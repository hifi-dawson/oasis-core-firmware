/* Wi-Fi sync found on the network (D297): see wifi_sync_mdns.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "wifi_sync_mdns.h"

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
#define SERVICE "_oasis-sync._tcp.local"
#define SERVICES_META "_services._dns-sd._udp.local"
#define BUF 1500
/* RFC 6762's: 120 s for what names a host (SRV, A), 75 minutes for the rest. One-shot queriers get 10 s at most. */
#define TTL_HOST 120
#define TTL_OTHER 4500
#define TTL_LEGACY 10
#define T_A 1
#define T_PTR 12
#define T_TXT 16
#define T_SRV 33
#define T_ANY 255
#define CLASS_IN 1
#define CACHE_FLUSH 0x8000
#define UNICAST_ASKED 0x8000

static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_t thread;
static volatile bool running, stopping;
static bool announce_due;
static char instance_full[160], host_full[96], interface_name[IFNAMSIZ];
static uint16_t service_port, group_port = 5353;
static char txt_data[WS_MDNS_TXT_MAX][256];
static int txt_count;
static uint32_t answering; /* the address in use, network order */

/* ---- Names ---- */

/* The wire form of a dotted name whose first label may hold anything but a dot (an instance): no compression. */
static int put_name(uint8_t *b, int size, int at, const char *name) {
    const char *p = name;
    while (*p) {
        const char *dot = strchr(p, '.');
        int n = dot ? (int)(dot - p) : (int)strlen(p);
        if (n <= 0 || n > 63 || at < 0 || at + 1 + n >= size)
            return -1;
        b[at++] = (uint8_t)n;
        memcpy(b + at, p, (size_t)n);
        at += n;
        p = dot ? dot + 1 : p + n;
    }
    if (at < 0 || at >= size)
        return -1;
    b[at++] = 0;
    return at;
}
/* Instances and services are written as their labels: "<instance>" then the service's own labels. */
static int put_instance(uint8_t *b, int size, int at) {
    const char *label = instance_full; /* "<instance>\x01_oasis-sync._tcp.local": the first label kept whole */
    const char *end = strchr(label, '\x01');
    int n = end ? (int)(end - label) : 0;
    if (n <= 0 || n > 63 || at < 0 || at + 1 + n >= size)
        return -1;
    b[at++] = (uint8_t)n;
    memcpy(b + at, label, (size_t)n);
    return put_name(b, size, at + n, SERVICE);
}
static int put16(uint8_t *b, int size, int at, unsigned v) {
    if (at < 0 || at + 2 > size)
        return -1;
    b[at] = (uint8_t)(v >> 8);
    b[at + 1] = (uint8_t)v;
    return at + 2;
}
static int put32(uint8_t *b, int size, int at, uint32_t v) {
    at = put16(b, size, at, v >> 16);
    return put16(b, size, at, v & 0xffff);
}
static unsigned get16(const uint8_t *b, int at) { return (unsigned)b[at] << 8 | b[at + 1]; }

