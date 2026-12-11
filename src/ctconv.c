/* Chrono Trigger Steam -> Nintendo DS save converter: core
 *
 * Steam save (save_XX.bin):
 *   8-byte IV (XOR 75 FA 29 95 05 4D 41 5F) + Blowfish-CBC data, big-endian blocks,
 *   8-byte key BA EC B7 8A EA 25 CA E4. The last 4 plaintext bytes hold the real length.
 *   The plaintext is a packed serialisation of the game's save struct (see tables.h).
 *
 * DS save (64 KB): 0x28-byte header, three 0x2800-byte slots at 0x28 + n*0x2800,
 *   system block at 0x7828. Each block starts with a 32-bit sum of the rest of the block.
 */
#include "ctconv.h"
#include "tables.h"
#include "bf_tables.h"
#include "template.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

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
static void put_le(uint8_t *p, uint32_t v, int n) { for (int i = 0; i < n; i++) { p[i] = (uint8_t)v; v >>= 8; } }

/* Decrypt a Steam save. Returns malloc'd plaintext and its length, or NULL. */
static uint8_t *steam_decrypt(const uint8_t *in, size_t len, size_t *outlen) {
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
#define STEAM_STRUCT_DWORDS (0x7c34 / 4)
typedef struct { uint32_t v[STEAM_STRUCT_DWORDS]; uint8_t name[10][32]; uint8_t namelen[10]; } steam_struct;

static int steam_parse(const uint8_t *d, size_t n, steam_struct *s) {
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

/* ---------------- DS helpers ---------------- */
#define DS_SLOT_SIZE 0x2800
#define DS_SLOT_OFF(n) (0x28 + (n) * DS_SLOT_SIZE)
#define DS_SYS_OFF 0x7828
#define DS_SYS_END 0x8000

static void ds_template(uint8_t *out) {
    size_t o = 0;
    for (size_t i = 0; i + 1 < sizeof DS_TEMPLATE_RLE && o < CT_DS_SAVE_SIZE; i += 2) {
        memset(out + o, DS_TEMPLATE_RLE[i + 1], DS_TEMPLATE_RLE[i]);
        o += DS_TEMPLATE_RLE[i];
    }
}
static uint32_t sum_bytes(const uint8_t *p, size_t n) { uint32_t s = 0; while (n--) s += *p++; return s; }

/* Shift-JIS strings used as block titles */
static const uint8_t TITLE_SAVE[] = {0x83,0x4e,0x83,0x8d,0x83,0x6d,0x83,0x67,0x83,0x8a,0x83,0x4b,0x81,0x5b,0x83,0x5a,0x81,0x5b,0x83,0x75,0x83,0x66,0x81,0x5b,0x83,0x5e}; /* クロノトリガーセーブデータ */
static const uint8_t TITLE_FMT[]  = {0x83,0x74,0x83,0x48,0x81,0x5b,0x83,0x7d,0x83,0x62,0x83,0x67,0x8d,0xcf,0x82,0xdd}; /* フォーマット済み */
static const uint8_t TITLE_SYS[]  = {0x83,0x4e,0x83,0x8d,0x83,0x6d,0x83,0x67,0x83,0x8a,0x83,0x4b,0x81,0x5b,0x94,0xe9,0x96,0xa7}; /* クロノトリガー秘密 */

static int slot_is_save(const uint8_t *slot) {
    return memcmp(slot + 4, TITLE_SAVE, sizeof TITLE_SAVE) == 0 &&
           le32(slot) == sum_bytes(slot + 4, DS_SLOT_SIZE - 4);
}

static void put_name(uint8_t *dst, const uint8_t *src, int len) {
    memset(dst, 0, 16);
    int o = 0;
    for (int i = 0; i < len && o + 2 <= 14; i++) {
        uint8_t c = src[i];
        uint16_t w = (c >= 0x20 && c < 0x7f) ? SJIS_FULLWIDTH[c - 0x20] : 0x8148; /* '?' */
        dst[o++] = w >> 8; dst[o++] = w & 0xff;
    }
}

#define FAIL(...) do { if (err && errlen) snprintf(err, errlen, __VA_ARGS__); goto done; } while (0)

int ct_convert(const uint8_t *steam, size_t steam_len,
               const uint8_t *base, size_t base_len, int slot,
               uint8_t out[CT_DS_SAVE_SIZE], ct_info_t *info,
               char *err, size_t errlen) {
    int rc = -1;
    size_t plen = 0;
    uint8_t *plain = NULL;
    steam_struct *s = NULL;
    uint8_t *tmpl = NULL;

    if (slot < 0 || slot > 2) FAIL("Slot must be 1, 2 or 3.");
    plain = steam_decrypt(steam, steam_len, &plen);
    if (!plain) FAIL("This doesn't look like a Chrono Trigger Steam save (decryption failed).");
    if (plen && plain[0] == '{') FAIL("This is the save index (meta.bin), not a save. Pick one of the save_XX.bin files.");
    if (plen < 2 || plain[0] < 1 || plain[0] > 3) FAIL("Unsupported Steam save version %d.", plen ? plain[0] : -1);
    s = malloc(sizeof *s);
    tmpl = malloc(CT_DS_SAVE_SIZE);
    if (!s || !tmpl) FAIL("Out of memory.");
    if (steam_parse(plain, plen, s)) FAIL("The Steam save is truncated or damaged.");

    /* base image */
    ds_template(tmpl);
    if (base) {
        if (base_len < CT_DS_SAVE_SIZE) FAIL("The DS save to insert into must be at least 64 KB.");
        if (memcmp(base + 4, TITLE_FMT, sizeof TITLE_FMT) != 0)
            FAIL("The DS save to insert into isn't a Chrono Trigger DS save.");
        memcpy(out, base, CT_DS_SAVE_SIZE);
    } else {
        memcpy(out, tmpl, CT_DS_SAVE_SIZE);
    }
    uint8_t *sl = out + DS_SLOT_OFF(slot);
    if (!slot_is_save(sl))                       /* empty slot: start from the built-in fresh save */
        memcpy(sl, tmpl + DS_SLOT_OFF(0), DS_SLOT_SIZE);

    /* fields */
    for (int r = 0; r < DS_MAP_N; r++) {
        const map_run_t *m = &DS_MAP[r];
        for (int k = 0; k < m->count; k++) {
            uint32_t v = s->v[(m->steam_off + 4 * k) / 4];
            if (m->width < 4 && v >> (8 * m->width))
                FAIL("Value out of range at 0x%x (%u).", (unsigned)(m->steam_off + 4 * k), (unsigned)v);
            put_le(sl + m->ds_off + m->width * k, v, m->width);
        }
    }
    for (int k = 0; k < 10; k++) put_name(sl + 0xc98 + 16 * k, s->name[k], s->namelen[k]);
    uint32_t secs = s->v[0x2ac0 / 4];
    put_le(sl + 0xd50, 0, 4);                    /* high half of the 64-bit play-time counter */
    put_le(sl + 0x21e8, secs, 4);                /* play time shown on the load screen */
    put_le(sl, sum_bytes(sl + 4, DS_SLOT_SIZE - 4), 4);

    /* system block: game cleared (enables New Game+) and last-used slot */
    uint8_t *sb = out + DS_SYS_OFF;
    if (memcmp(sb + 4, TITLE_SYS, sizeof TITLE_SYS) == 0) {
        sb[0x31] = 1;
        sb[0x34] = (uint8_t)slot;
        put_le(sb, sum_bytes(sb + 4, DS_SYS_END - DS_SYS_OFF - 4), 4);
    }

    if (info) {
        memset(info, 0, sizeof *info);
        info->version = plain[0];
        info->play_seconds = secs;
        info->gold = s->v[0x2ab4 / 4];
        info->map_id = (int)s->v[0x1000 / 4];
        for (int k = 0; k < 10; k++) memcpy(info->names[k], s->name[k], s->namelen[k]);
    }
    rc = 0;
done:
    free(plain); free(s); free(tmpl);
    return rc;
}
