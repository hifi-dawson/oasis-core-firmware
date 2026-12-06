// btstack.h on BlueZ 4, for the Surfans F28 (SONIX_BLUEZ4, its build alone).
//
// The F28's firmware has BlueZ 4.101 with HiBy's changes to its audio. Nothing of
// btstack.c applies there: no ObjectManager, no Adapter1 or Device1, and no
// bluealsa. What it has instead:
//
//   org.bluez.Manager on /, naming the adapter's object, whose path carries the
//   daemon's pid and so changes each time bluetoothd starts;
//   org.bluez.Adapter and org.bluez.Device, each with GetProperties, SetProperty
//   and a PropertyChanged signal of its own;
//   DeviceFound signals for what a search turns up, since a device seen is not an
//   object until something creates it;
//   org.bluez.Audio and org.bluez.AudioSink on a device, with a State.
//
// The sound goes through the ALSA plugin that comes with it (`type bluetooth`, see
// audio.c), which talks to bluetoothd over its own socket and encodes by itself.
// So there is no stream object to watch: an A2DP sink counts as there while its
// AudioSink says connected or playing, and the codec is the plugin's affair.
//
// The threading is btstack.c's: every call blocks and belongs to the Bluetooth
// worker; signals arrive on the reader thread, update the cache here and ring the
// change callback.
#ifdef SONIX_BLUEZ4
#include "btstack.h"

#include <ctype.h>
#include <dirent.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <time.h>
#include <unistd.h>

#include "src/gui/shell/gui.h"
#include "src/system/bluetooth/dbuslite.h"

#define BLUEZ "org.bluez"
#define MANAGER_IFACE "org.bluez.Manager"
#define ADAPTER_IFACE "org.bluez.Adapter"
#define DEVICE_IFACE "org.bluez.Device"
#define AUDIO_IFACE "org.bluez.Audio"
#define SINK_IFACE "org.bluez.AudioSink"
#define AGENT_IFACE "org.bluez.Agent"
#define AGENT_PATH "/org/sonix/bluetooth/agent"
#define AGENT_CAPABILITY "NoInputNoOutput"
#define UUID_A2DP_SINK "0000110b-0000-1000-8000-00805f9b34fb"
#define CALL_MS 8000
#define PATH_MAX_LEN 160
#define KNOWN_MAX 24
#define SINKS_MAX 4
// What the plugin runs at unless a pair of headphones asks otherwise: A2DP's
// mandatory rate, and the one every device takes.
#define STREAM_RATE 44100

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static dbus_conn_t *conn;
static void (*change_cb)(void);
static char adapter[PATH_MAX_LEN];
static btstack_device_t found[KNOWN_MAX]; // what the search has announced
static int found_count;
static char sinks[SINKS_MAX][BT_ADDR_MAX];
static int sink_count;
static bool keys_running;

static dbus_conn_t *connection(void) {
	pthread_mutex_lock(&lock);
	dbus_conn_t *c = conn;
	pthread_mutex_unlock(&lock);
	return c;
}

static void sleep_ms(int ms) {
	struct timespec ts = {ms / 1000, (long)(ms % 1000) * 1000000L};
	nanosleep(&ts, NULL);
}

static void note_change(void) {
	pthread_mutex_lock(&lock);
	void (*cb)(void) = change_cb;
	pthread_mutex_unlock(&lock);
	if (cb) {
		cb();
	}
}

// "/org/bluez/123/hci0/dev_AA_BB_CC_DD_EE_FF" gives "AA:BB:CC:DD:EE:FF".
static bool address_from_path(const char *path, char *out, size_t size) {
	const char *leaf = strstr(path, "/dev_");
	if (!leaf || strlen(leaf + 5) < 17 || size < 18) {
		return false;
	}
	memcpy(out, leaf + 5, 17);
	out[17] = '\0';
	for (char *p = out; *p; p++) {
		if (*p == '_') {
			*p = ':';
		}
	}
	return true;
}

