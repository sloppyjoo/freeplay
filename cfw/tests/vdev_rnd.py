"""FreePlay Randomize types (rnd.c, batch 38) on the virtual Play+: the Type knob runs past stock's last into ours
(name on the page), back again to stock; each type applied at 100 % to 8 trigs on track 0 changes what it should;
one applied through stock's page key 4 (its undo point around ours) and undone with Shift + Back.
usage: vdev_rnd.py image.ppf   (exit status 0 = all pass)"""
import os, sys, struct
TOP = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))  # this checkout
sys.path[:0] = [TOP + '/cfw/tests', TOP + '/cfw/vdev', TOP + '/cfw/tools']
os.environ.setdefault('VPLAY_DIR', '/tmp/vplay-rnd')
from vdev_slice import Device
from vdev_sliceview import BOOT_MS, WAVES, make_wavs, link_symbol

ppf = sys.argv[1]
work = os.environ['VPLAY_DIR']
os.makedirs(work, exist_ok=True)
wavdir = work + '/wavs'
if not all(os.path.exists(os.path.join(wavdir, n)) for n in WAVES):
    make_wavs(wavdir)
snap = os.path.join(work, 'boot.snap')
if not os.path.exists(snap):
    import stage
    files = {f'/Samples/{n}': open(os.path.join(wavdir, n), 'rb').read() for n in WAVES}
    stage.stage(ppf, None, snap, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, sd_files=files)
import flows
res = []


def check(name, ok, detail=''):
    res.append(bool(ok))
    print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''), flush=True)


d = Device(ppf, snap)
s, vp = d.s, d.vp
rnd = d.ctrl + 0x160
STEPS = list(range(0, 16, 2))
flows.load_samples(s, [0])
for c in STEPS:
    s.pad(0, c, hold_ms=40, after_ms=60)
vp.eve.cmd_log.clear()
s.touch(9)
s.run_ms(500)
names = ["Melodic Walk", "Octave Jump", "Mirror", "Humanize", "Accent", "Ratchet", "Chance Dice", "Action Dice",
         "Start Scatter"]
# the Type row: bottom key left of the screen, then the same knob
s.tap(3, after_ms=250)
knob, t0 = 9, vp.r32(rnd + 0xc)
s.knob(knob, 2, after_ms=300)
check('knob 9 on the bottom row turns Randomize Type', vp.r32(rnd + 0xc) != t0, str(vp.r32(rnd + 0xc)))
s.knob(knob, 30, after_ms=400)
check('Type runs past stock (stock index stays 9)', vp.r32(rnd + 0xc) == 9)
NAME_BUF = {'playplus-1.3.0': 0x2001dc78, 'play-1.6.0-rt': 0x2000e49c, 'play-1.6.0-k66': 0x20001f30}[vp.profile['name']] + 0x21
txt = bytes(vp.mu.mem_read(NAME_BUF, 0x21)).split(b'\0')[0].decode('latin1')  # stock's type-name buffer (fw_rnd_text literal)
check('our last type named on the page', txt == 'Start Scatter', txt)
s.knob(knob, -30, after_ms=400)
check('back to stock types', vp.r32(rnd + 0xc) < 9, str(vp.r32(rnd + 0xc)))

apply, step = link_symbol(ppf, 'cfw_rnd_apply'), link_symbol(ppf, 'cfw_rnd_step')
pv = vp.r32(d.sel + 0x5c)
PIDS = {0: [6], 1: [6], 2: [6], 3: [20, 0], 4: [0], 5: [16], 6: [18], 7: [19], 8: [10, 11]}  # layout.h SP_*


def snapshot(ids):
    return [[d.param(0, c, i) for i in ids] for c in STEPS]


def heard(c, pid, v):
    """parameter pid of step c as the sequencer reads it (value v), through the randomizer's modulator (its vtable slot 0:
    the live preview while the amount is up)"""
    from unicorn.arm_const import UC_ARM_REG_SP
    vp.w32((vp.mu.reg_read(UC_ARM_REG_SP) - 0x80) & ~7, 0)  # its fifth argument (call_fn's stack): no action passed
    r = vp.call_fn(vp.r32(vp.r32(rnd)), rnd, d.step(0, c), pid, v)
    return struct.unpack('<i', struct.pack('<I', r & 0xffffffff))[0]


