#include "io.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
static int widen(const char *s, wchar_t *w, int n) { return MultiByteToWideChar(CP_UTF8, 0, s, -1, w, n) > 0; }

uint8_t *io_read(const char *path, size_t *len) {
    wchar_t w[IO_PATH_MAX];
    *len = 0;
    if (!widen(path, w, IO_PATH_MAX)) return NULL;
    HANDLE h = CreateFileW(w, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, 0, NULL);
    if (h == INVALID_HANDLE_VALUE) return NULL;
    LARGE_INTEGER sz;
    if (!GetFileSizeEx(h, &sz) || sz.QuadPart > 16 * 1024 * 1024) { CloseHandle(h); return NULL; }
    uint8_t *b = malloc(sz.QuadPart ? (size_t)sz.QuadPart : 1);
    DWORD got = 0;
    if (b && sz.QuadPart && (!ReadFile(h, b, (DWORD)sz.QuadPart, &got, NULL) || got != sz.QuadPart)) { free(b); b = NULL; }
    CloseHandle(h);
    if (b) *len = (size_t)sz.QuadPart;
    return b;
}
int io_exists(const char *path) {
    wchar_t w[IO_PATH_MAX];
    return widen(path, w, IO_PATH_MAX) && GetFileAttributesW(w) != INVALID_FILE_ATTRIBUTES;
}
int io_is_dir(const char *path) {
    wchar_t w[IO_PATH_MAX];
    if (!widen(path, w, IO_PATH_MAX)) return 0;
    DWORD a = GetFileAttributesW(w);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
int io_write(const char *path, const void *data, size_t len) {
    wchar_t w[IO_PATH_MAX], t[IO_PATH_MAX + 8];
    if (!widen(path, w, IO_PATH_MAX)) return -1;
    _snwprintf(t, IO_PATH_MAX + 8, L"%s.tmp", w); t[IO_PATH_MAX + 7] = 0;
    HANDLE h = CreateFileW(t, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return -1;
    DWORD put = 0;
    BOOL ok = WriteFile(h, data, (DWORD)len, &put, NULL) && put == len && FlushFileBuffers(h);
    CloseHandle(h);
    if (!ok || !MoveFileExW(t, w, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) { DeleteFileW(t); return -1; }
    return 0;
}
int io_same(const char *a, const char *b) {
    wchar_t wa[IO_PATH_MAX], wb[IO_PATH_MAX];
    if (!widen(a, wa, IO_PATH_MAX) || !widen(b, wb, IO_PATH_MAX)) return 0;
    DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
    HANDLE ha = CreateFileW(wa, 0, share, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (ha == INVALID_HANDLE_VALUE) return 0;
    HANDLE hb = CreateFileW(wb, 0, share, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (hb == INVALID_HANDLE_VALUE) { CloseHandle(ha); return 0; }
    BY_HANDLE_FILE_INFORMATION ia, ib;
    int same = GetFileInformationByHandle(ha, &ia) && GetFileInformationByHandle(hb, &ib) &&
               ia.dwVolumeSerialNumber == ib.dwVolumeSerialNumber &&
               ia.nFileIndexHigh == ib.nFileIndexHigh && ia.nFileIndexLow == ib.nFileIndexLow;
    CloseHandle(ha); CloseHandle(hb);
    return same;
}
#define SEP '\\'
#else
#include <sys/stat.h>
uint8_t *io_read(const char *path, size_t *len) {
    *len = 0;
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    struct stat st;
    if (fstat(fileno(f), &st) || !S_ISREG(st.st_mode) || st.st_size > 16 * 1024 * 1024) { fclose(f); return NULL; }
    uint8_t *b = malloc(st.st_size ? (size_t)st.st_size : 1);
    if (b && st.st_size && fread(b, 1, (size_t)st.st_size, f) != (size_t)st.st_size) { free(b); b = NULL; }
    fclose(f);
    if (b) *len = (size_t)st.st_size;
    return b;
}
int io_exists(const char *path) { struct stat st; return stat(path, &st) == 0; }
int io_is_dir(const char *path) { struct stat st; return stat(path, &st) == 0 && S_ISDIR(st.st_mode); }
int io_write(const char *path, const void *data, size_t len) {
    char t[IO_PATH_MAX + 8];
    snprintf(t, sizeof t, "%s.tmp", path);
    FILE *f = fopen(t, "wb"); if (!f) return -1;
    int ok = fwrite(data, 1, len, f) == len;
    if (fclose(f) || !ok || rename(t, path)) { remove(t); return -1; }
    return 0;
}
int io_same(const char *a, const char *b) {
    struct stat sa, sb;
    return stat(a, &sa) == 0 && stat(b, &sb) == 0 && sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}
#define SEP '/'
#endif

int io_backup(const char *path, char *bak, size_t baklen) {
    size_t n; uint8_t *d = io_read(path, &n);
    if (!d) return -1;
    time_t now = time(NULL); struct tm *tm = localtime(&now);
    char stamp[32]; strftime(stamp, sizeof stamp, "%Y%m%d-%H%M%S", tm);
    snprintf(bak, baklen, "%s.%s.bak", path, stamp);
    for (int i = 2; io_exists(bak) && i < 100; i++) snprintf(bak, baklen, "%s.%s-%d.bak", path, stamp, i);
    int rc = io_write(bak, d, n);
    free(d);
    return rc;
}

void io_join(char *out, size_t n, const char *dir, const char *name) {
    size_t l = strlen(dir);
    if (l && dir[l - 1] != '/' && dir[l - 1] != '\\') snprintf(out, n, "%s%c%s", dir, SEP, name);
    else snprintf(out, n, "%s%s", dir, name);
}
