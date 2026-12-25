/* Updating Oasis from a file on the card (D107, D315), put at its top by hand or brought by a computer's sync (D330).
 * Only oasis-ui, in Oasis's own folder, and
 * never a flash. At no moment is there no program to start: the new one is written and tried
 * beside the running one, then renamed over it in one step, the old one kept by a hard link.
 * The fall back from one that will not start is in alone.sh, which is not updated this way,
 * as it must work whatever the program does. An image with Oasis in it has a copy of its own, which
 * runs when there is no program here, and which going back from a first update returns to (D112).
 * On the M1 Plus the program lives on its card and runs from a copy in /tmp (D202, D216): there the new
 * one is tried in /tmp, then written to the card beside the one before, which is kept, and its
 * run-oasis.sh falls back as alone.sh does (D315). Sonix build only.
 *
 * The file: a few lines of text, an empty line, then the program.
 *     OASIS-UPDATE 1
 *     size=4104508
 *     sha256=...
 *     version=0.9.0-beta.2
 *     program=hiby
 *     signature=...
 *
 * The signature is Ed25519 (Monocypher, vendor/monocypher) over every byte of the lines before it and then the
 * program, by one of the keys in update_keys.h. A file is offered only if it is signed so, says it is this program,
 * and is not older than this version; Go back is the way to an earlier one. tools/update_file.py makes it.
 */
#ifdef OASIS_SONIX
#include "update.h"
#include "data_root.h"
#include "update_keys.h"
#include "version.h"
#include "monocypher.h"
#include "monocypher-ed25519.h"
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <unistd.h>

#define FILE_NAME "oasis-update.bin" /* the name it always had; any name does since D344 (top_path) */
#define DELIVERED ".oasis-sync/firmware" /* <program>.bin there: what a computer's sync brought, the computer's to take away */
#define DOWNLOADED ".oasis/firmware"    /* <program>.bin there: what the player downloaded itself, its own (D336) */
#define SHA_LENGTH 64
#define ROOM_TO_SPARE (1024 * 1024)
#define LINE_LONGEST 254 /* the signature's is 138 */
#define KEYS_MOST 4

#ifdef OASIS_UPDATE_TEST /* tools/update-test.c: its own keys, version, program and folder, never a player's */
extern OasisUpdateKey oasis_update_test_keys[];
extern int oasis_update_test_key_count;
#define KEYS oasis_update_test_keys
#define KEY_COUNT oasis_update_test_key_count
static const char *this_version(void) { return getenv("OASIS_UPDATE_TEST_VERSION"); }
static const char *this_program(void) { return getenv("OASIS_UPDATE_TEST_PROGRAM"); }
static const char *own_home(void) { return getenv("OASIS_UPDATE_TEST_HOME"); }
static const char *self_exe(void) { /* the file the test says is running: the test itself is not one of its programs */
    const char *self = getenv("OASIS_UPDATE_TEST_SELF");
    return self && self[0] ? self : "/proc/self/exe";
}
#else
#define KEYS OASIS_UPDATE_KEYS
#define KEY_COUNT OASIS_UPDATE_KEY_COUNT
static const char *this_version(void) { return OASIS_VERSION; }
static const char *this_program(void) { return OASIS_PROGRAM; }
static const char *own_home(void) { return OASIS_DATA_ROOT "/oasis"; } /* /data/oasis on the F28 (D276) */
static const char *self_exe(void) { return "/proc/self/exe"; }
#endif

/* Where the program and its notes are. Oasis's folder on the player's own storage; on the M1 Plus the card's
 * oasis/oasis-core, which its run-oasis.sh names, where hard links cannot be made, a new one tried in /tmp first. */
typedef struct {
    bool card;
    char program[200], incoming[200], previous[200], swapping[200];
    char installed_note[200], previous_note[200], trial[200], failed[200], offered[200], checked[UPDATE_PLACES][200], refused[200];
    char staged[200];  /* where a new one is tried: beside the program, or in /tmp on the M1 Plus */
    char tries[200];   /* the M1 Plus's count of a trial's starts, run-oasis.sh's (D419); the HiBys' is session.c's */
    char restart[200]; /* on the M1 Plus, what tells run-oasis.sh to start the card's program again */
} Places;
static const Places *places(void) {
    static Places p;
    const char *card = getenv("OASIS_PROGRAM_HOME"), *run = getenv("OASIS_RUN_DIR"), *mark = getenv("OASIS_RESTART_MARK");
    memset(&p, 0, sizeof(p));
    p.card = card && card[0];
    const char *home = p.card ? card : own_home();
#define AT(field, name) snprintf(p.field, sizeof(p.field), "%s/" name, home)
    AT(program, "oasis-ui");
    AT(incoming, "oasis-ui.new");
    AT(previous, "oasis-ui.previous");
    AT(swapping, "oasis-ui.swap");
    AT(installed_note, "installed.txt"); /* the program's sha256, so as not to read it each start */
    AT(previous_note, "previous.txt");
    AT(trial, "update-trial");   /* a new one that has not stayed up yet; alone.sh looks at it */
    AT(failed, "update-failed"); /* what alone.sh turns it into, going back */
    AT(offered, "update-offered"); /* the file last told of, so as to tell of it once */
    AT(checked[0], "update-checked"); /* the last file's signature, judged, so as to judge it once: the card's top's, */
    AT(checked[1], "update-checked-delivered"); /* and a computer's, so that the two there are not read in turn, */
    AT(checked[2], "update-checked-downloaded"); /* and the player's own download's (D336) */
    AT(refused, "update-refused"); /* one brought or downloaded that would not install or start: passed over (D330, D336) */
#undef AT
    if (p.card && run && run[0])
        snprintf(p.staged, sizeof(p.staged), "%s/oasis-ui.new", run);
    else
        snprintf(p.staged, sizeof(p.staged), "%s", p.incoming);
    if (p.card)
        snprintf(p.tries, sizeof(p.tries), "%s/boot-tries", home);
    snprintf(p.restart, sizeof(p.restart), "%s", p.card && mark ? mark : "");
    return &p;
}

