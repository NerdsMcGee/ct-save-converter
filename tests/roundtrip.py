"""Build a synthetic Steam save (no real player data), run ct-steam-dump --struct on it,
and check every field lands at its loader-struct offset.
usage: roundtrip.py <path to ct-steam-dump>"""
import json, os, random, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'research'))
from ctcrypt import encrypt

here = os.path.dirname(os.path.abspath(__file__))
seq = json.load(open(os.path.join(here, '..', 'tools', 'data', 'seq.json')))
rnd = random.Random(1234)
names = [b'Crono', b'Marle', b'Lucca', b'Robo', b'Frog', b'Ayla', b'Magus', b'Epoch', b'Abc', b'XyZ12']
plain = bytearray([3]); vals = {}
for t, o, w in seq:
    if t == 'S':
        for n in names: plain += bytes([len(n)]) + n
        continue
    v = rnd.randrange(0, 1 << (8 * w))
    if o == 0x2bb4 and v == 2: v = 3          # the loader rewrites 2 -> 0 here
    plain += v.to_bytes(w, 'little'); vals[o] = v

with tempfile.TemporaryDirectory() as d:
    save, out = os.path.join(d, 'save_00.bin'), os.path.join(d, 'struct.bin')
    open(save, 'wb').write(encrypt(bytes(plain)))
    subprocess.run([sys.argv[1], save, '--struct', out], check=True)
    mem = open(out, 'rb').read()
    summary = subprocess.run([sys.argv[1], save], check=True, capture_output=True, text=True).stdout

bad = [o for o, v in vals.items() if struct.unpack_from('<I', mem, o)[0] != v]
assert not bad, 'mismatched fields at ' + ', '.join(hex(o) for o in bad[:10])
for n in names: assert n.decode() in summary, 'name %s missing from summary' % n
print('%d fields and %d names round-tripped' % (len(vals), len(names)))
