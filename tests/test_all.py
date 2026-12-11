"""End-to-end tests with synthetic saves (no real player data).
usage: test_all.py <path to ct-save-converter command-line build>"""
import json, os, random, struct, subprocess, sys, tempfile, glob
here = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(here, '..', 'research'))
from ctcrypt import encrypt, decrypt

EXE = os.path.abspath(sys.argv[1])
DATA = os.path.join(here, '..', 'tools', 'data')
seq = json.load(open(os.path.join(DATA, 'seq.json')))
dsmap = {int(k): v for k, v in json.load(open(os.path.join(DATA, 'dsmap.json'))).items()}
NAMES = ['Crono', 'Marle', 'Lucca', 'Robo', 'Frog', 'Ayla', 'Magus', 'Epoch', 'Abc', 'XyZ12']
LASTSLOT, QUIRK = 0x2b64, 0x2bb4
V1_DROPPED = {o for t, o, w in seq[-2:]}          # fields version 1 saves leave out
DEFAULTS = {0x10b4: 3200, 0x10b8: 1663, 0x10bc: 3, 0x2b78: 4, 0x2b98: 4, 0x2b84: 1,
            0x2b9c: 1, 0x2bb4: 1, 0x2ba8: 1, 0x7c2c: 100, 0x7c30: 100}


def make_plain(rnd, version=3):
    plain = bytearray([version]); vals = {}
    for t, o, w in seq:
        if t == 'S':
            for n in NAMES: plain += bytes([len(n)]) + n.encode()
            continue
        dw = dsmap.get(o, (0, 4))[1]
        v = rnd.randrange(0, 1 << (8 * min(w, dw)))
        if o == QUIRK and v == 2: v = 3            # the loader turns 2 into 0 here
        plain += v.to_bytes(w, 'little'); vals[o] = v
    if version == 1:
        plain = plain[:-2]
        for o in V1_DROPPED: vals[o] = 0
    return bytes(plain), vals


def parse(plain):
    pos = 1; V = {}; names = []
    for t, o, w in seq:
        if t == 'S':
            for _ in range(10):
                l = plain[pos]; names.append(plain[pos + 1:pos + 1 + l].decode()); pos += 1 + l
            continue
        V[o] = int.from_bytes(plain[pos:pos + w], 'little') if pos + w <= len(plain) else 0
        pos += w
    assert pos - (2 if plain[0] == 1 else 0) == len(plain), 'length mismatch'
    return V, names


def run(*args, ok=True):
    p = subprocess.run([EXE, *args], capture_output=True, text=True)
    if ok and p.returncode: raise AssertionError('%s failed: %s %s' % (args, p.stdout, p.stderr))
    if not ok and not p.returncode: raise AssertionError('%s should have failed' % (args,))
    return p.stdout + p.stderr


def meta_times(folder):
    meta = json.loads(decrypt(open(os.path.join(folder, 'meta.bin'), 'rb').read()))
    return [int(s['savedTime']) for s in meta['slotInfos']]


def same_fields(a, b, skip=()):
    bad = [hex(o) for o in a if o not in skip and a[o] != b.get(o)]
    assert not bad, 'fields differ: ' + ', '.join(bad[:10])


def read_save(folder, name):
    return parse(decrypt(open(os.path.join(folder, name), 'rb').read()))


def check(name, fn):
    fn(); print('ok  ', name)


rnd = random.Random(1234)
src_plain, src_vals = make_plain(rnd, 3)
T = tempfile.mkdtemp()
steam, switch, steam2, steam3 = (os.path.join(T, d) for d in ('steam', 'switch', 'steam2', 'steam3'))
for d in (steam, switch, steam2, steam3): os.mkdir(d)
for i in range(21): open(os.path.join(steam, 'save_%02d.bin' % i), 'wb').close()   # Steam keeps 0-byte empty slots
open(os.path.join(steam, 'save_01.bin'), 'wb').write(encrypt(src_plain))            # slot 2
ds = os.path.join(T, 'game.sav')


def steam_to_switch():
    run('convert', 'steam', steam, '2', 'switch', switch, '5')   # old name still accepted
    p = decrypt(open(os.path.join(switch, 'Chrono_sp_7_0.dat'), 'rb').read())   # slot 5 = index 4 -> file 7
    assert p[0] == 1, 'Mobile saves are written as version 1'
    V, names = parse(p)
    same_fields(src_vals, V, skip=V1_DROPPED | {LASTSLOT})
    assert V[LASTSLOT] == 4 and names == NAMES
    t = meta_times(switch)
    assert t[4] > 1e9 and sum(1 for x in t if x) == 1
check('Steam slot 2 -> Mobile slot 5 (Chrono_sp_7_0.dat, meta.bin)', steam_to_switch)


def switch_to_steam_slot4():
    run('convert', 'mobile', switch, '5', 'steam', steam2, '4')
    V, names = read_save(steam2, 'save_20.bin')          # slot 4 is save_20.bin
    same_fields(src_vals, V, skip=V1_DROPPED | {LASTSLOT})
    assert V[LASTSLOT] == 3 and names == NAMES and meta_times(steam2)[3] > 0
check('Mobile slot 5 -> Steam slot 4 (save_20.bin)', switch_to_steam_slot4)


def slot21():
    run('convert', 'steam', steam, '2', 'mobile', switch, '21')
    V, _ = read_save(switch, 'Chrono_sp_6_0.dat')
    assert V[LASTSLOT] == 255
check('Steam -> Mobile slot 21 (Chrono_sp_6_0.dat, last slot 255)', slot21)


