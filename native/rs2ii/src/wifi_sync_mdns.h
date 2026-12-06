/* Wi-Fi sync found on the network (D297): DNS-SD over multicast DNS (RFC 6762, 6763) for `_oasis-sync._tcp`, as
 * sync-spec/WIFI.md has it. A responder of its own, beside Sonix's mdns.c (which answers only an A record, for Wi-Fi
 * transfer's name) and shairport's: each listens on 5353 with the port shared.
 *
 * It answers what a computer looking for players asks: the service's PTR, the instance's SRV and TXT, the host's A,
 * and the list of services (`_services._dns-sd._udp`). It says them unasked as it starts and whenever the TXT record
 * changes, says goodbye (a TTL of 0) as it stops, and follows the address as it changes. A question from a port other
 * than 5353 (a one-shot querier) is answered to that port with its question, as RFC 6762 section 6.7 asks. No probing
 * for conflicts: the instance is the player's ID, which nothing else uses. IPv4 only. */
#ifndef OASIS_WIFI_SYNC_MDNS_H
#define OASIS_WIFI_SYNC_MDNS_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WS_MDNS_TXT_MAX 12

typedef struct {
    const char *instance;   /* the instance's label: the player's ID */
    const char *host;       /* the host's label, letters, digits and '-' (".local" is added) */
    uint16_t port;          /* where the service listens */
    const char *interface;  /* the one to answer on; NULL for wlan0, wlan1 then eth0 */
    uint16_t mdns_port;     /* 5353; another only for the tests */
} WsMdnsSetup;

/* Starts answering on its own thread; the TXT record is n strings "key=value". Copies what it is given. */
bool ws_mdns_start(const WsMdnsSetup *setup, const char *const *txt, int n);
/* A new TXT record, said unasked at once. */
void ws_mdns_update(const char *const *txt, int n);
/* Goodbye said, the socket closed, the thread gone. */
void ws_mdns_stop(void);
bool ws_mdns_running(void);
/* The address it answers with now ("192.168.1.20"), "" with none. */
void ws_mdns_address(char *out, size_t size);

/* For the tests: the answer to a query packet, as the responder would make it (0 when it says nothing), with the
 * records for address; *unicast set when it goes back to the asker alone. */
int ws_mdns_answer(const uint8_t *query, int len, bool from_mdns_port, uint32_t address, uint8_t *out, int size,
                   bool *unicast);
/* And what it says unasked: every record, with the TTLs given (0 for goodbye). */
int ws_mdns_announcement(uint32_t address, bool goodbye, uint8_t *out, int size);
/* Set up the names and TXT record without a thread or a socket, for those two. */
void ws_mdns_test_names(const WsMdnsSetup *setup, const char *const *txt, int n);

#endif
