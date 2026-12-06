/* Wi-Fi sync's cryptography (D297): see wifi_sync_crypto.h. */
#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif
#include "wifi_sync_crypto.h"

#include <dlfcn.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ---- The bits of OpenSSL's headers used here, restated ----
 *
 * As in Sonix's tls.c: the cross toolchains have no OpenSSL headers. Every type is opaque here, and every function and
 * constant is part of OpenSSL's ABI with the same shape in 1.1.1 (the players) and 3.x (a PC): the EC_KEY calls are
 * deprecated in 3 but still there. */
typedef struct ec_key_st EC_KEY;
typedef struct ec_group_st EC_GROUP;
typedef struct ec_point_st EC_POINT;
typedef struct bignum_st BIGNUM;
typedef struct bignum_ctx BN_CTX;
typedef struct evp_md_st EVP_MD;
typedef struct evp_md_ctx_st EVP_MD_CTX;
typedef struct evp_cipher_st EVP_CIPHER;
typedef struct evp_cipher_ctx_st EVP_CIPHER_CTX;
typedef struct engine_st ENGINE;

#define NID_X9_62_prime256v1 415
#define EVP_CTRL_GCM_SET_IVLEN 0x9
#define EVP_CTRL_GCM_GET_TAG 0x10
#define EVP_CTRL_GCM_SET_TAG 0x11

static struct {
    int (*RAND_bytes)(unsigned char *, int);
    EVP_MD_CTX *(*EVP_MD_CTX_new)(void);
    void (*EVP_MD_CTX_free)(EVP_MD_CTX *);
    const EVP_MD *(*EVP_sha256)(void);
    int (*EVP_DigestInit_ex)(EVP_MD_CTX *, const EVP_MD *, ENGINE *);
    int (*EVP_DigestUpdate)(EVP_MD_CTX *, const void *, size_t);
    int (*EVP_DigestFinal_ex)(EVP_MD_CTX *, unsigned char *, unsigned int *);
    unsigned char *(*HMAC)(const EVP_MD *, const void *, int, const unsigned char *, size_t, unsigned char *, unsigned int *);
    EVP_CIPHER_CTX *(*EVP_CIPHER_CTX_new)(void);
    void (*EVP_CIPHER_CTX_free)(EVP_CIPHER_CTX *);
    const EVP_CIPHER *(*EVP_aes_256_gcm)(void);
    int (*EVP_EncryptInit_ex)(EVP_CIPHER_CTX *, const EVP_CIPHER *, ENGINE *, const unsigned char *, const unsigned char *);
    int (*EVP_EncryptUpdate)(EVP_CIPHER_CTX *, unsigned char *, int *, const unsigned char *, int);
    int (*EVP_EncryptFinal_ex)(EVP_CIPHER_CTX *, unsigned char *, int *);
    int (*EVP_DecryptInit_ex)(EVP_CIPHER_CTX *, const EVP_CIPHER *, ENGINE *, const unsigned char *, const unsigned char *);
    int (*EVP_DecryptUpdate)(EVP_CIPHER_CTX *, unsigned char *, int *, const unsigned char *, int);
    int (*EVP_DecryptFinal_ex)(EVP_CIPHER_CTX *, unsigned char *, int *);
    int (*EVP_CIPHER_CTX_ctrl)(EVP_CIPHER_CTX *, int, int, void *);
    EC_KEY *(*EC_KEY_new_by_curve_name)(int);
    void (*EC_KEY_free)(EC_KEY *);
    int (*EC_KEY_generate_key)(EC_KEY *);
    const EC_GROUP *(*EC_KEY_get0_group)(const EC_KEY *);
    const BIGNUM *(*EC_KEY_get0_private_key)(const EC_KEY *);
    const EC_POINT *(*EC_KEY_get0_public_key)(const EC_KEY *);
    int (*EC_KEY_set_private_key)(EC_KEY *, const BIGNUM *);
    int (*EC_KEY_set_public_key)(EC_KEY *, const EC_POINT *);
    int (*EC_KEY_check_key)(const EC_KEY *);
    int (*EC_GROUP_get_curve_name)(const EC_GROUP *);
    EC_POINT *(*EC_POINT_new)(const EC_GROUP *);
    void (*EC_POINT_free)(EC_POINT *);
    int (*EC_POINT_mul)(const EC_GROUP *, EC_POINT *, const BIGNUM *, const EC_POINT *, const BIGNUM *, BN_CTX *);
    BIGNUM *(*BN_bin2bn)(const unsigned char *, int, BIGNUM *);
    int (*BN_bn2binpad)(const BIGNUM *, unsigned char *, int);
    void (*BN_clear_free)(BIGNUM *);
    int (*i2d_EC_PUBKEY)(const EC_KEY *, unsigned char **);
    EC_KEY *(*d2i_EC_PUBKEY)(EC_KEY **, const unsigned char **, long);
    int (*ECDH_compute_key)(void *, size_t, const EC_POINT *, const EC_KEY *, void *(*)(const void *, size_t, void *, size_t *));
    void (*ERR_clear_error)(void);
} C;

