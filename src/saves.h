/* One interface over the three save formats.
 *   Steam  : a folder with save_00.bin .. save_20.bin and meta.bin
 *   Mobile : a folder with Chrono_sp_3_0.dat .. Chrono_sp_23_0.dat and meta.bin
 *   DS     : one 64 KB .sav file with 3 slots
 * Slots are 0-based here (shown 1-based to people). */
#pragma once
#include <stddef.h>
#include <stdint.h>

typedef enum { CT_STEAM = 0, CT_MOBILE = 1, CT_DS = 2 } ct_fmt;
#define CT_MAX_SLOTS 21

typedef struct {
    int      state;            /* 0 empty, 1 save, -1 unreadable */
    uint32_t play_seconds;
    uint32_t gold;
    char     name[32];         /* first character name */
    char     file[40];         /* file name in the folder (Steam/Mobile) */
} ct_slot;

typedef struct {
    uint32_t play_seconds, gold;
    char     name[32];
    char     written[2][1024]; /* files written */
    char     backups[2][1024]; /* backups made, "" if none */
} ct_result;

const char *ct_fmt_name(ct_fmt f);
int  ct_slot_count(ct_fmt f);
void ct_slot_file(ct_fmt f, int slot, char *buf, size_t n);

/* Fill slots[] for the folder/file. Returns the number of saves, -1 if the folder doesn't exist,
 * -2 if a DS path exists but isn't a Chrono Trigger DS save. A DS file that doesn't exist yet lists as empty. */
int  ct_list(ct_fmt f, const char *path, ct_slot slots[CT_MAX_SLOTS]);

/* Guess the format of a folder or file. Returns a ct_fmt or -1. */
int  ct_detect(const char *path);

/* Convert one slot. backup: keep a timestamped .bak of every file replaced. Returns 0 on success. */
int  ct_transfer(ct_fmt from, const char *from_path, int from_slot,
                 ct_fmt to, const char *to_path, int to_slot,
                 int backup, ct_result *res, char *err, size_t errlen);
