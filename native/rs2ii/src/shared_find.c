/* Shared libraries found on the network (D327): see shared_find.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "shared_find.h"

#include <arpa/inet.h>
#include <errno.h>
#include <net/if.h>
#include <netinet/in.h>
#include <poll.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define GROUP "224.0.0.251"
#define SERVICE "_oasis-library._tcp.local"
#define PACKET 9000 /* what mDNS may send in one (RFC 6762 section 17) */
#define RECORDS_MOST 256
#define ADDRESSES 4
#define T_A 1
#define T_PTR 12
#define T_TXT 16
#define T_SRV 33
#define CACHE_FLUSH 0x8000

typedef struct {
    bool used;
    char name[300]; /* the instance, dotted as read_name gives it */
    char host[300];
    int port; /* 0: no SRV yet */
    bool txt, local_only;
    char id[64], title[SF_NAME], app[16], edition[16], v[8];
    int tracks;
    long long until; /* monotonic seconds: after it, not said again */
} Instance;
typedef struct {
    bool used;
    char name[300];
    uint32_t a[ADDRESSES];
    int n;
    long long until;
} Host;

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static Instance instances[SF_LIBRARIES];
static Host hosts[SF_LIBRARIES];
static unsigned serial;
static pthread_t thread;
static volatile bool running, stopping;
static char interface_name[IFNAMSIZ];
static uint16_t group_port = 5353;

static long long now_s(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (long long)t.tv_sec;
}
static unsigned get16(const uint8_t *b, int at) { return (unsigned)b[at] << 8 | b[at + 1]; }
static uint32_t get32(const uint8_t *b, int at) { return (uint32_t)get16(b, at) << 16 | get16(b, at + 2); }

/* A name read from a packet, dotted, a dot inside a label kept as \x01; compression followed with a budget. The offset
 * after it, or -1 (which a name too long for out is too). */
static int read_name(const uint8_t *b, int len, int at, char *out, int size) {
    int w = 0, budget = 32, after = -1, labels = 0;
    out[0] = 0;
    while (at >= 0 && at < len) {
        uint8_t n = b[at];
        if (n == 0)
            return after >= 0 ? after : at + 1;
        if ((n & 0xC0) == 0xC0) {
            if (at + 1 >= len || --budget <= 0)
                return -1;
            if (after < 0)
                after = at + 2;
            at = (n & 0x3F) << 8 | b[at + 1];
            continue;
        }
        if (n & 0xC0 || at + 1 + n > len || w + n + 2 > size)
            return -1;
        if (labels++)
            out[w++] = '.';
        for (int i = 0; i < n; i++)
            out[w++] = b[at + 1 + i] == '.' ? '\x01' : (char)b[at + 1 + i];
        out[w] = 0;
        at += 1 + n;
    }
    return -1;
}
static int put_name(uint8_t *b, int size, int at, const char *name) {
    for (const char *p = name; *p;) {
        const char *dot = strchr(p, '.');
        int n = dot ? (int)(dot - p) : (int)strlen(p);
        if (n <= 0 || n > 63 || at < 0 || at + 1 + n >= size)
            return -1;
        b[at++] = (uint8_t)n;
        for (int i = 0; i < n; i++)
            b[at++] = p[i] == '\x01' ? '.' : (uint8_t)p[i];
        p = dot ? dot + 1 : p + n;
    }
    if (at < 0 || at >= size)
        return -1;
    b[at++] = 0;
    return at;
}
static int put16(uint8_t *b, int size, int at, unsigned v) {
    if (at < 0 || at + 2 > size)
        return -1;
    b[at] = (uint8_t)(v >> 8);
    b[at + 1] = (uint8_t)v;
    return at + 2;
}

