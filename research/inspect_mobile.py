"""First look at a Chrono Trigger mobile (Android/iOS) save file.
usage: inspect_mobile.py <file> [<file> ...]

Prints size, header bytes, entropy, and whether the Steam key decrypts it.
Run it on saves from the same playthrough at different points to see what changes."""
import math, sys, os, struct
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

def entropy(b):
    if not b: return 0.0
    c = [0] * 256
    for x in b: c[x] += 1
    return -sum(n / len(b) * math.log2(n / len(b)) for n in c if n)

def try_steam(b):
    try:
        from ctcrypt import decrypt
        p = decrypt(b)
        return 'decrypts with the Steam key: %d bytes, first byte %d' % (len(p), p[0])
    except ImportError:
        return 'skipped (pip install pycryptodome)'
    except Exception as e:
        return 'no (%s)' % (e.__class__.__name__)

for path in sys.argv[1:]:
    b = open(path, 'rb').read()
    print('==', path)
    print('size      %d (0x%x), size%%8=%d' % (len(b), len(b), len(b) % 8))
    print('head      %s' % b[:32].hex(' '))
    print('entropy   %.3f bits/byte (8.0 = encrypted/compressed)' % entropy(b))
    for magic, what in ((b'\x1f\x8b', 'gzip'), (b'\x78\x9c', 'zlib'), (b'\x78\xda', 'zlib'),
                        (b'PK', 'zip'), (b'bplist', 'binary plist'), (b'{', 'JSON')):
        if b.startswith(magic): print('looks like %s' % what)
    print('steam key %s' % try_steam(b))
