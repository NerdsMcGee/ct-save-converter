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

## Target: homebrew Switch port of the mobile version

The main target is a homebrew Switch port that runs the mobile game. Its saves can be reached over FTP from the console. Where the port keeps them (SD card folder, file names) is still to be recorded here.

## Plan

1. **Collect samples.** On the Switch port, start a game, save in slot 1, note play time/gold/map, then pick up one item and save again. Pull the port's whole save folder over FTP each time.
2. **First look.** `python research/inspect_mobile.py files/*`. Check whether the Steam key works (possible, since the Steam port came from mobile), and whether the data is compressed or encrypted.
3. **Find the codec.** If the Steam key fails, look in `libchrono*.so` for the save/load functions (strings like the file name pattern, Blowfish/AES S-box constants) and recover the key and layout. Emulate the loader as `research/emu_loader.py` did for Steam, if needed.
4. **Map the fields.** Diff the two samples; compare against `ct-steam-dump --struct` output for a Steam save with the same values.
5. **Index/meta and integrity.** Work out any slot index, checksum, or device/account binding that made the file swap above fail.
6. **Write the converter** (`src/mobile.c`), test it with a synthetic save, then on a real device/emulator.
7. **iOS.** Check whether the iOS app uses the same files (an unencrypted iTunes/Finder backup includes the app's Documents folder).