static void sink_set(const char *address, bool there) {
	pthread_mutex_lock(&lock);
	int at = -1;
	for (int i = 0; i < sink_count; i++) {
		if (strcasecmp(sinks[i], address) == 0) {
			at = i;
		}
	}
	if (there && at < 0 && sink_count < SINKS_MAX) {
		snprintf(sinks[sink_count++], BT_ADDR_MAX, "%s", address);
	} else if (!there && at >= 0) {
		memmove(sinks[at], sinks[at + 1], (size_t)(sink_count - at - 1) * BT_ADDR_MAX);
		sink_count--;
	}
	pthread_mutex_unlock(&lock);
}

static bool state_is_up(const char *state) { return !strcmp(state, "connected") || !strcmp(state, "playing"); }

// An a{sv} of a device, from GetProperties or a DeviceFound. Alias wins over Name.
static void read_device_props(dbus_reader_t *r, btstack_device_t *dev) {
	dbus_array_iter_t props;
	if (!dbus_r_array_begin(r, "{sv}", &props)) {
		return;
	}
	while (dbus_r_array_more(r, &props)) {
		char key[64], sig[16];
		if (!dbus_r_string(r, key, sizeof(key)) || !dbus_r_signature(r, sig, sizeof(sig))) {
			return;
		}
		if (!strcmp(key, "Address") && !strcmp(sig, "s")) {
			dbus_r_string(r, dev->address, sizeof(dev->address));
		} else if ((!strcmp(key, "Alias") || !strcmp(key, "Name")) && !strcmp(sig, "s")) {
			char text[BT_DEV_NAME_MAX];
			dbus_r_string(r, text, sizeof(text));
			if (text[0] && (!strcmp(key, "Alias") || !dev->name[0])) {
				snprintf(dev->name, sizeof(dev->name), "%s", text);
			}
		} else if (!strcmp(key, "Paired") && !strcmp(sig, "b")) {
			dbus_r_bool(r, &dev->paired);
		} else if (!strcmp(key, "Trusted") && !strcmp(sig, "b")) {
			dbus_r_bool(r, &dev->trusted);
		} else if (!strcmp(key, "Connected") && !strcmp(sig, "b")) {
			dbus_r_bool(r, &dev->connected);
		} else if (!strcmp(key, "RSSI") && !strcmp(sig, "n")) {
			uint16_t raw = 0;
			dbus_r_u16(r, &raw);
			dev->rssi = (int)(int16_t)raw;
		} else if (!strcmp(key, "Class") && !strcmp(sig, "u")) {
			uint32_t raw = 0;
			dbus_r_u32(r, &raw);
			dev->cod = (unsigned)raw;
		} else if (!strcmp(key, "UUIDs") && !strcmp(sig, "as")) {
			dbus_array_iter_t uuids;
			if (dbus_r_array_begin(r, "s", &uuids)) {
				while (dbus_r_array_more(r, &uuids)) {
					char uuid[48];
					if (!dbus_r_string(r, uuid, sizeof(uuid))) {
						break;
					}
					if (!strcasecmp(uuid, UUID_A2DP_SINK)) {
						dev->audio_sink = true;
					}
				}
			}
		} else if (!dbus_r_skip(r, sig)) {
			return;
		}
	}
}

// Only the cache: a signal handler is on the reader thread and may not call out.
static void on_signal(dbus_conn_t *c, const dbus_msg_t *m, void *user) {
	(void)c;
	(void)user;
	dbus_reader_t r;
	dbus_reader_init(&r, m);

	if (!strcmp(m->interface, ADAPTER_IFACE) && !strcmp(m->member, "DeviceFound")) {
		btstack_device_t dev;
		memset(&dev, 0, sizeof(dev));
		if (!dbus_r_string(&r, dev.address, sizeof(dev.address))) {
			return;
		}
		read_device_props(&r, &dev);
		if (r.bad) {
			return;
		}
		pthread_mutex_lock(&lock);
		int at = -1;
		for (int i = 0; i < found_count; i++) {
			if (!strcasecmp(found[i].address, dev.address)) {
				at = i;
			}
		}
		if (at < 0 && found_count < KNOWN_MAX) {
			at = found_count++;
		}
		if (at >= 0) {
			found[at] = dev;
		}
		pthread_mutex_unlock(&lock);
		return;
	}

	if (!strcmp(m->interface, ADAPTER_IFACE) && !strcmp(m->member, "DeviceDisappeared")) {
		char address[BT_ADDR_MAX];
		if (dbus_r_string(&r, address, sizeof(address))) {
			pthread_mutex_lock(&lock);
			for (int i = 0; i < found_count; i++) {
				if (!strcasecmp(found[i].address, address)) {
					found[i] = found[--found_count];
					break;
				}
			}
			pthread_mutex_unlock(&lock);
		}
		return;
	}

	if (!strcmp(m->interface, SINK_IFACE) && !strcmp(m->member, "PropertyChanged")) {
		char name[32], sig[8], address[BT_ADDR_MAX];
		if (!address_from_path(m->path, address, sizeof(address)) || !dbus_r_string(&r, name, sizeof(name)) ||
			!dbus_r_signature(&r, sig, sizeof(sig))) {
			return;
		}
		if (!strcmp(name, "State") && !strcmp(sig, "s")) {
			char state[24];
			if (dbus_r_string(&r, state, sizeof(state))) {
				fprintf(stderr, "btstack: A2DP on %s is %s\n", address, state);
				if (strcmp(state, "connecting")) {
					sink_set(address, state_is_up(state));
				}
			}
		}
		note_change();
		return;
	}

	if (!strncmp(m->interface, "org.bluez.", 10)) {
		note_change();
	}
}

