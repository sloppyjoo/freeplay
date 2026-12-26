#!/usr/bin/env python3
"""Seeded random input (docs/DEBUG_PLAN.md step 5) on the virtual Play+ / Play RT / K66, real firmware end to end.

Boots with WAVs on the card, loads two of them into the pool, then runs --steps random actions from the seed: key
taps (with and without Shift, every key id), pad taps and holds (a knob turned while held), knob turns and touches,
encoder turns and clicks, play / stop, idle stretches. After every action:
  * the firmware still runs: no emulator stop (bad memory access, undefined instruction), FreePlay's fault handler
    (cfw_fault) never entered, no reboot (the display start-up, cfw_boot_display, not run again);
  * the main loop still passes (cfw_app_update) within every second of device time;
  * every display list fits the display chip's 8 KB;
  * stock's heap never runs out (fw_alloc_failed, Play+ / RT).
A failure names its step; the same seed with --until N stops just before it (screenshots in --out).

usage: vdev_stress.py <patched.ppf> [--seed N] [--steps N] [--until N [--save SNAP]] [--out DIR]   (exit status 0 =
all pass; --save: a snapshot before step --until, the card beside it as SNAP.sd.img, to look at a failure from there)
"""
import argparse
import os
import random
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, '..', 'vdev')]
from vdev_slice import Device  # noqa: E402
from vdev_sliceview import BOOT_MS, WAVES, make_wavs  # noqa: E402

KEYS = list(range(12))                # every key id the listener takes (layout.h: 0 top .. 11 View)
BTN_SHIFT, BTN_PLAY, BTN_BACK = 10, 8, 7
DL_MAX = 8192                         # the display chip's display list (FT81x RAM_DL)
RAM_DL_LAST = DL_MAX - 4
HANG_MS = 1000                        # the main loop passes at least once in this much device time


def symbols(ppf, prof=''):
    """the running board's link map (the universal Play image has two)"""
    d, sym = os.path.dirname(os.path.abspath(ppf)), {}
    for n in ('link.map', 'link_k66.map' if prof.endswith('k66') else 'link_rt1062.map'):
        if os.path.exists(os.path.join(d, n)):
            for ln in open(os.path.join(d, n)):
                p = ln.split()
                if len(p) == 2 and p[0].startswith('0x'):
                    sym.setdefault(p[1], int(p[0], 16))
            break
    return sym


