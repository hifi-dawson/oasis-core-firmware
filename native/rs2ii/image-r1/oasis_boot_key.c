// oasis_boot_key: whether the R1's Volume down is held, for its image's sonix_player.sh and for
// alone.sh (oasis-core's D166).
//
//     oasis_boot_key && echo held
//
// Held at power-on, it starts SonixOS where Oasis would otherwise start. The RS2 II's program of
// this name reads its lowest side button's pin; the R1 has no key that can do that job. Its Next is
// on PC28, the pin the chip reads at power-on for its USB boot mode, and Volume up's reading on the
// analog key line starts the recovery. Volume down is on that line at 1000 mV, which neither the
// chip nor the boot loader acts on (its window is 1600 to 1800 mV), so it can be held from the first
// moment. Asked of the line's input device, "jz adc keyboard": its driver polls the line, so a key
// already down when it loaded has been seen and counts as held.
//
// Exits 0 when held. Anything else, or anything it cannot read, is 1: the player starts as it was
// going to. Freestanding, like sonix_launch: no libc and no loader, so it works whatever a bad
// update has done to the rest.

#include <asm/ioctl.h>
#include <asm/unistd.h>

#define O_RDONLY 0
#define KEY_VOLUMEDOWN 114
#define EVIOCGNAME(len) _IOC(_IOC_READ, 'E', 0x06, len)
#define EVIOCGKEY(len) _IOC(_IOC_READ, 'E', 0x18, len)
#define THE_DEVICE "jz adc keyboard"

static long sys3(long n, long a, long b, long c) {
	register long r4 __asm__("$4") = a;
	register long r5 __asm__("$5") = b;
	register long r6 __asm__("$6") = c;
	register long r7 __asm__("$7");
	register long r2 __asm__("$2");
	__asm__ __volatile__("addu $2, $0, %2\n\tsyscall"
						 : "=&r"(r2), "=r"(r7)
						 : "ir"(n), "r"(r4), "r"(r5), "r"(r6)
						 : "$1", "$3", "$8", "$9", "$10", "$11", "$12", "$13", "$14", "$15", "$24", "$25", "hi",
						   "lo", "memory");
	return r7 && r2 > 0 ? -r2 : r2;
}

static char path[] = "/dev/input/event0"; // static: a local copy would need memcpy
static char name[32];
static unsigned char keys[96]; // KEY_MAX + 1 bits

static int is_the_device(void) {
	const char *want = THE_DEVICE;
	int i = 0;
	while (want[i] && name[i] == want[i])
		i++;
	return !want[i] && !name[i];
}

void __start(void) {
	int held = 0;
	for (char n = '0'; n <= '9' && !held; n++) {
		path[sizeof(path) - 2] = n;
		long fd = sys3(__NR_open, (long)path, O_RDONLY, 0);
		if (fd < 0)
			continue;
		for (unsigned i = 0; i < sizeof(name); i++)
			name[i] = 0;
		if (sys3(__NR_ioctl, fd, EVIOCGNAME(sizeof(name) - 1), (long)name) > 0 && is_the_device() &&
			sys3(__NR_ioctl, fd, EVIOCGKEY(sizeof(keys)), (long)keys) >= 0)
			held = keys[KEY_VOLUMEDOWN / 8] >> (KEY_VOLUMEDOWN % 8) & 1;
		sys3(__NR_close, fd, 0, 0);
	}
	sys3(__NR_exit, held ? 0 : 1, 0, 0);
	for (;;) {
	}
}