// Pairing, on the reader thread. A headset that wants a PIN wants the 0000 that
// HiBy's agent gives it; nothing here can ask anybody.
static void on_call(dbus_conn_t *c, const dbus_msg_t *m, void *user) {
	(void)user;
	if (strcmp(m->interface, AGENT_IFACE)) {
		dbus_error(c, m, "org.freedesktop.DBus.Error.UnknownInterface", "no such interface here");
		return;
	}
	if (!strcmp(m->member, "RequestPinCode")) {
		fprintf(stderr, "btstack: agent gives the PIN 0000\n");
		dbus_w_string(dbus_reply_begin(c, m, "s"), "0000");
		dbus_reply_send(c);
		return;
	}
	if (!strcmp(m->member, "RequestPasskey")) {
		dbus_w_u32(dbus_reply_begin(c, m, "u"), 0);
		dbus_reply_send(c);
		return;
	}
	static const char *const AGREED[] = {"Release", "Cancel", "RequestConfirmation", "Authorize", "ConfirmModeChange",
										 "DisplayPasskey", "DisplayPinCode"};
	for (size_t i = 0; i < sizeof(AGREED) / sizeof(AGREED[0]); i++) {
		if (!strcmp(m->member, AGREED[i])) {
			fprintf(stderr, "btstack: agent %s -> accepted\n", m->member);
			dbus_reply_begin(c, m, "");
			dbus_reply_send(c);
			return;
		}
	}
	dbus_error(c, m, "org.freedesktop.DBus.Error.UnknownMethod", "not implemented");
}

