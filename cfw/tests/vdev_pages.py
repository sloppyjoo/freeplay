#!/usr/bin/env python3
"""Knob-page visuals (pages.c) on the virtual Play+ / Play RT.

Boots with WAVs on the card, loads break120.wav, places 16 trigs on track 1 and plays them (audio
clock on), then checks per page:
  * Master Volume / Limiter (knob 0): our panel replaces the six stock widgets; titles, values, the
    dB scale and L / R; with the pattern playing the meter rises from the -48 dB floor and the level
    history fills,
  * Note / Microtune (knob 1): "Note", "C 4", octave labels; knob 1 +5 -> "F 4" and the panel's note
    is 53; the bottom key makes Microtune the active parameter (as stock, panel follows),
  * Volume / Panning (knob 6): titles, values, the dB scale, L / R,
  * Filter Cutoff / Resonance (knob 11): "No Filter"; knob 11 +20 -> "High-Pass 20" and the curve
    (a 101-point line strip) is in the frame; Knob Touch Turn Only: knob 11 turned on another page keeps an LP cutoff,
  * the Delay editor: LO-FI clockwise raises its %; back on the page the edited preset reads "User",
  * a page without a visual (Chance, knob 4): no panel, the six stock widgets visible again,
  * Menu over a page: panel gone; menu closed: back,
  * track 2, then track 3 with the same values: the view in track 3's colour.
Screenshots of every page go to --out.

usage: vdev_pages.py <patched.ppf> [--out DIR]   (exit status 0 = all pass)
"""
import argparse
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
from vdev_slice import Device  # noqa: E402
from vdev_sliceview import BOOT_MS, WAVES, make_wavs  # noqa: E402

