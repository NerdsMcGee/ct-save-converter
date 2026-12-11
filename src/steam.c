/* Chrono Trigger Steam save reader (decrypt + unpack into the game's save struct).
 * Lifted unchanged from ct-steam-to-ds (src/ctconv.c). */
#include "steam.h"
#include "tables.h"
#include "bf_tables.h"
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---------------- Blowfish ---------------- */
typedef struct { uint32_t P[18]; uint32_t S[4][256]; } bf_ctx;

static uint32_t bf_f(const bf_ctx *c, uint32_t x) {
    return ((c->S[0][x >> 24] + c->S[1][(x >> 16) & 0xff]) ^ c->S[2][(x >> 8) & 0xff]) + c->S[3][x & 0xff];
}
static void bf_encrypt_block(const bf_ctx *c, uint32_t *l, uint32_t *r) {
    uint32_t L = *l, R = *r, t;
    for (int i = 0; i < 16; i++) { L ^= c->P[i]; R ^= bf_f(c, L); t = L; L = R; R = t; }
    t = L; L = R; R = t;
    R ^= c->P[16]; L ^= c->P[17];
    *l = L; *r = R;
}
static void bf_decrypt_block(const bf_ctx *c, uint32_t *l, uint32_t *r) {
    uint32_t L = *l, R = *r, t;
    for (int i = 17; i > 1; i--) { L ^= c->P[i]; R ^= bf_f(c, L); t = L; L = R; R = t; }
    t = L; L = R; R = t;
    R ^= c->P[1]; L ^= c->P[0];
    *l = L; *r = R;
}
static void bf_init(bf_ctx *c, const uint8_t *key, int klen) {
    memcpy(c->P, BF_P_INIT, sizeof c->P);
    memcpy(c->S, BF_S_INIT, sizeof c->S);
    for (int i = 0, j = 0; i < 18; i++) {
        uint32_t d = 0;
        for (int k = 0; k < 4; k++, j = (j + 1) % klen) d = (d << 8) | key[j];
        c->P[i] ^= d;
    }
    uint32_t l = 0, r = 0;
    for (int i = 0; i < 18; i += 2) { bf_encrypt_block(c, &l, &r); c->P[i] = l; c->P[i + 1] = r; }
    for (int s = 0; s < 4; s++)
        for (int i = 0; i < 256; i += 2) { bf_encrypt_block(c, &l, &r); c->S[s][i] = l; c->S[s][i + 1] = r; }
}

static const uint8_t STEAM_KEY[8]  = {0xBA,0xEC,0xB7,0x8A,0xEA,0x25,0xCA,0xE4};
static const uint8_t STEAM_IVX[8]  = {0x75,0xFA,0x29,0x95,0x05,0x4D,0x41,0x5F};

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static void put_be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = (uint8_t)v; }
static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }

/* Decrypt a Steam save. Returns malloc'd plaintext and its length, or NULL. */
uint8_t *steam_decrypt(const uint8_t *in, size_t len, size_t *outlen) {
    if (len < 16 || (len - 8) % 8) return NULL;
    bf_ctx c; bf_init(&c, STEAM_KEY, 8);
    uint8_t iv[8]; for (int i = 0; i < 8; i++) iv[i] = in[i] ^ STEAM_IVX[i];
    size_t n = len - 8;
    uint8_t *p = malloc(n); if (!p) return NULL;
    for (size_t off = 0; off < n; off += 8) {
        const uint8_t *blk = in + 8 + off;
        uint32_t l = be32(blk), r = be32(blk + 4);
        bf_decrypt_block(&c, &l, &r);
        put_be32(p + off, l); put_be32(p + off + 4, r);
        for (int i = 0; i < 8; i++) { p[off + i] ^= iv[i]; iv[i] = blk[i]; }
    }
    uint32_t real = le32(p + n - 4);
    if (real > n || real + 12 <= n) { free(p); return NULL; }
    *outlen = real;
    return p;
}

/* ---------------- Steam save -> in-memory struct ---------------- */