// The headphones' buttons. BlueZ 4 has no media player to call: it turns AVRCP
// into key presses on an input device of its own, named with the headphones'
// address. A headset that is never told what is playing sends PLAY for every tap,
// so play and pause are one toggle here.
static int open_key_device(const char *address) {
	DIR *d = opendir("/dev/input");
	struct dirent *e;
	int found = -1;
	while (d && found < 0 && (e = readdir(d))) {
		char node[300], name[64] = "";
		if (strncmp(e->d_name, "event", 5)) {
			continue;
		}
		snprintf(node, sizeof(node), "/dev/input/%s", e->d_name);
		int fd = open(node, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
		if (fd < 0) {
			continue;
		}
		if (ioctl(fd, EVIOCGNAME(sizeof(name) - 1), name) >= 0 && !strcasecmp(name, address)) {
			found = fd;
		} else {
			close(fd);
		}
	}
	if (d) {
		closedir(d);
	}
	return found;
}

static void *key_thread(void *unused) {
	(void)unused;
	struct sched_param normal = {0};
	pthread_setschedparam(pthread_self(), SCHED_OTHER, &normal); // not the worker's background priority
	int fd = -1;
	while (connection()) {
		char sink[BT_ADDR_MAX];
		if (fd < 0) {
			if (btstack_audio_sink(sink, sizeof(sink)) && (fd = open_key_device(sink)) >= 0) {
				fprintf(stderr, "btstack: the buttons of %s are listened to\n", sink);
			} else {
				sleep_ms(1000);
				continue;
			}
		}
		struct pollfd p = {fd, POLLIN, 0};
		int ready = poll(&p, 1, 1000);
		if (ready > 0 && (p.revents & (POLLERR | POLLHUP | POLLNVAL))) {
			close(fd);
			fd = -1;
			continue;
		}
		struct input_event ev;
		while (ready > 0 && read(fd, &ev, sizeof(ev)) == (ssize_t)sizeof(ev)) {
			if (ev.type != EV_KEY || ev.value != 1) {
				continue;
			}
			if (ev.code == KEY_PLAYCD || ev.code == KEY_PAUSECD) {
				gui_notify_key(GUI_KEY_PLAY_PAUSE);
			} else if (ev.code == KEY_NEXTSONG) {
				gui_notify_key(GUI_KEY_NEXT);
			} else if (ev.code == KEY_PREVIOUSSONG) {
				gui_notify_key(GUI_KEY_PREV);
			}
		}
		if (!btstack_audio_sink(sink, sizeof(sink))) {
			close(fd);
			fd = -1;
		}
	}
	if (fd >= 0) {
		close(fd);
	}
	pthread_mutex_lock(&lock);
	keys_running = false;
	pthread_mutex_unlock(&lock);
	return NULL;
}

bool btstack_open(void) {
	pthread_mutex_lock(&lock);
	bool already = conn && dbus_alive(conn);
	pthread_mutex_unlock(&lock);
	if (already) {
		return true;
	}
	btstack_close();
	dbus_conn_t *c = dbus_connect_system(NULL, on_call, NULL);
	if (!c) {
		return false;
	}
	dbus_set_signal_handler(c, on_signal, NULL);
	dbus_add_match(c, "type='signal',sender='org.bluez'");
	pthread_mutex_lock(&lock);
	conn = c;
	bool start_keys = !keys_running;
	keys_running = true;
	pthread_mutex_unlock(&lock);
	pthread_t t;
	if (start_keys) {
		if (pthread_create(&t, NULL, key_thread, NULL) == 0) {
			pthread_detach(t);
		} else {
			pthread_mutex_lock(&lock);
			keys_running = false;
			pthread_mutex_unlock(&lock);
		}
	}
	return true;
}

void btstack_close(void) {
	pthread_mutex_lock(&lock);
	dbus_conn_t *c = conn;
	conn = NULL;
	adapter[0] = '\0';
	found_count = 0;
	sink_count = 0;
	pthread_mutex_unlock(&lock);
	if (c) {
		dbus_disconnect(c);
	}
}

bool btstack_alive(void) {
	pthread_mutex_lock(&lock);
	bool live = conn && dbus_alive(conn);
	pthread_mutex_unlock(&lock);
	return live;
}

void btstack_set_change_cb(void (*cb)(void)) {
	pthread_mutex_lock(&lock);
	change_cb = cb;
	pthread_mutex_unlock(&lock);
}

bool btstack_service_ready(const char *name) {
	dbus_conn_t *c = connection();
	if (!c || !name) {
		return false;
	}
	dbus_writer_t *w =
		dbus_call_begin(c, "org.freedesktop.DBus", "/org/freedesktop/DBus", "org.freedesktop.DBus", "NameHasOwner", "s");
	dbus_w_string(w, name);
	if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
		return false;
	}
	dbus_reader_t r;
	dbus_reply_reader(c, &r);
	bool owned = false;
	return dbus_r_bool(&r, &owned) && owned;
}

bool btstack_wait_service(const char *name, int timeout_ms) {
	for (int waited = 0;; waited += 100) {
		if (btstack_service_ready(name)) {
			return true;
		}
		if (waited >= timeout_ms) {
			return false;
		}
		sleep_ms(100);
	}
}

// The adapter's object, asked for afresh: its path has bluetoothd's pid in it.
static bool adapter_path(char *out, size_t size) {
	dbus_conn_t *c = connection();
	if (!c) {
		return false;
	}
	dbus_call_begin(c, BLUEZ, "/", MANAGER_IFACE, "DefaultAdapter", "");
	if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
		return false;
	}
	dbus_reader_t r;
	dbus_reply_reader(c, &r);
	char path[PATH_MAX_LEN];
	if (!dbus_r_string(&r, path, sizeof(path))) {
		return false;
	}
	pthread_mutex_lock(&lock);
	snprintf(adapter, sizeof(adapter), "%s", path);
	pthread_mutex_unlock(&lock);
	snprintf(out, size, "%s", path);
	return true;
}