static Instance *instance_at(const char *name, bool make) {
    Instance *spare = NULL;
    for (int i = 0; i < SF_LIBRARIES; i++) {
        if (instances[i].used && !strcasecmp(instances[i].name, name))
            return &instances[i];
        if (!instances[i].used && !spare)
            spare = &instances[i];
    }
    if (!make || !spare)
        return NULL;
    *spare = (Instance){.used = true, .tracks = -1};
    snprintf(spare->name, sizeof(spare->name), "%s", name);
    return spare;
}
static Host *host_at(const char *name, bool make) {
    Host *spare = NULL;
    for (int i = 0; i < SF_LIBRARIES; i++) {
        if (hosts[i].used && !strcasecmp(hosts[i].name, name))
            return &hosts[i];
        if (!hosts[i].used && !spare)
            spare = &hosts[i];
    }
    if (!make || !spare)
        return NULL;
    *spare = (Host){.used = true};
    snprintf(spare->name, sizeof(spare->name), "%s", name);
    return spare;
}
/* Whether a name is an instance of the service's: something, then the service's own labels. */
static bool of_service(const char *name) {
    size_t n = strlen(name), s = strlen(SERVICE);
    return n > s + 1 && name[n - s - 1] == '.' && !strcasecmp(name + n - s, SERVICE);
}
static bool is_localhost(const char *host) { return !strcasecmp(host, "localhost") || !strcasecmp(host, "localhost.local"); }

/* A value of a TXT record, only text: a control character is a space. */
static void take_value(char *out, size_t size, const uint8_t *p, int n) {
    size_t k = (size_t)n < size - 1 ? (size_t)n : size - 1;
    while (k < (size_t)n && k > 0 && (p[k] & 0xC0) == 0x80) /* never half a letter */
        k--;
    for (size_t i = 0; i < k; i++)
        out[i] = p[i] < 0x20 || p[i] == 0x7f ? ' ' : (char)p[i];
    out[k] = 0;
}
static void take_txt(Instance *it, const uint8_t *p, int n) {
    it->id[0] = it->title[0] = it->app[0] = it->edition[0] = it->v[0] = 0;
    it->tracks = -1;
    for (int at = 0; at < n;) {
        int k = p[at++];
        if (at + k > n)
            break;
        const uint8_t *s = p + at, *eq = memchr(s, '=', (size_t)k);
        at += k;
        if (!eq)
            continue;
        int key = (int)(eq - s), left = k - key - 1;
        const struct {
            const char *key;
            char *to;
            size_t size;
        } FIELDS[] = {{"v", it->v, sizeof(it->v)}, {"id", it->id, sizeof(it->id)}, {"name", it->title, sizeof(it->title)},
                      {"app", it->app, sizeof(it->app)}, {"edition", it->edition, sizeof(it->edition)}};
        for (size_t i = 0; i < sizeof(FIELDS) / sizeof(FIELDS[0]); i++)
            if ((size_t)key == strlen(FIELDS[i].key) && !strncasecmp((const char *)s, FIELDS[i].key, (size_t)key))
                take_value(FIELDS[i].to, FIELDS[i].size, eq + 1, left);
        if (key == 6 && !strncasecmp((const char *)s, "tracks", 6)) {
            char t[16];
            take_value(t, sizeof(t), eq + 1, left);
            char *stop;
            long v = strtol(t, &stop, 10);
            it->tracks = t[0] && !*stop && v >= 0 && v < 100000000 ? (int)v : -1;
        }
    }
    it->txt = true;
}

