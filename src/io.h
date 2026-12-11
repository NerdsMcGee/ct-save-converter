/* Small file helpers. Paths are UTF-8 on every platform (converted to UTF-16 on Windows). */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define IO_PATH_MAX 1024

uint8_t *io_read(const char *path, size_t *len);          /* malloc'd contents, NULL if unreadable */
int io_exists(const char *path);
int io_is_dir(const char *path);
int io_write(const char *path, const void *data, size_t len); /* via a temp file, then replace; 0 = ok */
int io_backup(const char *path, char *bak, size_t baklen);  /* copy to <path>.<time>.bak; 0 = ok */
int io_same(const char *a, const char *b);                 /* same file or folder */
void io_join(char *out, size_t n, const char *dir, const char *name);