/* A name read from a packet, dotted, compression followed with a budget; the first label may hold dots, which are
 * kept as \x01 so an instance whose name has a dot still compares whole. Returns the offset after it, or -1. */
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
        if (n & 0xC0 || at + 1 + n > len)
            return -1;
        if (labels++ && w + 1 < size)
            out[w++] = '.';
        for (int i = 0; i < n && w + 1 < size; i++)
            out[w++] = b[at + 1 + i] == '.' ? '\x01' : (char)b[at + 1 + i];
        out[w] = 0;
        at += 1 + n;
    }
    return -1;
}
/* A name as read_name gives it (a dot in a label kept as \x01) written out again. */
static int put_dotted(uint8_t *b, int size, int at, const char *name) {
    const char *p = name;
    while (*p) {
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
/* Whether a name read from a packet is the instance's (its first label as given, the rest the service's). */
static bool is_instance(const char *asked) {
    const char *end = strchr(instance_full, '\x01');
    size_t n = end ? (size_t)(end - instance_full) : 0;
    char first[64];
    if (!n || n >= sizeof(first))
        return false;
    memcpy(first, instance_full, n);
    first[n] = 0;
    for (size_t i = 0; i < n; i++)
        if (first[i] == '.')
            first[i] = '\x01';
    return !strncasecmp(asked, first, n) && asked[n] == '.' && !strcasecmp(asked + n + 1, SERVICE);
}

/* ---- Records ---- */

enum { R_PTR = 1, R_SRV = 2, R_TXT = 4, R_A = 8, R_META = 16 };

static int put_record(uint8_t *b, int size, int at, int which, uint32_t ttl, bool flush, uint32_t address) {
    int len_at;
    switch (which) {
    case R_META:
        at = put_name(b, size, at, SERVICES_META);
        at = put16(b, size, at, T_PTR);
        at = put16(b, size, at, CLASS_IN);
        at = put32(b, size, at, ttl);
        len_at = at;
        at = put16(b, size, at, 0);
        at = put_name(b, size, at, SERVICE);
        break;
    case R_PTR:
        at = put_name(b, size, at, SERVICE);
        at = put16(b, size, at, T_PTR);
        at = put16(b, size, at, CLASS_IN); /* shared: never a cache flush */
        at = put32(b, size, at, ttl);
        len_at = at;
        at = put16(b, size, at, 0);
        at = put_instance(b, size, at);
        break;
    case R_SRV:
        at = put_instance(b, size, at);
        at = put16(b, size, at, T_SRV);
        at = put16(b, size, at, CLASS_IN | (flush ? CACHE_FLUSH : 0));
        at = put32(b, size, at, ttl);
        len_at = at;
        at = put16(b, size, at, 0);
        at = put16(b, size, at, 0); /* priority */
        at = put16(b, size, at, 0); /* weight */
        at = put16(b, size, at, service_port);
        at = put_name(b, size, at, host_full);
        break;
    case R_TXT:
        at = put_instance(b, size, at);
        at = put16(b, size, at, T_TXT);
        at = put16(b, size, at, CLASS_IN | (flush ? CACHE_FLUSH : 0));
        at = put32(b, size, at, ttl);
        len_at = at;
        at = put16(b, size, at, 0);
        if (!txt_count && at >= 0 && at < size)
            b[at++] = 0; /* RFC 6763: never empty, one empty string */
        for (int i = 0; i < txt_count && at >= 0; i++) {
            size_t n = strlen(txt_data[i]);
            if (n > 255 || at + 1 + (int)n > size)
                return -1;
            b[at++] = (uint8_t)n;
            memcpy(b + at, txt_data[i], n);
            at += (int)n;
        }
        break;
    case R_A:
        at = put_name(b, size, at, host_full);
        at = put16(b, size, at, T_A);
        at = put16(b, size, at, CLASS_IN | (flush ? CACHE_FLUSH : 0));
        at = put32(b, size, at, ttl);
        len_at = at;
        at = put16(b, size, at, 4);
        if (at >= 0 && at + 4 <= size) {
            memcpy(b + at, &address, 4); /* already in network order */
            at += 4;
        } else
            at = -1;
        break;
    default:
        return -1;
    }
    if (at < 0 || len_at < 0)
        return -1;
    put16(b, size, len_at, (unsigned)(at - len_at - 2));
    return at;
}

/* A response: answers, then additional records, none of them twice. */
static int put_response(uint8_t *b, int size, unsigned id, const uint8_t *question, int question_len, int answers,
                        int additional, uint32_t ttl_cap, bool legacy, uint32_t address) {
    additional &= ~answers;
    int na = 0, nx = 0;
    for (int bit = 1; bit <= R_META; bit <<= 1) {
        na += !!(answers & bit);
        nx += !!(additional & bit);
    }
    int at = put16(b, size, 0, id);
    at = put16(b, size, at, 0x8400); /* a response, authoritative */
    at = put16(b, size, at, question ? 1 : 0);
    at = put16(b, size, at, (unsigned)na);
    at = put16(b, size, at, 0);
    at = put16(b, size, at, (unsigned)nx);
    if (question && at >= 0) {
        if (at + question_len > size)
            return -1;
        memcpy(b + at, question, (size_t)question_len);
        at += question_len;
    }
    for (int pass = 0; pass < 2; pass++)
        for (int bit = 1; bit <= R_META && at >= 0; bit <<= 1) {
            if (!((pass ? additional : answers) & bit))
                continue;
            uint32_t ttl = bit == R_SRV || bit == R_A ? TTL_HOST : TTL_OTHER;
            if (ttl > ttl_cap)
                ttl = ttl_cap;
            /* A one-shot querier is told no cache flush: it is not a responder. */
            at = put_record(b, size, at, bit, ttl, !legacy, address);
        }
    return at;
}

int ws_mdns_answer(const uint8_t *in, int len, bool from_mdns_port, uint32_t address, uint8_t *out, int size,
                   bool *unicast) {
    *unicast = false;
    if (len < 12 || (get16(in, 2) & 0x8000) || !address) /* a response, or nothing to say */
        return 0;
    unsigned questions = get16(in, 4);
    int at = 12, answers = 0, additional = 0;
    bool qu = false;
    /* The first question answered, written out again for a one-shot querier (RFC 6762 section 6.7): its own bytes
     * may point elsewhere in its packet. */
    uint8_t echo[320];
    int echo_len = 0;
    pthread_mutex_lock(&mu);
    for (unsigned i = 0; i < questions && i < 32; i++) {
        char asked[300];
        at = read_name(in, len, at, asked, sizeof(asked));
        if (at < 0 || at + 4 > len)
            break;
        unsigned type = get16(in, at), cls = get16(in, at + 2);
        at += 4;
        if ((cls & 0x7FFF) != CLASS_IN && (cls & 0x7FFF) != T_ANY)
            continue;
        int was = answers;
        if (!strcasecmp(asked, SERVICE) && (type == T_PTR || type == T_ANY)) {
            answers |= R_PTR;
            additional |= R_SRV | R_TXT | R_A;
        } else if (!strcasecmp(asked, SERVICES_META) && (type == T_PTR || type == T_ANY))
            answers |= R_META;
        else if (is_instance(asked)) {
            if (type == T_SRV || type == T_ANY)
                answers |= R_SRV;
            if (type == T_TXT || type == T_ANY)
                answers |= R_TXT;
            additional |= R_A | R_SRV | R_TXT;
        } else if (!strcasecmp(asked, host_full) && (type == T_A || type == T_ANY))
            answers |= R_A;
        if (answers != was) {
            qu = qu || (cls & UNICAST_ASKED);
            if (!echo_len) {
                int e = put_dotted(echo, (int)sizeof(echo) - 4, 0, asked);
                e = put16(echo, sizeof(echo), e, type);
                e = put16(echo, sizeof(echo), e, cls & 0x7FFF);
                echo_len = e > 0 ? e : 0;
            }
        }
    }
    int n = 0;
    if (answers) {
        /* A one-shot querier gets its ID and its question back, and short TTLs. */
        bool legacy = !from_mdns_port;
        n = put_response(out, size, legacy ? get16(in, 0) : 0, legacy && echo_len ? echo : NULL, legacy ? echo_len : 0, answers,
                         additional, legacy ? TTL_LEGACY : TTL_OTHER, legacy, address);
        *unicast = legacy || qu;
    }
    pthread_mutex_unlock(&mu);
    return n < 0 ? 0 : n;
}

int ws_mdns_announcement(uint32_t address, bool goodbye, uint8_t *out, int size) {
    pthread_mutex_lock(&mu);
    int n = put_response(out, size, 0, NULL, 0, R_PTR | R_SRV | R_TXT | R_A, 0, goodbye ? 0 : TTL_OTHER, false, address);
    pthread_mutex_unlock(&mu);
    return n < 0 ? 0 : n;
}

/* ---- The socket and its thread ---- */

static uint32_t local_address(void) {
    static const char *const defaults[] = {"wlan0", "wlan1", "eth0"};
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    uint32_t a = 0;
    if (fd < 0)
        return 0;
    for (int i = 0; i < 3 && !a; i++) {
        const char *name = interface_name[0] ? interface_name : defaults[i];
        struct ifreq r;
        memset(&r, 0, sizeof(r));
        snprintf(r.ifr_name, sizeof(r.ifr_name), "%s", name);
        if (!ioctl(fd, SIOCGIFADDR, &r))
            a = ((struct sockaddr_in *)&r.ifr_addr)->sin_addr.s_addr;
        if (interface_name[0])
            break;
    }
    close(fd);
    return a;
}

static int open_socket(uint32_t address) {
    int fd = socket(AF_INET, SOCK_DGRAM, 0), one = 1;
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
        printf("OASIS_WIFI_SYNC mdns: cannot listen on %u: %s\n", group_port, strerror(errno));
        close(fd);
        return -1;
    }
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof(ttl));
    setsockopt(fd, IPPROTO_IP, IP_MULTICAST_IF, &out_if, sizeof(out_if));
    return fd;
}