void sf_packet(const uint8_t *b, int len, uint32_t from, uint32_t local) {
    if (len < 12 || !(get16(b, 2) & 0x8000)) /* a question */
        return;
    bool from_here = (ntohl(from) >> 24) == 127 || (local && from == local);
    int questions = (int)get16(b, 4), records = (int)get16(b, 6) + (int)get16(b, 8) + (int)get16(b, 10), at = 12;
    char name[300], target[300];
    for (int i = 0; i < questions; i++) {
        at = i < 32 ? read_name(b, len, at, name, sizeof(name)) : -1;
        if (at < 0 || at + 4 > len)
            return;
        at += 4;
    }
    if (records > RECORDS_MOST)
        records = RECORDS_MOST;
    long long now = now_s();
    pthread_mutex_lock(&mu);
    Instance was[SF_LIBRARIES];
    Host was_hosts[SF_LIBRARIES];
    memcpy(was, instances, sizeof(was));
    memcpy(was_hosts, hosts, sizeof(was_hosts));
    /* Three times over, as records come in any order: the instances, then what each is, then where its host is. */
    bool flushed[SF_LIBRARIES] = {0};
    for (int pass = 0; pass < 3; pass++) {
        int p = at;
        for (int i = 0; i < records; i++) {
            p = read_name(b, len, p, name, sizeof(name));
            if (p < 0 || p + 10 > len)
                break;
            unsigned type = get16(b, p), cls = get16(b, p + 2);
            uint32_t ttl = get32(b, p + 4);
            int n = (int)get16(b, p + 8), rd = p + 10;
            if (rd + n > len)
                break;
            p = rd + n;
            if ((cls & 0x7FFF) != 1)
                continue;
            long long until = now + (ttl > 86400 ? 86400 : (long long)ttl);
            if (pass == 0 && type == T_PTR && !strcasecmp(name, SERVICE) && read_name(b, len, rd, target, sizeof(target)) >= 0 &&
                of_service(target)) {
                Instance *it = instance_at(target, ttl > 0);
                if (it && !ttl)
                    it->used = false; /* goodbye */
                else if (it && until > it->until)
                    it->until = until;
            } else if (pass == 1 && type == T_SRV && n > 6 && of_service(name)) {
                Instance *it = instance_at(name, ttl > 0);
                if (it && ttl && read_name(b, len, rd + 6, target, sizeof(target)) >= 0) {
                    it->port = (int)get16(b, rd + 4);
                    it->local_only = is_localhost(target) && !from_here;
                    snprintf(it->host, sizeof(it->host), "%s", target);
                    if (until > it->until)
                        it->until = until;
                } else if (it && !ttl)
                    it->used = false;
            } else if (pass == 1 && type == T_TXT && of_service(name)) {
                Instance *it = instance_at(name, false);
                if (it && ttl)
                    take_txt(it, b + rd, n);
            } else if (pass == 2 && type == T_A && n == 4) {
                bool ours = false; /* only the hosts of libraries: the network is full of others */
                for (int k = 0; k < SF_LIBRARIES; k++)
                    ours = ours || (instances[k].used && !strcasecmp(instances[k].host, name));
                Host *h = ours ? host_at(name, true) : NULL;
                uint32_t a;
                memcpy(&a, b + rd, 4);
                if (!h || !ttl)
                    continue;
                if ((cls & CACHE_FLUSH) && !flushed[h - hosts]) {
                    flushed[h - hosts] = true;
                    h->n = 0;
                }
                bool have = false;
                for (int k = 0; k < h->n; k++)
                    have = have || h->a[k] == a;
                if (!have && h->n < ADDRESSES)
                    h->a[h->n++] = a;
                /* Where the packet came from is an address that answers: put first. */
                for (int k = 1; k < h->n; k++)
                    if (h->a[k] == from) {
                        h->a[k] = h->a[0];
                        h->a[0] = from;
                    }
                h->until = until;
            }
        }
    }
    /* A host no library has any more makes room. */
    for (int i = 0; i < SF_LIBRARIES; i++) {
        bool wanted = false;
        for (int k = 0; k < SF_LIBRARIES; k++)
            wanted = wanted || (instances[k].used && hosts[i].used && !strcasecmp(instances[k].host, hosts[i].name));
        if (!wanted)
            hosts[i].used = false;
    }
    /* Moved only by what would show: a time put off is not a change. */
    bool moved = false;
    for (int i = 0; i < SF_LIBRARIES; i++) {
        const Instance *x = &was[i], *y = &instances[i];
        moved = moved || x->used != y->used ||
                (y->used && (x->port != y->port || strcmp(x->host, y->host) || strcmp(x->id, y->id) || strcmp(x->title, y->title) ||
                             strcmp(x->app, y->app) || strcmp(x->edition, y->edition) || x->tracks != y->tracks));
        moved = moved || was_hosts[i].used != hosts[i].used || (hosts[i].used && was_hosts[i].a[0] != hosts[i].a[0]);
    }
    if (moved)
        serial++;
    pthread_mutex_unlock(&mu);
}

