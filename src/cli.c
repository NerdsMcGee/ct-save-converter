/* Command line:
 *   ct-save-converter list <steam|mobile|ds> <folder or .sav>
 *   ct-save-converter convert <from-format> <from> <from-slot> <to-format> <to> <to-slot> [--no-backup]
 *   ct-save-converter decrypt <file> <out>     decrypt a Steam/Mobile save or meta.bin
 *   ct-save-converter struct  <file> <out>     unpacked save struct (0x7C34 bytes, one LE u32 per field)
 * Slots are numbered from 1, as in the games. */
#include "cli.h"
#include "saves.h"
#include "steam.h"
#include "io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int usage(void) {
    fprintf(stderr,
        "usage:\n"
        "  ct-save-converter list <steam|mobile|ds> <folder or .sav>\n"
        "  ct-save-converter convert <from-format> <from> <from-slot> <to-format> <to> <to-slot> [--no-backup]\n"
        "  ct-save-converter decrypt <file> <out>\n"
        "  ct-save-converter struct <file> <out>\n"
        "Steam and mobile take the save folder, DS takes the .sav file. Slots start at 1.\n");
    return 2;
}
static int parse_fmt(const char *s) {
    if (!strcmp(s, "steam")) return CT_STEAM;
    if (!strcmp(s, "mobile") || !strcmp(s, "switch")) return CT_MOBILE;   /* "switch" kept as an alias */
    if (!strcmp(s, "ds")) return CT_DS;
    return -1;
}

int cli_main(int argc, char **argv) {
    if (argc < 2) return usage();
    const char *cmd = argv[1];

    if (!strcmp(cmd, "list") && argc == 4) {
        int f = parse_fmt(argv[2]);
        if (f < 0) return usage();
        ct_slot sl[CT_MAX_SLOTS];
        int n = ct_list((ct_fmt)f, argv[3], sl);
        if (n == -1) { fprintf(stderr, "Folder not found: %s\n", argv[3]); return 1; }
        if (n == -2) { fprintf(stderr, "Not a Chrono Trigger DS save: %s\n", argv[3]); return 1; }
        for (int i = 0; i < ct_slot_count((ct_fmt)f); i++) {
            printf("slot %2d  %-20s ", i + 1, sl[i].file);
            if (sl[i].state == 1) {
                uint32_t t = sl[i].play_seconds;
                printf("%3u:%02u:%02u  gold %-8u %s\n", t / 3600, t / 60 % 60, t % 60, sl[i].gold, sl[i].name);
            } else printf("%s\n", sl[i].state < 0 ? "unreadable" : "empty");
        }
        return 0;
    }

    if (!strcmp(cmd, "convert") && (argc == 8 || argc == 9)) {
        int backup = 1;
        if (argc == 9) { if (strcmp(argv[8], "--no-backup")) return usage(); backup = 0; }
        int ff = parse_fmt(argv[2]), tf = parse_fmt(argv[5]);
        if (ff < 0 || tf < 0) return usage();
        ct_result r; char err[512];
        if (ct_transfer((ct_fmt)ff, argv[3], atoi(argv[4]) - 1, (ct_fmt)tf, argv[6], atoi(argv[7]) - 1,
                        backup, &r, err, sizeof err)) {
            fprintf(stderr, "Not converted: %s\n", err);
            return 1;
        }
        uint32_t t = r.play_seconds;
        printf("Converted %s slot %s to %s slot %s (play time %u:%02u:%02u, gold %u, %s).\n",
               ct_fmt_name((ct_fmt)ff), argv[4], ct_fmt_name((ct_fmt)tf), argv[7], t / 3600, t / 60 % 60, t % 60, r.gold, r.name);
        for (int i = 0; i < 2; i++) if (r.written[i][0]) printf("wrote   %s\n", r.written[i]);
        for (int i = 0; i < 2; i++) if (r.backups[i][0]) printf("backup  %s\n", r.backups[i]);
        return 0;
    }

    if ((!strcmp(cmd, "decrypt") || !strcmp(cmd, "struct")) && argc == 4) {
        size_t n, plen;
        uint8_t *raw = io_read(argv[2], &n);
        if (!raw) { fprintf(stderr, "Can't read %s\n", argv[2]); return 1; }
        uint8_t *plain = steam_decrypt(raw, n, &plen);
        free(raw);
        if (!plain) { fprintf(stderr, "Not a Chrono Trigger Steam/Mobile file (decryption failed).\n"); return 1; }
        int rc = 0;
        if (!strcmp(cmd, "decrypt")) rc = io_write(argv[3], plain, plen) ? 1 : 0;
        else {
            static steam_struct s;
            if (plen < 2 || plain[0] < 1 || plain[0] > 3 || steam_parse(plain, plen, &s)) {
                fprintf(stderr, "Unsupported or damaged save.\n"); rc = 1;
            } else rc = io_write(argv[3], s.v, sizeof s.v) ? 1 : 0;
        }
        free(plain);
        return rc;
    }
    return usage();
}