def as_read(c, pid):
    """the value the getter hands the modulator: the trig's, else its track's / default (stock's vt+0x5c)"""
    st = d.step(0, c)
    v = d.param(0, c, pid)
    return v if v is not None else struct.unpack('<i', struct.pack('<I', vp.call_fn(d.vfn(st, 0x5c), st, pid) & 0xffffffff))[0]


ALL = [0, 1, 2, 3, 5, 6, 7, 8, 10, 11, 12, 13, 14, 16, 18, 19, 20]
for x, nm in enumerate(names):
    vp.call_fn(step, rnd, -40)
    vp.call_fn(step, rnd, 9 + x + 1)
    sel = vp.r32(rnd + 4)
    pairs = vp.r32(sel + 4)
    for j, c in enumerate(STEPS):
        vp.mu.mem_write(pairs + 2 * j, bytes([0, c]))
    vp.w32(pairs + 0x800, len(STEPS))
    if x in (0, 2):  # notes going up, so a walk / mirror shows
        for j, c in enumerate(STEPS):
            st = d.step(0, c)
            vp.call_fn(d.vfn(st, 0x10), st, 6, 48 + j)
    before = snapshot(PIDS[x])
    vp.mu.mem_write(rnd + 0x30, struct.pack('<f', 1.0))
    base = [[as_read(c, i) for i in ALL] for c in STEPS]
    prev = [[heard(c, i, b) for i, b in zip(ALL, bs)] for c, bs in zip(STEPS, base)]
    vp.call_fn(apply, rnd, pv)
    after = snapshot(PIDS[x])
    now = [[as_read(c, i) for i in ALL] for c in STEPS]
    bad = [(c, i, b, p, n) for c, bs, ps, ns in zip(STEPS, base, prev, now) for i, b, p, n in zip(ALL, bs, ps, ns) if p != n]
    check(f'{nm}: the live preview plays what Apply sets, nothing else', not bad and prev != base,
          f'{len(bad)} differ (step, param, was, heard, set): {bad[:6]}')
    amt = struct.unpack('<f', vp.mu.mem_read(rnd + 0x30, 4))[0]
    ch = sum(a != b for a, b in zip(before, after))
    check(f'{nm}: {ch}/8 trigs changed, amount reset', ch >= (1 if x != 2 else 4) and amt == 0,
          f'{before} -> {after} amt {amt}')
    vp.w32(pairs + 0x800, 0)

# stock's own path (the hook "Randomize apply"): page key 4 on this page, inside stock's undo "Randomize"; Shift + Back
# undoes it (the first presses may leave the page first, as in vdev_chance)
BTN_SHIFT, BTN_BACK = 10, 7
vp.call_fn(step, rnd, -40)
vp.call_fn(step, rnd, 9 + 1 + 1)                     # Octave Jump
sel = vp.r32(rnd + 4)
pairs = vp.r32(sel + 4)
for j, c in enumerate(STEPS):
    vp.mu.mem_write(pairs + 2 * j, bytes([0, c]))
vp.w32(pairs + 0x800, len(STEPS))
vp.mu.mem_write(rnd + 0x30, struct.pack('<f', 1.0))
before = snapshot(PIDS[1])
vp.eve.cmd_log.clear()
s.tap(4, after_ms=400)
after, said = snapshot(PIDS[1]), any('Randomization applied' in t for t in d.texts())
check('page key 4 (stock\'s key, its undo around ours): Octave Jump applied, "Randomization applied"',
      after != before and said, f'{before} -> {after}, toast {said}')
presses = 0
while presses < 4 and snapshot(PIDS[1]) != before:
    vp.inputs.button(BTN_SHIFT, 0)
    s.run_ms(60)
    s.tap(BTN_BACK, after_ms=300)
    vp.inputs.button(BTN_SHIFT, 1)
    s.run_ms(100)
    presses += 1
