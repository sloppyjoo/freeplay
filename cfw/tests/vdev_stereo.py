#!/usr/bin/env python3
"""The waveforms show both channels (GitHub issue 6): two samples with sound on the right channel only, one short (all of
it in the pool), one long (streamed from the card: stream.c's waveform parts), on the Start / End page. It moves the mixer's meter too. (The Play's stock
loader keeps one channel: there the long one, read from the card, is checked.)
usage: vdev_stereo.py <patched.ppf>   (exit status 0 = all pass)"""
import io
import math
import os
import struct
import sys
import wave
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [os.path.join(HERE, '..', 'vdev'), HERE]
from vdev_slice import Device  # noqa: E402
from vdev_sliceview import BOOT_MS, link_symbol  # noqa: E402
import flows  # noqa: E402
import hle  # noqa: E402
import stage  # noqa: E402

ppf = sys.argv[1]
work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-stereo'))
os.makedirs(work, exist_ok=True)
res = []


def check(name, ok, detail=''):
    res.append(bool(ok))
    print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''), flush=True)


def right_only(sec):
    f = io.BytesIO()
    with wave.open(f, 'wb') as w:
        w.setparams((2, 2, 44100, 0, 'NONE', ''))
        w.writeframes(b''.join(struct.pack('<hh', 0, int(28000 * math.sin(i * 0.09))) for i in range(int(sec * 44100))))
    return f.getvalue()


snap = os.path.join(work, 'boot.snap')
if not os.path.exists(snap):
    stage.stage(ppf, None, snap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True,
                sd_files={'/Samples/a_short.wav': right_only(0.4), '/Samples/b_long.wav': right_only(4)})
d = Device(ppf, snap)
s, vp = d.s, d.vp


def tall():
    """the last frame's upright lines over 20 px, as a loud waveform draws one per column"""
    n, last, begin = 0, None, 0
    for (w,) in struct.iter_unpack('<I', vp.eve.last_dl):
        if w >> 24 == 0x1f:
            begin, last = w & 15, None
        elif w >> 30 == 1 and begin == 3:
            p = (w >> 15 & 0x7fff, w & 0x7fff)
            if last and last[0] == p[0]:
                n += abs(last[1] - p[1]) > 20 * 16
                last = None
            else:
                last = p
        elif w == 0:
            break
    return n


for i, what in enumerate(('short', 'long, streamed')):
    flows.load_samples(s, [i])
    s.run_ms(4000)                                  # (the long one: its waveform parts are read)
    if i:
        s.pad(0, 0, hold_ms=40, after_ms=200)       # the first trig off: the new trig takes the sample just loaded
    s.pad(0, 0, hold_ms=40, after_ms=300)
    s.touch(7)
    s.run_ms(600)
    n = tall()
    if i == 0 and 'play-1.6.0' in vp.profile['name']:
        print(f'  (short: {n} columns; the Play keeps one channel)')
        continue
    check(f'{what}: sound on the right channel only shows in the waveform', n >= 150, f'{n} tall columns')
    s.tap(7, after_ms=400)
    if i == 0:                                      # ... and in the mixer's meter
        hle.enable_audio(vp)
        s.tap(8, hold_ms=40, after_ms=20)
        pk = []
        for _ in range(60):
            s.run_ms(30)
            pk.append(vp.call_fn(link_symbol(ppf, 'cfw_track_peak') | 1, 0))
        s.tap(8, hold_ms=40, after_ms=300)
        check(f'{what}: it moves the meter while it plays', sum(x > 8000 for x in pk) >= 8, str(pk))
print(f'{sum(res)}/{len(res)} passed')
sys.exit(0 if all(res) else 1)
