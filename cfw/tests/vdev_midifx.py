#!/usr/bin/env python3
"""MIDI FX on a MIDI track's Repeat page (midifx.c, canvas 51) on the virtual Play+, real firmware end to end.
Notes are played into stock's MIDI device through its hooked vtable slots (as the sequencer and the pads do); what goes
out is logged at stock's handler with the effect's own sample clock.
  * the page: Menu has no MIDI FX; Shift on a MIDI track's Repeat page shows ARP / ECHO, Shift + top key the ARP editor
    (it stays without Shift), its ON row's click = ARP on (the project's FreePlay settings), a row's click + turn changes it
  * ARP Up 1/16 at 120 BPM over C E G: C E G C ... every 5512 samples, each off after 60 %; let go: it stops
  * a channel without an effect: notes pass untouched
  * ECHO 4 x 3/16, 30 % softer, Pitch +2: the note, then 4 repeats 16537 samples apart
  * a trig on a MIDI track reaches the arp (the sequencer's path)
  * GitHub issues 5, 7, 11: two notes of a pitch held, one let go: the arp plays on; Stop (CC 123) ends the repeats to
    come, lets go what sounds, and a restart plays clean; the last note let go while the editor draws: no division by 0
  * the Play+'s synths (hardware 2026-12-04): their input hooked; Synth 1's own ARP (not Jack channel 1's) over C E G
    played into it: C E G in order on the synth, every note let go
usage: vdev_midifx.py <patched.ppf> [--out DIR]   (exit status 0 = all pass)
"""
import argparse
import glob
import hashlib
import os
import struct
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
from vdev_slice import Device, boot_snapshot  # noqa: E402