int steam_parse(const uint8_t *d, size_t n, steam_struct *s) {
    memset(s, 0, sizeof *s);
    size_t p = 1;
    for (int r = 0; r < READ_SPEC_N; r++) {
        const read_run_t *rr = &READ_SPEC[r];
        if (rr->kind == 1) {
            for (uint32_t k = 0; k < rr->count; k++) {
                if (p >= n) return -1;
                uint8_t l = d[p++];
                if (p + l > n) return -1;
                uint8_t keep = l < 31 ? l : 31;
                memcpy(s->name[k], d + p, keep); s->namelen[k] = keep;
                p += l;
            }
            continue;
        }
        for (uint32_t k = 0; k < rr->count; k++) {
            uint32_t off = rr->off + 4 * k, v = 0;
            if (p + rr->width <= n) {               /* trailing fields are optional in older saves */
                for (int b = rr->width - 1; b >= 0; b--) v = v << 8 | d[p + b];
                p += rr->width;
            }
            if (off == 0x2bb4 && v == 2) v = 0;     /* same quirk as the game's loader */
            s->v[off / 4] = v;
        }
    }
    return 0;
}


/* Encrypt plaintext the way the game does: random IV (stored XOR'd), random padding,
 * real length in the last 4 bytes. out needs n + 20 bytes. Returns the output length. */
static uint32_t rng_state;
static uint8_t rng_byte(void) {
    if (!rng_state) rng_state = (uint32_t)time(NULL) ^ (uint32_t)clock() ^ (uint32_t)(uintptr_t)&rng_state ^ 0x9e3779b9u;
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 17; rng_state ^= rng_state << 5;
    return (uint8_t)(rng_state >> 24);
}
size_t steam_encrypt(const uint8_t *plain, size_t n, uint8_t *out) {
    bf_ctx c; bf_init(&c, STEAM_KEY, 8);
    size_t body = (n + 4 + 7) / 8 * 8;
    uint8_t iv[8];
    for (int i = 0; i < 8; i++) { out[i] = rng_byte(); iv[i] = out[i] ^ STEAM_IVX[i]; }
    uint8_t *b = out + 8;
    memcpy(b, plain, n);
    for (size_t i = n; i < body - 4; i++) b[i] = rng_byte();
    b[body - 4] = (uint8_t)n; b[body - 3] = (uint8_t)(n >> 8); b[body - 2] = (uint8_t)(n >> 16); b[body - 1] = (uint8_t)(n >> 24);
    for (size_t off = 0; off < body; off += 8) {
        for (int i = 0; i < 8; i++) b[off + i] ^= iv[i];
        uint32_t l = be32(b + off), r = be32(b + off + 4);
        bf_encrypt_block(&c, &l, &r);
        put_be32(b + off, l); put_be32(b + off + 4, r);
        memcpy(iv, b + off, 8);
    }
    return 8 + body;
}

/* Pack the struct back into save-file form. Version 1 (what the Switch port writes) leaves out
 * the last two 1-byte fields that version 3 Steam saves add. out needs STEAM_PLAIN_MAX bytes. */
size_t steam_serialize(const steam_struct *s, int version, uint8_t *out) {
    size_t p = 0;
    out[p++] = (uint8_t)version;
    for (int r = 0; r < READ_SPEC_N; r++) {
        const read_run_t *rr = &READ_SPEC[r];
        for (uint32_t k = 0; k < rr->count; k++) {
            if (rr->kind == 1) {
                out[p++] = s->namelen[k];
                memcpy(out + p, s->name[k], s->namelen[k]); p += s->namelen[k];
                continue;
            }
            uint32_t v = s->v[(rr->off + 4 * k) / 4];
            for (int b = 0; b < rr->width; b++) { out[p++] = (uint8_t)v; v >>= 8; }
        }
    }
    if (version == 1) p -= 2;
    return p;
}

int steam_field_width(uint32_t off) {
    for (int r = 0; r < READ_SPEC_N; r++) {
        const read_run_t *rr = &READ_SPEC[r];
        if (rr->kind == 0 && off >= rr->off && off < rr->off + 4 * rr->count && (off - rr->off) % 4 == 0) return rr->width;
    }
    return 0;
}
