#!/usr/bin/env python3
"""The Slicer (slicer.c, redesign 2026-12-05) on the virtual Play+ / Play RT / K66, driven as a user would: a track is
One Shot or Slice (Start / End page, Shift + top = ENGINE, the encoder picks); a Slice track keeps its own cut list and
the sequence only changes when PLACE writes the slices to steps.
  1. a Slice track without a sample says so; on SLICES the encoder click is stock's Menu,
  2. ENGINE: Shift shows ENGINE / END; Slice changes nothing in the sequence; the Slicer (SLICES / CUT, the four boxes),
     16 equal slices,
  3. the pads are the slices (selected white, past the count dark); the encoder sets the count; a pad selects its slice
     and plays it on the track's voice, its playhead moving on the waveform,
  4. CUT: the encoder / knob 7 move the selected slice's start, snapped to a zero crossing, the trigs untouched;
     Shift + encoder zooms,
  5. click splits the slice, Shift + click removes its cut; Shift + click on SLICES: 16 again,
  6. PLACE: the ghost on the pads, the trigs untouched until the click; Back cancels; the click writes them, one undo
     step,
  7. after placing, a cut move updates only the trigs playing the two slices it joins,
  8. held trigs (held before the page came up): the encoder gives them the next slice,
  9. One Shot and back: the trigs play the whole sample, the cut list stays,
 10. the cut list is saved (the workspace copy),
 11. an older file's Slice track (no cut list, its count / layout bytes): its trigs' slices are taken over,
 12. a 64-step track, 64 slices placed one per step: every box and every tile drawn; as One Shot, the Start / End
     page's 64 slice starts with every box,
 13. playing, each trig ending half way (a gap before the next step): the Slicer lights the slice playing and its pad
     is white, both held through the gaps; the home's chip names it all along, its picture not drawn again each step;
     Stop lets it go.
usage: vdev_slicer.py <patched.ppf> [--out DIR]   (exit status 0 = all pass)
"""
import argparse
import os
import struct
import sys
import wave

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
from vdev_slice import Device  # noqa: E402
from vdev_sliceview import BOOT_MS, WAVES, link_symbol, make_wavs  # noqa: E402

BTN_TOP, BTN_BOT, BTN_CLICK, BTN_BACK, BTN_PLAY, BTN_SHIFT = 0, 3, 6, 7, 8, 10
SE_WX0, SE_WX1, SE_WY0 = 30, 310, 43                   # the waveform's box (ui.h SE_WX0 / SE_WX1 / SE_WY0)
SE_KNOB, MAX = 7, 32767
TRIGS = [0, 4, 8, 12]
O_LPS, O_LPE, O_LPON, O_CUT = 500, 516, 532, 1344     # struct mod_save (slice.h)
PLUS = 'playplus' in os.environ.get('VPLAY_PROFILE', 'playplus-1.3.0')
RD_START, RD_END, RD_ACTIVE = (0x2c, 0x30, 0x18) if PLUS else (0x28, 0x2c, 0x18)   # the sample reader (target.h)
SNAP_POS = 2048 * MAX // 88200 + 2                    # slicer.c SNAP frames, in positions of the 2 s sample


