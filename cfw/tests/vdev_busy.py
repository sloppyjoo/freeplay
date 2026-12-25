#!/usr/bin/env python3
"""The screen while there is little time left for the main loop (a busy pattern, USB audio, a slow card: r/Polyend videos,
2026-12-25: the pads and the playhead went on, the screen stood still until Stop). Stock commits its redraws every 34 ms
while playing and each commit moved the mark the frame waits for, so a queue drained slower than that never made a
frame (chrome.c sync_commit). The virtual device's main loop is slowed down step by step, a pattern playing:
  * the home screen: frames keep coming, the longest gap within what drawing the whole queue once takes;
  * a knob turned all the time: the same;
  * the knob / key scanner: read again at the end of a slow pass (chrome.c cfw_catch_up), so no press is missed for want of
    passes (the events themselves are injected after it here);
  * after Stop, the full speed back: the display queue empty, nothing held (no commit lost or left waiting).
usage: vdev_busy.py <patched.ppf> [-v]   (exit status 0 = all pass)
"""
import argparse
import collections
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
import boards  # noqa: E402
import flows  # noqa: E402
import hle  # noqa: E402
import unicorn.arm_const as A  # noqa: E402
from vdev_slice import Device, boot_snapshot  # noqa: E402

BTN_PLAY = 8
SPEEDS = (100_000, 10_000, 6_000, 4_000)  # instructions a ms: as every suite, then a tenth of it and less
GAP_MS = {100_000: 120, 10_000: 500, 6_000: 800, 4_000: 1200}
RUN_MS = 4000


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('-v', action='store_true')
    a = ap.parse_args()
    work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    os.makedirs(work, exist_ok=True)
    snap = os.path.join(work, os.path.basename(a.ppf) + '.boot.snap')
    if not os.path.exists(snap):
        boot_snapshot(a.ppf, snap)
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and (a.v or not ok) else ''), flush=True)

    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    cls = type(vp)
    s.run_ms(300)
    flows.load_samples(s, [0, 1])
    for t in range(8):
        for c in range(0, 16, 4):
            s.pad(t, c, hold_ms=30, after_ms=60)
    hle.enable_audio(vp)
    swaps = []
    vp.eve.on_swap = getattr(vp.eve, 'on_swap', []) + [lambda e: swaps.append(vp.ms)]

    def run(ms):  # (s.run_ms stops on a chunk of the usual speed)
        t = vp.ms + ms
        vp.run(10 ** 12, chunk=max(cls.INSNS_PER_MS // 4, 50),
               on_chunk=lambda v: setattr(v, 'stopped', '_ok') if v.ms >= t else None)
        if vp.stopped == '_ok':
            vp.stopped = None
        if vp.stopped:
            raise RuntimeError(vp.stopped)

    def speed(n):
        cls.INSNS_PER_MS, cls.CYCLES_PER_INSN = n, 600_000 // n
        vp._chunk_acc = 0
        run(300)

    def gap(ms, knob=None):
        t0 = vp.ms
        swaps.clear()
        while vp.ms < t0 + ms:
            if knob is not None:
                vp.inputs.knob(knob, 1 if (vp.ms - t0) // 600 % 2 == 0 else -1)
            run(40)
        ts = [t0] + [x for x in swaps if x > t0] + [vp.ms]
        return max(b - a for a, b in zip(ts, ts[1:])), len(ts) - 2

    B, disp, scans = boards.of(vp), [0], collections.Counter()
    try:
        vp.hook_addr(B.code('fw_disp_step'), lambda *_: disp.__setitem__(0, vp.mu.reg_read(A.UC_ARM_REG_R0)))
        vp.hook_addr(B.code('fw_in_scan'), lambda *_: scans.update([vp.mu.reg_read(A.UC_ARM_REG_LR)]))
    except KeyError:  # (an image before 1.0.3's symbols)
        pass
    s.tap(BTN_PLAY, hold_ms=40, after_ms=500)
    stock = scans.most_common(1)[0][0] if scans else 0  # (the main loop's own call)
    for n in SPEEDS:
        speed(n)
        scans.clear()
        g, k = gap(RUN_MS)
        own = sum(scans.values()) - scans[stock]
        if n == SPEEDS[-1]:
            check(f'{n // 1000}k: the scanner read again after each pass', own >= scans[stock] > 0, f'{scans[stock]} by stock, {own} more')
        check(f'home, playing, {n // 1000}k instructions a ms: frames keep coming', g <= GAP_MS[n], f'longest gap {g} ms, {k} frames in {RUN_MS} ms')
        vp.inputs.touch(5, 0)
        g, k = gap(RUN_MS, 5)
        vp.inputs.touch(5, 1)
        check(f'a knob turned, {n // 1000}k: frames keep coming', g <= GAP_MS[n], f'longest gap {g} ms, {k} frames in {RUN_MS} ms')
        speed(SPEEDS[0])
        s.tap(7, after_ms=300)  # Back
    s.tap(BTN_PLAY, hold_ms=40, after_ms=1500)
    d = disp[0]
    q = [vp.r32(d + 0x20), vp.r32(d + 0x24), vp.r32(d + 0x14) >> 8 & 0xff] if d else None  # head, tail, hold
    check('after Stop: the queue drained, no frame held', q and q[0] == q[1] and not q[2], f'{q}')
    print(f'{sum(results)}/{len(results)} passed')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
