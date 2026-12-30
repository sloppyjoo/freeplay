#!/usr/bin/env python3
"""The external clock's tempo (GitHub issue 19) on the virtual Play+ / Play RT / K66: MIDI clock ticks (24 a beat) come in
through stock's own clock path (the sequencer's clock source, polled once an audio block; its average is the tempo).
  * Clock In: External, 113 BPM arriving, the project at 120: the top bar's pill says 113, as stock's Tempo page
  * MIDI FX's beat (Arp, Echo) and an LFO synced to the BPM run at 113
  * the clock stops: the pill says "-" (stock's Tempo page), Arp / Echo / LFOs keep the last tempo, as stock's sequencer
  * another tempo arrives: followed; Clock In: Internal: the project's tempo again
  * the ends of stock's tempo range, 10 and 400 BPM: Arp / Echo and the LFOs run at them
usage: vdev_extclock.py <patched.ppf>   (exit status 0 = all pass)
"""
import argparse
import os
import struct
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..', 'vdev'), HERE]
from vdev_slice import Device, boot_snapshot  # noqa: E402
from vdev_sliceview import link_symbol  # noqa: E402
import boards  # noqa: E402

MFX_PTR = 0x9c                       # cfw_ram.mfx; struct mfx: magic, now, beat
CLOCK_IN = 0xe0                      # u8 in the project: Clock In, 0 Internal / 1 External
LFO0_SYNC, UI_INC = 21, 52       # struct mod_save l[0].sync; struct cfw_mod: inc[4], cyc[4], out[4], ms, ui


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    a = ap.parse_args()
    work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    os.makedirs(work, exist_ok=True)
    snap = os.path.join(work, os.path.basename(a.ppf) + '.boot.snap')
    if not os.path.exists(snap):
        boot_snapshot(a.ppf, snap)
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''), flush=True)

    import flows
    import hle
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    B, mu = boards.of(vp), vp.mu
    app = vp.profile['app']
    proj = vp.r32(app + B.APP_PATMGR)
    seq = vp.r32(app + B.APP_SEQ_PTR)
    tempo = seq + (0x177a8 if vp.profile['name'].startswith('playplus') else 0x17628)
    clock_src = tempo - 0xe0  # the MIDI input the clock comes from
    hle.enable_audio(vp)
    s.run_ms(300)
    f32 = lambda x: struct.unpack('<f', mu.mem_read(x, 4))[0]  # noqa: E731

    clk = dict(bpm=0.0, acc=0.0, n=0)
    src = vp.r32(vp.r32(tempo - 0xec) + 4)  # (its MIDI inputs, a vector; all of one class: their slot 0 the next event)
    poll = vp.r32(vp.r32(src)) & ~1

    def tap(vp):                     # after each audio block: the clock's time (128 samples)
        clk['acc'] += 128 / 44100 * clk['bpm'] * 24 / 60
    vp.audio_taps.append(tap)

    def polled(vp, r0, r1, *_):      # an input's next event: {u32 type: 0 = clock tick}; 0 = no more
        if r0 != (vp.r32(clock_src) or src) or clk['acc'] < 1:
            return 0
        clk['acc'] -= 1
        clk['n'] += 1
        mu.mem_write(r1, bytes(4))
        return 1
    hle.hle(vp, poll, polled)

    def clock_in(ext):               # Menu > MIDI > Clock In: Internal / External; -> the menu's texts after it
        flows.open_menu(s)
        root = vp.r32(vp.r32(flows.ui_manager(vp) + 0x10) + 0x2c)
        lab = vp.r32(root + 0x34)
        names = [bytes(mu.mem_read(vp.r32(lab + 4 * i), 24)).split(b'\0')[0].decode('latin1')
                 for i in range(vp.r32(root + 0x0c))]
        flows.enter_item(s, names.index('MIDI'))
        flows.enter_item(s, 1)
        s.turn(1 if ext else -1, after_ms=200)
        s.tap(0, after_ms=3000)
        del vp.eve.cmd_log[:]
        s.turn(1, after_ms=300)
        t = d.texts()
        flows.close_menu(s)
        s.run_ms(300)
        return t

    def set_tempo(bpm):
        mu.mem_write(proj + B.PROJ_TEMPO, struct.pack('<f', bpm))
    save = vp.call_fn(link_symbol(a.ppf, 'cfw_mod_save_data'))
    inc = vp.call_fn(link_symbol(a.ppf, 'cfw_mod_ui')) - UI_INC
    mu.mem_write(save + LFO0_SYNC, b'\1')
    s.run_ms(200)

    last = {}                        # the top bar's pill as drawn last: its text ends at x = 308 in the bar
    ot = vp.eve.text

    def text(x, y, f, o, t):
        if x == 308 and y < 30:
            last['pill'] = t
        return ot(x, y, f, o, t)
    vp.eve.text = text

    def pill():
        s.run_ms(300)
        return last.get('pill')
    set_tempo(121)
    s.run_ms(300)
    set_tempo(120)

    def rates():
        return vp.r32(vp.r32(vp.profile['cfw_ram'] + MFX_PTR) + 8), vp.r32(inc)
    t = pill()
    b120, i120 = rates()
    check('Internal, 120 BPM: a beat of 22050 samples, a synced LFO runs', b120 == 22050 and i120 > 0, str((b120, i120)))
    check('... the pill says 120', t == '120', str(t))

    def follows(bpm, what):
        t = pill()
        b, i = rates()
        check(f'{what}: the pill says {bpm}', t == str(bpm), f'{t} stock {f32(tempo)}')
        check(f'{what}: Arp / Echo at {bpm} BPM', abs(b * bpm / 2646000 - 1) < 0.01, str(b))
        check(f'{what}: the synced LFO at {bpm} BPM', abs(i * 120 / (i120 * bpm) - 1) < 0.01, str((i, i120)))

    clk['bpm'] = 113.0
    t = clock_in(1)
    check('Menu > MIDI > Clock In: External, the row says 113 BPM', mu.mem_read(proj + CLOCK_IN, 1)[0] and vp.r32(clock_src)
          and any('113 BPM' in x for x in t), f'{t} source {vp.r32(clock_src):#x}')
    check('stock\'s own tempo from the ticks is 113', abs(f32(tempo) - 113) < 0.6, str((f32(tempo), clk['n'])))
    follows(113, 'External, 113 arriving')
    clk['bpm'] = 0.0
    s.run_ms(1500)
    t = pill()
    b, i = rates()
    check('the clock stops: the pill says "-"', t == '-', f'{t} stock {f32(tempo)}')
    check('... Arp / Echo and the LFO keep 113', abs(b * 113 / 2646000 - 1) < 0.01 and
          abs(i * 120 / (i120 * 113) - 1) < 0.01, str((b, i)))
    clk['bpm'] = 90.0
    s.run_ms(3500)
    follows(90, 'the clock again, at 90')
    clock_in(0)
    t = pill()
    check('Internal again: 120 everywhere', t == '120' and rates() == (b120, i120), f'{t} {rates()}')
    for bpm in (10, 400):
        set_tempo(bpm)
        s.run_ms(300)
        follows(bpm, f'the project at {bpm} BPM')
    print(f'{sum(results)}/{len(results)} passed')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