static pthread_once_t loaded_once = PTHREAD_ONCE_INIT;
static bool loaded;
static char load_why[160];

static bool bind_symbol(void *lib, const char *name, void *slot) {
    void *sym = dlsym(lib, name);
    if (!sym) {
        snprintf(load_why, sizeof(load_why), "%s is not in libcrypto", name);
        return false;
    }
    memcpy(slot, &sym, sizeof(sym));
    return true;
}
#define BIND(name)                                                                                                     \
    if (!bind_symbol(lib, #name, &C.name))                                                                                    \
        return;

static void load(void) {
    /* The players have 1.1; a PC may have 3. What is used here is the same in both. */
    static const char *const names[] = {"libcrypto.so.1.1", "libcrypto.so.3", "libcrypto.so"};
    void *lib = NULL;
    for (size_t i = 0; i < sizeof(names) / sizeof(names[0]) && !lib; i++)
        lib = dlopen(names[i], RTLD_NOW | RTLD_GLOBAL);
    if (!lib) {
        snprintf(load_why, sizeof(load_why), "no libcrypto on this player (%s)", dlerror());
        return;
    }
    BIND(RAND_bytes)
    BIND(EVP_MD_CTX_new)
    BIND(EVP_MD_CTX_free)
    BIND(EVP_sha256)
    BIND(EVP_DigestInit_ex)
    BIND(EVP_DigestUpdate)
    BIND(EVP_DigestFinal_ex)
    BIND(HMAC)
    BIND(EVP_CIPHER_CTX_new)
    BIND(EVP_CIPHER_CTX_free)
    BIND(EVP_aes_256_gcm)
    BIND(EVP_EncryptInit_ex)
    BIND(EVP_EncryptUpdate)
    BIND(EVP_EncryptFinal_ex)
    BIND(EVP_DecryptInit_ex)
    BIND(EVP_DecryptUpdate)
    BIND(EVP_DecryptFinal_ex)
    BIND(EVP_CIPHER_CTX_ctrl)
    BIND(EC_KEY_new_by_curve_name)
    BIND(EC_KEY_free)
    BIND(EC_KEY_generate_key)
    BIND(EC_KEY_get0_group)
    BIND(EC_KEY_get0_private_key)
    BIND(EC_KEY_get0_public_key)
    BIND(EC_KEY_set_private_key)
    BIND(EC_KEY_set_public_key)
    BIND(EC_KEY_check_key)
    BIND(EC_GROUP_get_curve_name)
    BIND(EC_POINT_new)
    BIND(EC_POINT_free)
    BIND(EC_POINT_mul)
    BIND(BN_bin2bn)
    BIND(BN_bn2binpad)
    BIND(BN_clear_free)
    BIND(i2d_EC_PUBKEY)
    BIND(d2i_EC_PUBKEY)
    BIND(ECDH_compute_key)
    BIND(ERR_clear_error)
    loaded = true;
}

bool ws_crypto_ready(char *why, size_t size) {
    pthread_once(&loaded_once, load);
    if (!loaded && why && size)
        snprintf(why, size, "%s", load_why[0] ? load_why : "libcrypto would not load");
    return loaded;
}

/* ---- Keys ---- */

struct WsKey {
    EC_KEY *ec;
    uint8_t der[WS_DER_LEN];
};

/* The DER of a key's public half, which must be the 91 bytes of a named P-256 point. */
static bool fill_der(WsKey *k) {
    int n = C.i2d_EC_PUBKEY(k->ec, NULL);
    if (n != WS_DER_LEN)
        return false;
    unsigned char *p = k->der;
    return C.i2d_EC_PUBKEY(k->ec, &p) == WS_DER_LEN;
}

WsKey *ws_key_new(void) {
    if (!ws_crypto_ready(NULL, 0))
        return NULL;
    WsKey *k = calloc(1, sizeof(*k));
    if (!k)
        return NULL;
    k->ec = C.EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
    if (!k->ec || C.EC_KEY_generate_key(k->ec) != 1 || !fill_der(k)) {
        C.ERR_clear_error();
        ws_key_free(k);
        return NULL;
    }
    return k;
}

WsKey *ws_key_from_raw(const uint8_t raw[WS_RAW_LEN]) {
    if (!ws_crypto_ready(NULL, 0))
        return NULL;
    WsKey *k = calloc(1, sizeof(*k));
    if (!k)
        return NULL;
    bool ok = false;
    BIGNUM *d = NULL;
    EC_POINT *q = NULL;
    k->ec = C.EC_KEY_new_by_curve_name(NID_X9_62_prime256v1);
    if (k->ec && (d = C.BN_bin2bn(raw, WS_RAW_LEN, NULL))) {
        const EC_GROUP *g = C.EC_KEY_get0_group(k->ec);
        /* The public point is d·G; check_key refuses a d of zero or not under the order. */
        ok = (q = C.EC_POINT_new(g)) && C.EC_POINT_mul(g, q, d, NULL, NULL, NULL) == 1 && C.EC_KEY_set_private_key(k->ec, d) == 1 &&
             C.EC_KEY_set_public_key(k->ec, q) == 1 && C.EC_KEY_check_key(k->ec) == 1 && fill_der(k);
    }
    if (q)
        C.EC_POINT_free(q);
    if (d)
        C.BN_clear_free(d);
    if (!ok) {
        C.ERR_clear_error();
        ws_key_free(k);
        return NULL;
    }
    return k;
}

void ws_key_free(WsKey *k) {
    if (!k)
        return;
    if (k->ec)
        C.EC_KEY_free(k->ec);
    free(k);
}

bool ws_key_raw(const WsKey *k, uint8_t raw[WS_RAW_LEN]) {
    const BIGNUM *d = k ? C.EC_KEY_get0_private_key(k->ec) : NULL;
    return d && C.BN_bn2binpad(d, raw, WS_RAW_LEN) == WS_RAW_LEN;
}

const uint8_t *ws_key_public(const WsKey *k) { return k ? k->der : NULL; }

/* The peer's key as OpenSSL holds it, or NULL when der isn't a named P-256 point of 91 bytes. */
static EC_KEY *peer_key(const uint8_t *der, size_t len) {
    if (!der || len != WS_DER_LEN || !ws_crypto_ready(NULL, 0))
        return NULL;
    const unsigned char *p = der;
    EC_KEY *k = C.d2i_EC_PUBKEY(NULL, &p, (long)len);
    if (!k || p != der + len || C.EC_GROUP_get_curve_name(C.EC_KEY_get0_group(k)) != NID_X9_62_prime256v1 ||
        C.EC_KEY_check_key(k) != 1) {
        if (k)
            C.EC_KEY_free(k);
        C.ERR_clear_error();
        return NULL;
    }
    return k;
}

bool ws_public_ok(const uint8_t *der, size_t len) {
    EC_KEY *k = peer_key(der, len);
    if (k)
        C.EC_KEY_free(k);
    return k != NULL;
}

bool ws_agree(const WsKey *mine, const uint8_t *their_der, size_t len, uint8_t out[WS_KEY_LEN]) {
    EC_KEY *theirs = mine ? peer_key(their_der, len) : NULL;
    if (!theirs)
        return false;
    int n = C.ECDH_compute_key(out, WS_KEY_LEN, C.EC_KEY_get0_public_key(theirs), mine->ec, NULL);
    C.EC_KEY_free(theirs);
    if (n != WS_KEY_LEN) {
        C.ERR_clear_error();
        return false;
    }
    return true;
}

bool ws_random(void *out, size_t n) {
    if (!ws_crypto_ready(NULL, 0) || n > 1u << 20)
        return false;
    if (C.RAND_bytes(out, (int)n) == 1)
        return true;
    C.ERR_clear_error();
    return false;
}

/* ---- Hashes ---- */

bool ws_sha256_begin(WsSha256 *h) {
    h->ctx = ws_crypto_ready(NULL, 0) ? C.EVP_MD_CTX_new() : NULL;
    if (h->ctx && C.EVP_DigestInit_ex(h->ctx, C.EVP_sha256(), NULL) == 1)
        return true;
    ws_sha256_drop(h);
    return false;
}

void ws_sha256_add(WsSha256 *h, const void *data, size_t n) {
    if (h->ctx && n && C.EVP_DigestUpdate(h->ctx, data, n) != 1)
        ws_sha256_drop(h); /* a digest that went wrong gives none, never a wrong one */
}

void ws_sha256_end(WsSha256 *h, uint8_t out[WS_KEY_LEN]) {
    unsigned int n = 0;
    if (!h->ctx || C.EVP_DigestFinal_ex(h->ctx, out, &n) != 1 || n != WS_KEY_LEN)
        memset(out, 0, WS_KEY_LEN);
    ws_sha256_drop(h);
}

void ws_sha256_drop(WsSha256 *h) {
    if (h->ctx)
        C.EVP_MD_CTX_free(h->ctx);
    h->ctx = NULL;
}

bool ws_sha256_parts(const WsPart *parts, int count, uint8_t out[WS_KEY_LEN]) {
    WsSha256 h;
    if (!ws_sha256_begin(&h))
        return false;
    for (int i = 0; i < count; i++)
        ws_sha256_add(&h, parts[i].p, parts[i].n);
    if (!h.ctx)
        return false;
    ws_sha256_end(&h, out);
    return true;
}

void ws_hex(const uint8_t *in, size_t n, char *out) {
    static const char digits[] = "0123456789abcdef";
    for (size_t i = 0; i < n; i++) {
        out[2 * i] = digits[in[i] >> 4];
        out[2 * i + 1] = digits[in[i] & 15];
    }
    out[2 * n] = 0;
}

bool ws_hmac_sha256(const void *key, size_t key_len, const void *data, size_t n, uint8_t out[WS_KEY_LEN]) {
    unsigned int got = 0;
    if (!ws_crypto_ready(NULL, 0) || key_len > 1024)
        return false;
    if (!C.HMAC(C.EVP_sha256(), key, (int)key_len, data, n, out, &got) || got != WS_KEY_LEN) {
        C.ERR_clear_error();
        return false;
    }
    return true;
}

bool ws_hkdf_sha256(const void *ikm, size_t ikm_len, const void *salt, size_t salt_len, const void *info, size_t info_len,
                    uint8_t *out, size_t len) {
    static const uint8_t zeros[WS_KEY_LEN];
    uint8_t prk[WS_KEY_LEN], t[WS_KEY_LEN], block[WS_KEY_LEN + 256 + 1];
    if (len > 255 * WS_KEY_LEN || info_len > 256)
        return false;
    /* RFC 5869: no salt is a salt of HashLen zeros. */
    if (!ws_hmac_sha256(salt_len ? salt : zeros, salt_len ? salt_len : sizeof(zeros), ikm, ikm_len, prk))
        return false;
    size_t done = 0, t_len = 0;
    for (unsigned i = 1; done < len; i++) {
        memcpy(block, t, t_len);
        memcpy(block + t_len, info, info_len);
        block[t_len + info_len] = (uint8_t)i;
        if (!ws_hmac_sha256(prk, sizeof(prk), block, t_len + info_len + 1, t))
            return false;
        t_len = WS_KEY_LEN;
        size_t take = len - done < WS_KEY_LEN ? len - done : WS_KEY_LEN;
        memcpy(out + done, t, take);
        done += take;
    }
    memset(prk, 0, sizeof(prk));
    memset(t, 0, sizeof(t));
    return true;
}

/* ---- AES-256-GCM ---- */

void ws_frame_nonce(uint64_t counter, uint8_t out[12]) {
    memset(out, 0, 4);
    for (int i = 0; i < 8; i++)
        out[4 + i] = (uint8_t)(counter >> (56 - 8 * i));
}

/* One frame at most 9 MiB: in one Update, which GCM does in place. */
bool ws_seal(const uint8_t key[WS_KEY_LEN], uint64_t counter, const uint8_t aad[4], uint8_t *buf, size_t n,
             uint8_t tag[WS_TAG_LEN]) {
    if (!ws_crypto_ready(NULL, 0) || n > (size_t)1 << 30)
        return false;
    uint8_t iv[12];
    ws_frame_nonce(counter, iv);
    EVP_CIPHER_CTX *c = C.EVP_CIPHER_CTX_new();
    int out = 0;
    bool ok = c && C.EVP_EncryptInit_ex(c, C.EVP_aes_256_gcm(), NULL, NULL, NULL) == 1 &&
              C.EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1 && C.EVP_EncryptInit_ex(c, NULL, NULL, key, iv) == 1 &&
              C.EVP_EncryptUpdate(c, NULL, &out, aad, 4) == 1 && (n == 0 || C.EVP_EncryptUpdate(c, buf, &out, buf, (int)n) == 1) &&
              C.EVP_EncryptFinal_ex(c, buf + n, &out) == 1 && C.EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_GET_TAG, WS_TAG_LEN, tag) == 1;
    if (c)
        C.EVP_CIPHER_CTX_free(c);
    if (!ok)
        C.ERR_clear_error();
    return ok;
}

bool ws_open(const uint8_t key[WS_KEY_LEN], uint64_t counter, const uint8_t aad[4], uint8_t *buf, size_t n,
             const uint8_t tag[WS_TAG_LEN]) {
    if (!ws_crypto_ready(NULL, 0) || n > (size_t)1 << 30)
        return false;
    uint8_t iv[12], t[WS_TAG_LEN];
    memcpy(t, tag, sizeof(t));
    ws_frame_nonce(counter, iv);
    EVP_CIPHER_CTX *c = C.EVP_CIPHER_CTX_new();
    int out = 0;
    bool ok = c && C.EVP_DecryptInit_ex(c, C.EVP_aes_256_gcm(), NULL, NULL, NULL) == 1 &&
              C.EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_IVLEN, 12, NULL) == 1 && C.EVP_DecryptInit_ex(c, NULL, NULL, key, iv) == 1 &&
              C.EVP_DecryptUpdate(c, NULL, &out, aad, 4) == 1 && (n == 0 || C.EVP_DecryptUpdate(c, buf, &out, buf, (int)n) == 1) &&
              C.EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_GCM_SET_TAG, WS_TAG_LEN, t) == 1 && C.EVP_DecryptFinal_ex(c, buf + n, &out) > 0;
    if (c)
        C.EVP_CIPHER_CTX_free(c);
    if (!ok)
        C.ERR_clear_error();
    return ok;
}