bool btstack_adapter_ready(void) {
	char path[PATH_MAX_LEN];
	return adapter_path(path, sizeof(path));
}

bool btstack_wait_adapter(int timeout_ms) {
	for (int waited = 0;; waited += 200) {
		if (btstack_adapter_ready()) {
			return true;
		}
		if (waited >= timeout_ms) {
			return false;
		}
		sleep_ms(200);
	}
}

bool btstack_register_agent(void) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN], err[DBUS_NAME_MAX];
	if (!c || !adapter_path(path, sizeof(path))) {
		return false;
	}
	dbus_writer_t *w = dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, "RegisterAgent", "os");
	dbus_w_path(w, AGENT_PATH);
	dbus_w_string(w, AGENT_CAPABILITY);
	if (!dbus_call_send(c, CALL_MS, err, sizeof(err)) && !strstr(err, "AlreadyExists")) {
		fprintf(stderr, "btstack: RegisterAgent refused: %s\n", err[0] ? err : "no reply");
		return false;
	}
	fprintf(stderr, "btstack: agent registered on %s\n", path);
	return true;
}

// SetProperty(name, value) on the object; `kind` is 'b', 'u' or 's'.
static bool set_property(const char *path, const char *iface, const char *name, char kind, bool b, unsigned u,
						 const char *s) {
	dbus_conn_t *c = connection();
	if (!c) {
		return false;
	}
	dbus_writer_t *w = dbus_call_begin(c, BLUEZ, path, iface, "SetProperty", "sv");
	dbus_w_string(w, name);
	if (kind == 'b') {
		dbus_w_variant_bool(w, b);
	} else if (kind == 'u') {
		dbus_w_variant_u32(w, u);
	} else {
		dbus_w_variant_string(w, s);
	}
	char err[DBUS_NAME_MAX];
	bool ok = dbus_call_send(c, CALL_MS, err, sizeof(err));
	if (!ok) {
		fprintf(stderr, "btstack: %s refused: %s\n", name, err[0] ? err : "no reply");
	}
	return ok;
}

static bool adapter_set(const char *name, char kind, bool b, unsigned u, const char *s) {
	char path[PATH_MAX_LEN];
	return adapter_path(path, sizeof(path)) && set_property(path, ADAPTER_IFACE, name, kind, b, u, s);
}

bool btstack_set_discoverable(bool on) { return adapter_set("Discoverable", 'b', on, 0, NULL); }
bool btstack_set_discoverable_timeout(unsigned seconds) {
	return adapter_set("DiscoverableTimeout", 'u', false, seconds, NULL);
}
bool btstack_set_pairable(bool on) { return adapter_set("Pairable", 'b', on, 0, NULL); }
bool btstack_set_alias(const char *alias) { return alias && alias[0] && adapter_set("Name", 's', false, 0, alias); }

bool btstack_get_powered(bool *out) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN];
	if (!c || !adapter_path(path, sizeof(path))) {
		return false;
	}
	dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, "GetProperties", "");
	if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
		return false;
	}
	dbus_reader_t r;
	dbus_reply_reader(c, &r);
	dbus_array_iter_t props;
	if (!dbus_r_array_begin(&r, "{sv}", &props)) {
		return false;
	}
	while (dbus_r_array_more(&r, &props)) {
		char key[64], sig[16];
		if (!dbus_r_string(&r, key, sizeof(key)) || !dbus_r_signature(&r, sig, sizeof(sig))) {
			return false;
		}
		if (!strcmp(key, "Powered") && !strcmp(sig, "b")) {
			return dbus_r_bool(&r, out);
		}
		if (!dbus_r_skip(&r, sig)) {
			return false;
		}
	}
	return false;
}

