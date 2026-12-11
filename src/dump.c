/* ct-steam-dump: decrypt a Chrono Trigger Steam save and print or export its contents.
 *   ct-steam-dump <save_XX.bin>                 summary
 *   ct-steam-dump <save_XX.bin> --plain out.bin decrypted plaintext
 *   ct-steam-dump <save_XX.bin> --struct out.bin unpacked loader struct (0x7c34 bytes, LE u32 per field)
 * The struct export is the baseline to diff against decoded mobile saves. */
#include "steam.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint8_t *read_file(const char *path, size_t *len) {
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *b = n > 0 ? malloc((size_t)n) : NULL;
    if (b && fread(b, 1, (size_t)n, f) != (size_t)n) { free(b); b = NULL; }
    fclose(f); *len = b ? (size_t)n : 0; return b;
}
static int write_file(const char *path, const void *p, size_t n) {
    FILE *f = fopen(path, "wb"); if (!f) return -1;
    int ok = fwrite(p, 1, n, f) == n; return (fclose(f) == 0 && ok) ? 0 : -1;
}

int main(int argc, char **argv) {
    if (argc != 2 && argc != 4) {
        fprintf(stderr, "usage: %s <save_XX.bin> [--plain|--struct <out>]\n", argv[0]);
        return 2;
    }
    size_t len, plen;
    uint8_t *raw = read_file(argv[1], &len);
    if (!raw) { fprintf(stderr, "cannot read %s\n", argv[1]); return 1; }
    uint8_t *plain = steam_decrypt(raw, len, &plen);
    if (!plain) { fprintf(stderr, "not a Chrono Trigger Steam save (decryption failed)\n"); return 1; }
    if (plen && plain[0] == '{') { printf("%.*s\n", (int)plen, plain); return 0; } /* meta.bin */
    if (argc == 4 && !strcmp(argv[2], "--plain")) return write_file(argv[3], plain, plen) ? 1 : 0;

    static steam_struct s;
    if (plen < 2 || plain[0] < 1 || plain[0] > 3 || steam_parse(plain, plen, &s)) {
        fprintf(stderr, "unsupported or damaged save (version %d)\n", plen ? plain[0] : -1);
        return 1;
    }
    if (argc == 4 && !strcmp(argv[2], "--struct")) return write_file(argv[3], s.v, sizeof s.v) ? 1 : 0;
    if (argc == 4) { fprintf(stderr, "unknown option %s\n", argv[2]); return 2; }

    uint32_t t = s.v[0x2ac0 / 4];
    printf("version     %d\nplaintext   %lu bytes\nplay time   %u:%02u:%02u\ngold        %u\n"
           "save count  %u\nmap         %u\nnames      ",
           plain[0], (unsigned long)plen, t / 3600, t / 60 % 60, t % 60, s.v[0x2ab4 / 4], s.v[0x2ab8 / 4], s.v[0x1000 / 4]);
    for (int k = 0; k < 10; k++) printf(" %.*s", s.namelen[k], s.name[k]);
    printf("\n");
    free(plain); free(raw);
    return 0;
}