static void to_group(int fd, const uint8_t *p, int n) {
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(group_port), .sin_addr.s_addr = inet_addr(GROUP)};
    if (n > 0)
        sendto(fd, p, (size_t)n, 0, (struct sockaddr *)&to, sizeof(to));
}

static uint32_t now_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint32_t)((uint64_t)t.tv_sec * 1000 + (uint64_t)t.tv_nsec / 1000000);
}

static void *responder(void *unused) {
    (void)unused;
    int fd = -1;
    uint32_t bound = 0, next_announce = 0;
    int announces_left = 0;
    uint8_t in[BUF], out[BUF];
    while (!stopping) {
        uint32_t a = local_address();
        if (a != bound) { /* no address yet, or another: goodbye to the old one, then start again on the new */
            if (fd >= 0) {
                to_group(fd, out, ws_mdns_announcement(bound, true, out, sizeof(out)));
                close(fd);
                fd = -1;
            }
            pthread_mutex_lock(&mu);
            answering = 0;
            pthread_mutex_unlock(&mu);
            bound = 0;
            if (a && (fd = open_socket(a)) >= 0) {
                bound = a;
                pthread_mutex_lock(&mu);
                answering = a;
                announce_due = true;
                pthread_mutex_unlock(&mu);
                char shown[INET_ADDRSTRLEN] = "?";
                inet_ntop(AF_INET, &a, shown, sizeof(shown));
                printf("OASIS_WIFI_SYNC mdns: %s at %s, port %u\n", host_full, shown, service_port);
            }
        }
        if (fd < 0) {
            usleep(500 * 1000);
            continue;
        }
        pthread_mutex_lock(&mu);
        if (announce_due) { /* said twice, a second apart (RFC 6762 section 8.3) */
            announce_due = false;
            announces_left = 2;
            next_announce = now_ms();
        }
        pthread_mutex_unlock(&mu);
        if (announces_left && (int32_t)(now_ms() - next_announce) >= 0) {
            to_group(fd, out, ws_mdns_announcement(bound, false, out, sizeof(out)));
            announces_left--;
            next_announce = now_ms() + 1000;
        }
        struct pollfd p = {.fd = fd, .events = POLLIN};
        if (poll(&p, 1, announces_left ? 250 : 1000) <= 0)
            continue;
        struct sockaddr_in from;
        socklen_t from_len = sizeof(from);
        ssize_t got = recvfrom(fd, in, sizeof(in), 0, (struct sockaddr *)&from, &from_len);
        if (got <= 0)
            continue;
        bool unicast = false;
        int n = ws_mdns_answer(in, (int)got, ntohs(from.sin_port) == group_port, bound, out, sizeof(out), &unicast);
        if (n <= 0)
            continue;
        if (unicast)
            sendto(fd, out, (size_t)n, 0, (struct sockaddr *)&from, from_len);
        else
            to_group(fd, out, n);
    }
    if (fd >= 0) {
        int n = ws_mdns_announcement(bound, true, out, sizeof(out));
        to_group(fd, out, n);
        usleep(100 * 1000);
        to_group(fd, out, n);
        close(fd);
    }
    pthread_mutex_lock(&mu);
    answering = 0;
    pthread_mutex_unlock(&mu);
    return NULL;
}