// Answered at once, and the adapter follows later: bluetoothd also brings it down
// by itself at its start when the last run left it off, so this is asked until it
// holds. Nothing else about the adapter can be set before it does.
bool btstack_set_powered(bool on) {
	bool now = false;
	if (on && btstack_get_powered(&now) && now) {
		return true; // and asked again it only says it is busy
	}
	bool ok = adapter_set("Powered", 'b', on, 0, NULL);
	for (int waited = 0; on && waited < 4000; waited += 100) {
		if (btstack_get_powered(&now) && now) {
			return true;
		}
		sleep_ms(100);
		if (waited % 1000 == 900) {
			ok = adapter_set("Powered", 'b', true, 0, NULL);
		}
	}
	return ok && !on;
}

bool btstack_discovery(bool on) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN], err[DBUS_NAME_MAX];
	if (!c || !adapter_path(path, sizeof(path))) {
		return false;
	}
	if (on) {
		pthread_mutex_lock(&lock);
		found_count = 0;
		pthread_mutex_unlock(&lock);
	}
	dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, on ? "StartDiscovery" : "StopDiscovery", "");
	if (dbus_call_send(c, CALL_MS, err, sizeof(err))) {
		return true;
	}
	// Asked for what is already so.
	return strstr(err, "InProgress") || (!on && (strstr(err, "NotAuthorized") || strstr(err, "NotReady")));
}

// The device objects bluez holds: everything paired, and what was connected.
static int list_devices(char out[][PATH_MAX_LEN], int max) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN];
	if (!c || !adapter_path(path, sizeof(path))) {
		return 0;
	}
	dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, "ListDevices", "");
	if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
		return 0;
	}
	dbus_reader_t r;
	dbus_reply_reader(c, &r);
	dbus_array_iter_t it;
	int count = 0;
	if (!dbus_r_array_begin(&r, "o", &it)) {
		return 0;
	}
	while (dbus_r_array_more(&r, &it)) {
		char one[PATH_MAX_LEN];
		if (!dbus_r_string(&r, one, sizeof(one))) {
			break;
		}
		if (count < max) {
			snprintf(out[count++], PATH_MAX_LEN, "%s", one);
		}
	}
	return count;
}

static bool device_props(const char *path, btstack_device_t *dev) {
	dbus_conn_t *c = connection();
	if (!c) {
		return false;
	}
	memset(dev, 0, sizeof(*dev));
	dbus_call_begin(c, BLUEZ, path, DEVICE_IFACE, "GetProperties", "");
	if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
		return false;
	}
	dbus_reader_t r;
	dbus_reply_reader(c, &r);
	read_device_props(&r, dev);
	return !r.bad && (dev->address[0] || address_from_path(path, dev->address, sizeof(dev->address)));
}

int btstack_devices(btstack_device_t *out, int max) {
	static char paths[KNOWN_MAX][PATH_MAX_LEN]; // the Bluetooth worker's alone
	if (!out || max <= 0) {
		return 0;
	}
	int listed = list_devices(paths, KNOWN_MAX), count = 0;
	for (int i = 0; i < listed && count < max; i++) {
		if (device_props(paths[i], &out[count])) {
			count++;
		}
	}
	int known = count;
	pthread_mutex_lock(&lock);
	for (int i = 0; i < found_count && count < max; i++) {
		bool have = false;
		for (int k = 0; k < known && !have; k++) {
			have = !strcasecmp(out[k].address, found[i].address);
		}
		if (!have) {
			out[count++] = found[i];
		}
	}
	pthread_mutex_unlock(&lock);
	return count;
}

// The device's object, when bluez has one.
static bool device_path(const char *address, char *out, size_t size) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN];
	if (!c || !address || !adapter_path(path, sizeof(path))) {
		return false;
	}
	dbus_w_string(dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, "FindDevice", "s"), address);
	if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
		return false;
	}
	dbus_reader_t r;
	dbus_reply_reader(c, &r);
	return dbus_r_string(&r, out, size);
}

static bool device_call(const char *address, const char *iface, const char *member, int timeout_ms, char *err_out,
						size_t err_size) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN], err[DBUS_NAME_MAX] = "";
	if (err_out && err_size) {
		err_out[0] = '\0';
	}
	if (!c || !device_path(address, path, sizeof(path))) {
		fprintf(stderr, "btstack: no object for %s\n", address ? address : "(null)");
		return false;
	}
	dbus_call_begin(c, BLUEZ, path, iface, member, "");
	bool ok = dbus_call_send(c, timeout_ms, err, sizeof(err));
	if (!ok) {
		fprintf(stderr, "btstack: %s.%s -> %s\n", iface, member, err[0] ? err : "no reply");
		if (err_out && err_size) {
			snprintf(err_out, err_size, "%s", err);
		}
	}
	return ok;
}