MFX_PTR = 0x9c                       # cfw_state.mfx
PROF = os.environ.get('VPLAY_PROFILE', 'playplus-1.3.0')
PLAY = 'play-1.6.0' in PROF  # the Play (RT / K66); every board: its MIDI outputs' own handlers (Jack, USB: flash vtable words)
K66 = PROF.endswith('k66')
STOCK_HANDLER = 0x42e0 if K66 else 0x6002290c if PLAY else 0x600ab67c   # the Jack output's
DEV_VT = 0x9aa8c if K66 else 0x600c1214 if PLAY else 0x60076bf8
USB_VT = 0x9ad40 if K66 else 0x600c1534 if PLAY else 0x60076f18
BTN_TOP, BTN_BOT, BTN_CLICK, BTN_BACK, BTN_PLAY, BTN_SHIFT = 0, 3, 6, 7, 8, 10
SCRATCH = 0x1fff8800 if K66 else 0x81fff000  # a message to send (K66: the SRAM_L tail; else SDRAM past the sample pool)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--out')
    a = ap.parse_args()
    work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    os.makedirs(work, exist_ok=True)
    tag = hashlib.sha256(open(a.ppf, 'rb').read()).hexdigest()[:10]
    snap = os.path.join(work, f'{os.path.basename(a.ppf)}.{tag}.boot.snap')
    if not os.path.exists(snap):
        boot_snapshot(a.ppf, snap)
    out = a.out or os.path.join(work, 'shots')
    os.makedirs(out, exist_ok=True)
    results = []

    def check(name, ok, detail=''):
        results.append(ok)
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''))

    import flows
    import hle
    from unicorn.arm_const import UC_ARM_REG_R0, UC_ARM_REG_R1
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    ram = vp.profile['cfw_ram']
    sym = {}
    mp = os.path.join(os.path.dirname(a.ppf), 'link.map')
    for ln in open(mp if os.path.exists(mp) else os.path.join(os.path.dirname(a.ppf), 'link_k66.map' if K66 else 'link_rt1062.map')):
        p = ln.split()
        if len(p) == 2 and p[0].startswith('0x'):
            sym[p[1]] = int(p[0], 16)
    sent = []

    def handler(vp):
        mx = vp.r32(ram + MFX_PTR)
        m = bytes(vp.mu.mem_read(vp.mu.reg_read(UC_ARM_REG_R1), 8))
        t = m[0]
        if t in (4, 5) or (t == 6 and m[6] == 123 and not m[4]):
            sent.append((vp.r32(mx + 4) if mx else 0, 5 if t == 4 and not m[7] else t, m[4], m[6], m[7]))
    vp.hook_addr(STOCK_HANDLER, handler)
    hle.enable_audio(vp)
    s.run_ms(400)
    r0 = 0x1fff0000 if K66 else 0x20000000
    m = bytes(vp.mu.mem_read(r0, 0x40000 if K66 else 0x80000))
    devs = [r0 + i for i in range(0, len(m) - 3, 4) if struct.unpack_from('<I', m, i)[0] == DEV_VT]
    check('stock MIDI device found', len(devs) >= 1, str(devs))
    dev = devs[0] if devs else 0
    g = 'cfw_g_' if K66 else ''  # the K66 enters through the guard stubs (guard.c)
    check('the Jack / USB outputs\' handlers point at FreePlay', vp.r32(DEV_VT) == sym[g + 'cfw_midi_jack'] and
          vp.r32(USB_VT) == sym[g + 'cfw_midi_usb'], hex(vp.r32(DEV_VT)))

    def note(ch, n, v, on=True):                   # into the Jack output's handler (as the sequencer does)
        vp.mu.mem_write(SCRATCH, struct.pack('<IBBBB', 4 if on else 5, ch, 0, n, v))
        vp.call_fn(sym['cfw_midi_jack'] | 1, dev, SCRATCH)

    def shift(on):
        vp.inputs.button(BTN_SHIFT, 0 if on else 1)
        s.run_ms(60)

    def ed():                                       # the editor up: 1 ARP, 2 ECHO (struct mfx: 6 words, then ed)
        mx = vp.r32(ram + MFX_PTR)
        return vp.mu.mem_read(mx + 24, 1)[0] if mx else -1

    def shot(name):
        f = os.path.join(out, name)
        s.shot(f)
        return open(f, 'rb').read()

    # the page: no Menu entry any more; a MIDI track (track 9 on Jack channel 1, a trig on step 1), its Repeat page
    flows.open_menu(s)
    scr = vp.r32(vp.r32(d.listener + 8) + 0x10)
    root = vp.r32(scr + 0x2c)
    lab = vp.r32(root + 0x34)
    names = [bytes(vp.mu.mem_read(vp.r32(lab + 4 * i), 24)).split(b'\0')[0].decode('latin1')
             for i in range(vp.r32(root + 0x0c))]
    check('Menu: no MIDI FX (it is on the Repeat page)', 'MIDI FX' not in names, str(names))
    flows.close_menu(s)
    s.run_ms(300)
    shift(1)
    s.tap(2, after_ms=200)
    shift(0)
    s.run_ms(200)
    s.pad(0, 19, hold_ms=40, after_ms=200)
    s.pad(0, 0, hold_ms=40, after_ms=200)
    vp.inputs.pad(0, 0, 0)                          # the trig held: its Device -> Jack Channel 1 (the Play+: Synth 1 first)
    s.run_ms(100)
    s.knob(2, -40, after_ms=300)
    vp.inputs.pad(0, 0, 1)
    s.run_ms(300)
    s.touch(13)
    s.run_ms(600)
    a0 = shot('mfx_repeat.png')
    shift(1)
    s.run_ms(500)
    a1 = shot('mfx_layer.png')
    check('Shift on a MIDI track\'s Repeat page: another picture (ARP / ECHO; mfx_layer.png)', a0 != a1)
    s.tap(BTN_TOP, after_ms=300)
    shift(0)
    s.run_ms(500)
    check('Shift + top key: the ARP editor; it stays without Shift', ed() == 1, str(ed()))
    shot('mfx_arp_off.png')
    s.tap(BTN_CLICK, after_ms=300)                  # the ON row: ARP on (channel 1)
    s.run_ms(500)
    s.shot(os.path.join(out, 'mfx_arp_on.png'))

    # ARP Up 1/16
    del sent[:]
    for n in (67, 60, 64):
        note(0, n, 100)
    s.run_ms(700)
    on = [x for x in sent if x[1] == 4]
    check('ARP: C E G C E ... in order', [x[3] for x in on[:5]] == [60, 64, 67, 60, 64], str(on[:6]))
    arp_on_cfg = vp.r32(vp.call_fn(sym['cfw_mod_save_data'] | 1) + 588)  # (channel 1's ARP setting: Synth 1's below)
    gaps = [on[i + 1][0] - on[i][0] for i in range(min(4, len(on) - 1))]
    check('ARP: a 1/16 at 120 BPM apart (5512 +- one block)', gaps and all(abs(g - 5512) <= 128 for g in gaps), str(gaps))
    offs = [x for x in sent if x[1] == 5]
    if on and offs:
        g = offs[0][0] - on[0][0]
        check('ARP: Gate 60 % (3307 +- one block)', abs(g - 3307) <= 128, str(g))
    for n in (60, 64, 67):
        note(0, n, 0, on=False)
    s.run_ms(100)
    n0 = len(sent)
    s.run_ms(500)
    check('let go: the arp stops', len(sent) == n0, str(sent[n0:][:4]))
    check('every arp note was let go', sum(1 for x in sent if x[1] == 4) == sum(1 for x in sent if x[1] == 5))
    def grid_ys():                                   # the roll's held-note lines (UI_GRID rects) in the last frame
        ys, col = [], 0
        for (w,) in struct.iter_unpack('<I', vp.eve.last_dl):
            if w >> 24 == 4:
                col = w & 0xFFFFFF
            elif w >> 30 == 1 and col == 0x2A2A30:
                ys.append((w & 0x7FFF) / 16)
            elif w == 0:
                break
        return ys
    for n in (36, 60, 72):                           # held notes three octaves apart (C2 C4 C5): their lines stay in
        note(0, n, 100)                              # the roll's box (y 50..142), not over the ARP title
    s.run_ms(400)
    ys = [y for y in grid_ys() if y > 24]              # (the header's own line at 23)
    shot('mfx_arp_wide.png')
    check('held notes three octaves apart: their lines inside the roll (y 50..142)',
          len(ys) >= 6 and all(50 <= y <= 142 for y in ys), str(ys))
    for n in (36, 60, 72):
        note(0, n, 0, on=False)
    s.run_ms(300)
    del sent[:]
    note(1, 50, 90)
    note(1, 50, 0, on=False)
    s.run_ms(100)
    check('channel 2 (no effect): passes untouched', [x[1:] for x in sent] == [(4, 1, 50, 90), (5, 1, 50, 0)], str(sent))

    # ECHO: its editor (the editor takes the keys), on, Pitch +2 (row 4: click, turn, click)
    s.tap(BTN_BOT, after_ms=300)
    s.tap(BTN_CLICK, after_ms=300)
    s.turn(4, after_ms=200)
    s.tap(BTN_CLICK, after_ms=200)
    s.turn(2, after_ms=200)
    s.tap(BTN_CLICK, after_ms=300)
    s.run_ms(400)
    s.shot(os.path.join(out, 'mfx_echo.png'))
    s.tap(BTN_TOP, after_ms=200)                     # back to ARP, and off: echo alone
    s.tap(BTN_CLICK, after_ms=300)
    del sent[:]
    note(0, 60, 100)
    s.run_ms(1800)
    note(0, 60, 0, on=False)
    s.run_ms(100)
    on = [x for x in sent if x[1] == 4]
    check('ECHO: the note and 4 repeats', len(on) == 5, str(on))
    if len(on) == 5:
        gaps = [on[i + 1][0] - on[i][0] for i in range(4)]
        check('ECHO: 3/16 apart (16537 +- one block)', all(abs(g - 16537) <= 128 for g in gaps), str(gaps))
        check('ECHO: 30 % softer each', [x[4] for x in on] == [100, 70, 49, 34, 23], str([x[4] for x in on]))
        check('ECHO: Pitch +2 each', [x[3] for x in on] == [60, 62, 64, 66, 68], str([x[3] for x in on]))
    check('ECHO: every repeat let go', sum(1 for x in sent if x[1] == 5 and x[3] != 60) == 4, str(sent))
    check('the ECHO editor, then ARP\'s again (the editor takes the keys)', ed() == 1, str(ed()))
    s.tap(BTN_BACK, after_ms=300)
    check('Back: the editor closes', ed() == 0, str(ed()))

    # the sequencer's path: the MIDI track's trig (Jack channel 1, which echoes now)
    del sent[:]
    s.tap(BTN_PLAY, hold_ms=40, after_ms=1200)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=200)
    on = [x for x in sent if x[1] == 4]
    check('a trig on a MIDI track is echoed', len(on) >= 2 and len({x[3] for x in on}) >= 2, str(on[:5]))

    # Stop: nothing new after its all notes off (channel 1 echoes; the trig repeats 3/16 later)
    s.run_ms(2500)
    for wait in (60, 420):                           # before the first repeat, during it
        del sent[:]
        s.tap(BTN_PLAY, hold_ms=40, after_ms=wait)
        s.tap(BTN_PLAY, hold_ms=40, after_ms=1800)
        cc = [i for i, x in enumerate(sent) if x[1] == 6]
        ons, off = [x[3] for x in sent if x[1] == 4], [x[3] for x in sent if x[1] == 5]
        check(f'Stop {wait} ms in: all notes off, no note after it, every note let go', len(cc) == 1 and
              not [x for x in sent[cc[0]:] if x[1] == 4] and set(ons) == set(off) and len(ons) <= len(off), str(sent))
    del sent[:]
    s.tap(BTN_PLAY, hold_ms=40, after_ms=60)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=20)
    n0 = len(sent)
    s.tap(BTN_PLAY, hold_ms=40, after_ms=700)        # again at once: the same note, its repeats once each
    again = [x[3] for x in sent[n0:] if x[1] == 4]
    s.tap(BTN_PLAY, hold_ms=40, after_ms=300)
    check('Play again at once: no repeat of the first run', len(again) >= 2 and len(set(again[:3])) == len(again[:3]), str(sent))

    # the arp on channel 1: two notes of one pitch, one let go
    ms = vp.call_fn(sym['cfw_mod_save_data'] | 1)
    vp.w32(ms + 588, arp_on_cfg)
    s.run_ms(300)
    note(0, 60, 100), note(0, 60, 100)
    s.run_ms(300)
    note(0, 60, 0, on=False)
    del sent[:]
    s.run_ms(400)
    n1 = sum(1 for x in sent if x[1] == 4)
    note(0, 60, 0, on=False)
    s.run_ms(50)
    del sent[:]
    s.run_ms(400)
    check('two notes of a pitch: one let go, the arp plays on; both: it stops', n1 >= 3 and not sent, f'{n1} {sent}')

    # Stop, then a new arp on another key: the first run's late note off (its trig's gate) leaves the arp's own note alone
    vp.w32(ms + 588, arp_on_cfg & ~(3 << 7) | 1 << 7)        # 2 octaves: 36 plays 36, 48
    note(0, 48, 100)
    s.run_ms(300)
    vp.mu.mem_write(SCRATCH, struct.pack('<IBBBB', 6, 0, 0, 123, 0))
    vp.call_fn(sym['cfw_midi_jack'] | 1, dev, SCRATCH)
    del sent[:]
    note(0, 36, 100)
    n = 0
    while n < 400 and not (sent and sent[-1][1] == 4 and sent[-1][3] == 48):
        s.run_ms(3)
        n += 1
    del sent[:]
    note(0, 48, 0, on=False)
    late = list(sent)
    s.run_ms(300)
    check('a late note off from before Stop does not cut the new arp\'s note', n < 400 and not late and
          len([x for x in sent if x[1] == 5 and x[3] == 48]) >= 1, f'{n} {late}')
    note(0, 36, 0, on=False)
    s.run_ms(50)
    vp.w32(ms + 588, arp_on_cfg)

    # the editor's picture while the interrupt lets the last note go: the arp's count reads 0 after its first read
    from unicorn import UC_HOOK_CODE, UC_HOOK_MEM_READ
    from unicorn import arm_const
    import capstone
    md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB | capstone.CS_MODE_MCLASS)
    note(0, 60, 100)
    s.run_ms(100)
    mx = vp.r32(ram + MFX_PTR)
    arps = mx + 28
    a0 = next(a for a in range(arps, arps + 4 * 36, 36) if vp.mu.mem_read(a + 1, 1)[0])
    reads, zero = [0], []

    def rd(mu, acc, addr, size, val, _):
        reads[0] += 1
        if reads[0] == 2:
            mu.mem_write(a0 + 1, b'\0')

    def code(mu, addr, size, _):
        if size == 4 and mu.mem_read(addr, 2)[1] == 0xfb and mu.mem_read(addr, 2)[0] & 0xd0 == 0x90:
            i = next(md.disasm(bytes(mu.mem_read(addr, 4)), addr), None)
            if i and i.mnemonic in ('udiv', 'sdiv'):
                r = i.op_str.split(', ')[-1]
                if mu.reg_read(getattr(arm_const, 'UC_ARM_REG_' + r.upper())) == 0:
                    zero.append(hex(addr))
    x_ed = vp.mu.mem_read(mx + 24, 1)
    vp.mu.mem_write(mx + 24, b'\1')                  # the ARP editor (its roll reads the held notes)
    h1 = vp.mu.hook_add(UC_HOOK_MEM_READ, rd, None, a0 + 1, a0 + 1)
    h2 = vp.mu.hook_add(UC_HOOK_CODE, code)
    vp.call_fn(sym['cfw_mfx_draw'] | 1, 0)
    vp.mu.hook_del(h1), vp.mu.hook_del(h2)
    vp.mu.mem_write(mx + 24, bytes(x_ed))
    check('the last note let go while the ARP picture is drawn: no division by 0', reads[0] >= 2 and not zero, f'{reads} {zero[:4]}')

    if not PLAY and not K66:  # the Play+'s synths: their input (`.data` vtable 0x200022c4 slot 3, the secondary's slot 0)
        SYN_OBJ, SYN_VT, SYN_VT2, SYN_STOCK, O_MFX, O_SMFX = 0x20042390, 0x200022c4, 0x200022e0, 0x600ddf44, 588, 1332
        check('the synths\' input points at FreePlay', vp.r32(SYN_VT + 12) == sym['cfw_synth_in'] and
              vp.r32(SYN_VT2) == sym['cfw_synth_in8'], f'{vp.r32(SYN_VT + 12):#x} {vp.r32(SYN_VT2):#x}')
        ms = vp.call_fn(sym['cfw_mod_save_data'] | 1)
        arp_cfg = arp_on_cfg or vp.r32(ms + O_MFX)
        vp.mu.mem_write(ms + O_SMFX, struct.pack('<I', arp_cfg))       # Synth 1: ARP (as channel 1 had it)
        vp.mu.mem_write(ms + O_MFX, struct.pack('<I', 0))              # Jack channel 1: off (the synth's own setting)
        syn = []
        vp.hook_addr(SYN_STOCK, lambda vp: syn.append(bytes(vp.mu.mem_read(vp.mu.reg_read(UC_ARM_REG_R1), 8))))

        def snote(n, v, on=True):
            vp.mu.mem_write(SCRATCH, struct.pack('<IBBBB', 4 if on else 5, 0, 0, n, v))
            vp.call_fn(sym['cfw_synth_in'] | 1, SYN_OBJ, SCRATCH)
        s.run_ms(3000)                              # (the MIDI track's echo repeats above end first)
        del sent[:]
        for n in (60, 64, 67):
            snote(n, 100)
        s.run_ms(1500)
        for n in (60, 64, 67):
            snote(n, 0, False)
        s.run_ms(400)
        son = [m[6] for m in syn if m[0] == 4 and m[7]]
        soff = sum(1 for m in syn if m[0] == 5 or (m[0] == 4 and not m[7]))
        check('Synth 1\'s ARP: C E G C ... in order on the synth', son[:4] == [60, 64, 67, 60], str(son[:6]))
        check('Synth 1: every arp note let go', len(son) >= 4 and soff >= len(son), f'{len(son)} on, {soff} off')
        del syn[:]                                  # all notes off (stock's Stop) while the arp plays: it ends
        snote(60, 100)
        s.run_ms(300)
        vp.mu.mem_write(SCRATCH, struct.pack('<IBBBB', 6, 0, 0, 123, 0))
        vp.call_fn(sym['cfw_synth_in'] | 1, SYN_OBJ, SCRATCH)
        n0 = len(syn)
        s.run_ms(400)
        check('Synth 1: all notes off ends its arp', n0 > 2 and not [m for m in syn[n0:] if m[0] == 4], str(syn[n0:][:4]))
        check('Synth 1\'s notes stay off the Jack (its own settings)', not [x for x in sent if x[1] == 4], str(sent[:3]))
    print(f'{sum(results)}/{len(results)} passed')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
