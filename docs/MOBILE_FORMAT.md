# Mobile save format

The mobile version of Chrono Trigger keeps its saves in the **same format as the Steam version**: the same encryption and the same packed save structure, under different file names. Everything here was worked out from saves made in [ct_nx](https://github.com/NaGaa95/ct_nx), a homebrew Nintendo Switch port of the mobile game, and checked by loading converted saves in it.

For the Steam format itself (encryption details, field order, DS layout) see the DS converter's [docs/FORMAT.md](https://github.com/NerdsMcGee/ct-steam-to-ds-windows/blob/main/docs/FORMAT.md).

## Where the saves are

| Version | Save folder |
|---|---|
| ct_nx (Switch) | `/switch/ct_nx/saves` on the SD card |
| Android | `/data/data/com.square_enix.android_googleplay.chrono/files/` (unverified, from a forum post; the folder is app-private, so it needs root or an `adb` backup) |
| iOS | unknown |

The folder is flat: no subfolders.

## Files

| File | Contents |
|---|---|
| `Chrono_sp_N_0.dat` | one save per filled slot, 7,896 bytes for a version 1 save |
| `meta.bin` | slot index (JSON, encrypted) |
| `common.bin` | last-used slot (encrypted) |

### Slot → file name

**Steam `save_XX.bin` = mobile `Chrono_sp_{XX+3}_0.dat`.** The game numbers slots 1–21; the file number is the slot index plus 3, except that slots 4 and 21 swap file names, exactly as on Steam:

| In-game slot | `meta.bin` entry | Mobile file | Steam file |
|---|---|---|---|
| 1 | 0 | `Chrono_sp_3_0.dat` | `save_00.bin` |
| 2 | 1 | `Chrono_sp_4_0.dat` | `save_01.bin` |
| 3 | 2 | `Chrono_sp_5_0.dat` | `save_02.bin` |
| 4 | 3 | `Chrono_sp_23_0.dat` | `save_20.bin` |
| 5–20 | 4–19 | `Chrono_sp_7_0.dat` … `Chrono_sp_22_0.dat` | `save_04.bin` … `save_19.bin` |
| 21 | 20 | `Chrono_sp_6_0.dat` | `save_03.bin` |

## Encryption

Same as Steam: an 8-byte IV stored XOR `75 FA 29 95 05 4D 41 5F`, then Blowfish-CBC (key `BA EC B7 8A EA 25 CA E4`, big-endian 32-bit halves). The plaintext is padded with random bytes to a multiple of 8, and its last 4 bytes hold the real length.

## Saves (`Chrono_sp_N_0.dat`)

The plaintext is the Steam save structure (`tools/data/seq.json` lists every field), written as **version 1**: the first byte is `01` and the last two 1-byte fields that version 3 Steam saves add are left out (7,880 bytes of plaintext). The Steam game also loads version 1 saves, so the converter writes version 1 for both.

Fields the converter sets on every Steam or mobile save it writes:

| Struct offset | Meaning | Value |
|---|---|---|
| `0x2B64` | slot index the game saved to | 0–19 for slots 1–20, 255 for slot 21 |

When converting **from DS**, these Steam-only fields have no DS equivalent and get the values the game itself writes (the same in every mobile save sampled, on different maps and at different play times):

| Struct offset | Value | | Struct offset | Value |
|---|---|---|---|---|
| `0x10B4` | 3200 | | `0x2B9C` | 1 |
| `0x10B8` | 1663 | | `0x2BA8` | 1 |
| `0x10BC` | 3 | | `0x2BB4` | 1 |
| `0x2B78` | 4 | | `0x7C2C` | 100 |
| `0x2B84` | 1 | | `0x7C30` | 100 |
| `0x2B98` | 4 | | | |

The last two look like volume settings. The rest are presumably option settings as well.

## `meta.bin`

Encrypted like a save. The plaintext is JSON with one entry per slot:

```json
{"slotInfos": [{"savedTime": "1700000000"}, {"savedTime": "0"}, ... 21 entries ...]}
```

`savedTime` is the Unix time of the save, as a string; `"0"` means empty. The converter sets the target slot's entry to the current time and leaves the rest of the file unchanged (it creates the file if there's none).

## `common.bin`

A 2-byte little-endian length (`0E 00`), then the usual encryption. The plaintext is 10 bytes, for example `02 00 00 02 00 00 00 00 00 00`; byte 3 is the last slot saved to. The game rewrites it on every save. The converter leaves it alone, and the game is fine with that.

## How this was worked out

1. Saves were pulled off a Switch running ct_nx over FTP. The Steam key decrypted them straight away, and the Steam field table parsed every byte.
2. Saving the same game to known slots, a few seconds apart, gave saves with distinct play times. Matching those against the `savedTime` entries in `meta.bin` gave the slot → file rule, and a save to slot 4 confirmed the slot 4/21 swap.
3. Comparing those saves showed `0x2B64` tracking the slot saved to, and the Steam-only fields above staying constant.
4. Converted saves were written into slots 6–8 of a real ct_nx save folder: a ct_nx save sent through Steam and back, an early New Game+ DS save and a 100% DS save (GameFAQs saves 18484 and 18394). All three showed the right location, party, play time and levels in the load menu and worked in game.

## Not yet confirmed

- **Real Android and iOS installs.** The file names match the one Android report, but nobody has checked a phone's folder for `meta.bin` and `common.bin`, or a phone save's encryption and version. One save folder from a phone would settle it.
- **Cloud saves.** One Android user reported that copied-in saves were ignored, which points to cloud sync replacing local files. If that's it, turning cloud saves off before copying would be the fix.