static bool remove_device(const char *address) {
	dbus_conn_t *c = connection();
	char device[PATH_MAX_LEN], path[PATH_MAX_LEN];
	if (!c || !device_path(address, device, sizeof(device)) || !adapter_path(path, sizeof(path))) {
		return false;
	}
	dbus_w_path(dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, "RemoveDevice", "o"), device);
	return dbus_call_send(c, CALL_MS, NULL, 0);
}

bool btstack_pair(const char *address, int timeout_ms) {
	dbus_conn_t *c = connection();
	char path[PATH_MAX_LEN], err[DBUS_NAME_MAX];
	if (!c || !address || !adapter_path(path, sizeof(path))) {
		return false;
	}
	for (int attempt = 0; attempt < 2; attempt++) {
		dbus_writer_t *w = dbus_call_begin(c, BLUEZ, path, ADAPTER_IFACE, "CreatePairedDevice", "sos");
		dbus_w_string(w, address);
		dbus_w_path(w, AGENT_PATH);
		dbus_w_string(w, AGENT_CAPABILITY);
		if (dbus_call_send(c, timeout_ms, err, sizeof(err))) {
			return true;
		}
		fprintf(stderr, "btstack: CreatePairedDevice -> %s\n", err[0] ? err : "no reply");
		if (!strstr(err, "AlreadyExists")) {
			return false;
		}
		// Known already: fine if paired, and otherwise made afresh, as an object
		// without a bond cannot be paired in place here.
		char device[PATH_MAX_LEN];
		btstack_device_t dev;
		if (device_path(address, device, sizeof(device)) && device_props(device, &dev) && dev.paired) {
			return true;
		}
		remove_device(address);
	}
	return false;
}

bool btstack_connect(const char *address, int timeout_ms, char *err_out, size_t err_size) {
	return device_call(address, AUDIO_IFACE, "Connect", timeout_ms, err_out, err_size);
}
bool btstack_connect_a2dp(const char *address, int timeout_ms) {
	return device_call(address, SINK_IFACE, "Connect", timeout_ms, NULL, 0);
}
bool btstack_connect_a2dp_source(const char *address, int timeout_ms) {
	(void)address;
	(void)timeout_ms;
	return false; // the F28 is offered as a source only
}
bool btstack_disconnect(const char *address) { return device_call(address, DEVICE_IFACE, "Disconnect", CALL_MS, NULL, 0); }

bool btstack_trust(const char *address, bool on) {
	char device[PATH_MAX_LEN];
	return device_path(address, device, sizeof(device)) && set_property(device, DEVICE_IFACE, "Trusted", 'b', on, 0, NULL);
}

bool btstack_set_device_alias(const char *address, const char *alias) {
	char device[PATH_MAX_LEN];
	return device_path(address, device, sizeof(device)) &&
		   set_property(device, DEVICE_IFACE, "Alias", 's', false, 0, alias ? alias : "");
}

bool btstack_remove(const char *address) {
	bool ok = remove_device(address);
	pthread_mutex_lock(&lock);
	for (int i = 0; i < found_count; i++) {
		if (!strcasecmp(found[i].address, address)) {
			found[i] = found[--found_count];
			break;
		}
	}
	pthread_mutex_unlock(&lock);
	return ok;
}

// ---------------------------------------------------------------------------
// the audio path
// ---------------------------------------------------------------------------

bool btstack_audio_sink(char *address_out, size_t size) {
	pthread_mutex_lock(&lock);
	bool there = sink_count > 0;
	if (there && address_out && size) {
		snprintf(address_out, size, "%s", sinks[0]);
	}
	pthread_mutex_unlock(&lock);
	return there;
}

