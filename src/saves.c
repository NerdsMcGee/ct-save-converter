/* Conversions between the Steam, Mobile and DS save formats.
 *
 * Steam and Mobile saves are the same thing under different names: the same Blowfish
 * encryption and the same packed save struct. The mobile game (as run by the Switch port) writes version 1 saves,
 * so every Steam/Mobile save written here is version 1 (the Steam game loads those too).
 * To DS goes through the tested ct-steam-to-ds core (ctconv.c). From DS runs its field
 * map in reverse; Steam-only fields get the values the game itself writes. */
#include "saves.h"
#include "steam.h"
#include "ctconv.h"
#include "io.h"
#include "tables.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define DS_SLOT_SIZE 0x2800
#define DS_SLOT_OFF(n) (0x28 + (n) * DS_SLOT_SIZE)
#define OFF_PLAYTIME 0x2ac0
#define OFF_GOLD     0x2ab4
#define OFF_LASTSLOT 0x2b64   /* slot index the game saved to (255 for slot 21) */

static const uint8_t TITLE_SAVE[] = {0x83,0x4e,0x83,0x8d,0x83,0x6d,0x83,0x67,0x83,0x8a,0x83,0x4b,0x81,0x5b,0x83,0x5a,0x81,0x5b,0x83,0x75,0x83,0x66,0x81,0x5b,0x83,0x5e};
static const uint8_t TITLE_FMT[]  = {0x83,0x74,0x83,0x48,0x81,0x5b,0x83,0x7d,0x83,0x62,0x83,0x67,0x8d,0xcf,0x82,0xdd};

/* Steam-only fields with no DS equivalent: values every Switch save had (settings and constants). */
static const struct { uint16_t off; uint16_t v; } STEAM_DEFAULTS[] = {
    {0x10b4, 3200}, {0x10b8, 1663}, {0x10bc, 3}, {0x2b78, 4}, {0x2b98, 4}, {0x2b84, 1},
    {0x2b9c, 1}, {0x2bb4, 1}, {0x2ba8, 1}, {0x7c2c, 100}, {0x7c30, 100},
};

