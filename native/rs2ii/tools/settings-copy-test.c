/* settings_copy.c on its own, on folders standing in for the player's and the card's (D108).
 * Built and run by tools/asan-check.sh. */
#include "../src/settings_copy.c"
#include <assert.h>

#define CARD SETTINGS_ROOT "/../card"
#define PREFS SETTINGS_ROOT "/oasis/prefs.txt"
#define CONFIG SETTINGS_ROOT "/oasis/config.ini"
#define SCAN SETTINGS_ROOT "/oasis/scan_folders.txt"
#define SONIX SETTINGS_ROOT "/device_config.ini"
#define KEPT(name) CARD "/" FOLDER "/" name

static void put(const char *path, const char *text) {
    FILE *f = fopen(path, "w");
    assert(f);
    fputs(text, f);
    fclose(f);
}
static bool holds(const char *path, const char *text) {
    size_t length = 0;
    char *data = read_whole(path, &length, false);
    bool same = data && length == strlen(text) && !memcmp(data, text, length);
    free(data);
    return same;
}
static bool gone(const char *path) {
    return access(path, F_OK) != 0;
}
static void fresh_memory(void) {
    memset(kept_known, 0, sizeof(kept_known));
}
int main(void) {
    assert(!system("rm -rf " CARD " " SETTINGS_ROOT " && mkdir -p " SETTINGS_ROOT "/oasis " CARD));

    /* Nothing on the card yet: nothing comes back, and nothing is made. */
    assert(!settings_copy_restore(CARD));
    assert(gone(PREFS) && gone(CARD "/" FOLDER));

    /* All four go across, whole, with nothing left beside them. */
    put(PREFS, "version=7\nday=0\n");
    put(CONFIG, "[player]\nvolume = 34\n");
    put(SCAN, "Music\n");
    put(SONIX, "[player]\nvolume = 12\n");
    settings_copy_keep(CARD);
    assert(holds(KEPT("prefs.txt"), "version=7\nday=0\n") && holds(KEPT("config.ini"), "[player]\nvolume = 34\n"));
    assert(holds(KEPT("scan_folders.txt"), "Music\n") && holds(KEPT("device_config.ini"), "[player]\nvolume = 12\n"));
    assert(gone(KEPT("prefs.txt.part")));

    /* What changed goes across. What did not costs nothing: a copy taken away stays away. */
    put(CONFIG, "[player]\nvolume = 40\n");
    remove(KEPT("prefs.txt"));
    settings_copy_keep(CARD);
    assert(holds(KEPT("config.ini"), "[player]\nvolume = 40\n") && gone(KEPT("prefs.txt")));
    /* A new start knows nothing of it, and looks. */
    fresh_memory();
    settings_copy_keep(CARD);
    assert(holds(KEPT("prefs.txt"), "version=7\nday=0\n"));

    /* Nothing gone: nothing comes back over what is there. */
    put(PREFS, "version=7\nday=1\n");
    assert(!settings_copy_restore(CARD));
    assert(holds(PREFS, "version=7\nday=1\n"));
    put(PREFS, "version=7\nday=0\n");

    /* One of Oasis's gone: that one back, and SonixOS's left as they are. */
    remove(PREFS);
    remove(SCAN);
    put(SONIX, "[player]\nvolume = 99\n");
    assert(settings_copy_restore(CARD));
    assert(holds(PREFS, "version=7\nday=0\n") && holds(SCAN, "Music\n") && holds(SONIX, "[player]\nvolume = 99\n"));
    assert(gone(PREFS ".part"));

    /* An erase: all gone, and SonixOS has made its own afresh. All of it back. */
    remove(PREFS);
    remove(CONFIG);
    remove(SCAN);
    put(SONIX, "[player]\nvolume = 40\n");
    assert(settings_copy_restore(CARD));
    assert(holds(PREFS, "version=7\nday=0\n") && holds(CONFIG, "[player]\nvolume = 40\n"));
    assert(holds(SCAN, "Music\n") && holds(SONIX, "[player]\nvolume = 12\n"));

    /* A copy that is no good does not come back, and the file stays gone. */
    remove(PREFS);
    put(KEPT("prefs.txt"), "");
    assert(!settings_copy_restore(CARD));
    assert(gone(PREFS));
    FILE *f = fopen(KEPT("prefs.txt"), "w");
    assert(f);
    fwrite("ver\0sion", 1, 8, f); /* what a card that lost power can leave */
    fclose(f);
    assert(!settings_copy_restore(CARD));
    assert(gone(PREFS));
    put(KEPT("prefs.txt"), "version=7\nday=0\n");

    /* One here that is gone, empty or spoiled never goes over a good copy. */
    fresh_memory();
    put(CONFIG, "");
    settings_copy_keep(CARD);
    assert(holds(KEPT("prefs.txt"), "version=7\nday=0\n") && holds(KEPT("config.ini"), "[player]\nvolume = 40\n"));
    f = fopen(CONFIG, "w");
    assert(f);
    fwrite("[pl\0ayer", 1, 8, f);
    fclose(f);
    settings_copy_keep(CARD);
    assert(holds(KEPT("config.ini"), "[player]\nvolume = 40\n"));

    /* An empty scan list says the whole card: it goes across, and comes back. */
    put(CONFIG, "[player]\nvolume = 40\n");
    put(SCAN, "");
    fresh_memory();
    settings_copy_keep(CARD);
    assert(!gone(KEPT("scan_folders.txt")));
    {
        struct stat st;
        assert(!stat(KEPT("scan_folders.txt"), &st) && st.st_size == 0);
    }
    remove(SCAN);
    assert(settings_copy_restore(CARD));
    assert(!gone(SCAN));
    put(SCAN, "Music\n");

    /* An erase with no card in. The session's defaults must not go over the copy when the card comes. */
    settings_copy_no_card();
    assert(gone(FRESH)); /* settings there: nothing to note */
    remove(PREFS);
    remove(CONFIG);
    settings_copy_no_card();
    assert(!gone(FRESH));
    put(CONFIG, "[player]\nvolume = 9\n");
    assert(settings_copy_restore(CARD));
    assert(holds(CONFIG, "[player]\nvolume = 40\n") && holds(PREFS, "version=7\nday=0\n") && gone(FRESH));

    /* No card: nothing is made where it would be, and it is tried again. */
    put(CONFIG, "[player]\nvolume = 41\n");
    assert(!system("rm -rf " CARD));
    fresh_memory();
    settings_copy_keep(CARD);
    assert(gone(CARD));
    assert(!system("mkdir -p " CARD));
    settings_copy_keep(CARD);
    assert(holds(KEPT("config.ini"), "[player]\nvolume = 41\n"));

    /* A card that takes nothing: a file where the folder goes. */
    assert(!system("rm -rf " CARD "/" FOLDER));
    put(CARD "/" FOLDER, "in the way");
    fresh_memory();
    settings_copy_keep(CARD);
    assert(holds(CARD "/" FOLDER, "in the way"));

    /* Each player its own copy (D172): another player's, in "settings", never comes back to this one, even
     * at what looks like an erase; this one's goes to its own folder, and the other's is left as it was. */
    assert(!system("rm -rf " CARD " && mkdir -p " CARD "/" FOLDER));
    put(KEPT("prefs.txt"), "version=9\nfrom=another\n");
    put(KEPT("device_config.ini"), "[player]\nvolume = 0\n");
    remove(PREFS);
    remove(CONFIG);
    put(SONIX, "[player]\nvolume = 36\n");
    settings_copy_folder("settings-r3proii");
    assert(!settings_copy_restore(CARD));
    assert(gone(PREFS) && holds(SONIX, "[player]\nvolume = 36\n"));
    put(PREFS, "version=9\nfrom=here\n");
    fresh_memory();
    settings_copy_keep(CARD);
    assert(holds(CARD "/settings-r3proii/prefs.txt", "version=9\nfrom=here\n") &&
           holds(CARD "/settings-r3proii/device_config.ini", "[player]\nvolume = 36\n"));
    assert(holds(KEPT("prefs.txt"), "version=9\nfrom=another\n") && holds(KEPT("device_config.ini"), "[player]\nvolume = 0\n"));
    remove(PREFS);
    assert(settings_copy_restore(CARD) && holds(PREFS, "version=9\nfrom=here\n")); /* its own does come back */
    settings_copy_folder("../elsewhere"); /* not a folder name: the usual one */
    assert(!strcmp(folder_name, FOLDER));
    settings_copy_folder(NULL);

    /* Reset all settings (D432): this player's own copy goes, whichever folder it is in (D172), or the next start would
     * bring the old settings back. What the library reads stays, and so does another player's copy. */
    assert(!system("rm -rf " CARD " " SETTINGS_ROOT " && mkdir -p " SETTINGS_ROOT "/oasis " CARD "/settings"));
    put(CARD "/settings/prefs.txt", "version=13\nday=1\n"); /* the RS2 II's, on the same card */
    settings_copy_folder("settings-r1");
    put(PREFS, "version=13\nday=0\n");
    put(CONFIG, "[player]\nvolume = 34\n");
    put(SCAN, "Music\n");
    put(SETTINGS_ROOT "/oasis/artist_exceptions.txt", "Me & You\n");
    fresh_memory();
    settings_copy_keep(CARD);
    assert(holds(CARD "/settings-r1/prefs.txt", "version=13\nday=0\n"));
    settings_copy_forget(CARD);
    assert(gone(CARD "/settings-r1/prefs.txt") && gone(CARD "/settings-r1/config.ini") && gone(CARD "/settings-r1/artist_exceptions.txt"));
    assert(holds(CARD "/settings-r1/scan_folders.txt", "Music\n") && holds(CARD "/settings/prefs.txt", "version=13\nday=1\n"));
    remove(PREFS); /* as the reset leaves them: no prefs, and a config with the volume and the time */
    remove(SETTINGS_ROOT "/oasis/artist_exceptions.txt");
    assert(!settings_copy_restore(CARD) && gone(PREFS));

    /* A new setup, and a player in use (D431): new only with no settings here or on the card, and no library of Oasis's on
     * the card either. Anything less plain than that is a player in use. */
    const char *const WIPE = "rm -rf " CARD " " SETTINGS_ROOT " && mkdir -p " SETTINGS_ROOT "/oasis " CARD;
    assert(!system(WIPE));
    assert(!settings_copy_restore(CARD) && settings_copy_new_setup(CARD));
    put(SONIX, "[player]\nvolume = 12\n"); /* SonixOS's are not Oasis's */
    assert(!settings_copy_restore(CARD) && settings_copy_new_setup(CARD));
    put(CARD "/library.db", "filed as it is\n");
    assert(!settings_copy_restore(CARD) && !settings_copy_new_setup(CARD));
    remove(CARD "/library.db");
    put(CONFIG, "[player]\nvolume = 34\n"); /* nothing changed yet but the volume: in use */
    assert(!settings_copy_restore(CARD) && !settings_copy_new_setup(CARD));
    remove(CONFIG);
    put(PREFS, "version=13\n");
    assert(!settings_copy_restore(CARD) && !settings_copy_new_setup(CARD));
    fresh_memory();
    settings_copy_keep(CARD);
    remove(PREFS); /* erased, and back from the card: in use */
    assert(settings_copy_restore(CARD) && !settings_copy_new_setup(CARD));
    /* First started with no card: its defaults are there by the time the card comes, and it is new all the same. */
    assert(!system(WIPE));
    settings_copy_no_card();
    put(CONFIG, "[player]\nvolume = 9\n");
    assert(!settings_copy_restore(CARD) && settings_copy_new_setup(CARD));
    assert(!settings_copy_restore(CARD) && !settings_copy_new_setup(CARD)); /* and not at the start after */

    puts("settings copy: all as they should be");
    return 0;
}