// What the sinks say now, for a connection that opened after they came up.
void btstack_refresh_audio(void) {
	static char paths[KNOWN_MAX][PATH_MAX_LEN];
	dbus_conn_t *c = connection();
	if (!c) {
		return;
	}
	int listed = list_devices(paths, KNOWN_MAX);
	for (int i = 0; i < listed; i++) {
		char address[BT_ADDR_MAX];
		if (!address_from_path(paths[i], address, sizeof(address))) {
			continue;
		}
		dbus_call_begin(c, BLUEZ, paths[i], SINK_IFACE, "GetProperties", "");
		if (!dbus_call_send(c, CALL_MS, NULL, 0)) {
			continue; // not an audio device
		}
		dbus_reader_t r;
		dbus_reply_reader(c, &r);
		dbus_array_iter_t props;
		if (!dbus_r_array_begin(&r, "{sv}", &props)) {
			continue;
		}
		while (dbus_r_array_more(&r, &props)) {
			char key[32], sig[8];
			if (!dbus_r_string(&r, key, sizeof(key)) || !dbus_r_signature(&r, sig, sizeof(sig))) {
				break;
			}
			if (!strcmp(key, "State") && !strcmp(sig, "s")) {
				char state[24];
				if (dbus_r_string(&r, state, sizeof(state))) {
					sink_set(address, state_is_up(state));
				}
			} else if (!dbus_r_skip(&r, sig)) {
				break;
			}
		}
	}
}

bool btstack_stream_info(const char *address, bool receiving, btstack_stream_t *out) {
	char sink[BT_ADDR_MAX];
	if (receiving || !out || !btstack_audio_sink(sink, sizeof(sink)) || (address && strcasecmp(address, sink))) {
		return false;
	}
	memset(out, 0, sizeof(*out));
	out->rate = STREAM_RATE;
	out->channels = 2;
	out->bits = 16;
	return true;
}

bool btstack_audio_info(const char *address, char *out, size_t size) {
	btstack_stream_t s;
	if (!btstack_stream_info(address, false, &s)) {
		return false;
	}
	snprintf(out, size, "BlueZ's ALSA plugin, %u Hz, %u ch, %u bit", s.rate, s.channels, s.bits);
	return true;
}

// What BlueZ 5 and bluealsa give the other players and this stack has no way to.
bool btstack_audio_source(char *address_out, size_t size) {
	(void)address_out;
	(void)size;
	return false;
}
int btstack_transport_sending(const char *address, unsigned *serial_out) {
	(void)address;
	if (serial_out) {
		*serial_out = 0;
	}
	return -1;
}
bool btstack_media_command(const char *address, const char *member) {
	(void)address;
	(void)member;
	return false;
}
bool btstack_media_status(char *out, size_t size) {
	(void)out;
	(void)size;
	return false;
}
bool btstack_media_track(btstack_track_t *out) {
	(void)out;
	return false;
}
unsigned btstack_media_serial(void) { return 0; }
void btstack_refresh_media_status(const char *address) { (void)address; }
void btstack_forget_media(void) {}
void btstack_note_media_status(const char *status) { (void)status; }
int btstack_codecs(const char *address, char out[][BT_CODEC_NAME_MAX], int max, char *selected, size_t selected_size) {
	return btstack_codecs_dir(address, false, out, max, selected, selected_size);
}
int btstack_codecs_dir(const char *address, bool receiving, char out[][BT_CODEC_NAME_MAX], int max, char *selected,
					   size_t selected_size) {
	(void)address;
	(void)receiving;
	(void)out;
	(void)max;
	if (selected && selected_size) {
		selected[0] = '\0';
	}
	return 0;
}
bool btstack_select_codec_dir(const char *address, bool receiving, const char *codec) {
	(void)address;
	(void)receiving;
	(void)codec;
	return false;
}
bool btstack_select_codec(const char *address, const char *codec) {
	(void)address;
	(void)codec;
	return false;
}
bool btstack_pcm_volume_get(const char *address, bool receiving, int *out) {
	(void)address;
	(void)receiving;
	(void)out;
	return false;
}
bool btstack_pcm_volume_set(const char *address, bool receiving, int volume) {
	(void)address;
	(void)receiving;
	(void)volume;
	return false;
}
bool btstack_bluealsa_version(char *out, size_t size) {
	(void)out;
	(void)size;
	return false;
}
bool btstack_a2dp_streams(const char *address, char *out, size_t size) {
	(void)address;
	(void)out;
	(void)size;
	return false;
}
#endif /* SONIX_BLUEZ4 */
