/* Wi-Fi sync's cryptography (D297), the pieces sync-spec/WIFI.md names: P-256 keys (SubjectPublicKeyInfo DER on the
 * wire, ECDH's x-coordinate as the secret), SHA-256, HKDF-SHA256 and AES-256-GCM, and the protocol's own steps made of
 * them (the commitment, the pairing code, the session keys, the frame's nonce).
 *
 * Every primitive is OpenSSL's libcrypto, opened with dlopen as Sonix's tls.c opens libssl: each player with Wi-Fi has
 * libcrypto.so.1.1 in its own image (the R1, R3 Pro II, AP80 Pro Max and M1 Plus), and a PC has 1.1 or 3. Nothing of
 * it is compiled into Oasis, and the cross toolchains need no OpenSSL headers: the few prototypes used are restated in
 * the .c, each part of OpenSSL's ABI with the same shape in 1.1.1 and 3.x. OpenSSL 1.1.1 is under the OpenSSL and
 * SSLeay licences, 3.x under Apache 2.0.
 *
 * Safe from any thread once ws_crypto_ready() has said yes. */
#ifndef OASIS_WIFI_SYNC_CRYPTO_H
#define OASIS_WIFI_SYNC_CRYPTO_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define WS_DER_LEN 91   /* a P-256 public key as SubjectPublicKeyInfo DER */
#define WS_RAW_LEN 32   /* a private key: its scalar, big-endian */
#define WS_NONCE_LEN 16 /* the pairing's and each connection's nonces */
#define WS_KEY_LEN 32   /* an AES-256 key, an ECDH secret, a SHA-256 */
#define WS_TAG_LEN 16   /* GCM's tag */

/* libcrypto opened and every function found, once; false with the reason in why (size bytes) when it can't be. */
bool ws_crypto_ready(char *why, size_t size);

/* A P-256 key pair: made new, or from its 32 raw bytes (how the player keeps its own). */
typedef struct WsKey WsKey;
WsKey *ws_key_new(void);
WsKey *ws_key_from_raw(const uint8_t raw[WS_RAW_LEN]);
void ws_key_free(WsKey *k);
bool ws_key_raw(const WsKey *k, uint8_t raw[WS_RAW_LEN]);
/* Its public key as it travels: SubjectPublicKeyInfo DER, the curve named, the point uncompressed. */
const uint8_t *ws_key_public(const WsKey *k);
/* Whether der is a P-256 public key, as WIFI.md has them (91 bytes, the curve named, a point on it). */
bool ws_public_ok(const uint8_t *der, size_t len);
/* The ECDH secret with a peer's public key (DER): the shared point's x-coordinate. */
bool ws_agree(const WsKey *mine, const uint8_t *their_der, size_t len, uint8_t out[WS_KEY_LEN]);

bool ws_random(void *out, size_t n);

/* SHA-256, in pieces (a file as it arrives) or of parts one after another. */
typedef struct {
    void *ctx;
} WsSha256;
bool ws_sha256_begin(WsSha256 *h);
void ws_sha256_add(WsSha256 *h, const void *data, size_t n);
void ws_sha256_end(WsSha256 *h, uint8_t out[WS_KEY_LEN]); /* and the context is gone */
void ws_sha256_drop(WsSha256 *h);                         /* gone without a digest; harmless when already gone */
typedef struct {
    const void *p;
    size_t n;
} WsPart;
bool ws_sha256_parts(const WsPart *parts, int count, uint8_t out[WS_KEY_LEN]);
void ws_hex(const uint8_t *in, size_t n, char *out); /* lower case, out has 2n + 1 bytes */

bool ws_hmac_sha256(const void *key, size_t key_len, const void *data, size_t n, uint8_t out[WS_KEY_LEN]);
/* HKDF-SHA256 (RFC 5869), len at most 255 * 32. */
bool ws_hkdf_sha256(const void *ikm, size_t ikm_len, const void *salt, size_t salt_len, const void *info, size_t info_len,
                    uint8_t *out, size_t len);