static void set_txt(const char *const *txt, int n) {
    txt_count = 0;
    for (int i = 0; i < n && i < WS_MDNS_TXT_MAX; i++)
        if (txt[i] && strlen(txt[i]) <= 255)
            snprintf(txt_data[txt_count++], sizeof(txt_data[0]), "%s", txt[i]);
}

void ws_mdns_test_names(const WsMdnsSetup *s, const char *const *txt, int n) {
    pthread_mutex_lock(&mu);
    char label[64];
    snprintf(label, sizeof(label), "%s", s->instance ? s->instance : "oasis");
    snprintf(instance_full, sizeof(instance_full), "%s\x01" SERVICE, label);
    snprintf(host_full, sizeof(host_full), "%s.local", s->host && s->host[0] ? s->host : "oasis");
    snprintf(interface_name, sizeof(interface_name), "%s", s->interface ? s->interface : "");
    service_port = s->port;
    group_port = s->mdns_port ? s->mdns_port : 5353;
    set_txt(txt, n);
    pthread_mutex_unlock(&mu);
}

bool ws_mdns_start(const WsMdnsSetup *s, const char *const *txt, int n) {
    if (running)
        ws_mdns_stop();
    if (!s || !s->instance || !s->instance[0] || strlen(s->instance) > 63 || !s->host || !s->host[0] || strlen(s->host) > 63)
        return false;
    ws_mdns_test_names(s, txt, n);
    stopping = false;
    if (pthread_create(&thread, NULL, responder, NULL))
        return false;
    running = true;
    return true;
}

void ws_mdns_update(const char *const *txt, int n) {
    pthread_mutex_lock(&mu);
    set_txt(txt, n);
    announce_due = true;
    pthread_mutex_unlock(&mu);
}

void ws_mdns_stop(void) {
    if (!running)
        return;
    stopping = true;
    pthread_join(thread, NULL);
    running = false;
}

bool ws_mdns_running(void) { return running; }

void ws_mdns_address(char *out, size_t size) {
    pthread_mutex_lock(&mu);
    uint32_t a = answering;
    pthread_mutex_unlock(&mu);
    if (!a || !inet_ntop(AF_INET, &a, out, (socklen_t)size))
        snprintf(out, size, "%s", "");
}
