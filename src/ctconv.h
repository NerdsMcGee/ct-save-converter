/* Chrono Trigger Steam -> Nintendo DS save converter: core API */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define CT_DS_SAVE_SIZE 0x10000

typedef struct {
    int      version;          /* Steam save format version (1..3) */
    uint32_t play_seconds;
    uint32_t gold;
    int      map_id;
    char     names[10][32];    /* character names as stored in the Steam save */
} ct_info_t;

/* Convert one Steam save (save_XX.bin, still encrypted) into a DS save image.
 *  steam, steam_len : contents of the Steam save file
 *  base             : optional existing 64 KB DS save to insert into (NULL = built-in fresh save)
 *  slot             : DS save slot 0..2
 *  out              : receives the 64 KB DS save
 *  info             : optional, receives a few values for display
 *  err, errlen      : receives a message on failure
 * Returns 0 on success. */
int ct_convert(const uint8_t *steam, size_t steam_len,
               const uint8_t *base, size_t base_len, int slot,
               uint8_t out[CT_DS_SAVE_SIZE], ct_info_t *info,
               char *err, size_t errlen);
