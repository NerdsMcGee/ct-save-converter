# Chrono Trigger Save Converter: Steam ↔ Mobile ↔ DS

Moves a Chrono Trigger save between the **Steam (PC)** version, the **mobile version** (tested with [ct_nx](https://github.com/NaGaa95/ct_nx), a homebrew Nintendo Switch port of it; Android and iOS should use the same files but haven't been checked) and the **Nintendo DS** version, in any direction.

It's a single small Windows program (`ct-save-converter.exe`, no installer). It doesn't need the game installed.

> Status: works on synthetic and real saves, and converted saves work in the [ct_nx](https://github.com/NaGaa95/ct_nx) Switch port (see Tested). Loading converted saves in the Steam and DS games hasn't been re-checked with this tool.

## Using it

1. Download `ct-save-converter.exe` from the [Releases](../../releases) page. (Every CI run also builds one, under Actions → ci → artifact `ct-save-converter-windows`.)
   The exe isn't code-signed, so the first time you run it Windows may show **Windows protected your PC**. Click **More info**, then **Run anyway**. The source and the CI build that produced each release are in this repo if you'd rather check or build it yourself.
2. **From**: pick the format and where the saves are. Steam saves open from `Documents\My Games\Chrono Trigger` automatically. For **Mobile**, use the mobile game's save folder. For ct_nx that's `/switch/ct_nx/saves` on the SD card: copy it to your PC (over FTP, for example) and pick the copy (the one with `Chrono_sp_*.dat` and `meta.bin`). For DS, pick the `.sav` file.
3. Pick the save to convert in the list. Each slot shows play time, gold and the first character's name.
4. **To**: pick the format and where to write. For Steam and Mobile, that's the save folder. For DS, a `.sav` file (an existing one keeps its other slots, a new one is created).
5. Pick the slot to write into and click **Convert**. For ct_nx, copy the folder's contents back to `/switch/ct_nx/saves` (back up the console's copy first).

Warnings under the lists tell you before converting if a slot will be replaced or which settings fall back to defaults.

### Safety

- The source save is only ever read.
- With **Back up any file that gets replaced** ticked (the default), every replaced file is kept next to it as `<name>.<date-time>.bak`.
- Files are written to a temporary name first, then swapped in.
- It refuses to convert between the same format, to put Steam and Mobile saves in the same folder (both use `meta.bin`), or to write a DS save named `.bin`/`.dat`.

### Command line

```
ct-save-converter.exe list <steam|mobile|ds> <folder or .sav>
ct-save-converter.exe convert <from-format> <from> <from-slot> <to-format> <to> <to-slot> [--no-backup]
ct-save-converter.exe decrypt <file> <out>      # decrypt a Steam/Mobile save or meta.bin
```

Slots start at 1, as in the games.

## How the formats relate

| | Steam | Mobile (ct_nx on Switch) | DS |
|---|---|---|---|
| Location | `Documents\My Games\Chrono Trigger` | ct_nx: `/switch/ct_nx/saves` on the SD card. Android (unverified): `/data/data/com.square_enix.android_googleplay.chrono/files/` | any `.sav` file |
| Files | `save_00.bin` … `save_20.bin` + `meta.bin` | `Chrono_sp_3_0.dat` … `Chrono_sp_23_0.dat` + `meta.bin` | one 64 KB `.sav`, 3 slots (also `.dsv`, 256 KB flashcart files, Action Replay `.duc`/`.dst`) |
| Slot → file | `save_XX`, XX = slot − 1, slots 4 and 21 swapped | `Chrono_sp_{XX+3}_0.dat`, same swap | slot 1–3 |
| Encoding | Blowfish, packed save struct | identical to Steam (version 1) | the game's native struct |

- **Steam ↔ Mobile** is the same data re-encrypted under the other name, plus the slot's entry in `meta.bin`. Saves are written as version 1, which is what ct_nx writes and the Steam game also loads.
- **To DS** uses the converter from [ct-steam-to-ds-windows](https://github.com/NerdsMcGee/ct-steam-to-ds-windows), unchanged. DS-only settings come from a built-in fresh DS save.
- **From DS** runs that field map in reverse. The Steam-only fields with no DS equivalent (mostly settings such as volume) get the values the game itself writes.

Details: [docs/MOBILE_FORMAT.md](docs/MOBILE_FORMAT.md) for the mobile files, and the DS project's [docs/FORMAT.md](https://github.com/NerdsMcGee/ct-steam-to-ds-windows/blob/main/docs/FORMAT.md) for the Steam and DS formats.

## Tested

- `make test` builds synthetic saves and checks every direction field by field: Steam→Mobile, Mobile→Steam (including the slot 4/21 swap), →DS (all 7,273 mapped fields and checksums), DS→Steam (mapped fields, defaults, names), inserting into a DS save without touching its other slots, `meta.bin` updates, backups and refusals.
- A real Switch-port save converted Switch→Steam→Switch and Switch→DS→Steam with every field and name intact (only the "last saved slot" field changes, as it should).
- All 8 DS saves on GameFAQs (Action Replay `.duc`/`.dst`, 64–256 KB): every one of their 22 filled slots converts DS→Steam and DS→Mobile and back to DS with all 7,273 mapped fields unchanged. Rerun this on any saves with `python3 tests/check_real_saves.py <converter> <saves...>`.
- PlayStation (PS1 port) saves are not supported: that port uses its own save layout.
- In [ct_nx](https://github.com/NaGaa95/ct_nx) on a Switch (2026-12-11): three converted saves written into slots 6–8 of a real save folder showed the right location, party, play time and levels in the load menu and checked out in game. They were a Switch save sent through Steam and back, an early New Game+ DS save (GameFAQs 18484, slot 3) and a 100% DS save (GameFAQs 18394, slot 1).
- Not re-checked with this tool: loading converted saves in the Steam game and on a DS (the DS converter it reuses was tested on hardware).

## Building

Cross-compile from Linux or macOS with mingw-w64, or build natively with MSYS2/MinGW:

```
make ct-save-converter.exe   # Windows GUI + command line
make                          # command-line build for Linux/macOS
make test                     # needs python3 and pycryptodome
```

CI builds both and runs the tests on every push.

## Credits

Steam format, field tables, DS converter core and built-in DS save from [ct-steam-to-ds-windows](https://github.com/NerdsMcGee/ct-steam-to-ds-windows) (see its credits).

Chrono Trigger is a trademark of Square Enix. This project is not affiliated with or endorsed by Square Enix or Nintendo. No game code or assets are included.

## License

MIT, see [LICENSE](LICENSE).