/* ---- The protocol's own ---- */

const WsLabels WS_SYNC_LABELS = {"oasis-sync pair commit v1", "oasis-sync pair code v1", "oasis-sync session v1"};
const WsLabels WS_LIBRARY_LABELS = {"oasis-library pair commit v1", "oasis-library pair code v1", "oasis-library session v1"};

bool ws_commitment_as(const WsLabels *as, const uint8_t player_der[WS_DER_LEN], const uint8_t computer_der[WS_DER_LEN],
                   const uint8_t np[WS_NONCE_LEN], uint8_t out[WS_KEY_LEN]) {
    const WsPart parts[] = {{as->commit, strlen(as->commit)}, {player_der, WS_DER_LEN}, {computer_der, WS_DER_LEN}, {np, WS_NONCE_LEN}};
    return ws_sha256_parts(parts, 4, out);
}

int ws_pairing_code_as(const WsLabels *as, const uint8_t computer_der[WS_DER_LEN], const uint8_t player_der[WS_DER_LEN],
                    const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN]) {
    const WsPart parts[] = {{as->code, strlen(as->code)}, {computer_der, WS_DER_LEN}, {player_der, WS_DER_LEN},
                            {nc, WS_NONCE_LEN}, {np, WS_NONCE_LEN}};
    uint8_t d[WS_KEY_LEN];
    if (!ws_sha256_parts(parts, 5, d))
        return -1;
    uint32_t n = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | (uint32_t)d[2] << 8 | d[3];
    return (int)(n % 1000000u);
}

