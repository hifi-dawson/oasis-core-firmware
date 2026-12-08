#ifndef OASIS_UPDATE_ONLINE_HTTP_H
#define OASIS_UPDATE_ONLINE_HTTP_H
/* update_online.c's requests through Sonix's net/http.c (D337): OasisOnlineHost's get_small and get_range. */
#include <stdbool.h>
#include <stddef.h>

bool update_online_http_small(const char *url, size_t limit, char **body, size_t *n, int *status);
bool update_online_http_range(void *ctx, const char *url, unsigned long from, unsigned long to, char **body, size_t *n,
                              int *status);
#endif
