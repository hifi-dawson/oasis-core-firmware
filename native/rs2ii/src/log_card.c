/* The log kept on the card (log_card.h, D115, D299). */
#include "log_card.h"
#include <stdio.h>
#include <unistd.h>

int log_card_rotate(const char *dir, const char *marker) {
    if (!access(marker, F_OK))
        return 0;
    char from[512], to[512];
    snprintf(from, sizeof(from), "%s/%s", dir, LOG_CARD_NAME);
    snprintf(to, sizeof(to), "%s/%s", dir, LOG_CARD_PREVIOUS);
    int moved = access(from, F_OK) ? 0 : rename(from, to) ? -1 : 1;
    FILE *f = fopen(marker, "w"); /* a failed move is not tried again: the new log would only overwrite it */
    if (f)
        fclose(f);
    return moved;
}