bool ws_session_keys_as(const WsLabels *as, const WsKey *mine, const uint8_t their_static[WS_DER_LEN], const WsKey *my_eph,
                     const uint8_t their_eph[WS_DER_LEN], const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN],
                     uint8_t computer_sends[WS_KEY_LEN], uint8_t player_sends[WS_KEY_LEN]) {
    uint8_t ikm[2 * WS_KEY_LEN], salt[2 * WS_NONCE_LEN], okm[2 * WS_KEY_LEN];
    bool ok = ws_agree(mine, their_static, WS_DER_LEN, ikm) && ws_agree(my_eph, their_eph, WS_DER_LEN, ikm + WS_KEY_LEN);
    memcpy(salt, nc, WS_NONCE_LEN);
    memcpy(salt + WS_NONCE_LEN, np, WS_NONCE_LEN);
    ok = ok && ws_hkdf_sha256(ikm, sizeof(ikm), salt, sizeof(salt), as->session, strlen(as->session), okm, sizeof(okm));
    if (ok) {
        memcpy(computer_sends, okm, WS_KEY_LEN);
        memcpy(player_sends, okm + WS_KEY_LEN, WS_KEY_LEN);
    }
    memset(ikm, 0, sizeof(ikm));
    memset(okm, 0, sizeof(okm));
    return ok;
}

