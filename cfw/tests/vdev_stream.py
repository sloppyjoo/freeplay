#!/usr/bin/env python3
"""SD streaming, pool side (stream.c, docs/STREAM_PLAN.md stage S1) on the virtual Play+.

Imports a 20 s 16-bit stereo WAV and a 12 s 24-bit mono WAV (both stream: 256 KB or more as 16-bit data) and checks:
the pool holds only their first 32768 frames, the pool entries still say the full length, the workspace copies are
stock's 16-bit files with every frame, the cluster runs stream.c made read those bytes from the card, the pool's start
matches the file, Save Project copies the whole sample, and File > Open Project of that project keeps the workspace
copy whole (stock writes it again from the project's file) and the runs reading it; an import into a hole under a loaded
sample (stock's header read: cfw_st_hdr); a boot from that workspace; a short sample's slot taken by a streamed one at
the same address, from a folder named my_workspace (replaced()); a workspace copy in more than 32 pieces playing from
the card, and a voice past a full pool's end once its sample is deleted playing silent (fragmented()).

usage: vdev_stream.py <PlayPlus_FreePlay.ppf> [--out DIR]   (exit status 0 = all pass)
"""
import argparse
import os
import struct
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'vdev')]

from vdev_slice import Device  # noqa: E402
import boards  # noqa: E402
from vdev_sliceview import BOOT_MS, link_symbol  # noqa: E402

RES = 32768


def state_at(vp, board, pool):
    """streaming's state: the Play+ and the RT above their arena, the K66 at a fixed place"""
    B = boards.Board(board)
    if B.get('ST_STATE_AT'):
        return B.ST_STATE_AT
    return vp.r32(pool + B.POOL_DATA) + vp.r32(pool + B.POOL_CAP) * 2 + B.get('CFW_POOL_ARENA', 32)
ST_MAGIC = 0x5354524d
ENT, ENT0, RUNS = 684, 340, 76  # struct st_ent size, offset of e[0] in struct st (its small fields, the big buffers' pointers,
                                # src), the run table's pointer in it (stream.c's _Static_assert)
WAVS = {'a_st16.wav': (2, 2, 20.0), 'b_m24.wav': (1, 3, 12.0)}   # channels, bytes per sample, seconds


def make(d):
    import numpy as np
    os.makedirs(d, exist_ok=True)
    rng = np.random.default_rng(7)
    for n, (ch, bps, sec) in WAVS.items():
        fr = int(44100 * sec)
        t = np.arange(fr) / 44100
        x = np.stack([np.sin(2 * np.pi * (110 + 40 * c) * t) * 0.6 + rng.standard_normal(fr) * 0.05 for c in range(ch)], 1)
        full = 2 ** (8 * bps - 1) - 1
        v = np.clip(np.round(x * full), -full, full).astype(np.int64).reshape(-1)
        raw = b''.join(int(s).to_bytes(bps, 'little', signed=True) for s in v) if bps == 3 else v.astype('<i2').tobytes()
        with wave.open(os.path.join(d, n), 'wb') as w:
            w.setnchannels(ch), w.setsampwidth(bps), w.setframerate(44100), w.writeframes(raw)


def wav_data(b):
    """(fmt fields, data bytes) of a RIFF WAV"""
    o, fmt = 12, None
    while o + 8 <= len(b):
        cid, sz = b[o:o + 4], struct.unpack_from('<I', b, o + 4)[0]
        if cid == b'fmt ':
            fmt = struct.unpack_from('<HHIIHH', b, o + 8)
        if cid == b'data':
            return fmt, b[o + 8:o + 8 + sz]
        o += 8 + sz + (sz & 1)
    return fmt, None


def files_under(card, dr):
    """{path: bytes} of every file under a folder of the card image"""
    import sdcard
    out = {}
    for ln in sdcard.ls(card, dr).splitlines():
        nm = ln.rpartition(' ')[0]
        if nm.endswith('/'):
            out.update(files_under(card, dr + '/' + nm[:-1]))
        elif nm:
            out[dr + '/' + nm] = sdcard.read_file(card, dr + '/' + nm)
    return out


