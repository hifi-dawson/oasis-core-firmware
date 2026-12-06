/* The JSON and the growing buffer Wi-Fi sync's protocols share (D297, D327): read into a flat list of nodes, written
 * a value at a time. One of them was wifi_sync.c's own until the listener's side (shared_link.c) came beside it. */
#ifndef OASIS_WS_JSON_H
#define OASIS_WS_JSON_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Their names outside these files: they are short, and Sonix's library is linked beside them. */
#define buf_room ws_buf_room
#define buf_add ws_buf_add
#define buf_cap ws_buf_cap
#define buf_free ws_buf_free
#define j_free ws_j_free
#define j_parse ws_j_parse
#define j_get ws_j_get
#define j_str ws_j_str
#define j_long ws_j_long
#define j_bool ws_j_bool
#define jw_raw ws_jw_raw
#define jw_strn ws_jw_strn
#define jw_str ws_jw_str
#define jw_key ws_jw_key
#define jw_begin ws_jw_begin
#define jw_end ws_jw_end
#define jw_int ws_jw_int
#define jw_bool ws_jw_bool
#define jw_null ws_jw_null
#define j_parse_max ws_j_parse_max

typedef struct {
    uint8_t *p;
    size_t n, cap;
    bool bad;
} Buf;
bool buf_room(Buf *b, size_t more);
void buf_add(Buf *b, const void *p, size_t n);
/* Room for cap bytes in all, whatever is in it now. */
bool buf_cap(Buf *b, size_t cap);
void buf_free(Buf *b);

/* Reading: objects, arrays, strings (every escape), numbers, true, false, null. */
typedef enum { J_NULL, J_FALSE, J_TRUE, J_NUM, J_STR, J_ARR, J_OBJ } JType;
typedef struct {
    JType type;
    double num;
    long long whole; /* the number, exactly, when it was written as a whole one */
    bool is_whole;
    char *str;       /* a string's text, NUL-terminated */
    bool nul;        /* it had a NUL in it, which no path or name may: j_str gives it as no string */
    char *key;
    int first, next;
} JNode;
typedef struct {
    const char *p, *end;
    JNode *nodes;
    int count, cap;
    bool bad, nul;
    int max; /* the most nodes it may take, 0 for any number: what a stranger sends is bounded */
} Doc;
/* The document's root, which must be an object, or -1; j_free after either. max: the most nodes, 0 for any number. */
int j_parse(Doc *d, const void *text, size_t n);
int j_parse_max(Doc *d, const void *text, size_t n, int max);
void j_free(Doc *d);
int j_get(const Doc *d, int obj, const char *key);
const char *j_str(const Doc *d, int obj, const char *key);
/* A whole number, or fallback when it isn't one. */
long long j_long(const Doc *d, int obj, const char *key, long long fallback);
int j_bool(const Doc *d, int obj, const char *key); /* 1, 0, -1 when it isn't a boolean */

/* Writing. */
typedef struct {
    Buf *b;
    int depth;
    bool more[16]; /* the container at each depth has something in it: the next needs a comma */
    bool after_key;
} JW;
void jw_raw(JW *w, const char *s);
void jw_strn(JW *w, const char *s, size_t n);
void jw_str(JW *w, const char *s);
void jw_key(JW *w, const char *k);
void jw_begin(JW *w, char c);
void jw_end(JW *w, char c);
void jw_int(JW *w, long long v);
void jw_bool(JW *w, bool v);
void jw_null(JW *w);

#endif