/* Under mu. */
static bool fill(const Instance *it, SfLibrary *out) {
    if (!it->used || !it->port || !it->txt || it->local_only || !it->id[0] || strcmp(it->v, "1"))
        return false;
    const Host *h = NULL;
    for (int i = 0; i < SF_LIBRARIES && !h; i++)
        if (hosts[i].used && hosts[i].n && !strcasecmp(hosts[i].name, it->host))
            h = &hosts[i];
    if (!h)
        return false;
    *out = (SfLibrary){.port = it->port, .tracks = it->tracks};
    snprintf(out->id, sizeof(out->id), "%s", it->id);
    snprintf(out->name, sizeof(out->name), "%s", it->title[0] ? it->title : it->id);
    snprintf(out->app, sizeof(out->app), "%s", it->app);
    snprintf(out->edition, sizeof(out->edition), "%s", it->edition);
    return inet_ntop(AF_INET, &h->a[0], out->host, sizeof(out->host)) != NULL;
}
int sf_list(SfLibrary *out, int max) {
    int n = 0;
    pthread_mutex_lock(&mu);
    for (int i = 0; i < SF_LIBRARIES && n < max; i++) {
        SfLibrary one;
        if (!fill(&instances[i], &one))
            continue;
        bool twice = false;
        for (int k = 0; k < n; k++)
            twice = twice || !strcmp(out[k].id, one.id);
        if (twice)
            continue;
        int k = n++;
        for (; k > 0 && strcasecmp(out[k - 1].name, one.name) > 0; k--)
            out[k] = out[k - 1];
        out[k] = one;
    }
    pthread_mutex_unlock(&mu);
    return n;
}
bool sf_by_id(const char *id, SfLibrary *out) {
    bool got = false;
    pthread_mutex_lock(&mu);
    for (int i = 0; id && i < SF_LIBRARIES && !got; i++)
        got = instances[i].used && !strcmp(instances[i].id, id) && fill(&instances[i], out);
    pthread_mutex_unlock(&mu);
    return got;
}
unsigned sf_serial(void) {
    pthread_mutex_lock(&mu);
    unsigned s = serial;
    pthread_mutex_unlock(&mu);
    return s;
}
void sf_reset(void) {
    pthread_mutex_lock(&mu);
    memset(instances, 0, sizeof(instances));
    memset(hosts, 0, sizeof(hosts));
    serial++;
    pthread_mutex_unlock(&mu);
}
void sf_expire(long long now) {
    pthread_mutex_lock(&mu);
    for (int i = 0; i < SF_LIBRARIES; i++)
        if (instances[i].used && instances[i].until <= now) {
            instances[i].used = false;
            serial++;
        }
    pthread_mutex_unlock(&mu);
}

int sf_question(uint8_t *out, int size) {
    int at = 12, asked = 1;
    if (size < 12)
        return 0;
    memset(out, 0, 12);
    at = put_name(out, size, at, SERVICE);
    at = put16(out, size, at, T_PTR);
    at = put16(out, size, at, 1);
    /* What an instance known still lacks, by name. */
    pthread_mutex_lock(&mu);
    for (int i = 0; i < SF_LIBRARIES; i++) {
        const Instance *it = &instances[i];
        bool known = false;
        for (int k = 0; k < SF_LIBRARIES; k++)
            known = known || (hosts[k].used && hosts[k].n && !strcasecmp(hosts[k].name, it->host));
        const struct {
            bool lacks;
            const char *name;
            unsigned type;
        } ASK[] = {{it->used && !it->port, it->name, T_SRV}, {it->used && !it->txt, it->name, T_TXT},
                   {it->used && it->port && !it->local_only && !known, it->host, T_A}};
        for (int k = 0; k < 3; k++) {
            if (!ASK[k].lacks)
                continue;
            int next = put_name(out, size, at, ASK[k].name);
            next = put16(out, size, next, ASK[k].type);
            next = put16(out, size, next, 1);
            if (next < 0)
                continue; /* no room: at the next question */
            at = next;
            asked++;
        }
    }
    pthread_mutex_unlock(&mu);
    if (at < 0)
        return 0;
    put16(out, size, 4, (unsigned)asked);
    return at;
}