def mono(sec, hz, ramp=False):
    """a 16-bit mono WAV: a sine (rising from silence: ramp) and a little noise"""
    import io
    import numpy as np
    t = np.arange(int(44100 * sec)) / 44100
    x = np.sin(2 * np.pi * hz * t) * (0.9 * t / sec if ramp else 0.6) + np.random.default_rng(9).standard_normal(len(t)) * 0.05
    b = io.BytesIO()
    with wave.open(b, 'wb') as w:
        w.setnchannels(1), w.setsampwidth(2), w.setframerate(44100)
        w.writeframes(np.clip(np.round(x * 32767), -32767, 32767).astype('<i2').tobytes())
    return b.getvalue()


def replaced(ppf, snap, src, check):
    """slot 0's short sample (in the pool whole) replaced in place by a streamed one, src (/Samples/my_workspace/long.wav):
    slot 0 deleted (stock's delete path, cfw_st_delete), the file imported into the hole, at the same address. The voice
    that played the short one streams the new one (it took the address for no streamed sample); the waveform past the
    pool's start comes from the file (cfw_st_minmax had met the address); the import's workspace copy is made from the
    file (a folder named my_workspace is not stock's own copy: the pool holds only the file's first 0.74 s)"""
    import flows
    import hle
    import numpy as np
    from vdev_audio import BTN_PLAY
    d = Device(ppf, snap)
    s, vp = d.s, d.vp
    s.run_ms(300)

    def to(name):                                    # the browser's cursor onto a row (its list: vdev_browser.py)
        br = vp.r32(vp.r32(d.listener + 8) + 8)
        nm, n = vp.r32(br + 0x68), vp.r32(br + 0x60)
        r = [bytes(vp.mu.mem_read(vp.r32(nm + 4 * i), 32)).split(b'\0')[0].decode('latin-1') for i in range(min(n, 16))]
        if name in r:
            s.turn(r.index(name) - vp.r32(br + 0x5c), after_ms=300)
        return name in r

    def browse(*path):                               # Menu > Samples > Load Files (in /Samples), down the folders
        flows.open_menu(s)
        flows.enter_item(s, flows.MENU_SAMPLES)
        flows.enter_item(s, flows.SAMPLES_LOAD_FILES, after_ms=1000)
        for f in path[:-1]:
            if not to('/' + f):
                return False
            s.tap(0, after_ms=1200)                  # (top key on a folder: open it)
        return to(path[-1])

    def load(settle_ms):                             # Load Wav into a new folder, Auto Name, confirm (flows.load_samples)
        s.tap(flows.BTN_SOFT3, after_ms=800)
        s.turn(12, after_ms=300)
        s.tap(flows.BTN_ENTER, after_ms=800)
        s.tap(flows.BTN_SOFT3, after_ms=500)
        s.tap(flows.BTN_ENTER, after_ms=settle_ms)
        flows.close_menu(s)
    pool = vp.r32(vp.r32(vp.profile['app'] + boards.of(vp).APP_PATMGR) + 0x418)

    def slot0():                                     # slot 0's first channel in the pool
        e = vp.r32(pool + 4)
        return vp.r32(vp.r32(e)) if vp.r32(e + 4) != vp.r32(e) else 0

    def voices(st):                                  # struct st_voice: rd, d0, slot, pos, lo, hi (struct st + 64: v)
        return [struct.unpack('<6I', vp.mu.mem_read(vp.r32(st + 64) + 32 * i, 24)) for i in range(8)]
    ok = browse('c_short.wav')
    load(3000)
    x0 = slot0()
    st = state_at(vp, vp.profile['name'], pool)
    hle.enable_audio(vp)
    s.pad(0, 0, hold_ms=40, after_ms=200)            # a trig on track 1's first step: slot 0
    s.tap(BTN_PLAY, hold_ms=40, after_ms=800)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=500)
    met = [v for v in voices(st) if v[1] == x0 and v[2] >= 255]   # (played it: no streamed slot, ST_SLOTS = 255 and up)
    ok = browse('my_workspace', 'long.wav') and ok and vp.r32(st) == ST_MAGIC
    mm = link_symbol(ppf, 'cfw_st_minmax')
    vp.call_fn(mm, x0, 0, 256, d.out_word)           # the home's waveform of the short one (it met the address)
    vp.call_fn(link_symbol(ppf, 'cfw_st_delete'), pool, 0)
    load(4000)
    sd = wav_data(src)[1]
    x1, full, E = slot0(), len(sd) // 2, st + ENT0
    for _ in range(40):                              # slot 0's stream entry bound (+17) and its waveform read (+104)
        if vp.r32(E) == full and vp.mu.mem_read(E + 17, 1)[0] == 1 and vp.r32(E + 104) >= full:
            break
        s.run_ms(500)
    cp = [wav_data(b)[1] or b'' for k, b in files_under(vp.card.path, '/workspace').items() if k.endswith('long.wav')]
    bad = [np.flatnonzero(np.frombuffer(c[:len(sd)], '<i2') != np.frombuffer(sd[:len(c)], '<i2'))[:1] for c in cp]
    check('an import from /Samples/my_workspace/ (a folder, not stock\'s copy): its workspace copy is the file, every frame',
          len(cp) == 1 and cp[0] == sd, f'{len(cp)} copies, {[len(c) for c in cp]} bytes vs {len(sd)}, first difference '
          f'at frame {bad}')
    a, b = full * 3 // 4, full * 3 // 4 + 2048       # a waveform column well past the pool's start
    got = vp.call_fn(mm, x1, a, b, d.out_word), struct.unpack('2b', vp.mu.mem_read(d.out_word, 2))
    y, bk = np.frombuffer(sd, '<i2').astype(np.int32) >> 8, (full + 255) // 256
    part = y[a // bk * bk:((b - 1) // bk + 1) * bk]  # (cfw_st_minmax: the waveform parts the column meets)
    want = 1, (max(min(0, int(part.min())), -127), min(max(0, int(part.max())), 127))
    ram = vp.call_fn(link_symbol(ppf, 'cfw_st_in_ram'), x1, full)
    check('a short sample replaced in place by a streamed one: the waveform past the pool\'s start is the file\'s '
          '(cfw_st_minmax), its RAM figure the pool\'s start (cfw_st_in_ram)', ok and x1 == x0 and got == want and ram == RES,
          f'{ok} {x1:#x} vs {x0:#x} {got} vs {want} {ram}')
    s.tap(BTN_PLAY, hold_ms=40, after_ms=1200)       # the trig again: past the pool's start (0.74 s)
    vs = [v for v in voices(st) if v[1] == x1]
    s.tap(BTN_PLAY, hold_ms=40, after_ms=300)
    check('... the voice that played the short one streams it (its slot, its ring past the pool\'s start)',
          ok and met and x1 == x0 and vs and all(v[2] == 0 and v[5] > RES for v in vs), f'{ok} {met} {vs}')


def holes(n):
    """stage()'s setup: every other one of the card's first 2 n free clusters taken by one file (FRAG.BIN), the free space
    left in one-cluster holes: the next files stock writes go into them, one piece a cluster"""
    def setup(vp):
        import pyfat
        fs = pyfat.Fat32(vp.card.path)
        take = [c for c in range(2, fs.nclus + 2) if fs.fat[c] == 0][:2 * n:2]
        for a, b in zip(take, take[1:] + [pyfat.EOC]):
            fs.fat[a] = b
        fs.dirty = True
        fs._add_entry(fs.root, 'FRAG.BIN', pyfat.ATTR_ARCHIVE, take[0], len(take) * fs.csize)
        fs.close()
    return setup


def pieces(card, path):
    """the pieces (runs of consecutive clusters) of a file on the card image, from its FAT chain"""
    import pyfat
    fs = pyfat.Fat32(card)
    try:
        r = fs._lookup(path)
        ch = fs._chain(r[1]) if isinstance(r, tuple) else []
    finally:
        fs.close()
    return sum(1 for a, b in zip([None] + ch, ch) if a is None or b != a + 1)


def fragmented(ppf, work, check):
    """a streamed sample whose workspace copy is in more pieces than the 32 runs a sample had (a card's free space in
    one-cluster holes): it plays past the pool's start (0.74 s) from the card, the file's frames (stream.c pack(): one
    table of runs for every sample). Then the voice past the pool's end: the sample deleted while it plays far past its
    start (stock's delete leaves the voice on), the pool full up to that sample's start (its capacity lowered to stand
    for a full pool, the memory past it someone else's): the voice plays silent blocks, never that memory (in_pool())"""
    import flows
    import hle
    import numpy as np
    import stage
    import vdev_audio as va
    from vdev_audio import BTN_PLAY
    fw = os.path.join(work, 'frag')
    os.makedirs(fw, exist_ok=True)
    os.environ['VPLAY_DIR'] = fw
    src = mono(4.0, 220)
    files = {'/Samples/d_frag.wav': src}
    fsnap = os.path.join(fw, 'frag.snap')
    stage.stage(ppf, None, fsnap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files, setup=holes(4096))
    d = Device(ppf, fsnap)
    s, vp = d.s, d.vp
    s.run_ms(300)
    flows.load_samples(s, [0], settle_ms=8000)
    s.run_ms(1000)
    B = boards.of(vp)
    pool = vp.r32(vp.r32(vp.profile['app'] + B.APP_PATMGR) + 0x418)
    st = state_at(vp, vp.profile['name'], pool)
    e = vp.r32(pool + 4)
    x = vp.r32(vp.r32(e)) if vp.r32(e + 4) != vp.r32(e) else 0     # slot 0's first channel in the pool
    sd = np.frombuffer(wav_data(src)[1], '<i2')
    cp = [k for k in files_under(vp.card.path, '/workspace') if k.endswith('d_frag.wav')]
    n = pieces(vp.card.path, cp[0]) if len(cp) == 1 else 0

    def voice():                                     # the voice on it (struct st_voice at st + 64: rd, d0, slot, pos,
        b = vp.r32(st + 64)                          # lo, hi; its ring +28)
        return next((struct.unpack('<6I', vp.mu.mem_read(b + 32 * i, 24)) + (vp.r32(b + 32 * i + 28),) for i in range(8)
                     if vp.r32(b + 32 * i + 4) == x), None)
    s.pad(0, 0, hold_ms=40, after_ms=200)            # a trig on track 1's first step: slot 0
    hle.enable_audio(vp)
    blocks = va.capture(vp)
    m0 = struct.unpack('<2I', vp.mu.mem_read(st + 4, 8))
    s.tap(BTN_PLAY, hold_ms=40, after_ms=1600)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=300)
    miss, reads = (a - b for a, b in zip(struct.unpack('<2I', vp.mu.mem_read(st + 4, 8)), m0))   # (state + 4, + 8)
    v = voice()
    lo, hi = (max(v[4], v[5] - 16384), v[5]) if v else (0, 0)   # (its ring: 16384 frames)
    ring = np.frombuffer(bytes(vp.mu.mem_read(v[6], 32768)), '<i2') if hi > lo else None
    bad = [f for f in range(lo, hi) if ring[f % 16384] != sd[f]][:1]
    out = np.abs(np.frombuffer(b''.join(blocks), '<i2').astype(np.float64))
    on = int(np.argmax(out > 64)) // 2               # (stereo out: the first loud frame)
    rms = [float(np.sqrt(np.mean(out[2 * (on + a):2 * (on + b)] ** 2))) for a, b in ((8820, 30870), (35280, 57330))]
    print(f'  {n} pieces: {miss} missed, {reads} chunks, voice {v and v[2:6]}, level {rms[0]:.0f} -> {rms[1]:.0f}')
    check(f'a workspace copy in more than 32 pieces ({n}, one-cluster holes): it plays past the pool\'s start (0.74 s) '
          f'from the card, the file\'s frames', n > 32 and hi > RES + 4096 and not bad and miss == 0 and reads > 0 and
          rms[1] > 0.5 * rms[0], f'voice {v and v[2:6]}, ring [{lo}, {hi}) first bad frame {bad}, {miss} missed, '
          f'{reads} chunks, level {rms[0]:.0f} -> {rms[1]:.0f} past 0.74 s')
    # the voice past the pool's end: from Start 26000 / 32768 (frame 140k), the pool's capacity (POOL_CAP, + 0x10) lowered
    # to end at this sample's start, the sample deleted as it plays (cfw_st_delete: stock's delete path), noise past the
    # pool's end
    o = d.step(0, 0)
    vp.call_fn(d.vfn(o, 0x10), o, 10, 26000)         # Sample Start (step param 10)
    s.run_ms(600)                                    # (streaming's pattern scan: every 200 ms)
    vp.w32(pool + 0x10, (x + 2 * RES - vp.r32(pool + 0xc)) // 2)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=200)
    rd = (voice() or [0])[0]
    pos, k0, fault = vp.r32(rd + B.RD_POS) if rd else 0, len(blocks), None
    vp.call_fn(link_symbol(ppf, 'cfw_st_delete'), pool, 0)
    vp.mu.mem_write(x + 2 * RES, np.random.default_rng(3).integers(-20000, 20000, len(sd) - RES + 4096).astype('<i2').tobytes())
    try:
        s.run_ms(150)
    except Exception as ex:                          # (an unmapped read: the vdev's fault)
        fault = repr(ex)
    on2, pos2 = (vp.mu.mem_read(rd + B.RD_ACTIVE, 1)[0], vp.r32(rd + B.RD_POS)) if rd else (0, 0)
    o2 = np.abs(np.frombuffer(b''.join(blocks[k0:]), '<i2').astype(np.int32))
    loud = int(o2[512:].max()) if len(o2) > 2048 else -1   # (after its first block)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=100)
    check(f'a streamed sample deleted while its voice plays past a full pool\'s end (frame {pos} > {RES}): the voice '
          f'(still on) plays silent blocks, nothing faults', not fault and pos > RES and on2 and 0 <= loud <= 64,
          f'fault {fault}, frame {pos} -> {pos2}, on {on2}, level {loud} after the delete')

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--out')
    a = ap.parse_args()
    work = os.path.join(os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid()))), 'stream')
    os.makedirs(work, exist_ok=True)
    os.environ['VPLAY_DIR'] = work
    wavdir = os.path.join(work, 'wavs')
    if not all(os.path.exists(os.path.join(wavdir, n)) for n in WAVS):
        make(wavdir)
    import hashlib
    sha = hashlib.sha256(open(a.ppf, 'rb').read()).hexdigest()[:10]   # (a snapshot only fits its own build)
    snap = os.path.join(work, os.path.basename(a.ppf) + f'.{sha}.stream.boot.snap')
    if not os.path.exists(snap):
        import stage
        files = {f'/Samples/{n}': open(os.path.join(wavdir, n), 'rb').read() for n in WAVS}
        stage.stage(a.ppf, None, snap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files)
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''))

    import flows
    import sdcard
    import unicorn.arm_const as A
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    pool = []
    board = vp.profile['name']
    maxch = boards.of(vp).ST_MAXCH
    vp.hook_addr(boards.of(vp).code('fw_pool_insert'), lambda *_: pool.append(vp.mu.reg_read(A.UC_ARM_REG_R0)))

    def ent(i):
        e = vp.r32(pool[0] + 4) + i * 0x38
        b, en = vp.r32(e), vp.r32(e + 4)
        return [vp.r32(b + 4 * c) for c in range((en - b) // 4)], vp.r32(e + 0xc)

    def stt():
        p = pool[0]
        st = state_at(vp, board, p)
        return st if vp.r32(st) == ST_MAGIC else None

    def sent(st, i):
        b = st + ENT0 + i * ENT
        full, res, d0, off = struct.unpack('<4I', vp.mu.mem_read(b, 16))
        nch, bound, nruns, r0 = struct.unpack('<BBHI', vp.mu.mem_read(b + 16, 8))
        t = vp.r32(st + RUNS) + 8 * r0             # (its runs in the shared table)
        runs = [struct.unpack_from('<2I', vp.mu.mem_read(t + 8 * k, 8)) for k in range(nruns)]
        ws = bytes(vp.mu.mem_read(b + 24, 80)).split(b'\0')[0].decode()
        return dict(full=full, res=res, d0=d0, off=off, nch=nch, bound=bound, runs=runs, ws=ws)

    src = {n: open(os.path.join(wavdir, n), 'rb').read() for n in WAVS}
    used, slots = 0, []
    flows.load_samples(s, list(range(len(WAVS))), settle_ms=15000)   # (one browser visit: it keeps its row)
    s.run_ms(3000)
    for i, n in enumerate(sorted(WAVS)):
        ch, bps, sec = WAVS[n]
        fr = int(44100 * sec)
        fch = ch
        ch = min(ch, maxch)       # channels in the pool and in the workspace copy
        check(f'{n}: the pool was used', bool(pool))
        if not pool:
            break
        p = pool[0]
        st = stt()
        check(f'{n}: streaming state above the arena', st is not None)
        if st is None:
            break
        slot = next((k for k in range(256) if ent(k)[0] and k not in slots), None)   # the new sample's pool slot
        slots.append(slot)
        check(f'{n}: in pool slot {slot}', slot is not None)
        if slot is None:
            break
        ptrs, frames = ent(slot)
        e = sent(st, slot)
        used = sum(RES * len(ent(k)[0]) * 2 for k in range(256) if ent(k)[0])   # every sample in the pool streams here
        check(f'{n}: pool entry says the full length ({fr} frames), {ch} channel(s)', frames == fr and len(ptrs) == ch,
              f'{frames} {len(ptrs)}')
        check(f'{n}: the pool holds {RES} frames a channel of each sample ({used} bytes in all)', vp.r32(p + 0x14) - vp.r32(p + 0xc) == used,
              f'{vp.r32(p + 0x14) - vp.r32(p + 0xc)} start {vp.r32(p + 0xc):#x} ptrs ' + str([(k, [hex(x) for x in ent(k)[0]], ent(k)[1]) for k in range(256) if ent(k)[0]]))
        check(f'{n}: stream entry {fr} / {RES}, bound, runs', e['full'] == fr and e['res'] == RES and e['bound'] == 1 and e['runs'],
              str({k: e[k] for k in ('full', 'res', 'bound', 'ws')}) + f' runs {len(e["runs"])}')
        ws = sdcard.read_file(vp.card.path, '/' + e['ws']) if e['ws'] else None
        fmt, data = wav_data(ws) if ws else (None, None)
        check(f'{n}: workspace copy {e["ws"]!r}: 16-bit PCM, every frame', fmt and fmt[0] == 1 and fmt[1] == ch and fmt[5] == 16
              and data is not None and len(data) == fr * ch * 2, f'{fmt} {len(data) if data else None}')
        if not data:
            continue
        sfmt, sdata = wav_data(src[n])
        if bps == 2 and ch == fch:
            check(f'{n}: workspace data = the source', data == sdata)
        pl = [bytes(vp.mu.mem_read(ptrs[c], RES * 2)) for c in range(ch)]
        inter = b''.join(b''.join(pl[c][2 * f:2 * f + 2] for c in range(ch)) for f in range(RES))
        check(f'{n}: the pool start = the workspace copy start (stock conversion both ways)', inter == data[:RES * ch * 2])
        raw = b''.join(vp.card.read(lba, cnt) for lba, cnt in e['runs'])[e['off']:e['off'] + fr * ch * 2]
        check(f'{n}: the cluster runs read the workspace data from the card', raw == data, f'{len(raw)} bytes')
    # Save Project: the project's copy is the whole sample
    saved_pool = [(ent(n)[1], len(ent(n)[0])) for n in range(8) if ent(n)[0]]
    flows.close_menu(s)
    s.run_ms(500)
    flows.open_menu(s)
    flows.enter_item(s, 0, after_ms=600)
    flows.enter_item(s, 2, after_ms=1500)       # File > Save Project (a new project: Auto Name, confirm)
    s.tap(9, after_ms=500)
    s.tap(0, after_ms=20000)
    s.run_ms(3000)
    st = stt()
    e = sent(st, slots[0]) if st and slots else None
    ws = sdcard.read_file(vp.card.path, '/' + e['ws']) if e and e['ws'] else None
    names = sdcard.ls(vp.card.path, '/Projects')
    proj = next((ln.split()[0].rstrip('/') for ln in names.splitlines() if ln.startswith('Project')), None)
    pc = sdcard.read_file(vp.card.path, f'/Projects/{proj}/samples/{e["ws"].split("/")[-1]}') if proj and e else None
    check('Save Project: the project copy = the workspace copy', ws and pc == ws, f'{proj} {len(pc) if pc else None}')
    # File > Open Project, the saved one: its streamed sample loads from the project's folder and stock writes the
    # workspace copy again (cfw_st_wswrite, no import source): still the whole sample, and the runs read it
    ram = vp.profile['cfw_ram']
    patmgr = vp.profile['app'] + boards.of(vp).APP_PATMGR

    def rows():                                      # stock's file list on the question screen (cfw_view.ctx)
        q = vp.r32(ram + 0x08 + 0x10)
        n, arr = (vp.r32(q + 0x38), vp.r32(q + 0x58)) if q else (0, 0)
        names = [bytes(vp.mu.mem_read(vp.r32(arr + 4 * i), 40)).split(b'\0')[0].decode('latin1') for i in range(min(n, 40))]
        return (vp.r32(q + 0x34) if q else 0), names
    flows.close_menu(s)
    s.run_ms(500)
    flows.open_menu(s)
    flows.enter_item(s, 0, after_ms=600)             # File
    flows.enter_item(s, 1, after_ms=1500)            # Open Project: the list starts in /Projects
    cur, names = rows()
    if '/Projects' in names:                         # (at the card's top: into /Projects)
        s.turn(names.index('/Projects') - cur, after_ms=400)
        s.tap(6, after_ms=1500)
        cur, names = rows()
    k = names.index('/' + proj) if proj and '/' + proj in names else None
    vp.w32(vp.r32(patmgr) + 0x18, 7)                 # stock's last file operation (project + 0x18): Open sets 0
    if k is not None:
        s.turn(k - cur, after_ms=400)
        s.tap(9, after_ms=1500)                      # Open (the right soft key)
        s.run_ms(30000)
    st = stt()
    e2 = sent(st, slots[0]) if st and slots else None
    ws2 = sdcard.read_file(vp.card.path, '/' + e2['ws']) if e2 and e2['ws'] else None
    check('Open Project: the saved project opens', k is not None and vp.r32(vp.r32(patmgr) + 0x18) == 0, f'{names} {k}')
    inpool = [(ent(n)[1], len(ent(n)[0])) for n in range(8) if ent(n)[0]]
    check('Open Project: the pool holds the project\'s samples, each once (frames, channels)', inpool == saved_pool,
          f'{inpool} saved {saved_pool}')
    check('Open Project: the workspace copy is still the whole sample (= the project copy)', ws2 and ws2 == pc,
          f'{e2 and e2["ws"]} {len(ws2) if ws2 else None} vs {len(pc) if pc else None}')
    fmt2, data2 = wav_data(ws2) if ws2 else (None, None)
    raw2 = b''.join(vp.card.read(lba, cnt) for lba, cnt in e2['runs'])[e2['off']:e2['off'] + len(data2)] \
        if e2 and data2 and e2['bound'] == 1 else None
    check('Open Project: the cluster runs read the workspace copy', raw2 is not None and raw2 == data2,
          f'bound {e2 and e2["bound"]} {len(raw2) if raw2 else None}')
    # the boot's workspace load: each sample into the slot its name numbers, the pool holding its start. (Its order:
    # stock's listing sorts by number, so a folder written last to first loads in slot order all the same: it never
    # inserts under a loaded sample, the coverage run showed.) Booted from this workspace written last to first.
    ws_files = files_under(vp.card.path, '/workspace')
    numbered = sorted((k for k in ws_files if k.rpartition('/')[2][:3].isdigit()), reverse=True)
    staged = {k: ws_files[k] for k in ws_files if k not in numbered}
    staged.update({k: ws_files[k] for k in numbered})               # (written last to first: the directory lists them so)
    staged.update({f'/Samples/{n}': src[n] for n in WAVS})      # (for the hole's import below)
    want = {int(k.rpartition('/')[2][:3]): wav_data(ws_files[k]) for k in numbered}
    import stage
    rw = os.path.join(work, 'rev')
    os.makedirs(rw, exist_ok=True)
    os.environ['VPLAY_DIR'] = rw
    rsnap = os.path.join(rw, 'rev.snap')
    stage.stage(a.ppf, None, rsnap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=staged)
    d = Device(a.ppf, rsnap)
    s, vp = d.s, d.vp
    s.run_ms(3000)
    p = vp.r32(vp.r32(vp.profile['app'] + boards.of(vp).APP_PATMGR) + 0x418)
    pool[:] = [p]
    st = stt()
    rows, good = [], True
    for n, (fmt, data) in sorted(want.items()):
        ch = fmt[1] if fmt else 0
        fr = len(data) // (2 * ch) if data else 0
        ptrs, frames = ent(n)
        e = sent(st, n) if st else None
        start = b''.join(b''.join(bytes(vp.mu.mem_read(ptrs[c] + 2 * f, 2)) for c in range(len(ptrs))) for f in range(64)) \
            if len(ptrs) == ch else b''
        ok = frames == fr and len(ptrs) == ch and e is not None and e['full'] == fr and e['res'] == min(fr, RES) and \
            start == data[:64 * ch * 2]
        good = good and ok
        rows.append((n, frames, len(ptrs), e and (e['full'], e['res'], e['bound']), ok))
    used = vp.r32(p + 0x14) - vp.r32(p + 0xc)
    check('workspace written last to first: every sample in its slot, whole length, its start, streamed',
          numbered and good and st is not None, f'{numbered} {rows}')
    check('... and the pool holds only their starts', used == sum(RES * len(ent(n)[0]) * 2 for n in want),
          f'{used} vs {sum(RES * len(ent(n)[0]) * 2 for n in want)}')
    # a hole: stock imports into the first empty slot (0x600ccea0), so after a sample with others above it is deleted
    # the next import goes in under a loaded one: stock reads the new file's header (cfw_st_hdr: a streamed sample's
    # start, not its whole length) and moves the ones above up by that. Slot 0 deleted (through stock's delete path,
    # cfw_st_delete) on the device booted from the workspace, a WAV imported: into slot 0.
    hdr = []
    vp.hook_addr(link_symbol(a.ppf, 'cfw_st_hdr') & ~1, lambda *_: hdr.append(1))
    p = vp.r32(vp.r32(vp.profile['app'] + boards.of(vp).APP_PATMGR) + 0x418)
    pool[:] = [p]

    def head(k):                                     # slot k's first 64 frames, every channel
        ptrs, _ = ent(k)
        return b''.join(bytes(vp.mu.mem_read(c, 128)) for c in ptrs)
    up = next((k for k in range(1, 256) if ent(k)[0]), None)
    up_before = (ent(up)[1], head(up)) if up else None
    vp.call_fn(link_symbol(a.ppf, 'cfw_st_delete'), p, 0)
    s.run_ms(500)
    gone = not ent(0)[0]
    flows.load_samples(s, [0], settle_ms=15000)      # a WAV from /Samples (which one: by its length)
    s.run_ms(3000)
    n0 = next((n for n in WAVS if int(44100 * WAVS[n][2]) == ent(0)[1]), sorted(WAVS)[0])
    ch0, fr0 = min(WAVS[n0][0], maxch), int(44100 * WAVS[n0][2])
    st = stt()
    e0 = sent(st, 0) if st else None
    check('a hole: the import goes into it, under a loaded sample (stock reads its header: cfw_st_hdr)',
          gone and len(hdr) > 0 and ent(0)[1] == fr0 and len(ent(0)[0]) == ch0, f'{gone} {len(hdr)} {ent(0)[1]} {fr0}')
    check('... it streams (its start in the pool), the sample above it unchanged',
          e0 is not None and e0['full'] == fr0 and e0['res'] == RES and up_before == (ent(up)[1], head(up)),
          f'{e0 and (e0["full"], e0["res"])} {up}')
    used = vp.r32(p + 0x14) - vp.r32(p + 0xc)
    check('... the pool holds only the starts', used == sum(RES * len(ent(k)[0]) * 2 for k in range(256) if ent(k)[0]), str(used))
    # a short sample's slot taken by a streamed one at the same address, from /Samples/my_workspace (replaced())
    sw = os.path.join(work, 'swap')
    os.makedirs(sw, exist_ok=True)
    os.environ['VPLAY_DIR'] = sw
    lw = mono(4.0, 220, ramp=True)
    files = {'/Samples/c_short.wav': mono(0.5, 330), '/Samples/my_workspace/long.wav': lw}
    ssnap = os.path.join(sw, 'swap.snap')
    stage.stage(a.ppf, None, ssnap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files)
    replaced(a.ppf, ssnap, lw, check)
    fragmented(a.ppf, work, check)                   # a fragmented workspace copy; a voice past the pool's end
    print(f'{sum(results)}/{len(results)} passed')
    sys.exit(0 if results and all(results) else 1)


if __name__ == '__main__':
    main()