/* AES-256-GCM in place: buf of n bytes sealed (or opened), the 4-byte frame length as the additional data, the nonce
 * made from counter (ws_frame_nonce). ws_open is false when the tag doesn't match: what was in buf then means nothing. */
bool ws_seal(const uint8_t key[WS_KEY_LEN], uint64_t counter, const uint8_t aad[4], uint8_t *buf, size_t n,
             uint8_t tag[WS_TAG_LEN]);
bool ws_open(const uint8_t key[WS_KEY_LEN], uint64_t counter, const uint8_t aad[4], uint8_t *buf, size_t n,
             const uint8_t tag[WS_TAG_LEN]);

/* ---- The protocol's own (WIFI.md) ---- */

/* Each protocol made of these has labels of its own: Wi-Fi sync's (WIFI.md) and a shared library's (SHARING.md, D327),
 * where the listener takes the computer's part and the library the player's. */
typedef struct {
    const char *commit, *code, *session;
} WsLabels;
extern const WsLabels WS_SYNC_LABELS, WS_LIBRARY_LABELS;
bool ws_commitment_as(const WsLabels *as, const uint8_t player_der[WS_DER_LEN], const uint8_t computer_der[WS_DER_LEN],
                      const uint8_t np[WS_NONCE_LEN], uint8_t out[WS_KEY_LEN]);
int ws_pairing_code_as(const WsLabels *as, const uint8_t computer_der[WS_DER_LEN], const uint8_t player_der[WS_DER_LEN],
                       const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN]);
bool ws_session_keys_as(const WsLabels *as, const WsKey *mine, const uint8_t their_static[WS_DER_LEN], const WsKey *my_eph,
                        const uint8_t their_eph[WS_DER_LEN], const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN],
                        uint8_t computer_sends[WS_KEY_LEN], uint8_t player_sends[WS_KEY_LEN]);

/* Wi-Fi sync's: */
/* 4 zero bytes, then the count of frames sealed before in that direction, big-endian. */
void ws_frame_nonce(uint64_t counter, uint8_t out[12]);
/* SHA-256("oasis-sync pair commit v1" || playerKey || computerKey || nP), the keys as DER. */
bool ws_commitment(const uint8_t player_der[WS_DER_LEN], const uint8_t computer_der[WS_DER_LEN],
                   const uint8_t np[WS_NONCE_LEN], uint8_t out[WS_KEY_LEN]);
/* The six digits both screens show: the first 4 bytes of SHA-256("oasis-sync pair code v1" || computerKey ||
 * playerKey || nC || nP), big-endian, modulo 1,000,000. -1 when the hash can't be made. */
int ws_pairing_code(const uint8_t computer_der[WS_DER_LEN], const uint8_t player_der[WS_DER_LEN],
                    const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN]);
/* Both directions' keys: HKDF-SHA256(ECDH(static) || ECDH(ephemeral), salt nC || nP, "oasis-sync session v1", 64).
 * The same call at either end: mine and my_eph are that end's own keys, the DERs the other's. */
bool ws_session_keys(const WsKey *mine, const uint8_t their_static[WS_DER_LEN], const WsKey *my_eph,
                     const uint8_t their_eph[WS_DER_LEN], const uint8_t nc[WS_NONCE_LEN], const uint8_t np[WS_NONCE_LEN],
                     uint8_t computer_sends[WS_KEY_LEN], uint8_t player_sends[WS_KEY_LEN]);

/* Base64 (RFC 4648, with padding). ws_base64 writes 4 * ceil(n / 3) + 1 bytes; ws_unbase64 returns the bytes decoded
 * into out (at most max), or -1 when text isn't base64 or doesn't fit. */
void ws_base64(const uint8_t *in, size_t n, char *out);
int ws_unbase64(const char *text, uint8_t *out, size_t max);

#endif