def to_ds():
    run('convert', 'mobile', switch, '5', 'ds', ds, '2')
    d = open(ds, 'rb').read()
    assert len(d) == 0x10000
    base = 0x28 + 0x2800
    for o, (off, w) in dsmap.items():
        if o in V1_DROPPED: continue
        assert int.from_bytes(d[base + off:base + off + w], 'little') == src_vals[o], 'DS field %#x' % o
    assert struct.unpack_from('<I', d, base)[0] == sum(d[base + 4:base + 0x2800]) & 0xffffffff
check('Mobile slot 5 -> DS slot 2 (all mapped fields, checksum)', to_ds)


def from_ds():
    run('convert', 'ds', ds, '2', 'steam', steam3, '1')
    V, names = read_save(steam3, 'save_00.bin')
    for o in dsmap:
        if o not in V1_DROPPED: assert V[o] == src_vals[o], 'field %#x' % o
    for o, v in DEFAULTS.items(): assert V[o] == v, 'default %#x' % o
    assert names == NAMES and V[LASTSLOT] == 0
check('DS slot 2 -> Steam slot 1 (mapped fields back, defaults, names)', from_ds)


def ds_insert_keeps_other_slots():
    before = open(ds, 'rb').read()
    run('convert', 'steam', steam, '2', 'ds', ds, '3')
    after = open(ds, 'rb').read()
    assert before[0x2828:0x5028] == after[0x2828:0x5028]
check('Writing DS slot 3 keeps slot 2', ds_insert_keeps_other_slots)


def backups():
    baks = lambda: set(glob.glob(os.path.join(switch, '*.bak')))
    before = baks()
    out = run('convert', 'steam', steam, '2', 'mobile', switch, '5')
    made = baks() - before
    assert len(made) == 2 and any('Chrono_sp_7_0.dat.' in b for b in made) and any('meta.bin.' in b for b in made), made
    assert 'backup' in out
    before = baks()
    run('convert', 'steam', steam, '2', 'mobile', switch, '5', '--no-backup')
    assert baks() == before
check('Backups when replacing, none with --no-backup', backups)


def meta_preserved():
    t1 = meta_times(switch)
    run('convert', 'steam', steam, '2', 'mobile', switch, '1')
    t2 = meta_times(switch)
    assert t2[4] == t1[4] and t2[20] == t1[20] and t2[0] > 0
check('meta.bin keeps the other slots', meta_preserved)


def v1_source():
    p1, v1 = make_plain(random.Random(7), 1)
    open(os.path.join(steam, 'save_05.bin'), 'wb').write(encrypt(p1))
    run('convert', 'steam', steam, '6', 'mobile', switch, '6')
    V, _ = read_save(switch, 'Chrono_sp_8_0.dat')
    same_fields(v1, V, skip={LASTSLOT})
check('Version 1 Steam save converts', v1_source)


def listing():
    out = run('list', 'mobile', switch)
    assert 'Chrono_sp_7_0.dat' in out and 'Crono' in out
    rows = run('list', 'ds', ds).splitlines()
    assert len(rows) == 3 and all('Crono' in r for r in rows[1:]), rows   # slot 1 is the built-in fresh save
    assert 'empty' in run('list', 'steam', steam)
check('list', listing)


def refusals():
    run('convert', 'steam', steam, '2', 'steam', steam2, '1', ok=False)                          # same format
    run('convert', 'steam', steam, '2', 'mobile', steam, '1', ok=False)                          # same folder
    run('convert', 'steam', steam, '3', 'mobile', switch, '1', ok=False)                         # empty slot
    run('convert', 'steam', steam, '2', 'ds', os.path.join(steam, 'save_02.bin'), '1', ok=False)  # .bin as DS
    run('convert', 'steam', steam, '2', 'mobile', os.path.join(T, 'nope'), '1', ok=False)        # no folder
    assert os.path.getsize(os.path.join(steam, 'save_02.bin')) == 0
check('Refusals', refusals)


def action_replay_and_big_files():
    img = open(ds, 'rb').read()[:0x10000]
    hdr = b'ARDS000000000001' + 'Chrono Trigger'.encode('utf-16-le')
    hdr += bytes(500 - len(hdr))
    duc = os.path.join(T, 'game.duc'); open(duc, 'wb').write(hdr + img)
    big = os.path.join(T, 'big.sav'); open(big, 'wb').write(img + b'\xff' * (0x40000 - 0x10000))
    rows = run('list', 'ds', duc).splitlines()
    assert all('Crono' in r for r in rows[1:]), rows
    d4 = os.path.join(T, 'steam4'); os.mkdir(d4)
    run('convert', 'ds', duc, '2', 'steam', d4, '1')
    V, names = read_save(d4, 'save_00.bin')
    for o in dsmap:
        if o not in V1_DROPPED: assert V[o] == src_vals[o], 'field %#x' % o
    for target in (duc, big):
        before = open(target, 'rb').read()
        run('convert', 'steam', d4, '1', 'ds', target, '1')
        after = open(target, 'rb').read()
        off = 500 if target == duc else 0
        assert len(after) == len(before) and after[:off] == before[:off], 'header/size kept'
        assert after[off + 0x10000:] == before[off + 0x10000:], 'data after the save kept'
        assert after[off + 0x2828:off + 0x7828] == before[off + 0x2828:off + 0x7828], 'other slots kept'
        rows = run('list', 'ds', target).splitlines()
        assert 'Crono' in rows[0], rows
check('Action Replay .duc and 256 KB DS saves (read, write back, keep header and size)', action_replay_and_big_files)


def source_untouched():
    assert decrypt(open(os.path.join(steam, 'save_01.bin'), 'rb').read()) == src_plain
check('Source save unchanged', source_untouched)
print('all tests passed')
