/* update_online.c's two kinds of request through Sonix's own HTTP client, net/http.c (D337): HTTPS over the image's
 * OpenSSL with the certificate list Oasis names, plain HTTP for a development build's stand-in. Its own file so that the
 * PC's test (tools/update-online-http-test.sh) drives the very code the player does. Everything here blocks: the
 * update's thread only. */
#include "update_online_http.h"
#include "src/system/net/http.h"
#include <stdio.h>

#define TIMEOUT_S 20

bool update_online_http_small(const char *url, size_t limit, char **body, size_t *n, int *status) {
    http_req_t req = {.method = "GET", .want_error_body = true, .allow_empty_body = true};
    return http_request(url, &req, body, n, limit, TIMEOUT_S, status);
}

bool update_online_http_range(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n,
                              int *status) {
    (void)ctx;
    char range[80];
    snprintf(range, sizeof(range), "Range: bytes=%lu-%lu\r\n", from, to);
    http_req_t req = {.method = "GET", .extra_headers = range, .want_error_body = true, .allow_empty_body = true};
    /* Room for the whole file, should a server answer a range with all of it (update_fetch takes that too). */
    return http_request(url, &req, body, n, 16UL << 20, TIMEOUT_S, status);
}
