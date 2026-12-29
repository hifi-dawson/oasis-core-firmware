/* A network's password and name reach wpa_supplicant as they were typed (D491): Sonix's own wifi.c, with this program in
 * wpa_cli's place, found on PATH as the player's is. It reads a value as wpa_supplicant 2.9 does, the version the R1, the
 * AP80 Pro Max and the M1 Plus have (wpa_config_parse_psk in wpa_supplicant/config.c, wpa_config_parse_string and
 * printf_encode in src/utils/common.c): what is between the first quote and the last, with nothing in it unescaped.
 * Built and run by tools/asan-check.sh.
 *
 *   wifi-password-test DIR     DIR: an empty folder of the test's */
#include "src/system/net/wifi.c"

#include <assert.h>

/* --- the player around it: no daemon, so everything goes to wpa_cli --- */
void clock_network_sync(void) {}
long config_get_int(const char *section, const char *key, long fallback) { (void)section, (void)key; return fallback; }
void config_set_int(const char *section, const char *key, long value) { (void)section, (void)key, (void)value; }
bool config_save(void) { return true; }
void logging_child_stdio(void) {}
bool power_screen_is_on(void) { return true; }
const sysinfo_model_t *sysinfo_model(void) { return NULL; }
bool sysserver_available(void) { return false; }
int sysserver_request(const char *command, char *reply, size_t size) { (void)command, (void)reply, (void)size; return -1; }
void thread_be_background(const char *name) { (void)name; }
void deadline_in_ms(struct timespec *out, unsigned int ms) { clock_gettime(CLOCK_REALTIME, out); out->tv_sec += ms / 1000 + 1; }

/* --- wpa_cli and the supplicant behind it. Network N is the files N.ssid and N.psk in the folder. --- */
static void put(const char *dir, const char *id, const char *what, const char *data, size_t len) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.%s", dir, id, what);
    FILE *f = fopen(path, "wb");
    assert(f && fwrite(data, 1, len, f) == len && !fclose(f));
}
static int got(const char *dir, const char *id, const char *what, char *data, size_t size) {
    char path[512];
    snprintf(path, sizeof(path), "%s/%s.%s", dir, id, what);
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    size_t n = fread(data, 1, size - 1, f);
    data[n] = 0;
    fclose(f);
    return (int)n;
}
static bool set_network(const char *dir, const char *id, const char *name, const char *value) {
    if (!strcmp(name, "psk")) {
        if (*value != '"') { /* the key itself */
            size_t n = strlen(value);
            if (n != 64 || strspn(value, "0123456789abcdefABCDEF") != 64)
                return false;
            put(dir, id, "psk", value, n);
            return true;
        }
        const char *end = strrchr(++value, '"');
        size_t n = end ? (size_t)(end - value) : strlen(value);
        if (n < 8 || n > 63)
            return false;
        for (size_t i = 0; i < n; i++)
            if ((unsigned char)value[i] < 32 || value[i] == 127)
                return false;
        put(dir, id, "psk", value, n);
        return true;
    }
    if (!strcmp(name, "ssid")) {
        const char *end = *value == '"' ? strrchr(value + 1, '"') : NULL;
        if (!end || end[1] || end - value - 1 > 32)
            return false;
        put(dir, id, "ssid", value + 1, (size_t)(end - value - 1));
        return true;
    }
    return true;
}
static int as_wpa_cli(int argc, char **argv) {
    const char *dir = getenv("WIFI_TEST_DIR"), *a = argc > 3 ? argv[3] : "";
    char ssid[64], id[16];
    if (!strcmp(a, "list_networks")) {
        printf("network id / ssid / bssid / flags\n");
        for (int i = 0; snprintf(id, sizeof(id), "%d", i) && got(dir, id, "ssid", ssid, sizeof(ssid)) >= 0; i++) {
            printf("%d\t", i);
            for (const char *p = ssid; *p; p++)
                printf(*p == '"' || *p == '\\' ? "\\%c" : "%c", *p);
            printf("\tany\t[DISABLED]\n");
        }
    } else if (!strcmp(a, "add_network")) {
        int i = 0;
        while (snprintf(id, sizeof(id), "%d", i) && got(dir, id, "ssid", ssid, sizeof(ssid)) >= 0)
            i++;
        printf("%d\n", i);
    } else if (!strcmp(a, "set_network"))
        puts(argc == 7 && set_network(dir, argv[4], argv[5], argv[6]) ? "OK" : "FAIL");
    else
        puts("OK");
    return 0;
}

/* --- the checks --- */
static const char *dir;
static int next_id, checks;
static void joins(const char *ssid, const char *password) {
    char id[16], had[128];
    int at = saved_network_id(ssid);
    snprintf(id, sizeof(id), "%d", at < 0 ? next_id++ : at);
    direct_result_t r = connect_direct(ssid, password);
    if (r != DIRECT_OK) {
        printf("%s with %s was refused\n", ssid, password);
        exit(1);
    }
    if (got(dir, id, "ssid", had, sizeof(had)) < 0 || strcmp(had, ssid)) {
        printf("the name %s was kept as %s\n", ssid, had);
        exit(1);
    }
    if (got(dir, id, "psk", had, sizeof(had)) < 0 || strcmp(had, password)) {
        printf("the password %s was kept as %s\n", password, had);
        exit(1);
    }
    assert(saved_network_id(ssid) == atoi(id)); /* and is found again by its name */
    checks++;
}
int main(int argc, char **argv) {
    const char *me = strrchr(argv[0], '/');
    if (!strcmp(me ? me + 1 : argv[0], "wpa_cli"))
        return as_wpa_cli(argc, argv);
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    dir = argv[1];
    char self[512], link[600], path[1024];
    ssize_t n = readlink("/proc/self/exe", self, sizeof(self) - 1);
    assert(n > 0);
    self[n] = 0;
    snprintf(link, sizeof(link), "%s/wpa_cli", dir);
    assert(!symlink(self, link));
    snprintf(path, sizeof(path), "%s:%s", dir, getenv("PATH"));
    setenv("PATH", path, 1);
    setenv("WIFI_TEST_DIR", dir, 1);

    /* Every character of a keyboard, each in a password of its own, inside it and at both its ends. */
    joins("Home", "plain password");
    for (int c = 32; c < 127; c++) {
        char password[16];
        snprintf(password, sizeof(password), "%cabc%cdef%c", c, c, c);
        joins("Home", password); /* the same network again: its password typed anew */
    }
    joins("Quotes", "\"\"\"\"\"\"\"\"");
    joins("Slashes", "\\\\\\\\\\\\\\\\");
    /* The shortest, the longest and the key itself; nothing shorter or longer. */
    char longest[64], key[65];
    memset(longest, '"', 63), longest[63] = 0;
    memset(key, 'a', 64), key[64] = 0;
    joins("Shortest", "12345678");
    joins("Longest", longest);
    joins("Key", key);
    key[0] = 'x';
    assert(connect_direct("Longer", key) == DIRECT_REFUSED && connect_direct("Longer", "1234567") == DIRECT_REFUSED);
    /* A network's name is a value like it. */
    next_id++; /* "Longer" has its name, and no password */
    joins("Dad's \"5G\" \\o/", "a\"b\\c$d_e");
    printf("OASIS_WIFI_PASSWORD_OK checks=%d\n", checks);
    return 0;
}
