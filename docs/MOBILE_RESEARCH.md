# Mobile save format: research plan

## Known (Steam side)

See ct-steam-to-ds's `docs/FORMAT.md`. Summary: 8-byte XOR'd IV + Blowfish-CBC (key `BA EC B7 8A EA 25 CA E4`); plaintext is a version byte followed by a packed serialisation of the save struct. The field order is in `tools/data/seq.json`.

## Leads (unverified)

| What | Source | Confidence |
|---|---|---|
| Android save folder `/data/data/com.square_enix.android_googleplay.chrono/files/` (also `/data/user/0/...`) | Reddit r/chronotrigger thread, 2025 | single forum claim |
| Saves named like `Chrono_sp_3_0.dat` | GameFAQs Android Q&A, 2012; poster hadn't tested it | low, and probably from an older app version |
| One user replaced the files on a new phone and the game still showed the new saves | same Reddit thread | suggests an index/meta file, cloud sync, or a device-bound check |
| Steam and Android versions don't share saves | Steam community forum | expected |

The folder is app-private: reading or writing it needs a rooted phone, an emulator with root (for example a rooted Android emulator image), or `adb backup` where the app allows it.

## Target: ct_nx, a homebrew Switch port of the mobile version

The main target is [ct_nx](https://github.com/NaGaa95/ct_nx), a homebrew Switch port that runs the mobile game. Its saves can be reached over FTP from the console. All the samples and the console test below come from ct_nx. Its save folder is `/switch/ct_nx/saves` on the SD card: a flat folder holding `Chrono_sp_N_0.dat`, `meta.bin` and `common.bin` (see Findings). The file names match the one Android report (`Chrono_sp_3_0.dat` in the app's `files/` folder); whether a phone's folder also has `meta.bin` and `common.bin` is unconfirmed.

## Plan

1. **Collect samples.** In ct_nx, start a game, save in slot 1, note play time/gold/map, then pick up one item and save again. Pull the port's whole save folder over FTP each time.
2. **First look.** `python research/inspect_mobile.py files/*`. Check whether the Steam key works (possible, since the Steam port came from mobile), and whether the data is compressed or encrypted.
3. **Find the codec.** If the Steam key fails, look in `libchrono*.so` for the save/load functions (strings like the file name pattern, Blowfish/AES S-box constants) and recover the key and layout. Emulate the loader as `research/emu_loader.py` did for Steam, if needed.
4. **Map the fields.** Diff the two samples; compare against `ct-steam-dump --struct` output for a Steam save with the same values.
5. **Index/meta and integrity.** Work out any slot index, checksum, or device/account binding that made the file swap above fail.
6. **Write the converter** (`src/mobile.c`), test it with a synthetic save, then on a real device/emulator.
7. **iOS.** Check whether the iOS app uses the same files (an unencrypted iTunes/Finder backup includes the app's Documents folder).

## Findings from real Switch-port saves (2026-12-11)

Files the port keeps in its save folder: `Chrono_sp_3_0.dat`, `Chrono_sp_6_0.dat` (7,896 bytes each), `meta.bin` (472), `common.bin` (26).

- **Same encryption as Steam.** The `.dat` saves and `meta.bin` decrypt with the Steam Blowfish key and IV mask.
- **Same save layout as Steam.** The saves are format **version 1** (current Steam saves are version 3). `tools/data/seq.json` parses all 7,880 plaintext bytes exactly; only the last 2 optional trailing fields are absent, which the Steam reader already treats as optional. Names, play time, gold and map all decode to sensible values.
- **`meta.bin`** decrypts to the same JSON as Steam: `{"slotInfos": [{"savedTime": "<unix time>"}, ...]}` with 21 entries. In the sample, entries 0 and 20 are filled.
- **File naming: `Chrono_sp_N_0.dat`, N = Steam file number + 3.** A second sample (saves in entries 1 and 2, 53 s apart in both wall-clock and play time) gives:

  | meta entry | play time | file | Steam file for this entry |
  |---|---|---|---|
  | 0 | 0:01:35 | `Chrono_sp_3_0.dat` | `save_00.bin` |
  | 1 | 0:02:11 | `Chrono_sp_4_0.dat` | `save_01.bin` |
  | 2 | 0:03:04 | `Chrono_sp_5_0.dat` | `save_02.bin` |
  | 3 | 0:04:04 | `Chrono_sp_23_0.dat` | `save_20.bin` (Steam's 3 ↔ 20 swap) |
  | 20 | 0:01:20 | `Chrono_sp_6_0.dat` | `save_03.bin` (Steam's 3 ↔ 20 swap) |

  Entry 20 landing on file 6 fits the same slot-3/slot-20 name swap the Steam game has, so the rule is simply **`save_XX.bin` → `Chrono_sp_{XX+3}_0.dat`**. Confirmed with a third sample: a save to entry 3 (in-game slot 4) appeared as `Chrono_sp_23_0.dat`.
- **`common.bin`**: a u16 length prefix (`0E 00`), then the usual Steam encryption (XOR'd IV + Blowfish-CBC, real length in the last 4 plaintext bytes). The plaintext is 10 bytes, e.g. `02 00 00 02 00 00 00 00 00 00`. Byte 3 matched the most recently saved meta entry in both samples (0, then 2), so it's probably the last-used slot. The game rewrites it on every save. The DS converter's README notes that Steam also has a `common.bin`.

So the converter is: decrypt the Steam save, re-encrypt it as `Chrono_sp_{XX+3}_0.dat` (possibly re-encoded as version 1 without the Steam-only trailing fields), and set its entry's `savedTime` in `meta.bin`.

Confirmed on the console with ct_nx: it lists and loads version-1 saves written by the converter, with `meta.bin` updated as above.

Open questions:
1. Whether the port also loads a version-3 plaintext as-is (the converter always writes version 1, so this doesn't matter in practice).
2. Whether `common.bin` needs updating (probably not: it only seems to remember the last-used slot).
