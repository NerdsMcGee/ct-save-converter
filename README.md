# Chrono Trigger Steam → Mobile Save Converter

**Status: work in progress.** The Steam side is done; the mobile save format is still being worked out.

This will convert a save from the **Steam (PC) version of Chrono Trigger** into a save for the **mobile version**, first for a homebrew Nintendo Switch port of the mobile game (the main target), and Android/iOS if their files match. It works the same way [ct-steam-to-ds-windows](https://github.com/NerdsMcGee/ct-steam-to-ds-windows) does for the Nintendo DS.

## What works now

`ct-steam-dump` decrypts a Steam `save_XX.bin` and unpacks it into the game's save structure. This code is the tested Steam reader from ct-steam-to-ds, unchanged.

```
ct-steam-dump <save_XX.bin>                    # summary: version, play time, gold, map, names
ct-steam-dump <save_XX.bin> --plain  out.bin   # decrypted plaintext
ct-steam-dump <save_XX.bin> --struct out.bin   # unpacked struct (0x7C34 bytes, one LE u32 per field)
```

Run on `meta.bin` it prints the save index JSON.

## What's missing: the mobile format

Nothing public documents the mobile save format. The research plan and known leads are in [docs/MOBILE_RESEARCH.md](docs/MOBILE_RESEARCH.md). In short, the work needs:

1. **Real saves from the Switch port**, pulled over FTP, ideally from the same playthrough at a few points (for example, before and after picking up one item).
2. **The port's save code** (the mobile game's native library, or the port's own wrapper) to find any key and the layout, the same way the Steam loader was emulated for the DS converter. Game binaries are not included and won't be committed.

The Steam release was ported from the mobile version, so the save structure is probably closely related. That would make the converter mostly a re-encoding job.

`research/inspect_mobile.py` gives a first look at a mobile save file: size, header, entropy, and whether the Steam key decrypts it.

## Building

```
make                 # ct-steam-dump (Linux/macOS/MSYS2)
make ct-steam-dump.exe   # Windows, cross-compiled with mingw-w64
make test            # needs python3 and pycryptodome
```

CI builds both and runs the test on every push.

## Credits

Steam format, field table (`tools/data/seq.json`, `src/tables.h`) and reader code from [ct-steam-to-ds-windows](https://github.com/NerdsMcGee/ct-steam-to-ds-windows).

Chrono Trigger is a trademark of Square Enix. This project is not affiliated with or endorsed by Square Enix. No game code or assets are included.

## License

MIT, see [LICENSE](LICENSE).
