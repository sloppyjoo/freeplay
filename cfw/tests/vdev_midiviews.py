#!/usr/bin/env python3
"""Canvas 48: the knob pages of a bank-2 (synth / MIDI) track. Track 9 with two trigs: as a MIDI device (Jack) the CC
rows are named by the CC Mapping slot ("CUTOFF \\x7f CC 74") with the trigs' values; Velocity / Note Length read from
the trigs; knob 1 is the pitch view with PITCHBEND in place of MICRO; as a synth (Synth 3) the sends read in % and the
macros from their centre, as stock writes the ones it shows; a sample track keeps its own views. Bank 2's trig pads
are stock's (white / blue), not the sample track's colour of the same row (hardware 2026-12-04).
usage: vdev_midiviews.py <patched.ppf>   (exit status 0 = all pass)"""
import hashlib
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..', 'vdev'), HERE]
from vdev_slice import Device, boot_snapshot  # noqa: E402
from viewer import leds  # noqa: E402

DOT = '\x7f'


def main():
    ppf = sys.argv[1]
    work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    os.makedirs(work, exist_ok=True)
    snap = os.path.join(work, f'{os.path.basename(ppf)}.{hashlib.sha256(open(ppf, "rb").read()).hexdigest()[:10]}.boot.snap')
    if not os.path.exists(snap):
        boot_snapshot(ppf, snap)
    d = Device(ppf, snap)
    s, vp = d.s, d.vp
    res = []

    def check(name, ok, detail=''):
        res.append(ok)
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if not ok else ''))

    def page(k, turn=0):  # touch knob k (its page), maybe turn it; the texts drawn meanwhile
        del vp.eve.cmd_log[:]
        s.touch(k, hold_ms=60, after_ms=300)
        if turn:
            s.knob(k, turn, after_ms=400)
        return d.texts()

    s.run_ms(300)
    vp.inputs.button(10, 0)  # Shift + key 2: bank 2 (tracks 9 .. 16)
    s.run_ms(50)
    s.tap(2, after_ms=200)
    vp.inputs.button(10, 1)
    s.run_ms(200)
    s.pad(0, 19, hold_ms=40, after_ms=300)  # track 9
    s.pad(0, 0, hold_ms=40, after_ms=300)   # two trigs
    s.pad(0, 4, hold_ms=40, after_ms=300)
    s.pad(0, 19, hold_ms=40, after_ms=300)  # track 9 selected again
    page(2, -40)                            # Device: Jack (a MIDI device)
    s.pad(0, 8, hold_ms=40, after_ms=300)   # a third trig: the selection clears, the trigs lit as stock's plain trigs
    px = [leds(vp)[c] for c in (0, 4)]     # (the new trig itself is lit as the last one set)
    s.pad(0, 8, hold_ms=40, after_ms=300)   # (taken off again; track 9 selected again)
    s.pad(0, 19, hold_ms=40, after_ms=300)
    check('bank 2, a MIDI track: its trig pads stock\'s (557755), not the sample track\'s colour of that row',
          all(max(p) > 0x30 and max(p) - min(p) < 0x30 for p in px), str(px))

    def home():  # Back: the home overview of the track
        del vp.eve.cmd_log[:]
        vp.inputs.button(7, 0)
        s.run_ms(60)
        vp.inputs.button(7, 1)
        s.run_ms(600)
        return d.texts()

    t = home()
    check('home, MIDI track: the device in the sample box, LENGTH', 'MIDI' in t and 'Jack Channel 1' in t and 'LENGTH' in t and
          'No trigs' not in t, str(t))
    t = page(11, 5)
    check('MIDI: knob 11 rows named by the CC slot', f'CUTOFF {DOT} CC 74' in t and f'RESO {DOT} CC 71' in t, str(t))
    check('MIDI: the turned CC reads 5 from the trigs', '5' in t, str(t))
    t = page(3)
    check('MIDI: knob 3 = CC 17 / 19 (Reverb / Delay slots)', f'REVERB {DOT} CC 17' in t and f'DELAY {DOT} CC 19' in t, str(t))
    t = page(1, 2)
    check('knob 1: the pitch view with BEND, no MICRO', 'BEND' in t and 'MICRO' not in t, str(t))
    t = page(6)
    check('knob 6: Velocity / Note Length, a length in steps', 'VELOCITY' in t and 'NOTE LENGTH' in t and
          any(x.endswith('.00') for x in t), str(t))

    for v in (1, 60, 61, 458, 3840):         # the page and the home read the same length (GitHub issue 10; 60 = a step)
        for c in (0, 4):
            st = d.step(8, c)
            vp.call_fn(d.vfn(st, 0x10), st, 1, v)
        a = [x for x in page(6) if '.' in x and x.replace('.', '').isdigit()]
        b = [x for x in home() if '.' in x and x.replace('.', '').isdigit()]
        want = f'{(v * 100 + 30) // 60 / 100:.2f}'
        check(f'Note Length {v} ticks: {want} on the page and the home', want in a and want in b, f'{a} {b}')
    for c in (0, 4):
        st = d.step(8, c)
        vp.call_fn(d.vfn(st, 0x10), st, 1, 60)

    synths = os.environ.get('VPLAY_PROFILE', 'playplus').startswith('playplus')  # (the Play has no synth engines)
    page(2, 40)                             # Device: Synth 3 (the Play: USB channel 16)
    t = home()
    if synths:
        check('home, synth track: engine and patch name', 'Synth 3 (WTFM)' in t and 'Init' in t, str(t))
    t = page(3, 3)
    if synths:
        check('synth: knob 3 sends in %', any(x.endswith('%') for x in t) and not any(DOT in x for x in t), str(t))
    vp.inputs.button(3, 0)
    s.run_ms(60)
    vp.inputs.button(3, 1)
    s.run_ms(200)
    t = page(8, 0)
    vals = [x for x in t if x.lstrip('-').isdigit()]
    if synths:
        check('synth: knob 8 macros from their centre (a value below 0)', any(x.startswith('-') for x in vals), str(t))

    vp.inputs.button(10, 0)  # back to bank 1: a sample track keeps its views
    s.run_ms(50)
    s.tap(2, after_ms=200)
    vp.inputs.button(10, 1)
    s.run_ms(200)
    s.pad(0, 19, hold_ms=40, after_ms=300)  # track 1
    t = page(11)
    check('sample track: knob 11 is the filter view (TYPE)', 'TYPE' in t and not any(DOT in x for x in t), str(t))
    t = page(1)
    check('sample track: knob 1 keeps MICRO', 'MICRO' in t and 'BEND' not in t, str(t))
    print(f'{sum(res)}/{len(res)} passed')
    sys.exit(0 if all(res) else 1)


if __name__ == '__main__':
    main()
