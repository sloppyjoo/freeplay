#!/usr/bin/env python3
"""Samples with long paths and long names stream (stream.c; r/Polyend 2026-12-25, "Not enough sample memory": up to 1.0.2 a
path of more than 62 characters, or a workspace copy's name over 40 at the next boot, loaded whole; samples then missing):
  * Menu > Samples > Load Files, the file two folders down, names of up to 70 characters (stock lists none of 80): each takes its first 0.74 s of the pool;
  * saved as a project and opened again: the same samples, the same room taken;
  * after a power cycle: the same.
usage: vdev_longname.py <patched.ppf> [-v]   (exit status 0 = all pass)
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
import boards  # noqa: E402
import flows  # noqa: E402
import pyfat  # noqa: E402
import stage  # noqa: E402
from vdev_projdir import FOLDER as LIST_AT  # noqa: E402
from vdev_stream import ENT, ENT0, ST_MAGIC, state_at  # noqa: E402
from vdev_slice import BOOT_MS, Device, boot_snapshot  # noqa: E402

FOLDER = 'Field recordings 2024/Ambient walks'
RES = 32768  # frames of a streamed sample kept in the pool (stream.c ST_RES)


def name(k, n):
    return (f'{k} a long field recording of the river at night ' + 'take two extra words here ' * 4)[:n - 4].rstrip().ljust(n - 4, 'x') + '.wav'


def wav(sec, ch):
    n = int(sec * 44100) * ch * 2
    head = struct.pack('<4sI4s4sIHHIIHH4sI', b'RIFF', 36 + n, b'WAVE', b'fmt ', 16, 1, ch, 44100, 88200 * ch, ch * 2, 16, b'data', n)
    pat = bytes((i * 37 + 11) & 0x3f for i in range(1024))
    return head + (pat * (n // 1024 + 1))[:n]


FILES = {name('a', 32): (8, 1), name('b', 45): (8, 1), name('c', 58): (8, 2), name('d', 70): (8, 2)}


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    os.makedirs(work, exist_ok=True)
    os.environ['VPLAY_SD_CLUSTER'] = '32768'
    snap = os.path.join(work, os.path.basename(a.ppf) + '.longname.snap')
    results = []

    def check(what, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {what}" + (f': {detail}' if detail and (a.v or not ok) else ''), flush=True)

    boot_snapshot(a.ppf, snap, {f'/Samples/{FOLDER}/{n}': wav(*w) for n, w in FILES.items()})  # (each run: its card anew)
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp

    def pool(vp):  # [(name's start, frames in the pool, channels)], bytes used
        B = boards.of(vp)
        p = vp.r32(vp.r32(vp.profile['app'] + B.APP_PATMGR) + 0x418)
        out = []
        for i in range(B.POOL_SLOTS):
            e = vp.r32(p + B.POOL_ENTRIES) + i * B.POOL_ENTRY_SIZE
            lo, hi = vp.r32(e + B.ENT_CH_BEGIN), vp.r32(e + B.ENT_CH_END)
            if lo != hi:
                nm = bytes(vp.mu.mem_read(e + B.ENT_NAME, 12)).split(b'\0')[0].decode('latin-1')
                out.append((nm, vp.r32(e + B.ENT_FRAMES), (hi - lo) // 4))
        return out, vp.r32(p + B.POOL_USED) - vp.r32(p + B.POOL_DATA)

    def ready(vp):  # the samples whose workspace copy was found and mapped (st_ent.bound 1: they play past the pool's start)
        p = vp.r32(vp.r32(vp.profile['app'] + boards.of(vp).APP_PATMGR) + 0x418)
        st = state_at(vp, vp.profile['name'], p)
        if vp.r32(st) != ST_MAGIC:
            return 0
        return sum(vp.r32(st + ENT0 + i * ENT) > 0 and bytes(vp.mu.mem_read(st + ENT0 + i * ENT + 17, 1)) == b'\x01' for i in range(16))

    s.run_ms(300)
    flows.open_menu(s)
    flows.enter_item(s, flows.MENU_SAMPLES)
    flows.enter_item(s, flows.SAMPLES_LOAD_FILES, after_ms=800)
    for _ in FOLDER.split('/'):  # the one folder there, below ".."
        s.turn(1, after_ms=300)
        s.tap(flows.BTN_ENTER, after_ms=1000)
        s.turn(-12, after_ms=300)
    for n in sorted(FILES):
        u0 = pool(vp)[1]
        s.turn(1, after_ms=250)
        s.tap(flows.BTN_SOFT3, after_ms=800)
        s.turn(24, after_ms=300)
        s.tap(flows.BTN_ENTER, after_ms=800)
        s.tap(flows.BTN_SOFT3, after_ms=500)
        s.tap(flows.BTN_ENTER, after_ms=500)
        vp.card_log = log = []
        c, q = 0, 0
        while q < 3:
            s.run_ms(500)
            q, c = (q + 1 if len(log) == c else 0), len(log)
        vp.card_log = None
        ents, used = pool(vp)
        ch, got = ents[-1][2], used - u0  # (the Play keeps channel 1 only)
        check(f'a {len(n)}-character name, a path of {len(FOLDER) + len(n) + 9}: streamed', got == RES * 2 * ch, f'{got} bytes of the pool')
        check('... and it is that file', ents[-1][0][:2] == n[:1] + ' ', f'{ents[-1]}')
    s.run_ms(1500)
    before = pool(vp)
    check('their workspace copies found', ready(vp) == len(FILES), f'{ready(vp)} of {len(FILES)}')

    def file_menu(item, after_ms):
        flows.close_menu(s)
        s.run_ms(500)
        flows.open_menu(s)
        flows.enter_item(s, 0, after_ms=600)  # File
        flows.enter_item(s, item, after_ms=after_ms)

    file_menu(2, 1200)  # Save Project
    for k in (9, 9, 0):  # Auto Name, again, confirm
        s.tap(k, after_ms=1200)
    s.run_ms(20000)
    fs = pyfat.Fat32(vp.card.path)
    new = [f'/{n}' for n, at, _ in fs.listdir('/Projects') if at & pyfat.ATTR_DIR and n not in ('.', '..')]
    fs.close()
    file_menu(1, 1500)  # Open Project
    q = vp.r32(LIST_AT[vp.profile['name']] - 0x28 + 4)  # (its list: vdev_projdir.py)
    arr = vp.r32(q + 0x58)
    rows = [bytes(vp.mu.mem_read(vp.r32(arr + 4 * i), 40)).split(b'\0')[0].decode('latin1') for i in range(min(vp.r32(q + 0x38), 40))]
    k = [i for i, r in enumerate(rows) if r in new]
    if k:
        s.turn(k[-1] - vp.r32(q + 0x34), after_ms=400)
        inserts = []
        vp.hook_addr(boards.of(vp).code('fw_pool_insert'), lambda *_: inserts.append(1))
        s.tap(9, after_ms=1500)
        s.run_ms(25000)
    opened = pool(vp)
    check('saved as a project and opened again: every sample there, the same room taken',
          k and len(inserts) >= len(FILES) and opened == before and ready(vp) == len(FILES), f'{new} {rows} {before} -> {opened}')
    vp2, _ = stage.stage(a.ppf, None, None, insns=(BOOT_MS + 6000) * 100_000, seconds=3600, quiet=True, keep_sd=True)
    after = pool(vp2)
    check('after a power cycle: every sample there, the same room taken', after[1] == before[1] and len(after[0]) == len(FILES) == ready(vp2), f'{before} -> {after}')
    print(f'{sum(results)}/{len(results)} passed')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
