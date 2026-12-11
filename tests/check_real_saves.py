"""Round-trip real DS saves (.sav, .dsv, Action Replay .duc/.dst) through Steam and Mobile and back.
Real saves aren't committed; put them in testdata/ (git-ignored).
usage: check_real_saves.py <ct-save-converter> <save files...>
For every filled slot: DS -> Steam, DS -> Mobile, then each back to DS. Every mapped field must
come back unchanged, and the Steam and Mobile saves must hold the same data."""
import json, os, subprocess, sys, tempfile, shutil
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'research'))
from ctcrypt import decrypt

exe = os.path.abspath(sys.argv[1])
DATA = os.path.join(here, '..', 'tools', 'data')
seq = json.load(open(os.path.join(DATA, 'seq.json')))
dsmap = {int(k): v for k, v in json.load(open(os.path.join(DATA, 'dsmap.json'))).items()}
V1_DROPPED = {o for t, o, w in seq[-2:]}
SAVE_TITLE = bytes([0x83, 0x4e, 0x83, 0x8d])


def run(*a):
    r = subprocess.run([exe, *a], capture_output=True, text=True)
    assert r.returncode == 0, '%s: %s%s' % (a, r.stdout, r.stderr)


def parse(path):
    p = decrypt(open(path, 'rb').read()); pos = 1; V = {}; names = []
    for t, o, w in seq:
        if t == 'S':
            for _ in range(10):
                l = p[pos]; names.append(p[pos + 1:pos + 1 + l]); pos += 1 + l
            continue
        V[o] = int.from_bytes(p[pos:pos + w], 'little') if pos + w <= len(p) else None
        pos += w
    return V, names


def ds_img(path):
    d = open(path, 'rb').read()
    return d[500:500 + 0x10000] if d[:16] == b'ARDS000000000001' else d[:0x10000]


def ds_fields(img, slot):
    b = 0x28 + slot * 0x2800
    return {o: int.from_bytes(img[b + off:b + off + w], 'little') for o, (off, w) in dsmap.items() if o not in V1_DROPPED}


failures = slots = 0
for src in sys.argv[2:]:
    src = os.path.abspath(src); orig = ds_img(src); T = tempfile.mkdtemp()
    for slot in range(3):
        if orig[0x28 + slot * 0x2800 + 4:][:4] != SAVE_TITLE: continue
        slots += 1
        st, sw = os.path.join(T, 'st%d' % slot), os.path.join(T, 'sw%d' % slot); os.mkdir(st); os.mkdir(sw)
        try:
            run('convert', 'ds', src, str(slot + 1), 'steam', st, '1')
            run('convert', 'ds', src, str(slot + 1), 'mobile', sw, '1')
            a, an = parse(os.path.join(st, 'save_00.bin')); b, bn = parse(os.path.join(sw, 'Chrono_sp_3_0.dat'))
            f0 = ds_fields(orig, slot)
            bad = [hex(o) for o in f0 if a[o] != f0[o]]
            for fmt, folder in (('steam', st), ('mobile', sw)):
                out = os.path.join(T, '%s%d.sav' % (fmt, slot))
                run('convert', fmt, folder, '1', 'ds', out, str(slot + 1))
                r = ds_fields(ds_img(out), slot)
                bad += [fmt + ':' + hex(o) for o in f0 if r[o] != f0[o]]
            assert a == b and an == bn, 'Steam and Mobile saves differ'
            assert not bad, 'fields differ: ' + ', '.join(bad[:10])
            t = a[0x2ac0]
            print('ok    %s slot %d  %s  %d:%02d:%02d' % (os.path.basename(src), slot + 1, an[0].decode('ascii', 'replace'), t // 3600, t // 60 % 60, t % 60))
        except AssertionError as e:
            failures += 1; print('FAIL  %s slot %d: %s' % (os.path.basename(src), slot + 1, e))
    shutil.rmtree(T)
print('%d slots checked, %d failed' % (slots, failures))
sys.exit(1 if failures or not slots else 0)
