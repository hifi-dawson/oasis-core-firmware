/* Shared libraries found on the network (D327): the asking side of DNS-SD over multicast DNS (RFC 6762, 6763) for
 * `_oasis-library._tcp`, as sync-spec/SHARING.md has it. Beside wifi_sync_mdns.c, which answers for this player and asks
 * nothing: each has its own socket on 5353, with the port shared.
 *
 * It asks as it starts, then 1, 3 and 9 s after, then every 20 s while it runs (the page is open), and takes every
 * answer heard, asked for or not: the service's PTRs, each instance's SRV and TXT, each host's A records, and a goodbye
 * (a TTL of 0). What an instance still lacks is asked for by name. An advert whose host is localhost is another
 * computer's own and is left out (SHARING.md, "Finding"), unless it came from this player. IPv4 only. At most
 * SF_LIBRARIES are kept, whatever the network says. */
#ifndef OASIS_SHARED_FIND_H
#define OASIS_SHARED_FIND_H
#include <stdbool.h>
#include <stdint.h>

#define SF_LIBRARIES 16
#define SF_NAME 96

typedef struct {
    char id[64], name[SF_NAME], app[16], edition[16];
    char host[48]; /* its address, "192.168.1.20" */
    int port;
    int tracks; /* as its advert says, -1 when it doesn't */
} SfLibrary;

/* interface: NULL for the player's own (wlan0, wlan1, then eth0); mdns_port: 0 for 5353, another for the tests. */
bool sf_start(const char *interface, uint16_t mdns_port);
void sf_stop(void);
bool sf_running(void);
/* Those known well enough to connect to, by name. */
int sf_list(SfLibrary *out, int max);
/* One by its sharing ID. */
bool sf_by_id(const char *id, SfLibrary *out);
unsigned sf_serial(void); /* moves as the list does */

/* For the tests: nothing known; a packet as heard from an address (network order), local the player's own; a question as it is asked. */
void sf_reset(void);
void sf_packet(const uint8_t *packet, int len, uint32_t from, uint32_t local);
int sf_question(uint8_t *out, int size);
/* Those whose time is up gone: now in seconds. */
void sf_expire(long long now);

#endif