bool ws_commitment(const uint8_t player_der[WS_DER_LEN], const uint8_t computer_der[WS_DER_LEN], const uint8_t np[WS_NONCE_LEN],
                   uint8_t out[WS_KEY_LEN]) {
    return ws_commitment_as(&WS_SYNC_LABELS, player_der, computer_der, np, out);
}
int ws_pairing_code(const uint8_t computer_der[WS_DER_LEN], const uint8_t player_der[WS_DER_LEN], const uint8_t nc[WS_NONCE_LEN],
                    const uint8_t np[WS_NONCE_LEN]) {
    return ws_pairing_code_as(&WS_SYNC_LABELS, computer_der, player_der, nc, np);
}
bool ws_session_keys(const WsKey *mine, const uint8_t their_static[WS_DER_LEN], const WsKey *my_eph, const uint8_t their_eph[WS_DER_LEN],
                     const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN], uint8_t computer_sends[WS_KEY_LEN],
                     uint8_t player_sends[WS_KEY_LEN]) {
    return ws_session_keys_as(&WS_SYNC_LABELS, mine, their_static, my_eph, their_eph, nc, np, computer_sends, player_sends);
}

/* ---- Base64 ---- */

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

void ws_base64(const uint8_t *in, size_t n, char *out) {
    size_t o = 0;
    for (size_t i = 0; i < n; i += 3) {
        uint32_t v = (uint32_t)in[i] << 16 | (i + 1 < n ? (uint32_t)in[i + 1] << 8 : 0) | (i + 2 < n ? in[i + 2] : 0);
        out[o++] = B64[v >> 18 & 63];
        out[o++] = B64[v >> 12 & 63];
        out[o++] = i + 1 < n ? B64[v >> 6 & 63] : '=';
        out[o++] = i + 2 < n ? B64[v & 63] : '=';
    }
    out[o] = 0;
}

int ws_unbase64(const char *text, uint8_t *out, size_t max) {
    size_t len = text ? strlen(text) : 0, o = 0;
    if (len % 4)
        return -1;
    for (size_t i = 0; i < len; i += 4) {
        uint32_t v = 0;
        int pad = 0;
        for (int j = 0; j < 4; j++) {
            char ch = text[i + j];
            const char *at = ch ? strchr(B64, ch) : NULL;
            if (ch == '=' && i + 4 == len && j >= 2 && (j == 3 || text[i + 3] == '=')) {
                pad++;
                v <<= 6;
            } else if (at && !pad) {
                v = v << 6 | (uint32_t)(at - B64);
            } else
                return -1;
        }
        int take = 3 - pad;
        if (o + (size_t)take > max)
            return -1;
        for (int j = 0; j < take; j++)
            out[o++] = (uint8_t)(v >> (16 - 8 * j));
    }
    return (int)o;
}