def actions(rng):
    """the next action: (name, args); weights favour the pads and knobs, the device's main surfaces"""
    r = rng.random()
    if r < 0.22:
        return 'pad', (rng.randrange(8), rng.randrange(20), rng.choice((30, 60, 120, 400)))
    if r < 0.34:
        return 'pad_knob', (rng.randrange(8), rng.randrange(16), rng.randrange(11), rng.randint(-24, 24))
    if r < 0.50:
        return 'knob', (rng.randrange(11), rng.randint(-30, 30))
    if r < 0.56:
        return 'touch', (rng.randrange(11),)
    if r < 0.68:
        return 'encoder', (rng.randint(-6, 6) or 1,)
    if r < 0.80:
        return 'key', (rng.choice(KEYS), rng.choice((40, 80, 600)))
    if r < 0.88:
        return 'shift_key', (rng.choice(KEYS),)
    if r < 0.93:
        return 'shift_pad', (rng.randrange(8), rng.randrange(20))
    if r < 0.96:
        return 'play', ()
    return 'idle', (rng.choice((200, 700, 2000)),)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--steps', type=int, default=400)
    ap.add_argument('--until', type=int, default=None)
    ap.add_argument('--out')
    ap.add_argument('--perf', action='store_true')    # the longest main-loop pass per screen (cycle vdev: vp.cyc)
    ap.add_argument('--prof', type=int)              # sample the PC every 1 ms during this step (where a slow pass goes)
    ap.add_argument('--save')                        # with --until: a snapshot there (and the card: <save>.sd.img)
    a = ap.parse_args()
    work = os.path.join(os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid()))), 'stress')
    os.makedirs(work, exist_ok=True)
    os.environ['VPLAY_DIR'] = work
    wavdir = os.path.join(work, 'wavs')
    if not all(os.path.exists(os.path.join(wavdir, n)) for n in WAVES):
        make_wavs(wavdir)
    snap = os.path.join(work, os.path.basename(a.ppf) + '.wav.boot.snap')
    if not os.path.exists(snap):
        import stage
        files = {f'/Samples/{n}': open(os.path.join(wavdir, n), 'rb').read() for n in WAVES}
        stage.stage(a.ppf, None, snap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files)
    out = a.out or os.path.join(work, 'shots')
    os.makedirs(out, exist_ok=True)

    import flows
    import hle
    import shutil
    card, boot_card = os.path.join(work, 'sd.img'), snap + '.sd.img'   # (each run from the card as it booted: a
    if not os.path.exists(boot_card):                                  # seed replays the same)
        shutil.copy(card, boot_card)
    shutil.copy(boot_card, card)
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    sym = symbols(a.ppf, vp.profile['name'])
    seen = {'loop': 0, 'fault': 0, 'boot': 0}
    for name, key in (('cfw_app_update', 'loop'), ('cfw_fault', 'fault'), ('cfw_boot_display', 'boot')):
        if name in sym:
            vp.hook_addr(sym[name] & ~1, lambda *_, k=key: seen.__setitem__(k, seen[k] + 1))
    perf, step, prof, cur = {}, [0], {}, []
    from unicorn.arm_const import UC_ARM_REG_PC                             # --perf: wmode -> [longest pass (cycles), its step, passes, cycles]
    if a.perf and 'cfw_app_update' in sym and hasattr(vp, 'cyc'):
        wm_at, last = vp.profile['cfw_ram'] + 0x08 + 0x29, [None]   # (cfw_ram.view.wmode, as vdev_browser reads it)

        def pass_(*_):                               # (one hook an address: this one counts the passes too)
            seen['loop'] += 1
            c = vp.cyc
            if last[0] is not None:
                w = vp.mu.mem_read(wm_at, 1)[0]
                e = perf.setdefault(w, [0, 0, 0, 0])
                d = c - last[0]
                if d > 20 * vp.clock()[0]:
                    for pc in cur:
                        prof[pc] = prof.get(pc, 0) + 1
                cur.clear()
                if d > e[0]:
                    e[0], e[1] = d, step[0]
                e[2] += 1
                e[3] += d
            last[0] = c
        vp.hook_addr(sym['cfw_app_update'] & ~1, pass_)
    missing = [n for n in ('cfw_app_update', 'cfw_fault') if n not in sym]
    import boards
    try:                                             # stock's allocation came back empty (Play+ / RT; it then stops)
        vp.hook_addr(boards.of(vp).sym('fw_alloc_failed'), lambda *_: seen.__setitem__('oom', seen.get('oom', 0) + 1))
    except (KeyError, AttributeError, TypeError):
        pass
    e, frame = vp.eve, {'max': 0, 'last': 0, 'full': False, 'over': 0}
    append = e.dl_append

    def dl_append(word):                         # the chip's list pointer: its peak, and a wrap past 8 KB (the vdev
        p = e.dl_ptr                             # wraps silently; the chip faults)
        if p != frame['last']:                   # (moved by another hand: a new list, CMD_DLSTART)
            frame['full'] = False
        if p == 0 and frame['full']:
            frame['over'] += 1
        append(word)
        frame['full'] = p == RAM_DL_LAST
        frame['last'] = e.dl_ptr
        frame['max'] = max(frame['max'], p + 4)
    e.dl_append = dl_append
    hle.enable_audio(vp)
    s.run_ms(300)
    flows.load_samples(s, [0, 1])                    # two samples in the pool: the sample tracks have something to play
    log, err = [], None
    dl_max = frame['max'] = 0
    rng = random.Random(a.seed)
    shift = [False]

    def run(ms):                                     # device time in slices: the main loop watched in each
        nonlocal dl_max
        left = ms
        while left > 0:
            k = 1 if a.prof is not None and step[0] == a.prof else min(left, 250)
            if k == 1:                               # (this pass's samples; kept in prof if the pass runs > 20 ms)
                cur.append(vp.mu.reg_read(UC_ARM_REG_PC) & ~0xf)
            t0, l0 = vp.ms, seen['loop']
            s.run_ms(k)
            left -= k
            dl_max = frame['max'] if not frame['over'] else DL_MAX + 4 * frame['over']
            if 'cfw_app_update' in sym and seen['loop'] == l0:   # (adds up over short actions; no map: not watched)
                run.still = getattr(run, 'still', 0) + (vp.ms - t0)
                if run.still >= HANG_MS:
                    raise RuntimeError(f'main loop stopped ({run.still} ms without a pass)')
            else:
                run.still = 0

    def do(name, args):
        inp = vp.inputs
        if name == 'pad':
            r, c, ms = args
            inp.pad(r, c, 0), run(ms), inp.pad(r, c, 1), run(80)
        elif name == 'pad_knob':
            r, c, k, dlt = args
            inp.pad(r, c, 0), run(60), inp.knob(k, dlt), run(150), inp.pad(r, c, 1), run(80)
        elif name == 'knob':
            inp.knob(*args), run(120)
        elif name == 'touch':
            inp.touch(args[0], 0), run(100), inp.touch(args[0], 1), run(150)
        elif name == 'encoder':
            inp.encoder(args[0]), run(120)
        elif name == 'key':
            k, ms = args
            inp.button(k, 0), run(ms), inp.button(k, 1), run(150)
        elif name == 'shift_key':
            inp.button(BTN_SHIFT, 0), run(60), inp.button(args[0], 0), run(60), inp.button(args[0], 1), run(40)
            inp.button(BTN_SHIFT, 1), run(150)
        elif name == 'shift_pad':
            inp.button(BTN_SHIFT, 0), run(60), inp.pad(*args, 0), run(60), inp.pad(*args, 1), run(40)
            inp.button(BTN_SHIFT, 1), run(150)
        elif name == 'play':
            inp.button(BTN_PLAY, 0), run(40), inp.button(BTN_PLAY, 1), run(300)
        else:
            run(args[0])

    boots0, t0 = seen['boot'], vp.ms
    n = 0
    for n in range(a.steps):
        act = actions(rng)
        if a.until is not None and n >= a.until:
            break
        log.append((n, vp.ms) + act)
        step[0] = n
        try:
            do(*act)
        except RuntimeError as e:
            err = f'step {n} {act}: {e}'
            break
        if seen['fault']:
            err = f'step {n} {act}: FreePlay\'s fault handler entered'
            break
        if seen.get('oom'):
            err = f'step {n} {act}: stock\'s heap ran out (fw_alloc_failed)'
            break
        if seen['boot'] != boots0:
            err = f'step {n} {act}: the device started again (display start-up)'
            break
        if dl_max > DL_MAX:
            err = f'step {n} {act}: a display list of {dl_max} bytes (> {DL_MAX})'
            break
    if a.save and a.until is not None and not err:
        s.save(a.save)
        shutil.copy(os.path.join(work, 'sd.img'), a.save + '.sd.img')
        print(f'saved {a.save} (+ .sd.img) before step {a.until}')
    try:
        s.shot(os.path.join(out, f'stress_{a.seed}_end.png'))
    except Exception:  # noqa: BLE001 (a stopped device draws nothing more)
        pass
    secs = (vp.ms - t0) / 1000
    print(f'seed {a.seed}: {len(log)} steps, {secs:.0f} s device time, {seen["loop"]} main-loop passes, '
          f'largest display list {dl_max} bytes' + (f'; no {", ".join(missing)} in the map' if missing else ''))
    for pc, c in sorted(prof.items(), key=lambda x: -x[1])[:25]:
        print(f'prof {pc:#010x} {c}' + ''.join(f' {nm}' for nm, v in sym.items() if v & ~0xf == pc)[:60])
    if perf:                                         # (cycles per ms: vp.clock()[0])
        k = vp.clock()[0]
        for w, (mx, st, cnt, tot) in sorted(perf.items(), key=lambda x: -x[1][0])[:12]:
            print(f'perf wmode {w}: longest pass {mx / k:.2f} ms (step {st}), mean {tot / cnt / k:.3f} ms over {cnt}')
    if err:
        print(f'FAIL {err}')
        for row in log[-12:]:
            print('   ', row)
        print(f'replay: --seed {a.seed} --until {log[-1][0]}')
    else:
        print('PASS no fault, no hang, no reboot, display lists in budget')
    print(f'{0 if err else 1}/1 passed')
    return 1 if err else 0


if __name__ == '__main__':
    sys.exit(main())
