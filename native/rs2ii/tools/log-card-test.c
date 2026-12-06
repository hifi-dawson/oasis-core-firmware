/* The last start's log kept on the card (log_card.c, D299), in a folder of the test's. Built and run by
 * tools/asan-check.sh:
 *
 *   gcc -Wall -Wextra -fsanitize=address,undefined -I src tools/log-card-test.c src/log_card.c -o log-card-test
 *   ./log-card-test /tmp/log-card
 */
#include "log_card.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static char dir[200], marker[240];

static void put(const char *name, const char *text) {
    char path[700];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
/* What a file holds, "" when there is none. */
static const char *got(const char *name) {
    static char text[200];
    char path[700];
    snprintf(path, sizeof(path), "%s/%s", dir, name);
    FILE *f = fopen(path, "r");
    text[0] = '\0';
    if (f) {
        size_t n = fread(text, 1, sizeof(text) - 1, f);
        text[n] = '\0';
        fclose(f);
    }
    return text;
}
static void reboot(void) { unlink(marker); } /* /tmp is empty after a start of the player */

int main(int argc, char **argv) {
    snprintf(dir, sizeof(dir), "%s", argc > 1 ? argv[1] : "/tmp/log-card");
    snprintf(marker, sizeof(marker), "%s/rotated", dir);
    char cmd[1024];
    snprintf(cmd, sizeof(cmd), "rm -rf '%s' && mkdir -p '%s'", dir, dir);
    assert(!system(cmd));

    /* A first start: no log on the card yet. Nothing to keep, and it is not looked for again this start. */
    assert(log_card_rotate(dir, marker) == 0 && !access(marker, F_OK));
    put(LOG_CARD_NAME, "start 1\n");

    /* The next start (the player forced off by its key, say): start 1's log kept, and the new one begins. */
    reboot();
    assert(log_card_rotate(dir, marker) == 1);
    assert(!strcmp(got(LOG_CARD_PREVIOUS), "start 1\n") && !strcmp(got(LOG_CARD_NAME), ""));
    put(LOG_CARD_NAME, "start 2\n");

    /* Oasis starting again in the same start (the card taken back): the log goes on, start 1's is still the one kept. */
    assert(log_card_rotate(dir, marker) == 0);
    assert(!strcmp(got(LOG_CARD_PREVIOUS), "start 1\n") && !strcmp(got(LOG_CARD_NAME), "start 2\n"));

    /* And the start after: start 2's over start 1's. */
    reboot();
    assert(log_card_rotate(dir, marker) == 1);
    assert(!strcmp(got(LOG_CARD_PREVIOUS), "start 2\n") && !strcmp(got(LOG_CARD_NAME), ""));

    /* A start with Log to the card switched off since: no log to keep, the last kept one left. */
    reboot();
    assert(log_card_rotate(dir, marker) == 0 && !strcmp(got(LOG_CARD_PREVIOUS), "start 2\n"));

    /* A folder that cannot take the move (the card gone): -1, and not tried again this start. */
    char gone[240];
    snprintf(gone, sizeof(gone), "%s/no-such-folder", dir);
    reboot();
    assert(log_card_rotate(gone, marker) == 0); /* no log there either: nothing to move is not a failure */
    put(LOG_CARD_NAME, "start 5\n");
    snprintf(cmd, sizeof(cmd), "rm -f '%s/%s' && mkdir -p '%s/%s'", dir, LOG_CARD_PREVIOUS, dir,
             LOG_CARD_PREVIOUS); /* a folder in the way of the move */
    assert(!system(cmd));
    snprintf(cmd, sizeof(cmd), "touch '%s/%s/x'", dir, LOG_CARD_PREVIOUS);
    assert(!system(cmd));
    reboot();
    assert(log_card_rotate(dir, marker) == -1 && !access(marker, F_OK));
    assert(log_card_rotate(dir, marker) == 0);
    assert(!strcmp(got(LOG_CARD_NAME), "start 5\n"));

    puts("OASIS_LOG_CARD_OK");
    return 0;
}