/* ---- The socket and its thread ---- */

static uint32_t local_address(void) {
    static const char *const defaults[] = {"wlan0", "wlan1", "eth0"};
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    uint32_t a = 0;
    if (fd < 0)
        return 0;
    for (int i = 0; i < 3 && !a; i++) {
        struct ifreq r;
        memset(&r, 0, sizeof(r));
        snprintf(r.ifr_name, sizeof(r.ifr_name), "%s", interface_name[0] ? interface_name : defaults[i]);
        if (!ioctl(fd, SIOCGIFADDR, &r))
            a = ((struct sockaddr_in *)&r.ifr_addr)->sin_addr.s_addr;
        if (interface_name[0])
            break;
    }
    close(fd);
    return a;
}
static int open_socket(uint32_t address) {
    int fd = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0), one = 1;
    if (fd < 0)
        return -1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
#ifdef SO_REUSEPORT
    setsockopt(fd, SOL_SOCKET, SO_REUSEPORT, &one, sizeof(one));
#endif
    struct sockaddr_in a = {.sin_family = AF_INET, .sin_port = htons(group_port), .sin_addr.s_addr = htonl(INADDR_ANY)};
    struct ip_mreq m = {.imr_multiaddr.s_addr = inet_addr(GROUP), .imr_interface.s_addr = address};
    unsigned char ttl = 255;
    struct in_addr out_if = {.s_addr = address};
    if (bind(fd, (struct sockaddr *)&a, sizeof(a)) || setsockopt(fd, IPPROTO_IP, IP_ADD_MEMBERSHIP, &m, sizeof(m))) {
        printf("OASIS_SHARED mdns: cannot listen on %u: %s\n", group_port, strerror(errno));
        close(fd);
        return -1;
    }
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &out_if, sizeof(out_if));
    return fd;
}
static void *finding(void *unused) {
    (void)unused;
    static const int AFTER[] = {0, 1, 2, 6}; /* 0, 1, 3 and 9 s in, then every 20 */
    uint8_t *in = malloc(PACKET), out[1400];
    int fd = -1, asked = 0;
    uint32_t bound = 0;
    long long next = 0;
    while (in && !stopping) {
        uint32_t a = local_address();
        if (a != bound) {
            if (fd >= 0)
                close(fd);
            fd = a ? open_socket(a) : -1;
            bound = fd >= 0 ? a : 0;
            asked = 0;
            next = 0;
        }
        if (fd < 0) {
            usleep(250 * 1000);
            continue;
        }
        long long now = now_s();
        if (now >= next) {
            sf_expire(now);
            int n = sf_question(out, sizeof(out));
            struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(group_port), .sin_addr.s_addr = inet_addr(GROUP)};
            if (n > 0)
                sendto(fd, out, (size_t)n, 0, (struct sockaddr *)&to, sizeof(to));
            asked++;
            next = now + (asked < 4 ? AFTER[asked] : 20);
        }
        struct pollfd p = {.fd = fd, .events = POLLIN};
        if (poll(&p, 1, 250) <= 0)
            continue;
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        ssize_t got = recvfrom(fd, in, PACKET, 0, (struct sockaddr *)&from, &from_len);
        if (got > 0 && ntohs(from.sin_port) == group_port)
            sf_packet(in, (int)got, from.sin_addr.s_addr, bound);
    }
    if (fd >= 0)
        close(fd);
    free(in);
    return NULL;
}
bool sf_start(const char *interface, uint16_t mdns_port) {
    if (running)
        return true;
    snprintf(interface_name, sizeof(interface_name), "%s", interface ? interface : "");
    group_port = mdns_port ? mdns_port : 5353;
    stopping = false;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setstacksize(&attr, 256 * 1024);
    running = !pthread_create(&thread, &attr, finding, NULL);
    pthread_attr_destroy(&attr);
    return running;
}
void sf_stop(void) {
    if (!running)
        return;
    stopping = true;
    pthread_join(thread, NULL);
    running = false;
    /* What was found goes: by the next time it may be elsewhere. */
    sf_reset();
}
bool sf_running(void) { return running; }