check('Shift + Back undoes it', snapshot(PIDS[1]) == before, f'{snapshot(PIDS[1])} (before {before}), {presses} presses')

# notes at the edges (GitHub issues 9, 12): an octave is an octave or nothing; bank 2's "no note" (0) and lock-only trigs
# stay as they are and count for no other trig's note; the same for a trig without a note of its own (its lock bit off)
pv = vp.r32(d.sel + 0x5c)             # (stock's undo changed the pattern's buffer)
vp.inputs.button(BTN_SHIFT, 0); s.run_ms(50); s.tap(2, after_ms=200); vp.inputs.button(BTN_SHIFT, 1); s.run_ms(200)  # bank 2
for c in STEPS:
    s.pad(0, c, hold_ms=40, after_ms=60)
for t, top, notes in ((0, 119, [115, 119, 3, 0, 60, 60, 108, 12]), (8, 127, [115, 127, 0, 12, 60, 60, 13, 23])):
    for x in (0, 1, 2):                              # Melodic Walk, Octave Jump, Mirror
        for j, c in enumerate(STEPS):
            st = d.step(t, c)
            vp.call_fn(d.vfn(st, 0x10), st, 6, notes[j])
        lock = d.step(t, STEPS[4]) + 0x29            # (step + mask + 3: the lock-only bit)
        m = vp.mu.mem_read(lock, 1)[0]
        vp.mu.mem_write(lock, bytes([m | 0x10]))
        vp.call_fn(step, rnd, 40)                    # (bank 2 has fewer of stock's types: its index stays at their last)
        last = vp.r32(rnd + 0xc)
        vp.call_fn(step, rnd, -40)
        vp.call_fn(step, rnd, last + x + 1)
        pairs = vp.r32(vp.r32(rnd + 4) + 4)
        for j, c in enumerate(STEPS):
            vp.mu.mem_write(pairs + 2 * j, bytes([t, c]))
        vp.w32(pairs + 0x800, len(STEPS))
        bad, seen = [], set()
        for seed in range(1, 9):
            for j, c in enumerate(STEPS):
                st = d.step(t, c)
                vp.call_fn(d.vfn(st, 0x10), st, 6, notes[j])
            own = d.step(t, STEPS[5]) + 0x26         # (the sixth trig: its Note lock bit)
            vp.mu.mem_write(own, bytes([vp.mu.mem_read(own, 1)[0] & ~0x40]))
            vp.w32(rnd + 0x10, seed)
            vp.mu.mem_write(rnd + 0x30, struct.pack('<f', 1.0))
            prev = [heard(c, 6, n) for c, n in zip(STEPS, notes)] if t == 0 else None
            was = d.param(t, STEPS[5], 6)
            vp.call_fn(apply, rnd, pv)
            now = [d.param(t, c, 6) for c in STEPS]
            mute = [j for j in range(8) if j in (4, 5) or (t and not notes[j])]
            kept = was is None and now[5] is None
            now[5] = notes[5]
            if prev:
                prev[5] = notes[5]
            play = [j for j in range(8) if j not in mute]
            if not kept or any(now[j] != notes[j] for j in mute) or any(not (12 if t else 0) <= now[j] <= top for j in play) or \
                    (x == 1 and any(abs(now[j] - notes[j]) != 12 for j in play)) or \
                    (x == 2 and [now[j] for j in play] != [notes[j] for j in play][::-1]) or (prev and prev != now):
                bad.append((seed, notes, prev, now))
            seen.add(tuple(now))
        check(f'{names[x]}, track {t + 1}: "no note" and lock-only trigs untouched, every other note in range' +
              (', exactly an octave' if x == 1 else ''), not bad and (x == 2 or len(seen) > 1), f'{bad[:2]}')
        vp.mu.mem_write(lock, bytes([m]))
        vp.w32(pairs + 0x800, 0)
print(f'{sum(res)}/{len(res)} passed')
sys.exit(0 if all(res) else 1)