static bool read_note(const char *path, char *out, size_t size) {
    FILE *f = fopen(path, "r");
    out[0] = 0;
    if (!f)
        return false;
    if (!fgets(out, (int)size, f))
        out[0] = 0;
    fclose(f);
    out[strcspn(out, "\r\n")] = 0;
    return out[0] != 0;
}
/* A note is written whole beside its place, then renamed into it (D479): storage that is full or fails leaves the note that
 * was there, and the caller is told. errno says why. */
static bool note_ready(const char *path, const char *text) {
    char fresh[208];
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    int fd = open(fresh, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (fd < 0)
        return false;
    size_t n = strlen(text);
    errno = 0;
    ssize_t wrote = write(fd, text, n);
    if (wrote >= 0 && (size_t)wrote < n)
        errno = ENOSPC;
    bool ok = wrote == (ssize_t)n && !fsync(fd);
    int why = errno;
    if (close(fd) && ok) {
        ok = false;
        why = errno;
    }
    if (!ok)
        unlink(fresh);
    errno = why;
    return ok;
}
static bool note_placed(const char *path) {
    char fresh[208];
    snprintf(fresh, sizeof(fresh), "%s.new", path);
    if (!rename(fresh, path))
        return true;
    int why = errno;
    unlink(fresh);
    errno = why;
    return false;
}
static bool write_note(const char *path, const char *text) { return note_ready(path, text) && note_placed(path); }
/* Which program is which, worked out again when it isn't written down: none is better than the one before's. */
static void write_which(const char *path, const char *sha) {
    if (!write_note(path, sha))
        unlink(path);
}
static bool file_sha(const char *path, char out[SHA_LENGTH + 1]) {
    char command[260];
    snprintf(command, sizeof(command), "sha256sum '%s' 2>/dev/null", path);
    FILE *p = popen(command, "r");
    out[0] = 0;
    if (!p)
        return false;
    bool ok = fgets(out, SHA_LENGTH + 1, p) && strlen(out) == SHA_LENGTH;
    pclose(p);
    if (!ok)
        out[0] = 0;
    return ok;
}
/* The copy in the image, where there is one. On the PC's say-so to try it on an image without. */
static const char *image_program(void) {
    static char path[200];
    const char *dir = getenv("OASIS_IMAGE_DIR");
    snprintf(path, sizeof(path), "%s/oasis-ui", dir ? dir : "/usr/oasis");
    return path;
}
/* What going back would run: the one kept here, or the image's when there is none. Written down, as
 * reading the program takes a moment. False if there is nothing to go back to. */
static bool previous_is(const Places *p, char *out, size_t size) {
    int ready = p->card ? F_OK : X_OK; /* a card's files carry no modes of their own */
    bool kept = !access(p->previous, ready), program = !access(p->program, ready);
    if (p->card) { /* the one kept beside it on the card, and nothing else */
        if (!kept)
            return out[0] = 0, false;
        if (read_note(p->previous_note, out, size))
            return true;
        if (size <= SHA_LENGTH || !file_sha(p->previous, out))
            return false;
        write_note(p->previous_note, out);
        return true;
    }
    if (read_note(p->previous_note, out, size) && (kept || (program && !access(image_program(), X_OK))))
        return true;
    out[0] = 0;
    if (kept || !program || access(image_program(), X_OK) || !file_sha(image_program(), out))
        return false;
    write_note(p->previous_note, out);
    return true;
}
static void short_build(const char *sha, char *out, size_t size) {
    snprintf(out, size, "%.8s", sha);
}

/* The file's header, as it says itself. */
typedef struct {
    unsigned long size;
    char sha[SHA_LENGTH + 1];
    char version[68];
    char program[16];
    unsigned char signature[64];
    bool has_signature;
    long signed_end; /* the lines signed end here, where the signature's begins */
    long start;      /* and the program is from here */
} Header;
static bool all_of(const char *s, const char *set, size_t least, size_t most) {
    size_t n = strlen(s);
    return n >= least && n <= most && strspn(s, set) == n;
}
static int hex_digit(char c) {
    return c >= '0' && c <= '9' ? c - '0' : c - 'a' + 10;
}
/* Its lines, leaving the file at the program: false for what is not an update file. Each is name=value; the
 * signature's is the last; lines it does not know are signed with the rest and otherwise passed over. */
static bool read_header(FILE *f, Header *h) {
    char line[LINE_LONGEST + 2];
    memset(h, 0, sizeof(*h));
    if (!fgets(line, sizeof(line), f) || strcmp(line, "OASIS-UPDATE 1\n"))
        return false;
    bool sized = false;
    for (;;) {
        long at = ftell(f);
        if (at < 0 || !fgets(line, sizeof(line), f))
            return false;
        size_t n = strlen(line);
        if (!n || line[n - 1] != '\n') /* too long, or a nul in it */
            return false;
        if (n == 1)
            break;
        if (h->has_signature) /* nothing after the signature, as nothing after it is signed */
            return false;
        line[n - 1] = 0;
        char *value = strchr(line, '=');
        if (!value || value == line)
            return false;
        *value++ = 0;
        if (!strcmp(line, "size")) {
            if (sized || !all_of(value, "0123456789", 1, 10))
                return false;
            sized = true;
            h->size = strtoul(value, NULL, 10);
        } else if (!strcmp(line, "sha256")) {
            if (h->sha[0] || !all_of(value, "0123456789abcdef", SHA_LENGTH, SHA_LENGTH))
                return false;
            snprintf(h->sha, sizeof(h->sha), "%s", value);
        } else if (!strcmp(line, "version")) {
            OasisVersion v;
            if (h->version[0] || !oasis_version_parse(value, &v))
                return false;
            snprintf(h->version, sizeof(h->version), "%s", value);
        } else if (!strcmp(line, "program")) {
            if (h->program[0] || !all_of(value, "abcdefghijklmnopqrstuvwxyz0123456789", 1, sizeof(h->program) - 1))
                return false;
            snprintf(h->program, sizeof(h->program), "%s", value);
        } else if (!strcmp(line, "signature")) {
            if (!all_of(value, "0123456789abcdef", 128, 128))
                return false;
            for (int i = 0; i < 64; i++)
                h->signature[i] = (unsigned char)(hex_digit(value[2 * i]) << 4 | hex_digit(value[2 * i + 1]));
            h->has_signature = true;
            h->signed_end = at;
        }
    }
    h->start = ftell(f);
    return sized && h->size > 0 && h->sha[0] && h->start > 0;
}
/* The file at the card's top (D344): whatever it is called. The listener copies it as it came, named as the Release
 * names it ("Oasis-Core-Firmware-0.9.0-beta.3-hiby.bin"), as a browser's second copy of it, or as oasis-update.bin as
 * before: any .bin at the top whose own lines say it is an update for this program. Of several, the newest by its lines,
 * and of two the same, oasis-update.bin, then the first by name. With none for this program, oasis-update.bin as ever
 * where it is there, else one for another program, so that what is wrong with it is said; else nothing. What it is
 * worth (its signature, its program, its version) is judged after, as for any. */
static int version_order(const char *a, const char *b) {
    OasisVersion x, y;
    bool ha = a[0] && oasis_version_parse(a, &x), hb = b[0] && oasis_version_parse(b, &y);
    return ha && hb ? oasis_version_compare(&x, &y) : (int)ha - (int)hb;
}
static void top_path(const char *card_root, char *out, size_t size) {
    char path[300], best[300] = "", best_version[68] = "", other[300] = "";
    bool best_named = false;
    snprintf(out, size, "%s/" FILE_NAME, card_root);
    DIR *d = opendir(card_root);
    for (struct dirent *e; d && (e = readdir(d));) {
        const char *dot = strrchr(e->d_name, '.');
        struct stat st;
        if (e->d_name[0] == '.' || !dot || strcasecmp(dot, ".bin") ||
            (size_t)snprintf(path, sizeof(path), "%s/%s", card_root, e->d_name) >= sizeof(path) || stat(path, &st) ||
            !S_ISREG(st.st_mode))
            continue;
        FILE *f = fopen(path, "r");
        Header h;
        bool update = f && read_header(f, &h);
        if (f)
            fclose(f);
        if (!update)
            continue;
        if (strcmp(h.program, this_program())) {
            if (!other[0])
                snprintf(other, sizeof(other), "%s", path);
            continue;
        }
        bool named = !strcmp(e->d_name, FILE_NAME);
        int order = best[0] ? version_order(h.version, best_version) : 1;
        if (order > 0 || (order == 0 && (named || (!best_named && strcmp(path, best) < 0)))) {
            snprintf(best, sizeof(best), "%s", path);
            snprintf(best_version, sizeof(best_version), "%s", h.version);
            best_named = named;
        }
    }
    if (d)
        closedir(d);
    if (best[0])
        snprintf(out, size, "%s", best);
    else if (access(out, F_OK) && other[0])
        snprintf(out, size, "%s", other);
}
static void file_path(const char *card_root, int where, char *out, size_t size) {
    if (where == UPDATE_FROM_SYNC)
        snprintf(out, size, "%s/" DELIVERED "/%s.bin", card_root, this_program());
    else if (where == UPDATE_FROM_DOWNLOAD)
        snprintf(out, size, "%s/" DOWNLOADED "/%s.bin", card_root, this_program());
    else
        top_path(card_root, out, size);
}
/* Whole, by its own account: the program in it is as long as it says. */
static bool open_path(const char *path, FILE **out, Header *h, struct stat *st) {
    FILE *f = fopen(path, "r");
    if (!f)
        return false;
    if (!read_header(f, h) || fstat(fileno(f), st) || (unsigned long)st->st_size != (unsigned long)h->start + h->size) {
        fclose(f);
        h->sha[0] = 0;
        return false;
    }
    *out = f;
    return true;
}
static bool open_update(const char *card_root, int where, FILE **out, Header *h, struct stat *st) {
    char path[300];
    file_path(card_root, where, path, sizeof(path));
    return open_path(path, out, h, st);
}
enum { NO_KEY = -1, NOT_READ = -2 };
/* Which key trusted here signed it, NO_KEY, or NOT_READ where the card stopped answering: Ed25519 over the lines before the signature and then the program, a hash
 * for each key in one reading of the file. Where `out` is open, the program is written there as it is read, so what
 * was checked is what is installed; `wrote` says whether all of it went. */
static int signed_by(FILE *f, const Header *h, int out, bool *wrote) {
    static unsigned char chunk[65536];
    crypto_sha512_ctx ctx[KEYS_MOST];
    int keys = KEY_COUNT < KEYS_MOST ? KEY_COUNT : KEYS_MOST;
    if (wrote)
        *wrote = false;
    if (!h->has_signature || !keys)
        return NO_KEY;
    for (int k = 0; k < keys; k++) {
        crypto_sha512_init(&ctx[k]);
        crypto_sha512_update(&ctx[k], h->signature, 32);
        crypto_sha512_update(&ctx[k], KEYS[k].key, 32);
    }
    if (fseek(f, 0, SEEK_SET))
        return NOT_READ;
    for (long left = h->signed_end; left > 0;) {
        size_t got = fread(chunk, 1, left < (long)sizeof(chunk) ? (size_t)left : sizeof(chunk), f);
        if (!got)
            return NOT_READ;
        for (int k = 0; k < keys; k++)
            crypto_sha512_update(&ctx[k], chunk, got);
        left -= (long)got;
    }
    if (fseek(f, h->start, SEEK_SET))
        return NOT_READ;
    bool written = out >= 0;
    unsigned long left = h->size;
    while (left) {
        size_t got = fread(chunk, 1, left < sizeof(chunk) ? left : sizeof(chunk), f);
        if (!got)
            break;
        for (int k = 0; k < keys; k++)
            crypto_sha512_update(&ctx[k], chunk, got);
        if (out >= 0 && written && write(out, chunk, got) != (ssize_t)got)
            written = false;
        left -= got;
    }
    if (wrote)
        *wrote = written && !left;
    int found = left ? NOT_READ : NO_KEY;
    for (int k = 0; k < keys; k++) {
        unsigned char hash[64], reduced[32];
        crypto_sha512_final(&ctx[k], hash);
        crypto_eddsa_reduce(reduced, hash);
        if (found == NO_KEY && !crypto_eddsa_check_equation(h->signature, KEYS[k].key, reduced))
            found = k;
    }
    return found;
}
static bool older_than_this(const char *version) {
    OasisVersion file, here;
    return oasis_version_parse(version, &file) && oasis_version_parse(this_version(), &here) &&
           oasis_version_compare(&file, &here) < 0;
}
/* What can be said of it from its lines alone: UPDATE_READY if nothing yet. */
static int judged_by_its_lines(const Header *h, const char *running) {
    if (!strcmp(h->sha, running))
        return UPDATE_SAME;
    if (!h->has_signature)
        return UPDATE_UNSIGNED;
    if (!h->version[0] || !h->program[0]) /* a signed file says both */
        return UPDATE_DAMAGED;
    if (strcmp(h->program, this_program()))
        return UPDATE_OTHER_PROGRAM;
    if (older_than_this(h->version))
        return UPDATE_OLDER;
    return UPDATE_READY;
}
/* What a note of a judged signature is of: the keys trusted here, as another build may trust others, then the file as it
 * stands. (The keys come first: a build from before D330 then finds it is not its own note, and judges afresh.) */
static void judged_key(const Header *h, const struct stat *st, char *out, size_t size) {
    size_t n = 0;
    for (int k = 0; k < KEY_COUNT && k < KEYS_MOST; k++)
        n += (size_t)snprintf(out + n, size - n, "%02x%02x%02x%02x", KEYS[k].key[0], KEYS[k].key[1], KEYS[k].key[2], KEYS[k].key[3]);
    n += (size_t)snprintf(out + n, size - n, " %lld.%09ld %lu ", (long long)st->st_mtim.tv_sec, (long)st->st_mtim.tv_nsec, h->size);
    for (int i = 0; i < 64; i++)
        n += (size_t)snprintf(out + n, size - n, "%02x", h->signature[i]);
}
#define JUDGED_KEY 280 /* 4 keys' 32, a time's 32, a size's 22, the signature's 128 */
static void note_judged(const char *checked, const Header *h, const struct stat *st, bool good) {
    char key[JUDGED_KEY], note[JUDGED_KEY + 8];
    judged_key(h, st, key, sizeof(key));
    snprintf(note, sizeof(note), "%s %s", key, good ? "good" : "bad");
    write_note(checked, note);
}
/* Its signature, judged once for a file as it stands: the reading takes a moment on a player. The install judges it
 * again as it copies, whatever this says. One that couldn't be read is not judged: the next look tries again. 1 good,
 * 0 not, -1 not read. */
static int signature_verdict(const char *checked, FILE *f, const Header *h, const struct stat *st) {
    char key[JUDGED_KEY], note[JUDGED_KEY + 8];
    judged_key(h, st, key, sizeof(key));
    if (read_note(checked, note, sizeof(note)) && !strncmp(note, key, strlen(key)) && note[strlen(key)] == ' ')
        return !strcmp(note + strlen(key) + 1, "good");
    int by = signed_by(f, h, -1, NULL);
    if (by != NOT_READ)
        note_judged(checked, h, st, by >= 0);
    return by >= 0 ? 1 : by == NOT_READ ? -1 : 0;
}
/* Any file, judged as the card's are, with no note kept: what a download is before it takes its name (D336). */
int update_judge_file(const char *path) {
    FILE *f = NULL;
    Header h;
    struct stat st;
    if (access(path, R_OK))
        return UPDATE_NONE;
    if (!open_path(path, &f, &h, &st))
        return UPDATE_DAMAGED;
    int state = judged_by_its_lines(&h, "");
    if (state == UPDATE_READY && signed_by(f, &h, -1, NULL) < 0)
        state = UPDATE_BAD_SIGNATURE;
    fclose(f);
    return state;
}
/* This program's sum. The M1 Plus's card run has its program in /tmp, neither here nor in an image: its script says
 * which it is (D207). Elsewhere the program's own sum, written down once. */
static void running_sha(const Places *p, char *installed, size_t size) {
    const char *said = getenv("OASIS_RUNNING_SHA");
    char self[256];
    ssize_t self_n;
    installed[0] = 0;
    if (said && strlen(said) == SHA_LENGTH && (p->card || access(p->program, X_OK)))
        snprintf(installed, size, "%s", said);
    else if (!p->card && access(p->program, X_OK) && access(image_program(), X_OK) &&
             (self_n = readlink("/proc/self/exe", self, sizeof(self) - 1)) > 0) { /* or the program itself, read */
        self[self_n] = 0;
        if (size <= SHA_LENGTH || !file_sha(self, installed))
            installed[0] = 0;
    } else if (!p->card && !read_note(p->installed_note, installed, size) && size > SHA_LENGTH &&
               file_sha(access(p->program, X_OK) ? image_program() : p->program, installed))
        write_note(p->installed_note, installed);
}
static bool refused_sha(const Places *p, const char *sha) {
    char refused[SHA_LENGTH + 2];
    return sha[0] && ((read_note(p->refused, refused, sizeof(refused)) && !strcmp(refused, sha)) ||
                      (read_note(p->failed, refused, sizeof(refused)) && !strcmp(refused, sha)));
}
/* What can be said of one of the three files, UPDATE_NONE if it isn't there; its lines in h, its build's none if
 * damaged; `unread` where the card stopped answering as it was read, so that nothing is concluded of it; `refused` where
 * it is one that would not install or start. */
static int judged(const Places *p, const char *card_root, int where, const char *running, Header *h, bool *unread,
                  bool *refused) {
    char path[300];
    FILE *f = NULL;
    struct stat st;
    memset(h, 0, sizeof(*h));
    *unread = *refused = false;
    file_path(card_root, where, path, sizeof(path));
    if (access(path, R_OK))
        return UPDATE_NONE;
    if (!open_update(card_root, where, &f, h, &st))
        return UPDATE_DAMAGED;
    int state = judged_by_its_lines(h, running);
    if (state == UPDATE_READY && where != UPDATE_FROM_TOP && (*refused = refused_sha(p, h->sha)))
        state = UPDATE_DAMAGED; /* it would not install, or not start: never again by itself, and another build in its place is */
    int verdict = state == UPDATE_READY ? signature_verdict(p->checked[where], f, h, &st) : 1;
    if (verdict != 1)
        state = UPDATE_BAD_SIGNATURE;
    *unread = verdict < 0;
    fclose(f);
    return state;
}
/* Which of the three is the one to offer (D330, D336), and what can be said of it: of those that are good the newest, and
 * level the one at the card's top, then the one a computer brought, then the player's own download. One a computer
 * brought or the player downloaded that is no good is never spoken of, as the listener did not put it there: the one at
 * the top is said as ever. The download is the player's own, so one that can't be offered, or is the same file as one
 * of the others, is deleted; one the card couldn't read is left for the next look, and one that would not install or
 * start is kept, never offered, so that the same file is not downloaded again (update_fetch finds it there). */
static int choose(const Places *p, const char *card_root, const char *running, Header *h, int *where) {
    Header got[UPDATE_PLACES];
    int state[UPDATE_PLACES];
    bool unread[UPDATE_PLACES], refused[UPDATE_PLACES];
    for (int w = 0; w < UPDATE_PLACES; w++)
        state[w] = judged(p, card_root, w, running, &got[w], &unread[w], &refused[w]);
    const int own = UPDATE_FROM_DOWNLOAD;
    bool twin = got[own].sha[0] && ((state[UPDATE_FROM_TOP] != UPDATE_NONE && !strcmp(got[own].sha, got[UPDATE_FROM_TOP].sha)) ||
                                    (state[UPDATE_FROM_SYNC] != UPDATE_NONE && !strcmp(got[own].sha, got[UPDATE_FROM_SYNC].sha)));
    if (state[own] != UPDATE_NONE && !unread[own] && !refused[own] && (state[own] != UPDATE_READY || twin)) {
        char path[300];
        file_path(card_root, own, path, sizeof(path));
        printf("OASIS_UPDATE the download is deleted: %s%s%s\n", twin ? "the same as another" : "not offered", got[own].version[0] ? ", " : "",
               got[own].version);
        unlink(path);
        state[own] = UPDATE_NONE;
        memset(&got[own], 0, sizeof(got[own]));
    }
    int sync = state[UPDATE_FROM_SYNC];
    if (sync != UPDATE_NONE && sync != UPDATE_READY && sync != UPDATE_SAME)
        printf("OASIS_UPDATE the sync's file is not offered: %d%s%s\n", sync, got[UPDATE_FROM_SYNC].version[0] ? ", " : "",
               got[UPDATE_FROM_SYNC].version);
    int best = -1;
    for (int w = 0; w < UPDATE_PLACES; w++) {
        OasisVersion a, b;
        if (state[w] == UPDATE_READY &&
            (best < 0 || (oasis_version_parse(got[w].version, &a) && oasis_version_parse(got[best].version, &b) &&
                          oasis_version_compare(&a, &b) > 0)))
            best = w;
    }
    *where = best < 0 ? UPDATE_FROM_TOP : best;
    *h = got[*where];
    return best < 0 ? state[UPDATE_FROM_TOP] : UPDATE_READY;
}
/* The file the last look offered, or said what it is of: what an install takes, or nothing. */
static bool looked;
static int looked_where;
static char looked_sha[SHA_LENGTH + 1];
void update_look(const char *card_root, OasisUpdateState *out) {
    const Places *p = places();
    memset(out, 0, sizeof(*out));
    snprintf(out->this_version, sizeof(out->this_version), "%s", this_version());
    char installed[SHA_LENGTH + 2], note[SHA_LENGTH + 2];
    running_sha(p, installed, sizeof(installed));
    short_build(installed, out->running, sizeof(out->running));
    if (previous_is(p, note, sizeof(note)) && strcmp(note, installed))
        short_build(note, out->previous, sizeof(out->previous));
    Header h;
    out->state = choose(p, card_root, installed, &h, &out->where);
    out->delivered = out->where == UPDATE_FROM_SYNC;
    looked = true;
    looked_where = out->where;
    snprintf(looked_sha, sizeof(looked_sha), "%s", h.sha);
    if (out->state == UPDATE_NONE || out->state == UPDATE_DAMAGED)
        return;
    short_build(h.sha, out->build, sizeof(out->build));
    snprintf(out->version, sizeof(out->version), "%s", h.version);
}
void update_outcome(const OasisUpdateState *state, char *out, size_t size) {
    const Places *p = places();
    out[0] = 0;
    if (!access(p->failed, F_OK)) {
        char sha[SHA_LENGTH + 2];
        snprintf(out, size, "That update wouldn't start, so Oasis went back");
        if (read_note(p->failed, sha, sizeof(sha)))
            write_note(p->refused, sha);
        unlink(p->failed);
    } else if (!access(p->trial, F_OK))
        snprintf(out, size, "Oasis updated to %s", state->running);
}
void update_news(const OasisUpdateState *state, const char *card_root, char *out, size_t size) {
    const Places *p = places();
    char note[SHA_LENGTH + 2];
    out[0] = 0;
    if (state->state == UPDATE_READY) {
        /* Once for a file: it is the user's to leave on the card as long as they like. */
        FILE *f = NULL;
        Header h;
        struct stat st;
        if (open_update(card_root, state->where, &f, &h, &st)) {
            fclose(f);
            if (!read_note(p->offered, note, sizeof(note)) || strcmp(note, h.sha)) {
                write_note(p->offered, h.sha);
                snprintf(out, size, "An update is on the card: Settings › Software update");
            }
        }
    }
}
/* It loads here and answers: the libraries are the ones it was made for, and it is the program and the version its
 * file says it is (D315). */
static bool answers(const char *path, const Header *h, bool *asked) {
    char command[260], line[160] = "", program[40], version[90];
    snprintf(command, sizeof(command), "'%s' --abi-check 2>/dev/null", path);
    FILE *p = popen(command, "r");
    *asked = p != NULL;
    if (!p)
        return false;
    bool said = fgets(line, sizeof(line), p) && !strncmp(line, "OASIS_ABI_OK", 12);
    int rc = pclose(p);
    line[strcspn(line, "\n")] = 0;
    snprintf(program, sizeof(program), " program=%s", h->program);
    snprintf(version, sizeof(version), " version=%s", h->version);
    char *at_program = strstr(line, program), *at_version = strstr(line, version);
    return !rc && said && at_program && (!at_program[strlen(program)] || at_program[strlen(program)] == ' ') && at_version &&
           (!at_version[strlen(version)] || at_version[strlen(version)] == ' ');
}
static bool copy_whole(const char *from, const char *to) {
    int in = open(from, O_RDONLY), out = in < 0 ? -1 : open(to, O_CREAT | O_WRONLY | O_TRUNC, 0755);
    static char chunk[65536];
    bool ok = in >= 0 && out >= 0;
    ssize_t got;
    while (ok && (got = read(in, chunk, sizeof(chunk))) > 0)
        ok = write(out, chunk, (size_t)got) == got;
    ok = ok && got == 0 && !fsync(out);
    if (in >= 0)
        close(in);
    if (out >= 0)
        close(out);
    return ok;
}
/* The count of a trial's starts belongs to that trial (D419). run-oasis.sh takes it away only at a start with nothing on
 * trial, so updates one after another in one run added theirs up, and the third was taken back as if it had failed. */
static bool tries_gone(const Places *p) { return p->tries[0] && !unlink(p->tries); }
/* No update goes in without its mark, as alone.sh and run-oasis.sh go back only from a program that has one (D479). */
static void no_mark(const Places *p, char *why, size_t size) {
    bool room = errno != ENOSPC;
    printf("OASIS_UPDATE not installed, as it could not be put on trial: %s\n", strerror(errno));
    snprintf(why, size, room ? "The update could not be installed" : p->card ? "No room for the update on the card" : "No room for the update on the player");
}
/* The mark of one that didn't go in is taken away, and one already on trial has its own again. */
static void trial_as_it_was(const Places *p, const char *earlier) {
    if (!earlier[0] || !write_note(p->trial, earlier))
        unlink(p->trial);
}
/* The M1 Plus's: tried in /tmp, now to the card beside the one before, which is kept. A card keeps no hard links, so
 * the one running there is renamed aside and the new one into its place; run-oasis.sh puts the one before back if
 * power goes between the two. */
static bool install_on_card(const Places *p, const Header *h, char *why, size_t size) {
    char check[SHA_LENGTH + 1], kept[SHA_LENGTH + 1] = "";
    unlink(p->incoming);
    if (!copy_whole(p->staged, p->incoming) || !file_sha(p->incoming, check) || strcmp(check, h->sha)) {
        printf("OASIS_UPDATE the card's copy is wrong: %s\n", strerror(errno));
        unlink(p->incoming);
        unlink(p->staged);
        snprintf(why, size, "No room for the update on the card");
        return false;
    }
    unlink(p->staged);
    /* Its mark is written before anything moves, and put in place once the old program is aside: power gone there leaves no
     * oasis-ui, and run-oasis.sh puts the old one back and drops the mark. Beside the old one still in place, the mark
     * would count that one's starts, and its minute doesn't end another's trial (D395). */
    if (!note_ready(p->trial, h->sha)) {
        no_mark(p, why, size);
        unlink(p->incoming);
        return false;
    }
    char earlier[SHA_LENGTH + 2], unplaced[208];
    read_note(p->trial, earlier, sizeof(earlier));
    bool had = !access(p->program, F_OK);
    if (had)
        file_sha(p->program, kept);
    unlink(p->previous);
    if (had && rename(p->program, p->previous)) {
        printf("OASIS_UPDATE cannot keep the old one: %s\n", strerror(errno));
        snprintf(unplaced, sizeof(unplaced), "%s.new", p->trial);
        unlink(unplaced);
        unlink(p->incoming);
        snprintf(why, size, "The update could not be installed");
        return false;
    }
    if (kept[0])
        write_which(p->previous_note, kept);
    else
        unlink(p->previous_note);
    if (!note_placed(p->trial)) {
        no_mark(p, why, size);
        if (had)
            rename(p->previous, p->program);
        unlink(p->incoming);
        return false;
    }
    tries_gone(p);
    unlink(p->failed);
    sync(); /* the mark is on the card before the program it is for */
    if (rename(p->incoming, p->program)) {
        printf("OASIS_UPDATE cannot put it in place: %s\n", strerror(errno));
        if (had)
            rename(p->previous, p->program);
        trial_as_it_was(p, earlier);
        unlink(p->incoming);
        snprintf(why, size, "The update could not be installed");
        return false;
    }
    write_which(p->installed_note, h->sha);
    sync();
    if (p->restart[0])
        write_note(p->restart, h->sha);
    printf("OASIS_UPDATE installed %.8s on the card over %.8s\n", h->sha, kept);
    return true;
}
bool update_install(const char *card_root, char *why, size_t size) {
    const Places *p = places();
    char running[SHA_LENGTH + 2] = "", check[SHA_LENGTH + 1];
    FILE *f = NULL;
    Header h;
    struct stat st;
    if (getenv("OASIS_RUNNING_SHA") && !p->card) { /* the M1 Plus's card run, by a run-oasis.sh from before D315 */
        snprintf(why, size, "Copy the new run-oasis.sh to the card first");
        return false;
    }
    /* The one that was offered (D330), never the other unseen: judged again below as it is copied, whatever its note says. */
    if (!looked) {
        OasisUpdateState now;
        update_look(card_root, &now);
    }
    int where = looked_where;
    bool delivered = where != UPDATE_FROM_TOP; /* brought or downloaded: not the listener's own, so passed over if it fails */
    if (!open_update(card_root, where, &f, &h, &st)) {
        snprintf(why, size, "The update file is damaged");
        return false;
    }
    if (strcmp(h.sha, looked_sha)) {
        fclose(f);
        puts("OASIS_UPDATE refused: the file on the card is not the one looked at");
        snprintf(why, size, "The update file is damaged");
        return false;
    }
    if (!p->card)
        read_note(p->installed_note, running, sizeof(running));
    switch (judged_by_its_lines(&h, "")) {
    case UPDATE_UNSIGNED:
        fclose(f);
        snprintf(why, size, "This update isn't signed");
        return false;
    case UPDATE_DAMAGED:
        fclose(f);
        snprintf(why, size, "The update file is damaged");
        return false;
    case UPDATE_OTHER_PROGRAM:
        fclose(f);
        printf("OASIS_UPDATE refused: it is for %s, and this is %s\n", h.program, this_program());
        snprintf(why, size, "This update is for another player");
        return false;
    case UPDATE_OLDER:
        fclose(f);
        printf("OASIS_UPDATE refused: %s is older than %s\n", h.version, this_version());
        snprintf(why, size, "This update is older than this version");
        return false;
    }
    unlink(p->staged);
    if (running[0] && !p->card) { /* the older one goes only for what it frees; this one's link stays till the swap */
        struct statvfs room;
        char home[200];
        snprintf(home, sizeof(home), "%s", p->program);
        *strrchr(home, '/') = 0;
        if (!statvfs(home, &room) && (unsigned long long)room.f_bavail * room.f_frsize < h.size + ROOM_TO_SPARE)
            unlink(p->previous);
    }
    int out = open(p->staged, O_CREAT | O_WRONLY | O_TRUNC, 0700);
    bool wrote = false;
    int key = out >= 0 ? signed_by(f, &h, out, &wrote) : -1;
    wrote = wrote && !fsync(out);
    if (out >= 0)
        close(out);
    fclose(f);
    if (out >= 0 && key < 0) {
        printf("OASIS_UPDATE refused: %s\n", key == NOT_READ ? "it could not be read" : "not signed by a key this build trusts");
        if (key == NO_KEY) /* its bytes changed under its note: the note says so now */
            note_judged(p->checked[where], &h, &st, false);
        unlink(p->staged);
        snprintf(why, size, "This update isn't signed by Oasis");
        return false;
    }
    if (!wrote || !file_sha(p->staged, check) || strcmp(check, h.sha)) {
        printf("OASIS_UPDATE copied wrong: wanted %.8s, got %.8s\n", h.sha, check);
        unlink(p->staged);
        if (wrote && delivered && check[0]) /* signed, and not the program it says */
            write_note(p->refused, h.sha);
        snprintf(why, size, wrote ? "The update file is damaged" : "No room for the update on the player");
        return false;
    }
    printf("OASIS_UPDATE %s for %s, signed with the %s key\n", h.version, h.program, KEYS[key].name);
    bool asked;
    if (!answers(p->staged, &h, &asked)) {
        puts("OASIS_UPDATE it does not run here");
        unlink(p->staged);
        if (delivered && asked)
            write_note(p->refused, h.sha);
        snprintf(why, size, "This update isn't for this player");
        return false;
    }
    if (p->card)
        return install_on_card(p, &h, why, size);
    /* From here, each step leaves a program to start. The mark first: power gone before the swap leaves it beside this
     * program, which ends it a minute into its next start, as the one in place (D395). */
    char earlier[SHA_LENGTH + 2];
    read_note(p->trial, earlier, sizeof(earlier));
    if (!write_note(p->trial, h.sha)) {
        no_mark(p, why, size);
        unlink(p->staged);
        return false;
    }
    unlink(p->previous);
    if (!access(p->program, F_OK) && link(p->program, p->previous)) { /* with none here, the image's stays what it was */
        printf("OASIS_UPDATE cannot keep the old one: %s\n", strerror(errno));
        trial_as_it_was(p, earlier);
        unlink(p->staged);
        snprintf(why, size, "The update could not be installed");
        return false;
    }
    write_which(p->previous_note, running);
    unlink(p->failed);
    sync(); /* the mark is on the storage before the program it is for */
    if (rename(p->staged, p->program)) {
        printf("OASIS_UPDATE cannot put it in place: %s\n", strerror(errno));
        trial_as_it_was(p, earlier);
        unlink(p->staged);
        snprintf(why, size, "The update could not be installed");
        return false;
    }
    write_which(p->installed_note, h.sha);
    sync();
    printf("OASIS_UPDATE installed %.8s over %.8s\n", h.sha, running);
    return true;
}
/* The M1 Plus's: the two swapped on the card by renames, its run then starting the card's program again. */
static bool back_on_card(const Places *p, char *why, size_t size) {
    char was[SHA_LENGTH + 2], now[SHA_LENGTH + 1] = "";
    if (!previous_is(p, was, sizeof(was))) {
        snprintf(why, size, "There is no version to go back to");
        return false;
    }
    bool program = !access(p->program, F_OK), moved;
    if (program)
        file_sha(p->program, now);
    unlink(p->swapping);
    if (program) {
        moved = !rename(p->program, p->swapping);
        if (moved && rename(p->previous, p->program)) {
            rename(p->swapping, p->program);
            moved = false;
        }
        moved = moved && !rename(p->swapping, p->previous);
    } else
        moved = !rename(p->previous, p->program);
    if (!moved) {
        printf("OASIS_UPDATE cannot go back: %s\n", strerror(errno));
        snprintf(why, size, "Oasis could not go back");
        return false;
    }
    write_which(p->installed_note, was);
    if (now[0])
        write_which(p->previous_note, now);
    else
        unlink(p->previous_note);
    unlink(p->trial);
    tries_gone(p);
    sync();
    if (p->restart[0])
        write_note(p->restart, was);
    printf("OASIS_UPDATE back to %.8s from %.8s on the card\n", was, now);
    return true;
}
bool update_back(char *why, size_t size) {
    const Places *p = places();
    if (p->card)
        return back_on_card(p, why, size);
    char was[SHA_LENGTH + 2], now[SHA_LENGTH + 2];
    if (!previous_is(p, was, sizeof(was)) || !read_note(p->installed_note, now, sizeof(now))) {
        snprintf(why, size, "There is no version to go back to");
        return false;
    }
    /* Each to the other's place, and a program to start throughout: this one, or the image's. */
    bool program = !access(p->program, X_OK), kept = !access(p->previous, X_OK), moved;
    unlink(p->swapping);
    if (program && kept)
        moved = !link(p->program, p->swapping) && !rename(p->previous, p->program) && !rename(p->swapping, p->previous);
    else if (program) /* kept beside, and the image's runs */
        moved = !rename(p->program, p->previous);
    else /* the image's is running: the one set aside comes back */
        moved = !rename(p->previous, p->program);
    if (!moved) {
        printf("OASIS_UPDATE cannot go back: %s\n", strerror(errno));
        unlink(p->swapping);
        snprintf(why, size, "Oasis could not go back");
        return false;
    }
    write_which(p->installed_note, was);
    write_which(p->previous_note, now);
    unlink(p->trial);
    sync();
    printf("OASIS_UPDATE back to %.8s from %.8s\n", was, now);
    return true;
}
/* Whether the update on trial is this program (D395). An Oasis that installs one runs on until it ends, and its own
 * minute can come after the install: the trial is the new one's, and only the new one may end it. Here, the program in
 * place, as the same file (renamed over, the old one runs on from a file that is no longer there); on the M1 Plus's
 * card run, from /tmp, the sum its script names. What cannot be told is taken as this one, as before D395. */
static bool trial_is_this_one(const Places *p, const char *trial) {
    if (p->card) {
        const char *said = getenv("OASIS_RUNNING_SHA");
        return !said || strlen(said) != SHA_LENGTH || !strcmp(said, trial);
    }
    struct stat self, placed;
    if (stat(self_exe(), &self) || stat(p->program, &placed))
        return true;
    return self.st_dev == placed.st_dev && self.st_ino == placed.st_ino;
}
void update_proven(void) {
    const Places *p = places();
    char trial[SHA_LENGTH + 2];
    if (read_note(p->trial, trial, sizeof(trial)) && !trial_is_this_one(p, trial)) {
        printf("OASIS_UPDATE up a minute, but %.8s is the one on trial: its trial stays\n", trial);
        return;
    }
    bool ended = !unlink(p->trial), counted = tries_gone(p);
    if (ended || counted)
        sync();
    if (ended)
        puts("OASIS_UPDATE stayed up: it stays");
}
#endif
