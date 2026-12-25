#include "transferserver.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

// ---------------------------------------------------------------------------
// the server's time limit
// ---------------------------------------------------------------------------

// Larger than any thttpd by far (they are 80 to 110 KB).
#define SERVER_MAX (1024 * 1024)

// What cgi_kill's callers log when the timer cannot be made: only in a thttpd
// that has the limit.
#define LIMIT_MARK "cgi_kill child"

// The instructions looked for and written, MIPS32 little-endian.
#define LI_A3_30000 0x24077530u // CGI_TIMELIMIT * 1000, tmr_create's fourth
#define LI_A1_SIGINT 0x24050002u
#define JR_RA 0x03e00008u
#define NOP 0u

static uint32_t word(const unsigned char *p) {
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

static void put_word(unsigned char *p, uint32_t w) {
	for (int i = 0; i < 4; i++) {
		p[i] = (unsigned char)(w >> (8 * i));
	}
}

static bool has_mark(const unsigned char *elf, size_t size) {
	const size_t n = sizeof(LIMIT_MARK) - 1;
	for (size_t i = 0; i + n <= size; i++) {
		if (memcmp(elf + i, LIMIT_MARK, n) == 0) {
			return true;
		}
	}
	return false;
}

// Where in the file an address of the program is, by its PT_LOAD headers, with
// `room` bytes after it. 0 when nowhere: the ELF header is there.
static size_t file_offset(const unsigned char *elf, size_t size, uint32_t address, uint32_t room) {
	uint32_t at = word(elf + 28);
	unsigned count = elf[44] | (unsigned)elf[45] << 8;
	unsigned each = elf[42] | (unsigned)elf[43] << 8;
	if (each < 32) {
		return 0;
	}
	for (unsigned i = 0; i < count; i++) {
		uint64_t header = (uint64_t)at + (uint64_t)i * each;
		if (header + 32 > size) {
			return 0;
		}
		const unsigned char *p = elf + header;
		uint32_t offset = word(p + 4), start = word(p + 8), length = word(p + 16);
		if (word(p) != 1 || address < start || (uint64_t)address + room > (uint64_t)start + length) {
			continue;
		}
		uint64_t found = (uint64_t)offset + (address - start);
		return found + room <= size ? (size_t)found : 0;
	}
	return 0;
}

int transferserver_lift(unsigned char *elf, size_t size) {
	if (size < 52 || memcmp(elf, "\177ELF\1\1", 6) != 0 || !has_mark(elf, size)) {
		return 0;
	}
	if (elf[18] != 8 || elf[19] != 0) { // not MIPS
		return -1;
	}

	// thttpd makes the timer in two places, for a program and for a directory's
	// index, both tmr_create(0, cgi_kill, client_data, 30000, 0):
	//
	//   lui a1,HI ; ... ; li a3,30000 ; addiu a1,a1,LO ; sw zero,16(sp)
	//
	// So cgi_kill is where both say it is.
	uint32_t kill_at = 0;
	int calls = 0;
	for (size_t i = 12; i + 12 <= size; i += 4) {
		if (word(elf + i) != LI_A3_30000) {
			continue;
		}
		uint32_t low = word(elf + i + 4), high = 0;
		for (int back = 4; back <= 12 && !high; back += 4) {
			uint32_t w = word(elf + i - back);
			if (w >> 16 == 0x3c05) { // lui a1
				high = w;
			}
		}
		if (!high || low >> 16 != 0x24a5 || word(elf + i + 8) != 0xafa00010u) {
			return -1;
		}
		uint32_t address = (high << 16) + (uint32_t)(int32_t)(int16_t)(low & 0xffff);
		if (calls++ && address != kill_at) {
			return -1;
		}
		kill_at = address;
	}
	if (calls != 2 || kill_at % 4) {
		return -1;
	}

	// And it is the function that sends SIGINT, from its first instruction.
	const uint32_t looked = 12 * 4;
	size_t at = file_offset(elf, size, kill_at, looked);
	if (!at || word(elf + at) >> 16 != 0x3c1c ||	   // lui gp
		word(elf + at + 4) >> 16 != 0x27bd ||		   // addiu sp,sp,
		!(word(elf + at + 4) & 0x8000)) {			   // down
		return -1;
	}
	bool interrupts = false;
	for (uint32_t i = 8; i < looked; i += 4) {
		interrupts |= word(elf + at + i) == LI_A1_SIGINT;
	}
	if (!interrupts) {
		return -1;
	}

	put_word(elf + at, JR_RA);
	put_word(elf + at + 4, NOP);
	return 1;
}

static bool copy_directory(const char *copy, char *out, size_t size) {
	const char *slash = strrchr(copy, '/');
	if (!slash || slash == copy || (size_t)(slash - copy) >= size) {
		return false;
	}
	memcpy(out, copy, (size_t)(slash - copy));
	out[slash - copy] = '\0';
	return true;
}

void transferserver_forget(const char *copy) {
	char dir[PATH_MAX];
	unlink(copy);
	if (copy_directory(copy, dir, sizeof(dir))) {
		rmdir(dir);
	}
}

static bool write_copy(const char *copy, const unsigned char *bytes, size_t size) {
	char dir[PATH_MAX];
	if (!copy_directory(copy, dir, sizeof(dir)) || (mkdir(dir, 0755) != 0 && errno != EEXIST)) {
		return false;
	}
	unlink(copy); // never written over: one that still runs cannot be
	int fd = open(copy, O_WRONLY | O_CREAT | O_EXCL | O_CLOEXEC, 0755);
	if (fd < 0) {
		return false;
	}
	bool ok = fchmod(fd, 0755) == 0;
	for (size_t done = 0; ok && done < size;) {
		ssize_t n = write(fd, bytes + done, size - done);
		if (n < 0 && errno == EINTR) {
			continue;
		}
		ok = n > 0;
		done += ok ? (size_t)n : 0;
	}
	return close(fd) == 0 && ok;
}

const char *transferserver_program(const char *firmware, const char *copy) {
	const char *program = firmware;
	transferserver_forget(copy);

	unsigned char *bytes = malloc(SERVER_MAX);
	FILE *f = bytes ? fopen(firmware, "rbe") : NULL;
	if (f) {
		size_t size = fread(bytes, 1, SERVER_MAX, f);
		bool whole = feof(f) && !ferror(f);
		fclose(f);

		int lifted = whole ? transferserver_lift(bytes, size) : -1;
		if (lifted < 0) {
			printf("wifitransfer: %s may end long uploads, and is not one known here; run as it is\n", firmware);
		} else if (lifted > 0) {
			if (write_copy(copy, bytes, size)) {
				program = copy;
			} else {
				printf("wifitransfer: cannot write %s: %s; long uploads will be cut off\n", copy, strerror(errno));
				transferserver_forget(copy);
			}
		}
	}
	free(bytes);
	return program;
}

// ---------------------------------------------------------------------------
// what cut-off uploads leave
// ---------------------------------------------------------------------------

static bool leftover_name(const char *name) {
	if (strncmp(name, "cgic", 4) != 0 || strlen(name) != 10) {
		return false;
	}
	for (const char *p = name + 4; *p; p++) { // mkstemp's own letters
		if (!((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9'))) {
			return false;
		}
	}
	return true;
}

int transferserver_sweep(const char *card) {
	DIR *dir = card && card[0] ? opendir(card) : NULL;
	if (!dir) {
		return 0;
	}

	int gone = 0;
	struct dirent *de;
	while ((de = readdir(dir)) != NULL) {
		struct stat st;
		if (leftover_name(de->d_name) && fstatat(dirfd(dir), de->d_name, &st, AT_SYMLINK_NOFOLLOW) == 0 &&
			S_ISREG(st.st_mode) && unlinkat(dirfd(dir), de->d_name, 0) == 0) {
			gone++;
		}
	}
	closedir(dir);

	if (gone) {
		printf("wifitransfer: %d unfinished upload%s removed from the card\n", gone, gone == 1 ? "" : "s");
	}
	return gone;
}

// ---------------------------------------------------------------------------
// uploads nobody is sending any more
// ---------------------------------------------------------------------------

#define STUCK_LOOK_MS 2000 // a walk of /proc, so not at every call
#define STUCK_STILL_MS 5000 // its file has not grown for so long
#define STUCK_WORK_MS 2000 // and it was at work for so much of it

typedef struct {
	pid_t pid;
	unsigned long long started; // with the pid, one process and no other
	off_t size;					// its file's, when it last grew
	uint32_t at;				// when that was seen
	uint32_t work;				// and what it had used of the processor by then
	bool seen;
} upload_t;

static uint32_t now_ms(void) {
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return (uint32_t)(ts.tv_sec * 1000u + ts.tv_nsec / 1000000u);
}

// Whether /proc/PID is an upload program, and if so since when it runs and what
// it has used of the processor.
static bool upload_process(const char *pid, unsigned long long *started, uint32_t *work) {
	char path[64], line[512];
	snprintf(path, sizeof(path), "/proc/%.16s/stat", pid);
	FILE *f = fopen(path, "re");
	if (!f) {
		return false;
	}
	bool got = fgets(line, sizeof(line), f) != NULL;
	fclose(f);

	// "PID (name) S ...": it goes by the name it was asked for or by its own.
	char *name = got ? strchr(line, '(') : NULL, *end = got ? strrchr(line, ')') : NULL;
	if (!name || !end || end < name) {
		return false;
	}
	*end = '\0';
	if (strcmp(name + 1, "upload") != 0 && strcmp(name + 1, "upload.cgi") != 0) {
		return false;
	}

	unsigned long user, system;
	if (sscanf(end + 1, " %*c %*d %*d %*d %*d %*d %*u %*u %*u %*u %*u %lu %lu %*d %*d %*d %*d %*d %*d %llu", &user,
			   &system, started) != 3) {
		return false;
	}
	long ticks = sysconf(_SC_CLK_TCK);
	*work = (uint32_t)((unsigned long long)(user + system) * 1000u / (unsigned long long)(ticks > 0 ? ticks : 100));
	return true;
}

// The unfinished file it has open at the card's root: its name and size. The
// program has the card under a path of its own, so the file is told by being
// the same one, not by its directory.
static bool upload_file(const char *pid, int card, char name[11], off_t *size) {
	char path[64];
	snprintf(path, sizeof(path), "/proc/%.16s/fd", pid);
	DIR *dir = opendir(path);
	if (!dir) {
		return false;
	}

	bool found = false;
	struct dirent *de;
	while (!found && (de = readdir(dir)) != NULL) {
		char target[PATH_MAX];
		ssize_t n = readlinkat(dirfd(dir), de->d_name, target, sizeof(target) - 1);
		if (n <= 0) {
			continue;
		}
		target[n] = '\0';
		const char *base = strrchr(target, '/');
		struct stat open_one, on_card;
		if (base && leftover_name(base + 1) && fstatat(dirfd(dir), de->d_name, &open_one, 0) == 0 &&
			fstatat(card, base + 1, &on_card, AT_SYMLINK_NOFOLLOW) == 0 && S_ISREG(on_card.st_mode) &&
			open_one.st_dev == on_card.st_dev && open_one.st_ino == on_card.st_ino) {
			snprintf(name, 11, "%s", base + 1);
			*size = open_one.st_size;
			found = true;
		}
	}
	closedir(dir);
	return found;
}

int transferserver_end_stuck(const char *card) {
	static upload_t uploads[8]; // the page sends one at a time
	enum { UPLOADS = sizeof(uploads) / sizeof(uploads[0]) };
	static uint32_t looked_at;
	static bool looked;

	uint32_t now = now_ms();
	if (!card || !card[0] || (looked && now - looked_at < STUCK_LOOK_MS)) {
		return 0;
	}
	looked = true;
	looked_at = now;

	DIR *proc = opendir("/proc");
	if (!proc) {
		return 0;
	}
	for (int i = 0; i < UPLOADS; i++) {
		uploads[i].seen = false;
	}

	int ended = 0, root = -1;
	struct dirent *de;
	while ((de = readdir(proc)) != NULL) {
		unsigned long long started;
		uint32_t work;
		char name[11];
		off_t size;
		if (de->d_name[0] < '0' || de->d_name[0] > '9' || !upload_process(de->d_name, &started, &work)) {
			continue;
		}
		if (root < 0 && (root = open(card, O_RDONLY | O_DIRECTORY | O_CLOEXEC)) < 0) {
			break;
		}
		if (!upload_file(de->d_name, root, name, &size)) {
			continue;
		}

		pid_t pid = (pid_t)atoi(de->d_name);
		upload_t *u = NULL, *spare = NULL;
		for (int i = 0; i < UPLOADS && !u; i++) {
			if (uploads[i].pid == pid && uploads[i].started == started) {
				u = &uploads[i];
			} else if (!uploads[i].pid && !spare) {
				spare = &uploads[i];
			}
		}
		if (!u && !spare) {
			continue; // looked at once another has ended
		}
		if (!u || u->size != size) {
			u = u ? u : spare;
			*u = (upload_t){.pid = pid, .started = started, .size = size, .at = now, .work = work};
		}
		u->seen = true;

		if (now - u->at >= STUCK_STILL_MS && work - u->work >= STUCK_WORK_MS && kill(pid, SIGKILL) == 0) {
			unlinkat(root, name, 0);
			u->seen = false;
			ended++;
		}
	}
	closedir(proc);
	if (root >= 0) {
		close(root);
	}

	for (int i = 0; i < UPLOADS; i++) {
		if (!uploads[i].seen) {
			uploads[i].pid = 0;
		}
	}
	if (ended) {
		printf("wifitransfer: %d upload%s nobody was sending any more ended, and removed from the card\n", ended,
			   ended == 1 ? "" : "s");
	}
	return ended;
}
