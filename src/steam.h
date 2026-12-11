/* Chrono Trigger Steam save reader */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define STEAM_STRUCT_DWORDS (0x7c34 / 4)

/* The Steam loader's in-memory save struct: one 32-bit value per field. */
typedef struct {
    uint32_t v[STEAM_STRUCT_DWORDS];
    uint8_t  name[10][32];
    uint8_t  namelen[10];
} steam_struct;

/* Decrypt a save_XX.bin. Returns malloc'd plaintext (caller frees) or NULL. */
uint8_t *steam_decrypt(const uint8_t *in, size_t len, size_t *outlen);
/* Unpack decrypted plaintext into the struct. Returns 0 on success. */
int steam_parse(const uint8_t *d, size_t n, steam_struct *s);

#define STEAM_PLAIN_MAX (16 * 1024)
/* Encrypt into out (needs n + 20 bytes). Returns the encrypted length. */
size_t steam_encrypt(const uint8_t *plain, size_t n, uint8_t *out);
/* Pack the struct into save-file plaintext (version 1 or 3). out needs STEAM_PLAIN_MAX bytes. */
size_t steam_serialize(const steam_struct *s, int version, uint8_t *out);
/* On-disk width (1..4) of the field at this struct offset, 0 if it isn't a saved field. */
int steam_field_width(uint32_t off);