VIEW = 0x08           # struct cfw_view in cfw_ram
PAGES_PTR = 0x80      # cfw_state.pages (slice.h asserts it)
WMODE_PAGE = 3


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--out')
    a = ap.parse_args()
    work = os.path.join(os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid()))), 'pages')
    os.makedirs(work, exist_ok=True)
    os.environ['VPLAY_DIR'] = work
    wavdir = os.path.join(work, 'wavs')
    if not all(os.path.exists(os.path.join(wavdir, n)) for n in WAVES):
        make_wavs(wavdir)
    snap = os.path.join(work, os.path.basename(a.ppf) + '.wav.boot.snap')
    if not os.path.exists(snap):
        import stage
        print('booting with WAVs on the card (one-off) ...', flush=True)
        files = {f'/Samples/{n}': open(os.path.join(wavdir, n), 'rb').read() for n in WAVES}
        stage.stage(a.ppf, None, snap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files)
    out = a.out or os.path.join(work, 'shots')
    os.makedirs(out, exist_ok=True)
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''))

    import flows
    import hle
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    ram = vp.profile['cfw_ram']
    s.run_ms(200)
    ui = vp.r32(d.listener + 8)

    def wmode():
        return vp.mu.mem_read(ram + VIEW + 0x29, 1)[0]

    def state():
        g = vp.r32(ram + PAGES_PTR)
        if not g:
            return None
        b = bytes(vp.mu.mem_read(g, 48))
        page, active, hpos = b[4], b[5], b[6]
        lvl = struct.unpack_from('<2h', b, 8)
        raw = struct.unpack_from('<2i', b, 40)
        return dict(page=page, active=active, hpos=hpos, lvl=lvl, raw=raw)

    def stock_visible():
        cur = vp.r32(ui + vp.profile['ui_cur'])
        tab = vp.r32(vp.r32(vp.r32(ui + 0x10) + 4) + 8)
        return [vp.r32(vp.r32(tab + 4 * vp.r32(cur + 0xdc + 4 * k)) + 0xc) & 1 for k in range(6)]

    def page(knob, ms=500):
        vp.eve.cmd_log.clear()
        s.touch(knob)
        s.run_ms(ms)
        return d.texts()

    def panel_up():
        return wmode() == WMODE_PAGE and stock_visible() == [0] * 6

    flows.load_samples(s, [0])                       # break120.wav -> pool slot 0
    for c in range(0, 16, 2):
        s.pad(0, c, hold_ms=40, after_ms=60)
    hle.enable_audio(vp)
    s.tap(8, hold_ms=40, after_ms=300)               # Play

    # Master Volume / Limiter
    t = page(0, 1500)
    st = state()
    check('Master: panel replaces the stock widgets', panel_up(), f'{wmode()} {stock_visible()}')
    check('Master: canvas-27 boxes, values, L / R',
          all(x in t for x in ('VOLUME', 'LIMITER', 'CUT', 'PEAK', '0.0 dB', 'L', 'R')), str(t[-24:]))
    check('Master: the meter follows the playing pattern (above -48 dB)', st and max(st['lvl']) > -480, str(st))
    s.run_ms(1500)
    st2 = state()
    check('Master: the level history moves', st and st2 and st2['hpos'] != st['hpos'], f'{st} {st2}')
    s.shot(os.path.join(out, 'pages_1_master.png'))

    # Note / Microtune
    t = page(1)
    # (the v3 full views since 2026-11-20: a keyboard + the four boxes NOTE / MICRO / ROOT / SCALE)
    check('Note: the v3 view, boxes NOTE / MICRO / ROOT / SCALE, the note "C4"',
          panel_up() and all(x in t for x in ('NOTE', 'MICRO', 'ROOT', 'SCALE')), str(t[-14:]))
    s.knob(1, 5, after_ms=400)
    st = state()
    check('Note: knob 1 +5 -> F 4 on the panel (note 53)', st and st['raw'][0] == 53, str(st))
    s.shot(os.path.join(out, 'pages_2_note.png'))
    s.tap(3, after_ms=300)                           # bottom key: Microtune active (stock)
    check('Note: bottom key -> Microtune active (panel follows)', state()['active'] == 1, str(state()))
    s.tap(0, after_ms=300)
    check('Note: top key -> Note active again', state()['active'] == 0, str(state()))

    # Volume / Panning
    t = page(6)
    check('Volume: the v3 view, boxes VOLUME / PAN, 0 dB mark, L / R',
          panel_up() and all(x in t for x in ('VOLUME', 'PAN', '0 dB', 'Center', 'L', 'R')), str(t[-16:]))
    s.knob(6, -10, after_ms=400)
    check('Volume: knob 6 -10 -> raw 5600 on the panel', state()['raw'][0] == 5600, str(state()))
    s.shot(os.path.join(out, 'pages_3_volume.png'))

    # Filter Cutoff / Resonance
    t = page(11)
    check('Filter: the v3 view, "No Filter", boxes, axis labels',
          panel_up() and all(x in t for x in ('CUTOFF', 'Q', 'TYPE', 'SLOPE', 'Off', '1 kHz', '10 kHz')),
          str(t[-12:]))
    vp.eve.cmd_log.clear()
    s.knob(11, 20, after_ms=500)
    dlw = vp.eve.last_dl
    strip = 0
    prim, n = None, 0
    for i in range(len(dlw) // 4):
        w = struct.unpack_from('<I', dlw, 4 * i)[0]
        if w >> 24 == 0x1f:
            prim, n = w & 15, 0
        elif w >> 30 == 1 and prim == 4:
            n += 1
        elif w == 0x21000000 and prim == 4:
            strip = max(strip, n)
    check('Filter: knob 11 +20 -> "High-Pass 20" (TYPE Bipolar), the curve is drawn (101-point strip)',
          '20' in d.texts() and 'B.POL' in d.texts() and strip == 101 and state()['raw'][0] == 2000, f'{strip} {state()} {d.texts()[-6:]}')
    def shift_turn(n):                               # Shift + TYPE latches it, the encoder turns it, its key again lets go
        vp.inputs.button(10, 0)
        s.run_ms(150)
        s.tap(0, after_ms=200)
        s.turn(n, after_ms=300)
        vp.inputs.button(10, 1)
        s.run_ms(300)
        s.tap(0, after_ms=200)                       # (the control rules since 2026-12-07: latched until the key again)
    shift_turn(1)                                    # TYPE order LP HP BP Bipolar Off: Bipolar (HP 20) -> Off
    check('Filter TYPE: Shift + TYPE, encoder +1: Bipolar -> Off (cutoff 0)', state()['raw'][0] == 0 and 'OFF' in d.texts(), f'{state()} {d.texts()[-6:]}')
    shift_turn(-4)                                   # Off -> LP, the amount kept
    check('Filter TYPE: encoder -4: Off -> LP 20 (amount kept)', state()['raw'][0] == -2000 and 'LP' in d.texts(), f'{state()}')
    s.knob(11, 40, after_ms=500)                     # LP: the knob stops before crossing into HP
    check('Filter TYPE LP: the knob stays on the low-pass side', -10000 <= state()['raw'][0] <= -100, f'{state()}')
    shift_turn(1)                                    # LP -> HP, the amount kept
    check('Filter TYPE: +1 LP -> HP', state()['raw'][0] > 0 and 'HP' in d.texts(), f'{state()}')
    shift_turn(1)                                    # HP -> BP
    check('Filter TYPE: +1 HP -> BP', state()['raw'][0] > 0 and 'BP' in d.texts(), f'{state()}')
    shift_turn(-9)                                   # clamped at the list's start
    check('Filter TYPE: -9 from BP stops at LP (clamped)', state()['raw'][0] < 0 and 'LP' in d.texts(), f'{state()}')
    c0 = state()['raw'][0]                           # Knob Touch Turn Only: the knob 11 turn that opens Filter from
    page(6)                                          # another page only opens it (before: the LP cutoff crossed to HP)
    vp.w32(ram + 0x4c, 1)                            # (cfw_ram.screen.ktouch = Turn Only, vdev_screen sets it in Settings)
    s.knob(11, 40, after_ms=500)
    check('Turn Only: knob 11 turned on Volume opens Filter, the LP cutoff unmoved', state()['page'] == 4 and
          state()['raw'][0] == c0, f'{c0} {state()}')
    vp.w32(ram + 0x4c, 0)
    page(11)
    # Shift held, TYPE picked: each encoder step shows at once and the cutoff snaps to it (hardware 2026-11-23)
    vp.inputs.button(10, 0)
    s.run_ms(600)
    s.tap(0, after_ms=250)
    for step, name, ok in ((1, 'HP', lambda c: c > 0), (1, 'BP', lambda c: c > 0), (1, 'B.POL', lambda c: c > 0),
                           (1, 'OFF', lambda c: c == 0), (-1, 'B.POL', lambda c: c > 0)):
        s.turn(step, after_ms=250)
        check(f'Filter TYPE, Shift held, encoder {step:+d}: -> {name} shown, cutoff snapped', name in d.texts() and ok(state()['raw'][0]),
              f'{state()} {d.texts()[-6:]}')
    s.tap(3, after_ms=250)                           # Shift + SLOPE picks it; right = 24 dB, left = 12
    s.turn(1, after_ms=250)
    check('Filter SLOPE, Shift + SLOPE, encoder +1: 24 dB', '24' in d.texts(), f'{d.texts()[-6:]}')
    s.turn(-1, after_ms=250)
    vp.inputs.button(10, 1)
    s.run_ms(500)
    s.tap(0, after_ms=200)                           # SLOPE let go (the top key: CUTOFF)
    s.knob(11, 4, after_ms=200)                     # resonance: Shift-free second knob is the same knob; use the key
    s.tap(3, after_ms=200)
    s.knob(11, 30, after_ms=400)
    s.tap(0, after_ms=200)
    s.shot(os.path.join(out, 'pages_4_filter.png'))

    # Reverb / Delay and Overdrive / Bit Depth: the v3 view always (pages.c fx_v3), stock widgets hidden
    for knob, pg_id, labs, name in ((3, 6, ('REVERB', 'DELAY'), 'fx'), (8, 7, ('DRIVE', 'RATE', 'TYPE', 'BITS'), 'drive')):
        t = page(knob)
        check(f'{name}: the v3 view, boxes {labs}', panel_up() and state()['page'] == pg_id and all(x in t for x in labs),
              f'{state()} {t[-8:]}')
        s.knob(knob, 30, after_ms=400)
        s.tap(3, after_ms=200)                       # the bottom key: the second parameter (Delay / Bit Depth)
        s.knob(knob, 40 if knob == 3 else -6, after_ms=600)
        s.tap(0, after_ms=200)
        s.shot(os.path.join(out, f'pages_5_{name}.png'))
    page(3)                                          # the Delay editor (Shift + bottom key), row LO-FI edited
    vp.inputs.button(10, 0)
    s.run_ms(150)
    s.tap(3, after_ms=300)
    vp.inputs.button(10, 1)
    s.run_ms(300)
    s.turn(4, after_ms=300)                          # rows PRESET TIME FDBK P-PONG LO-FI
    s.tap(6, after_ms=300)                           # click: edit it

    def lofi():                                      # the LO-FI box's value (the newest), its "%" small after it
        t = d.texts()
        i = [k for k, x in enumerate(t[:-2]) if x == 'LO-FI']
        return int(t[i[-1] + 1]) if i and t[i[-1] + 1].isdigit() and t[i[-1] + 2] == '%' else None
    vp.eve.cmd_log.clear()
    s.turn(-10, after_ms=400)                        # (Dubster's is 100 %: down first)
    l0 = lofi()
    vp.eve.cmd_log.clear()
    s.turn(3, after_ms=400)
    l1 = lofi()
    check('Delay editor: LO-FI clockwise raises the shown %', None not in (l0, l1) and l1 > l0, f'{l0} -> {l1}')
    s.shot(os.path.join(out, 'pages_5_delay_editor.png'))
    s.tap(6, after_ms=300)                           # done
    vp.eve.cmd_log.clear()
    s.tap(7, after_ms=500)                           # Back: the page, its Delay preset now the custom values
    t = d.texts()
    check('FX page after an editor edit: the Delay preset reads "User"', 'User' in t and 'PRESET' not in t,
          str([x for x in t if x != 'Stop'][-8:]))
    s.pad(1, 19, hold_ms=60, after_ms=300)          # (stress 602) track 2 selected (its 64 steps), no trig on it:
    t = page(4)                                      # stock shows no value; a two-row page (Chance) first, so
    check('a two-row page on a track with no trigs: "-" in both rows', t.count('-') >= 2, str(t[-12:]))
    s.shot(os.path.join(out, 'pages_5_rows_none.png'))  # the Drive page below is drawn afresh
    t = page(8)
    check('Drive on a track with no trigs: DRIVE and RATE "-" (stock shows no value), TYPE / BITS stay',
          t.count('-') >= 2 and 'TYPE' in t and 'BITS' in t, str([x for x in t if x != 'Stop'][-12:]))
    s.shot(os.path.join(out, 'pages_5_drive_none.png'))
    s.pad(1, 19, hold_ms=60, after_ms=300)

    # a page without its own visual: the UI kit's two-row page (pages.c PG_ROWS) covers it, stock widgets hidden
    t = page(4)
    check('Chance: the kit two-row panel, stock widgets hidden', wmode() == WMODE_PAGE and stock_visible() == [0] * 6,
          f'{wmode()} {stock_visible()}')

    # canvas 28 / 31 row pictures: Chance ring (41-point strip), Play Mode path
    def strips():
        dlw, prim, n, out_ = vp.eve.last_dl, None, 0, []
        for i in range(len(dlw) // 4):
            w = struct.unpack_from('<I', dlw, 4 * i)[0]
            if w >> 24 == 0x1f:
                prim, n = w & 15, 0
            elif w >> 30 == 1 and prim == 4:
                n += 1
            elif w == 0x21000000 and prim == 4:
                out_.append(n)
        return out_
    vp.inputs.pad(0, 0, 0)                            # a trig held: its own Chance / Action
    s.run_ms(300)
    vp.eve.cmd_log.clear()
    s.knob(4, 1, after_ms=500)
    t = d.texts()
    check('Chance: "90% Chance" with its ring (41-point strips)', any('Chance' in x for x in t) and 41 in strips(), f'{strips()} {t[-6:]}')
    s.shot(os.path.join(out, 'pages_6_chance.png'))
    s.knob(4, 10, after_ms=500)
    s.shot(os.path.join(out, 'pages_6_chance_skip.png'))
    print('CHANCE', d.texts()[-6:], flush=True)
    s.knob(4, -11, after_ms=300)
    vp.inputs.pad(0, 0, 1)
    s.run_ms(300)
    for k in (5, 9, 10, 12, 13, 14, 15):
        t = page(k)
        if 'PLAY MODE' in t:
            vp.inputs.pad(0, 19, 0)                  # track 1's select pad held: its own Play Mode
            s.run_ms(300)
            s.tap(3, after_ms=300)
            vp.eve.cmd_log.clear()
            s.knob(k, 3, after_ms=500)
            def rects():                         # vertices of RECTS primitives in the newest frame
                dlw, prim, n = vp.eve.last_dl, None, 0
                for i in range(len(dlw) // 4):
                    w = struct.unpack_from('<I', dlw, 4 * i)[0]
                    if w == 0:
                        break
                    if w >> 24 == 0x1f:
                        prim = w & 15
                    elif w >> 30 == 1 and prim == 9:
                        n += 1
                return n
            vp.eve.cmd_log.clear()
            s.run_ms(300)
            check('Play Mode: its pixel icon is drawn (no path)', rects() >= 60 and not any(x >= 8 for x in strips()),
                  f'{rects()} rect vertices, strips {strips()}')
            s.shot(os.path.join(out, 'pages_7_playmode.png'))
            s.knob(k, -3, after_ms=300)
            vp.inputs.pad(0, 19, 1)
            s.run_ms(300)
            print('PLAYMODE knob', k, d.texts()[-6:], flush=True)
            break

    # canvas 29 / 30: Randomize and Repeat rows (pictures checked on the screenshots)
    for k, nm in ((9, 'random'), (13, 'repeat')):
        t = page(k)
        check(f'{nm}: the kit two-row panel', wmode() == WMODE_PAGE and stock_visible() == [0] * 6, f'{wmode()} {t[-6:]}')
        s.shot(os.path.join(out, f'pages_8_{nm}.png'))

    # menu over a page
    page(6)
    flows.open_menu(s)
    s.run_ms(300)
    check('Menu over Volume: panel gone', wmode() != WMODE_PAGE)
    flows.close_menu(s)
    s.run_ms(500)
    check('menu closed: panel back', wmode() == WMODE_PAGE and panel_up(), f'{wmode()} {stock_visible()}')

    # the views' colour is the home track's: track 2, none, track 3, their values the same (a default trig each, as
    # the project's): the view redrawn in track 3's colour (before: the old track's stayed)
    from vdev_sliceview import link_symbol
    fn = link_symbol(a.ppf, 'ui_track_color')
    col = [vp.call_fn(fn, t) & 0xffffff for t in range(8)]

    def dl_cols():                                   # COLOR_RGB values in the newest frame
        dlw, out_ = vp.eve.last_dl, set()
        for i in range(len(dlw) // 4):
            w = struct.unpack_from('<I', dlw, 4 * i)[0]
            if w == 0:
                break
            if w >> 24 == 4:
                out_.add(w & 0xffffff)
        return out_
    for t in range(8):                               # (none selected: the pads are the eight tracks' steps)
        if vp.r32(d.ctrl + 0x2c + 0xc) >> t & 1:     # CTRL_SEL + SEL_TRACKS
            s.pad(t, 19, hold_ms=60, after_ms=300)
    s.pad(1, 0, hold_ms=40, after_ms=200)
    s.pad(2, 0, hold_ms=40, after_ms=200)
    for r in (1, 1, 2):
        s.pad(r, 19, hold_ms=60, after_ms=500)
    cl = dl_cols()
    check('Volume: track 2, then track 3 with the same values: the view in track 3\'s colour',
          col[2] in cl and not any(col[t] in cl for t in range(8) if t != 2),
          f'{[t for t in range(8) if col[t] in cl]} sel {vp.r32(d.ctrl + 0x2c + 0xc) & 0xffff:#x} {state()}')
    s.shot(os.path.join(out, 'pages_9_track3.png'))
    s.tap(8, hold_ms=40, after_ms=200)               # stop
    print(f'{sum(results)}/{len(results)} passed; screenshots in {out}')
    return 0 if all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