static uint32_t le32(const uint8_t *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t sum_bytes(const uint8_t *p, size_t n) { uint32_t s = 0; while (n--) s += *p++; return s; }

const char *ct_fmt_name(ct_fmt f) { return f == CT_STEAM ? "Steam" : f == CT_MOBILE ? "Mobile" : "DS"; }
int ct_slot_count(ct_fmt f) { return f == CT_DS ? 3 : 21; }
static int swap_slot(int i) { return i == 3 ? 20 : i == 20 ? 3 : i; }   /* the games swap slots 4 and 21 */

void ct_slot_file(ct_fmt f, int slot, char *buf, size_t n) {
    if (f == CT_STEAM) snprintf(buf, n, "save_%02d.bin", swap_slot(slot));
    else if (f == CT_MOBILE) snprintf(buf, n, "Chrono_sp_%d_0.dat", swap_slot(slot) + 3);
    else buf[0] = 0;
}

#define FAIL(...) do { if (err && errlen) snprintf(err, errlen, __VA_ARGS__); goto done; } while (0)

/* ---------- DS ---------- */
static int ds_image_ok(const uint8_t *img, size_t len) {
    return img && len >= CT_DS_SAVE_SIZE && memcmp(img + 4, TITLE_FMT, sizeof TITLE_FMT) == 0;
}
/* Read a DS save file. Action Replay backups (.duc) put a 500-byte "ARDS000000000001" header
 * in front of the raw save; *hdr gets that offset (0 for plain .sav/.dsv files, which may also
 * be longer than 64 KB). Returns the whole file; the 64 KB save starts at buf + *hdr. */
#define ARDS_HDR 500
static uint8_t *ds_read(const char *path, size_t *len, size_t *hdr) {
    uint8_t *d = io_read(path, len);
    *hdr = 0;
    if (d && *len >= ARDS_HDR + CT_DS_SAVE_SIZE && memcmp(d, "ARDS000000000001", 16) == 0) *hdr = ARDS_HDR;
    return d;
}
static int ds_slot_ok(const uint8_t *img, int slot) {
    const uint8_t *sl = img + DS_SLOT_OFF(slot);
    return memcmp(sl + 4, TITLE_SAVE, sizeof TITLE_SAVE) == 0 && le32(sl) == sum_bytes(sl + 4, DS_SLOT_SIZE - 4);
}
static int ds_name(const uint8_t *src, uint8_t *out) {   /* full-width Shift-JIS -> ASCII */
    int o = 0;
    for (int i = 0; i < 16 && src[i] && o < 31;) {
        if (src[i] < 0x80) { out[o++] = src[i++]; continue; }
        uint16_t w = (uint16_t)(src[i] << 8 | (i + 1 < 16 ? src[i + 1] : 0));
        uint8_t ch = '?';
        for (int k = 0; k < 95; k++) if (SJIS_FULLWIDTH[k] == w) { ch = (uint8_t)(0x20 + k); break; }
        out[o++] = ch; i += 2;
    }
    out[o] = 0;
    return o;
}
static void ds_to_struct(const uint8_t *img, int slot, steam_struct *s) {
    const uint8_t *sl = img + DS_SLOT_OFF(slot);
    memset(s, 0, sizeof *s);
    for (size_t i = 0; i < sizeof STEAM_DEFAULTS / sizeof *STEAM_DEFAULTS; i++)
        s->v[STEAM_DEFAULTS[i].off / 4] = STEAM_DEFAULTS[i].v;
    for (int r = 0; r < DS_MAP_N; r++) {
        const map_run_t *m = &DS_MAP[r];
        for (int k = 0; k < m->count; k++) {
            const uint8_t *p = sl + m->ds_off + m->width * k;
            uint32_t v = 0;
            for (int b = m->width - 1; b >= 0; b--) v = v << 8 | p[b];
            s->v[(m->steam_off + 4 * k) / 4] = v;
        }
    }
    for (int k = 0; k < 10; k++) s->namelen[k] = (uint8_t)ds_name(sl + 0xc98 + 16 * k, s->name[k]);
}

/* ---------- Steam / Mobile ---------- */
/* Read and unpack one slot. Returns 1 = save, 0 = empty/missing, -1 = unreadable. */
static int load_slot(ct_fmt f, const char *dir, int slot, steam_struct *s, uint8_t **raw, size_t *rawlen) {
    char name[40], path[IO_PATH_MAX];
    ct_slot_file(f, slot, name, sizeof name);
    io_join(path, sizeof path, dir, name);
    size_t n, plen;
    uint8_t *d = io_read(path, &n);
    if (!d) return 0;
    if (n == 0) { free(d); return 0; }
    uint8_t *plain = steam_decrypt(d, n, &plen);
    int ok = plain && plen >= 2 && plain[0] >= 1 && plain[0] <= 3 && steam_parse(plain, plen, s) == 0;
    free(plain);
    if (ok && raw) { *raw = d; *rawlen = n; } else free(d);
    return ok ? 1 : -1;
}

/* Set slot `slot`'s savedTime in meta.bin's JSON, keeping everything else. */
static char *meta_patch(const char *old, size_t oldlen, int slot, long long t, size_t *outlen) {
    char val[24]; snprintf(val, sizeof val, "%lld", t);
    if (old) {
        const char *p = old, *end = old + oldlen;
        for (int i = 0; p && i <= slot; i++) {
            p = strstr(p, "\"savedTime\"");
            if (p && i < slot) p += 11;
        }
        if (p && p < end) {
            const char *q = strchr(p + 11, ':');
            const char *a = q ? strchr(q, '"') : NULL;
            const char *b = a ? strchr(a + 1, '"') : NULL;
            if (b && b < end) {
                size_t pre = (size_t)(a + 1 - old), post = (size_t)(end - b);
                char *out = malloc(pre + strlen(val) + post + 1);
                memcpy(out, old, pre);
                memcpy(out + pre, val, strlen(val));
                memcpy(out + pre + strlen(val), b, post);
                *outlen = pre + strlen(val) + post;
                return out;
            }
        }
    }
    char *out = malloc(64 + 32 * CT_MAX_SLOTS);
    size_t o = (size_t)sprintf(out, "{\"slotInfos\": [");
    for (int i = 0; i < CT_MAX_SLOTS; i++)
        o += (size_t)sprintf(out + o, "%s{\"savedTime\": \"%s\"}", i ? ", " : "", i == slot ? val : "0");
    o += (size_t)sprintf(out + o, "]}");
    *outlen = o;
    return out;
}

/* ---------- public ---------- */
int ct_list(ct_fmt f, const char *path, ct_slot slots[CT_MAX_SLOTS]) {
    memset(slots, 0, sizeof(ct_slot) * CT_MAX_SLOTS);
    for (int i = 0; i < ct_slot_count(f); i++) ct_slot_file(f, i, slots[i].file, sizeof slots[i].file);
    if (!path || !*path) return -1;
    int found = 0;
    if (f == CT_DS) {
        if (io_is_dir(path)) return -2;
        size_t n, h; uint8_t *buf = ds_read(path, &n, &h), *img = buf + h;
        if (!buf) return io_exists(path) ? -2 : 0;
        if (!ds_image_ok(img, n - h)) { free(buf); return -2; }
        for (int i = 0; i < 3; i++) {
            if (!ds_slot_ok(img, i)) continue;
            const uint8_t *sl = img + DS_SLOT_OFF(i);
            slots[i].state = 1;
            slots[i].play_seconds = le32(sl + 0xd4c);
            slots[i].gold = le32(sl + 0xd44);
            ds_name(sl + 0xc98, (uint8_t *)slots[i].name);
            found++;
        }
        free(buf);
        return found;
    }
    if (!io_is_dir(path)) return -1;
    steam_struct *s = malloc(sizeof *s);
    if (!s) return -1;
    for (int i = 0; i < CT_MAX_SLOTS; i++) {
        int st = load_slot(f, path, i, s, NULL, NULL);
        slots[i].state = st;
        if (st != 1) continue;
        slots[i].play_seconds = s->v[OFF_PLAYTIME / 4];
        slots[i].gold = s->v[OFF_GOLD / 4];
        memcpy(slots[i].name, s->name[0], s->namelen[0]);
        found++;
    }
    free(s);
    return found;
}

int ct_detect(const char *path) {
    if (!path || !*path) return -1;
    if (io_is_dir(path)) {
        int st = 0, sw = 0;
        char name[40], p[IO_PATH_MAX];
        for (int i = 0; i < CT_MAX_SLOTS; i++) {
            ct_slot_file(CT_STEAM, i, name, sizeof name); io_join(p, sizeof p, path, name); st |= io_exists(p);
            ct_slot_file(CT_MOBILE, i, name, sizeof name); io_join(p, sizeof p, path, name); sw |= io_exists(p);
        }
        return st && !sw ? CT_STEAM : sw && !st ? CT_MOBILE : -1;
    }
    size_t n, h; uint8_t *d = ds_read(path, &n, &h);
    int ds = d && ds_image_ok(d + h, n - h);
    free(d);
    return ds ? CT_DS : -1;
}

static int ends_with(const char *p, const char *ext) {
    size_t n = strlen(p), e = strlen(ext);
    if (n < e) return 0;
    for (size_t i = 0; i < e; i++) {
        char c = p[n - e + i]; if (c >= 'A' && c <= 'Z') c += 32;
        if (c != ext[i]) return 0;
    }
    return 1;
}

int ct_transfer(ct_fmt from, const char *fp, int fs, ct_fmt to, const char *tp, int ts,
                int backup, ct_result *res, char *err, size_t errlen) {
    int rc = -1;
    steam_struct *s = NULL;
    uint8_t *raw = NULL, *img = NULL, *base = NULL, *plain = NULL, *enc = NULL, *meta_enc = NULL;
    char *meta = NULL;
    size_t rawlen = 0;
    ct_result dummy;
    if (!res) res = &dummy;
    memset(res, 0, sizeof *res);

    if (from == to) FAIL("From and To are both %s. Pick a different format to convert to.", ct_fmt_name(to));
    if (fs < 0 || fs >= ct_slot_count(from)) FAIL("The %s slot must be 1 to %d.", ct_fmt_name(from), ct_slot_count(from));
    if (ts < 0 || ts >= ct_slot_count(to)) FAIL("The %s slot must be 1 to %d.", ct_fmt_name(to), ct_slot_count(to));
    if (!fp || !*fp) FAIL("Choose where your %s saves are.", ct_fmt_name(from));
    if (!tp || !*tp) FAIL("Choose where to write the %s save.", ct_fmt_name(to));
    if (from != CT_DS && to != CT_DS && io_same(fp, tp))
        FAIL("From and To are the same folder. Steam and Mobile saves both use meta.bin, so keep them in separate folders.");
    if (!(s = malloc(sizeof *s))) FAIL("Out of memory.");

    /* read the source slot */
    if (from == CT_DS) {
        size_t n, h;
        if (!(img = ds_read(fp, &n, &h))) FAIL("Couldn't read the DS save.");
        if (!ds_image_ok(img + h, n - h)) FAIL("This isn't a Chrono Trigger DS save.");
        if (!ds_slot_ok(img + h, fs)) FAIL("DS slot %d is empty.", fs + 1);
        ds_to_struct(img + h, fs, s);
    } else {
        if (!io_is_dir(fp)) FAIL("The %s folder doesn't exist.", ct_fmt_name(from));
        int st = load_slot(from, fp, fs, s, &raw, &rawlen);
        if (st == 0) FAIL("%s slot %d is empty.", ct_fmt_name(from), fs + 1);
        if (st < 0) FAIL("%s slot %d is damaged or isn't a Chrono Trigger save.", ct_fmt_name(from), fs + 1);
    }
    res->play_seconds = s->v[OFF_PLAYTIME / 4];
    res->gold = s->v[OFF_GOLD / 4];
    memcpy(res->name, s->name[0], s->namelen[0]);

    if (to == CT_DS) {
        if (io_is_dir(tp)) FAIL("For a DS save, choose a file (for example \"Chrono Trigger.sav\"), not a folder.");
        if (ends_with(tp, ".bin") || ends_with(tp, ".dat"))
            FAIL("The DS save name ends in .bin or .dat, like Steam and Mobile saves. Use a name ending in .sav.");
        size_t blen = 0, bh = 0;
        base = ds_read(tp, &blen, &bh);
        if (base && blen == 0) { free(base); base = NULL; }
        static uint8_t out[CT_DS_SAVE_SIZE];
        ct_info_t info;
        if (ct_convert(raw, rawlen, base ? base + bh : NULL, blen - bh, ts, out, &info, err, errlen)) goto done;
        if (base && backup && io_backup(tp, res->backups[0], sizeof res->backups[0]))
            FAIL("Couldn't back up the existing DS save, so nothing was changed.");
        /* an existing file keeps its size and any Action Replay header; only the 64 KB save changes */
        if (base) memcpy(base + bh, out, sizeof out);
        if (base ? io_write(tp, base, blen) : io_write(tp, out, sizeof out)) FAIL("Couldn't write the DS save.");
        snprintf(res->written[0], sizeof res->written[0], "%s", tp);
        rc = 0;
        goto done;
    }

    /* to Steam or Mobile: save file + meta.bin */
    if (!io_is_dir(tp)) FAIL("The %s folder doesn't exist.", ct_fmt_name(to));
    if (from == CT_DS) {
        for (uint32_t o = 0; o < STEAM_STRUCT_DWORDS * 4; o += 4) {
            int w = steam_field_width(o);
            if (w && w < 4 && s->v[o / 4] >> (8 * w)) FAIL("Value out of range at 0x%x (%u).", (unsigned)o, (unsigned)s->v[o / 4]);
        }
    }
    s->v[OFF_LASTSLOT / 4] = ts == 20 ? 255 : (uint32_t)ts;
    if (!(plain = malloc(STEAM_PLAIN_MAX)) || !(enc = malloc(STEAM_PLAIN_MAX + 32))) FAIL("Out of memory.");
    size_t plen = steam_serialize(s, 1, plain);
    size_t elen = steam_encrypt(plain, plen, enc);

    char name[40], save_path[IO_PATH_MAX], meta_path[IO_PATH_MAX];
    ct_slot_file(to, ts, name, sizeof name);
    io_join(save_path, sizeof save_path, tp, name);
    io_join(meta_path, sizeof meta_path, tp, "meta.bin");

    size_t mlen = 0, mplen = 0, molen = 0;
    uint8_t *mraw = io_read(meta_path, &mlen), *mplain = NULL;
    if (mraw && mlen) mplain = steam_decrypt(mraw, mlen, &mplen);
    free(mraw);
    if (mplain && (mplen == 0 || mplain[0] != '{')) { free(mplain); mplain = NULL; }
    meta = meta_patch((char *)mplain, mplen, ts, (long long)time(NULL), &molen);
    free(mplain);
    if (!(meta_enc = malloc(molen + 32))) FAIL("Out of memory.");
    size_t melen = steam_encrypt((uint8_t *)meta, molen, meta_enc);

    if (backup) {
        size_t n = 0; uint8_t *old = io_read(save_path, &n); free(old);
        if (old && n && io_backup(save_path, res->backups[0], sizeof res->backups[0]))
            FAIL("Couldn't back up %s, so nothing was changed.", name);
        if (io_exists(meta_path) && io_backup(meta_path, res->backups[1], sizeof res->backups[1]))
            FAIL("Couldn't back up meta.bin, so nothing was changed.");
    }
    if (io_write(save_path, enc, elen)) FAIL("Couldn't write %s.", name);
    snprintf(res->written[0], sizeof res->written[0], "%s", save_path);
    if (io_write(meta_path, meta_enc, melen)) FAIL("Wrote %s, but couldn't update meta.bin.", name);
    snprintf(res->written[1], sizeof res->written[1], "%s", meta_path);
    rc = 0;
done:
    free(s); free(raw); free(img); free(base); free(plain); free(enc); free(meta); free(meta_enc);
    return rc;
}
