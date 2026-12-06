/* The look a card is owed, kept on it (look_owed.c, D325), in a folder of the test's. Built and run by
 * tools/asan-check.sh:
 *   gcc -Wall -Wextra -fsanitize=address,undefined -I src tools/look-owed-test.c src/look_owed.c -o look-owed-test
 *   ./look-owed-test /tmp/look-owed */
#include "look_owed.h"

#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
static void check(const char *name, int ok) {
    printf("%s %s\n", ok ? "  ok  " : "  FAIL", name);
    if (!ok)
        failures++;
}

int main(int argc, char **argv) {
    if (argc < 2)
        return 2;
    const char *dir = argv[1];
    mkdir(dir, 0755);
    char path[600], gone[620];
    snprintf(path, sizeof(path), "%s/" LOOK_OWED_NAME, dir);
    snprintf(gone, sizeof(gone), "%s/none", dir);
    unlink(path);

    check("nothing owed on a card never lent", !look_owed_take(dir));
    check("marked as the card is lent", look_owed_mark(dir));
    check("owed at the next start", look_owed_take(dir));
    check("still owed at the one after, not read yet", look_owed_take(dir));
    look_owed_done(dir);
    check("read, and no longer owed", !look_owed_take(dir) && access(path, F_OK));

    look_owed_mark(dir);
    int taken = 0;
    for (int i = 0; i < 10; i++)
        taken += look_owed_take(dir);
    check("a look that never ends is taken up three times, not for ever", taken == LOOK_OWED_TRIES && access(path, F_OK));

    look_owed_mark(dir);
    look_owed_take(dir);
    look_owed_take(dir);
    look_owed_mark(dir);
    taken = 0;
    for (int i = 0; i < 10; i++)
        taken += look_owed_take(dir);
    check("lent again: its tries from the start", taken == LOOK_OWED_TRIES);

    FILE *f = fopen(path, "w");
    if (f)
        fclose(f);
    check("a mark cut short by a pulled card is still owed", look_owed_take(dir));
    f = fopen(path, "w");
    if (f) {
        fputs("rubbish", f);
        fclose(f);
    }
    check("and one that says nothing", look_owed_take(dir));
    look_owed_done(dir);

    check("a folder that is not there is not written", !look_owed_mark(gone));
    check("nor owed", !look_owed_take(gone));
    look_owed_done(gone);
    printf(failures ? "LOOK_OWED_TEST FAILED %d\n" : "LOOK_OWED_TEST_OK\n", failures);
    return failures != 0;
}