def equal(n):
    return [(2 * k * MAX + n) // (2 * n) for k in range(1, n)]


def edges(cl, k):
    return (cl[k - 1] if k else 0, cl[k] if k < len(cl) else MAX)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--out', default=None)
    a = ap.parse_args()
    work = os.path.join(os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid()))), 'slicer')
    os.makedirs(work, exist_ok=True)
    os.environ['VPLAY_DIR'] = work
    wavdir = os.path.join(work, 'wavs')
    if not all(os.path.exists(os.path.join(wavdir, n)) for n in WAVES):
        make_wavs(wavdir)
    snap = os.path.join(work, os.path.basename(a.ppf) + '.wavfonts.boot.snap')
    if not os.path.exists(snap):
        import stage
        print('booting with WAVs on the card (one-off) ...', flush=True)
        files = {f'/Samples/{n}': open(os.path.join(wavdir, n), 'rb').read() for n in WAVES}
        stage.stage(a.ppf, None, snap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files)
    out = a.out or os.path.join(work, 'shots')
    os.makedirs(out, exist_ok=True)
    with wave.open(os.path.join(wavdir, WAVES[0])) as w:        # break120.wav: its first channel, for the zero crossings
        nch, frames = w.getnchannels(), w.getnframes()
        x = struct.unpack(f'<{frames * nch}h', w.readframes(frames))[::nch]
    sym_save, sym_rd = link_symbol(a.ppf, 'cfw_mod_save_data'), link_symbol(a.ppf, 'cfw_mod_reader')
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''))

    import flows
    import viewer

    def fresh():
        d = Device(a.ppf, snap)
        d.s.run_ms(200)
        return d

    def shift(d, on):
        d.vp.inputs.button(BTN_SHIFT, 0 if on else 1)
        d.s.run_ms(80)

    def frame_texts(d):
        """the newest drawing's texts (the view only draws again when something changes)"""
        last, seg = [], []
        for n, a_ in d.vp.eve.cmd_log:
            if 'DLSTART' in n:
                if seg:
                    last, seg = seg, []
            elif n == 'TEXT' and len(a_) > 2:
                seg.append(a_[2])
        return seg or last

    def page(d, knob, ms=400):
        d.s.touch(knob)
        d.s.run_ms(ms)
        return frame_texts(d)

    def texts(d, ms=300):
        d.s.run_ms(ms)
        return frame_texts(d)

    def engine(d, way):
        """Start / End page: Shift + top key (ENGINE latched), the encoder (+1 Slice, -1 One Shot), Shift up, Back lets go"""
        page(d, SE_KNOB)
        shift(d, True)
        d.s.tap(BTN_TOP, after_ms=300)
        d.s.turn(way, after_ms=300)
        shift(d, False)
        d.s.tap(BTN_BACK, after_ms=300)

    def shift_tap(d, btn):
        shift(d, True)
        d.s.tap(btn, after_ms=400)
        shift(d, False)
        d.s.run_ms(200)

    def on_steps(d, t=0, n=16):
        return [i for i in range(n) if d.is_on(t, i)]

    def se(d, steps, t=0):
        return [(d.param(t, i, 10), d.param(t, i, 11)) for i in steps]

    def cutlist(d, t=0):
        p = d.vp.call_fn(sym_save) + O_CUT + 128 * t
        n = struct.unpack('<H', d.vp.mu.mem_read(p, 2))[0]
        return list(struct.unpack(f'<{n - 1}H', d.vp.mu.mem_read(p + 2, 2 * (n - 1)))) if n > 1 else []

    def pads(d, n=16, row=0):
        lv = viewer.leds(d.vp)
        return [lv[row * 20 + c] for c in range(n)]

    def lit(c):
        return sum(c) > 0

    def white(c):
        return min(c) > 0 and max(c) - min(c) <= max(c) // 8

    def crossing(q):
        f = int(q * frames / MAX)
        return any((x[i - 1] < 0) != (x[i] < 0) for i in range(max(f - 1, 1), f + 2))

    # --- 1. a Slice track without a sample ------------------------------------------------------
    d = fresh()
    s = d.s
    engine(d, 1)
    t = page(d, SE_KNOB)
    check('a Slice track without a sample says so', 'No sample on this track' in t and 'Place a trig to give it one' in t,
          str(t[-6:]))
    was = d.menu_is_open()
    s.tap(BTN_CLICK, after_ms=500)
    check("SLICES: the encoder click is stock's (the Menu opens)", not was and d.menu_is_open(), f'{was} {d.menu_is_open()}')

    # --- 2. ENGINE: Slice changes nothing in the sequence -----------------------------------------
    d = fresh()
    s, vp = d.s, d.vp
    flows.load_samples(s, [0])                       # break120.wav, 2.00 s, in the pool
    for c in TRIGS:
        s.pad(0, c, hold_ms=40, after_ms=60)         # four trigs on track 1
    before = se(d, TRIGS)
    page(d, SE_KNOB)
    check('Start / End page: tiles START / END', d.tiles() == ['START', 'END'], str(d.tiles()))
    shift(d, True)
    s.run_ms(300)
    check('Shift: tiles ENGINE / END', d.tiles() == ['ENGINE', 'END'], str(d.tiles()))
    s.tap(BTN_TOP, after_ms=300)
    s.turn(1, after_ms=300)
    shift(d, False)
    latched = d.tiles() == ['ENGINE', 'PLACE']        # (the control rules, 2026-12-07: ENGINE stays latched)
    s.tap(BTN_BACK, after_ms=300)                    # Back lets go
    t = texts(d)
    check('ENGINE latched after Shift is let go; Back lets go', latched, str(d.tiles()))
    check('Shift + top, encoder: Slice; the trigs untouched', on_steps(d) == TRIGS and se(d, TRIGS) == before,
          f'{on_steps(d)} {se(d, TRIGS)} vs {before}')
    check('the Slicer: tiles SLICES / CUT', d.tiles() == ['SLICES', 'CUT'], str(d.tiles()))
    check('boxes SLICES / CUT / ENGINE / PLACE, 16 slices, none placed',
          all(w in t for w in ('SLICES', 'CUT', 'ENGINE', 'PLACE', '16', '0/16')), str(t[-12:]))
    check('the cut list: 16 equal slices', cutlist(d) == equal(16), str(cutlist(d)))
    s.shot(os.path.join(out, 'slicer_2_slice.png'))
    s.turn(4, after_ms=400)                          # 16 -> 24 -> 32 -> 48 -> 64: the busiest picture
    t = texts(d)
    check('64 slices: every box still drawn (the display-list budget)',
          cutlist(d) == equal(64) and all(w in t for w in ('SLICES', 'CUT', 'ENGINE', 'PLACE', '64', '0/64')), str(t[-12:]))
    s.shot(os.path.join(out, 'slicer_2b_64.png'))
    s.turn(-4, after_ms=400)

    # --- 3. the pads, the count, audition ----------------------------------------------------------
    p = pads(d)
    check('pads: one per slice, the selected (1) white', all(lit(c) for c in p) and white(p[0]) and not white(p[1]),
          str(p[:3]))
    check('pads: the rows below dark', not any(lit(c) for c in pads(d, row=1)), str(pads(d, row=1)[:3]))
    s.turn(-2, after_ms=400)
    p = pads(d)
    check('encoder -2: 8 equal slices (16 -> 12 -> 8), pads 1-8 lit, 9-16 dark, the trigs untouched',
          cutlist(d) == equal(8) and all(lit(c) for c in p[:8]) and not any(lit(c) for c in p[8:]) and se(d, TRIGS) == before,
          f'{cutlist(d)} {[lit(c) for c in p]}')
    import hle
    hle.enable_audio(vp)                             # (the voices run on the audio clock)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=300)        # (the track's voice plays the sample once)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=2300)
    s.pad(0, 3, hold_ms=40, after_ms=40)
    rd = vp.call_fn(sym_rd, 0)
    a3, b3 = edges(equal(8), 3)
    got = (vp.r32(rd + RD_START), vp.r32(rd + RD_END), vp.mu.mem_read(rd + RD_ACTIVE, 1)[0]) if rd else None
    check('pad 4: the voice plays slice 4', got and abs(got[0] - a3 * frames // MAX) <= 1 and abs(got[1] - b3 * frames // MAX) <= 1
          and got[2] == 1, f'{got} vs {a3 * frames // MAX} {b3 * frames // MAX}')
    from vdev_mod import amber_x                     # (the voice's playhead: the playhead layer over the kept picture)
    s.run_ms(40)
    ax = amber_x(vp.eve.last_dl or b'')
    s.run_ms(80)
    ax2 = amber_x(vp.eve.last_dl or b'')
    check('the playhead shows in slice 4 and moves', len(ax) == 1 and len(ax2) == 1 and ax2[0] > ax[0], f'{ax} {ax2}')
    s.run_ms(180)
    p = pads(d)
    check('pad 4 selected: white', white(p[3]) and not white(p[0]), str(p[:5]))
    s.shot(os.path.join(out, 'slicer_3_pads.png'))

    # --- 4. CUT ------------------------------------------------------------------------------------
    s.tap(BTN_BOT, after_ms=400)
    check('bottom key: CUT (tiles stay SLICES / CUT)', d.tiles() == ['SLICES', 'CUT'], str(d.tiles()))
    cl0 = cutlist(d)
    s.turn(4, after_ms=400)
    cl = cutlist(d)
    o, q = cl0[2], cl[2]
    check('encoder +4: slice 4\'s start moves (4 x 257), snapped to a zero crossing, slice 3\'s end with it',
          q != o and abs(q - (o + 4 * 257)) <= SNAP_POS and crossing(q) and cl[:2] == cl0[:2] and cl[3:] == cl0[3:],
          f'{o} -> {q} (raw {o + 4 * 257}) crossing {crossing(q)}')
    check('the trigs untouched (not placed yet)', se(d, TRIGS) == before, str(se(d, TRIGS)))
    s.knob(SE_KNOB, -2, after_ms=400)
    q2 = cutlist(d)[2]
    check('knob 7 -2: back down, snapped', q2 < q and crossing(q2), f'{q} -> {q2}')
    ram = vp.profile['cfw_ram']
    zoom = lambda: vp.mu.mem_read(vp.r32(ram + 0x20) + 8, 1)[0]      # cfw_ram.view.pts -> struct cfw_pts .zoom  # noqa: E731
    shift(d, True)
    s.turn(1, after_ms=400)
    z1 = zoom()
    s.turn(-1, after_ms=400)
    shift(d, False)
    check('Shift + encoder zooms in and out, the cuts stay', z1 > 0 and zoom() == 0 and cutlist(d)[2] == q2,
          f'zoom {z1} -> {zoom()}')
    s.shot(os.path.join(out, 'slicer_4_cut.png'))

    # --- 5. split / remove ---------------------------------------------------------------------------
    cl0 = cutlist(d)
    s.tap(BTN_CLICK, after_ms=500)
    cl = cutlist(d)
    check('click: slice 4 split in two (9 slices, the new cut between, snapped)',
          len(cl) == 8 and cl[:3] == cl0[:3] and cl[4:] == cl0[3:] and cl0[2] < cl[3] < cl0[3] and crossing(cl[3]),
          f'{cl0} -> {cl}')
    cl1 = cl
    shift_tap(d, BTN_CLICK)
    cl = cutlist(d)
    check('Shift + click: slice 4\'s start cut removed (slices 3 and 4 one: 8 slices)', cl == cl1[:2] + cl1[3:],
          f'{cl1} -> {cl}')
    s.tap(BTN_TOP, after_ms=300)
    shift_tap(d, BTN_CLICK)
    check('SLICES, Shift + click: 16 equal again', cutlist(d) == equal(16), str(cutlist(d)))
    s.turn(-2, after_ms=400)
    check('and 8', cutlist(d) == equal(8), str(cutlist(d)))
    s.turn(-4, after_ms=400)                         # 8 -> 6 -> 4 -> 3 -> 2
    s.tap(BTN_BOT, after_ms=300)
    shift_tap(d, BTN_CLICK)                          # its one cut removed: one slice
    s.tap(BTN_TOP, after_ms=300)
    c1 = cutlist(d)
    s.turn(-1, after_ms=400)
    check('one slice, SLICES turned down: still one (review 2026-12-11: it went up to 2)', c1 == [] and cutlist(d) == [],
          f'{c1} -> {cutlist(d)}')
    shift_tap(d, BTN_CLICK)
    s.turn(-2, after_ms=400)                         # (16 -> 8 again, as before)

    # --- 6. PLACE ------------------------------------------------------------------------------------
    shift_tap(d, BTN_BOT)
    t = texts(d)
    p = pads(d)
    check('Shift + bottom: PLACE open (tile PLACE), onto my trigs: the ghost on pads 1 / 5 / 9 / 13, the trigs untouched',
          d.tiles() == ['PLACE'] and 'On my trigs' in t and [lit(c) for c in p] == [i in TRIGS for i in range(16)]
          and se(d, TRIGS) == before, f'{d.tiles()} {[lit(c) for c in p]}')
    s.turn(2, after_ms=400)
    t = texts(d)
    p = pads(d)
    check('encoder +2: One per step: steps 1-8 lit, the trigs on 9 / 13 dim (they would go)',
          'One per step' in t and all(lit(c) for c in p[:8]) and lit(p[8]) and lit(p[12]) and sum(p[8]) < sum(p[0]) and
          not lit(p[9]) and on_steps(d) == TRIGS and se(d, TRIGS) == before, f'{[sum(c) for c in p]}')
    s.shot(os.path.join(out, 'slicer_6_ghost.png'))
    s.tap(BTN_BACK, after_ms=400)
    check('Back: cancelled, nothing changed, the Slicer still up', d.tiles() == ['SLICES', 'CUT'] and on_steps(d) == TRIGS
          and se(d, TRIGS) == before, f'{d.tiles()} {on_steps(d)}')
    shift_tap(d, BTN_BOT)
    s.tap(BTN_CLICK, after_ms=500)
    want = [edges(equal(8), k) for k in range(4)]
    check('click: the four trigs get slices 1-4', on_steps(d) == TRIGS and se(d, TRIGS) == want and d.tiles() == ['SLICES', 'CUT'],
          f'{se(d, TRIGS)} vs {want}')
    check('boxes: 4/8 placed', '4/8' in texts(d), str(texts(d)[-8:]))
    presses = 0
    while presses < 4 and se(d, [0]) != before[:1]:  # Undo (Shift + Back; the first ones leave the knob screen)
        shift_tap(d, BTN_BACK)
        presses += 1
    check('one undo: all four trigs back as they were', se(d, TRIGS) == before, f'{se(d, TRIGS)} ({presses} presses)')

    # --- 7. after placing: a cut move updates only the trigs playing its two slices ------------------
    page(d, SE_KNOB)
    shift_tap(d, BTN_BOT)
    s.tap(BTN_CLICK, after_ms=500)
    st12 = d.step(0, 12)
    vp.call_fn(d.vfn(st12, 0x10), st12, 10, 100)    # trig 13: its own Start (no slice any more)
    s.tap(BTN_BOT, after_ms=300)                     # CUT
    s.pad(0, 2, hold_ms=40, after_ms=300)            # slice 3
    s.turn(2, after_ms=400)
    q = cutlist(d)[1]
    got = se(d, TRIGS)
    check('slice 3\'s start moved: trig 5 (slice 2) ends there, trig 9 (slice 3) starts there, trigs 1 / 13 untouched',
          q != want[2][0] and got == [want[0], (want[1][0], q), (q, want[2][1]), (100, want[3][1])], f'{got} q {q}')

    # --- 8. held trigs: the next slice -----------------------------------------------------------------
    s.tap(BTN_BACK, after_ms=400)                    # (the view closed: the pads are the steps again)
    # the home while it plays (user, 2026-12-07): the whole sample still, the playing slice lit on the layer, its number
    s.tap(BTN_PLAY, hold_ms=40, after_ms=100)
    seen = set()
    for _ in range(16):
        vp.eve.cmd_log.clear()
        s.run_ms(120)
        seen.update(x for x in d.texts() if x.count('/') == 1 and all(p.strip().isdigit() for p in x.split('/')))
    s.tap(BTN_PLAY, hold_ms=40, after_ms=300)
    check('home, playing: the chip names the playing slice (k/n), several in a loop', len(seen) >= 2, str(sorted(seen)))
    # the Sample page stays Sample / Folder on a Slice track (hardware 2026-12-12: the Slicer there took the Folder row)
    t = page(d, 2)
    was = cutlist(d)
    s.knob(2, 3, after_ms=500)                       # (one sample in the pool: stock's value stays; the cuts must too)
    t2 = texts(d)
    check('Slice track, the Sample page: Sample / Folder (no Slicer), knob 2 is stock\'s (the cuts stay)',
          'SLICES' not in t + t2 and 'SAMPLE' in t2 and 'FOLDER' in t2 and cutlist(d) == was, f'{was} {cutlist(d)} {t2[-6:]}')
    s.knob(2, -3, after_ms=500)
    s.tap(BTN_BACK, after_ms=400)
    vp.inputs.pad(0, TRIGS[0], 0)                    # two trigs held: the Start / End page is the Slicer (TRIG)
    vp.inputs.pad(0, TRIGS[1], 0)
    s.run_ms(300)
    t = page(d, SE_KNOB)
    k0 = se(d, [TRIGS[0]])
    s.turn(1, after_ms=400)
    t = texts(d)
    vp.inputs.pad(0, TRIGS[1], 1)
    vp.inputs.pad(0, TRIGS[0], 1)
    s.run_ms(300)
    cl = cutlist(d)
    check('trigs 1, 2 held, Start / End page (TRIG), encoder +1: trig 1 plays the next slice',
          'TRIG' in t and k0 == [edges(cl, 0)] and se(d, [TRIGS[0]]) == [edges(cl, 1)], f'{k0} {se(d, [TRIGS[0]])} vs {edges(cl, 1)} {t[-6:]}')

    # one trig held (user, 2026-12-25: the picker instead of its Start / End editor)
    def held(c, on):
        vp.inputs.pad(0, c, 0 if on else 1)
        s.run_ms(300)

    def plays(c):                                    # the slice (1 ..) step c plays, 0 none
        e = se(d, [c])[0]
        return next((k + 1 for k in range(len(cl) + 1) if e == edges(cl, k)), 0)

    s.tap(BTN_BACK, after_ms=400)
    rest = se(d, [0, 4, 12])
    held(TRIGS[2], True)
    t = page(d, SE_KNOB)
    k0, got = plays(TRIGS[2]), []
    for way in (1, 1, -1):
        s.turn(way, after_ms=300)
        got.append(plays(TRIGS[2]))
    t2 = texts(d)
    held(TRIGS[2], False)
    check('one trig held, Start / End page: the Slicer (TRIG), encoder +1 +1 -1: its slice follows, it stays, the others untouched',
          'TRIG' in t2 and 'START' not in t + t2 and k0 and got == [k0 + 1, k0 + 2, k0 + 1] and on_steps(d) == TRIGS and
          se(d, [0, 4, 12]) == rest, f'{k0} {got} {on_steps(d)} {t2[-6:]}')
    # a slice pad tapped meanwhile gives the trig that slice (user, 2026-12-25)
    s.tap(BTN_BACK, after_ms=400)
    held(TRIGS[2], True)
    page(d, SE_KNOB)
    got = []
    for c in (6, 1, 3):
        s.pad(0, c, hold_ms=60, after_ms=200)
        got.append(plays(TRIGS[2]))
    held(TRIGS[2], False)
    check('one trig held, slice pads 7, 2, 4 tapped: it plays 7, 2, 4 and stays; no other step changed',
          got == [7, 2, 4] and on_steps(d) == TRIGS and se(d, [0, 4, 12]) == rest, f'{got} {on_steps(d)}')
    s.pad(0, 6)                                      # nothing held: only the selection
    check('no trig held, a slice pad: no trig changes', plays(TRIGS[2]) == 4 and se(d, [0, 4, 12]) == rest and on_steps(d) == TRIGS,
          f'{plays(TRIGS[2])} {on_steps(d)}')
    s.pad(0, 0)                                      # (slice 1 selected: not the trig's)
    s.tap(BTN_BACK, after_ms=400)
    k0 = plays(TRIGS[2])
    held(TRIGS[2], True)
    s.knob(SE_KNOB, 1, after_ms=300)                 # not touched first: stock's click, its Start moves
    off = plays(TRIGS[2])
    s.knob(SE_KNOB, 1, after_ms=300)
    k1 = plays(TRIGS[2])
    s.knob(SE_KNOB, 1, after_ms=300)
    k2 = plays(TRIGS[2])
    held(TRIGS[2], False)
    check("knob 7 turned without a touch: back on the trig's own slice (not the selected one), then the next",
          k0 > 1 and not off and (k1, k2) == (k0, k0 + 1), f'{k0} {off} {k1} {k2}')
    s.pad(0, 5)                                      # slice 6 selected
    s.tap(BTN_BACK, after_ms=400)
    held(2, True)                                    # an empty step: its new trig
    page(d, SE_KNOB)
    s.turn(1, after_ms=300)
    held(2, False)
    check('an empty step held: its new trig gets the selected slice', on_steps(d) == sorted(TRIGS + [2]) and plays(2) == 6,
          f'{on_steps(d)} {plays(2)} {se(d, [2])}')
    s.tap(BTN_BACK, after_ms=400)
    s.pad(0, 2)                                      # (away again)
    check('(step 3 empty again)', on_steps(d) == TRIGS, str(on_steps(d)))

    # --- 9. One Shot and back ----------------------------------------------------------------------------
    cl = cutlist(d)
    engine(d, -1)
    check('ENGINE One Shot: every trig the whole sample, tiles START / END, the cut list kept',
          se(d, TRIGS) == [(0, MAX)] * 4 and d.tiles() == ['START', 'END'] and cutlist(d) == cl,
          f'{se(d, TRIGS)} {on_steps(d)} {d.tiles()} {cutlist(d)} vs {cl}')
    engine(d, 1)
    check('ENGINE Slice again: the same cuts, the trigs untouched', cutlist(d) == cl and se(d, TRIGS) == [(0, MAX)] * 4
          and d.tiles() == ['SLICES', 'CUT'], f'{cutlist(d)} {d.tiles()}')

    # --- 10. saved --------------------------------------------------------------------------------------
    s.run_ms(2500)
    import sdcard
    f = sdcard.read_file(vp.card.path, '/workspace/cfwMod')
    ram_cut = bytes(vp.mu.mem_read(vp.call_fn(sym_save) + O_CUT, 1024))
    check('the workspace copy holds the cut lists', f is not None and f[32 + O_CUT:32 + O_CUT + 1024] == ram_cut,
          f'{len(f) if f else None}')

    # --- 11. an older file's Slice track: its slices taken over ------------------------------------------
    s.tap(BTN_BACK, after_ms=400)                    # (home: its track follows the step pads touched)
    for c in range(8):
        s.pad(1, c * 2, hold_ms=40, after_ms=60)     # track 2: trigs on 1, 3 .. 15, Like the sample, as the old Slicer put them
    sv = vp.call_fn(sym_save)
    old = [(k * 2, edges(equal(8), k)) for k in range(8)]
    for c, (a_, b_) in old:
        st = d.step(1, c)
        vp.call_fn(d.vfn(st, 0x10), st, 10, a_)
        vp.call_fn(d.vfn(st, 0x10), st, 11, b_)
    vp.mu.mem_write(sv + O_LPS + 2, struct.pack('<H', 5))       # count index 4 + 1: 8
    vp.mu.mem_write(sv + O_LPE + 2, struct.pack('<H', 0))       # Like the sample
    vp.mu.mem_write(sv + O_LPON + 1, b'\x02')                   # Slice
    vp.mu.mem_write(sv + O_CUT + 128, b'\0' * 128)              # no cut list (a widened older file)
    s.pad(1, 0, hold_ms=40, after_ms=200)            # (track 2 the home's: its step 1 off and on again)
    s.pad(1, 0, hold_ms=40, after_ms=200)
    st = d.step(1, 0)
    vp.call_fn(d.vfn(st, 0x10), st, 10, old[0][1][0])
    vp.call_fn(d.vfn(st, 0x10), st, 11, old[0][1][1])
    page(d, SE_KNOB)
    t = texts(d)
    check('older Slice track: 8 equal slices, its 8 trigs counted as placed', cutlist(d, 1) == equal(8) and '8/8' in t,
          f'{cutlist(d, 1)} {t[-8:]}')
    s.tap(BTN_BOT, after_ms=300)
    s.pad(0, 1, hold_ms=40, after_ms=300)            # slice 2
    s.turn(3, after_ms=400)
    q = (cutlist(d, 1) or [0])[0]
    got = se(d, [0, 2, 4], t=1)
    check('and a cut move updates them', cutlist(d, 1) and q != old[1][1][0] and got == [(0, q), (q, old[1][1][1]), old[2][1]], f'{got} q {q}')
    s.shot(os.path.join(out, 'slicer_11_old.png'))

    # --- 12. the busiest picture: a 64-step track, 64 slices, one per step -----------------------------------
    d = fresh()
    s, vp = d.s, d.vp
    flows.load_samples(s, [0])
    s.pad(0, 0, hold_ms=40, after_ms=60)
    s.pad(0, 19, hold_ms=40, after_ms=300)          # track 1, Track Length up to 64 (as vdev_bounds)
    page(d, 10, ms=500)
    s.knob(10, 80, after_ms=600)
    s.tap(BTN_BACK, after_ms=300)
    engine(d, 1)
    page(d, SE_KNOB)
    s.turn(4, after_ms=400)                          # 64 slices
    shift_tap(d, BTN_BOT)
    s.turn(2, after_ms=400)                          # One per step
    s.tap(BTN_CLICK, after_ms=600)
    t = texts(d)
    im = vp.eve.renderer.image(1).convert('RGB')     # (step 64's tile: x 311..314, rows 124..144)
    check('64 steps, 64 slices placed: every box drawn, every tile (the display-list budget cut both before)',
          all(w in t for w in ('SLICES', 'CUT', 'ENGINE', 'PLACE', '64/64')) and sum(im.getpixel((312, 134))) > 60,
          f'{t[-10:]} {im.getpixel((312, 134))}')
    s.shot(os.path.join(out, 'slicer_12_64.png'))
    vp.mu.mem_write(vp.call_fn(sym_save) + O_LPON, b'\x00')   # One Shot, the 64 trigs keep their own Starts
    s.tap(BTN_BACK, after_ms=400)
    t = page(d, SE_KNOB, ms=800)
    check("and as One Shot: the Start / End page's 64 slice starts, every box drawn",
          all(w in t for w in ('START', 'END', 'ENGINE', 'SLICE', '1/64')), str(t[-10:]))
    s.shot(os.path.join(out, 'slicer_13_se64.png'))

    # --- 13. playing with gaps between the trigs: the slice playing lit, its pad white, held; the home's chip ------
    import hle
    d = fresh()
    s, vp = d.s, d.vp
    hle.enable_audio(vp)
    flows.load_samples(s, [0])
    s.pad(0, 0, hold_ms=40, after_ms=60)
    engine(d, 1)
    page(d, SE_KNOB)
    shift_tap(d, BTN_BOT)
    s.turn(2, after_ms=400)                          # One per step: 16 slices on 16 steps
    s.tap(BTN_CLICK, after_ms=600)
    for k in range(16):                              # each trig ends half way through its slice
        st = d.step(0, k)
        vp.call_fn(d.vfn(st, 0x10), st, 11, (d.param(0, k, 10) + d.param(0, k, 11)) // 2)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=200)
    seen, alone, band, pxs, last = set(), 0, 0, [], -1
    amber = lambda q: 40 <= q[0] <= 80 and 25 <= q[1] <= 60 and q[2] <= 20   # noqa: E731 (60 / 255 over black)
    for i in range(40):                              # two seconds: one bar at 120
        s.run_ms(50)
        w = [c for c, x in enumerate(pads(d)) if white(x)]
        p = [c for c in w if c]                      # (slice 1 is the selected one: white anyway)
        seen.update(p)
        alone += not p
        if p:  # its band: amber over the black inset, top row, 3/4 into the slice (each trig ends half way: the
            # playhead stops at mid-slice, over the band); the picture follows the pads within a display frame (a
            # pad just moved: the band may still be on the slice before)
            im = vp.eve.renderer.image(1).convert('RGB')
            at = lambda k: im.getpixel((SE_WX0 + (4 * k + 3) * (SE_WX1 - SE_WX0) // 64, SE_WY0 + 1))  # noqa: E731
            px = at(p[0])
            band += amber(px) or (p[0] != last and last > 0 and amber(at(last)))
            pxs.append(px)
            last = p[0]
            if i == 20:
                s.shot(os.path.join(out, 'slicer_14_playing.png'))
    check('Slicer, playing: the slice playing lit and its pad white, through the gaps (pad 1: the selected one)',
          len(seen) >= 10 and alone <= 4 and band >= 30, f'seen {sorted(seen)} alone {alone} band {band} {pxs[:6]}')
    s.tap(BTN_BACK, after_ms=400)                    # the home, still playing
    vp.eve.cmd_log.clear()
    s.run_ms(2000)
    frames, seg = [], []
    for n, a_ in vp.eve.cmd_log:
        if 'DLSTART' in n:
            frames.append(seg)
            seg = []
        elif n == 'TEXT' and len(a_) > 2:
            seg.append(a_[2])
    chips = [x for f in frames for x in f if x.endswith(' / 16')]
    whole = sum('break120' in f for f in frames)
    stopped = sum('16 slices' in f for f in frames)
    check("home, playing with gaps: the chip names the slice all along ('16 slices' never), the picture kept",
          len(set(chips)) >= 10 and not stopped and whole <= 2, f'{len(frames)} frames, chips {sorted(set(chips))}, '
          f'drawn whole {whole}, stopped {stopped}')
    s.shot(os.path.join(out, 'slicer_15_home.png'))
    vp.eve.cmd_log.clear()
    s.tap(BTN_PLAY, hold_ms=40, after_ms=500)        # Stop (the voice already quiet): the slice let go
    t = frame_texts(d)
    check("Stop between two trigs: '16 slices' again, no slice chip", '16 slices' in t and not any(
        x.endswith(' / 16') for x in t), str(t[-12:]))

    print(f'{sum(results)}/{len(results)} passed')
    return 0 if all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
