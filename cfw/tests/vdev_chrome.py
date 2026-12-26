#!/usr/bin/env python3
"""FreePlay top bar + soft keys (chrome.c) on the virtual Play+ / Play RT / K66.

Boots once (one-off snapshot, as vdev_uikit.py), then checks:
  * the chrome widgets (UI manager slots) run FreePlay's vtable copies; the stock title / right / key texts draw
    nothing themselves
  * the knob page's top bar shows "Project", "Pattern 1" and the tempo pill "120"
  * a knob turn redraws neither the top bar nor the soft keys (no CMD_TEXT "Pattern 1" / "Live Rec" / "Perform")
    and copies fewer widget caches than the widgets on screen
  * Play: the bar is redrawn by itself (stock doesn't refresh it) and the middle key says "Stop"
  * a menu: the bar shows the menu path; Perform: the right key is drawn amber (#ffb02e) in the screenshot
  * the screensaver: Life / Cascade / Pipes come up after the wait when stopped (frames at ~60 Hz, each new, the
    display list under 8 KB, no fault), Off never, the wait honoured, playback holds it and Screen Dim away, a key
    wakes it (eaten; the encoder click and Back too, their releases), a pad too (its press and release eaten: no trig
    toggled; the same pad works again after)
  * a warm reset (the reset button, an update's reboot) keeps the RAM: started from the reset vector over this
    device's RAM, the chrome builds its copies again and draws (Play: Project, Pattern 1, Stop)
Screenshots: <out>/chrome_*.png

usage: vdev_chrome.py <patched.ppf> [--out DIR]   (exit status 0 = all pass)
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
from vdev_uikit import boot  # noqa: E402
from vdev_sliceview import BOOT_MS  # noqa: E402
import boards  # noqa: E402

UIM = dict(a_bar=0xa8, a_title=0xac, a_right=0xb0, b_bar=0x5c, b_right=0x60, b_title=0x64)
KEY_TILE, KEY_TEXT = 0xec, 0xf8


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--out')
    a = ap.parse_args()
    base = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    work = os.path.join(base, 'chrome')
    os.makedirs(work, exist_ok=True)
    os.environ['VPLAY_DIR'] = work
    out = a.out or os.path.join(work, 'shots')
    os.makedirs(out, exist_ok=True)
    results = []

    def check(name, ok, detail=''):
        results.append(bool(ok))
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''), flush=True)

    snap = boot(a.ppf, work, True)
    import flows
    import hle
    from session import Session
    s = Session(snap, ppf=a.ppf)
    vp, e = s.vp, s.vp.eve
    hle.enable_audio(vp)
    texts, cmds = [], []
    ot, ol = e.text, e.log
    e.text = lambda x, y, f, o, t: (texts.append(t), ot(x, y, f, o, t))[1]
    e.log = lambda n, args: (cmds.append(n), ol(n, args))[1]
    e.max_log = 10 ** 7
    s.run_ms(1500)
    s.touch(6, after_ms=600)
    ui = flows.ui_manager(vp)
    sh = 0 if vp.profile['name'].startswith('playplus') else 4   # chrome.c UIM_CHROME_SHIFT
    disp = vp.r32(vp.r32(ui) + 4)
    tab = vp.r32(disp + 8)

    def w(off):
        return vp.r32(tab + 4 * vp.r32(ui + off - sh))

    vt = {k: vp.r32(w(o)) for k, o in UIM.items()}
    in_ram = lambda v: 0x1FFF0000 <= v < 0x20080000 or 0x80000000 <= v < 0x82000000  # noqa: E731  (state arena: SDRAM; K66 SRAM)
    check('chrome widgets use FreePlay vtable copies (RAM)', all(in_ram(v) for v in vt.values()) and
          all(in_ram(vp.r32(w(KEY_TILE + 4 * k))) and in_ram(vp.r32(w(KEY_TEXT + 4 * k))) for k in range(3)),
          str({k: hex(v) for k, v in vt.items()}))
    check('bars and key tiles share one vtable, title / right / key texts the silent one',
          vt['a_bar'] == vt['b_bar'] == vp.r32(w(KEY_TILE)) and vt['a_title'] == vt['b_right'] == vp.r32(w(KEY_TEXT))
          and vt['a_bar'] != vt['a_title'], str({k: hex(v) for k, v in vt.items()}))
    s.shot(os.path.join(out, 'chrome_knob.png'))
    copies = []
    for i in range(3):
        texts.clear()
        cmds.clear()
        vp.inputs.knob(6, -1)
        s.run_ms(300)
        copies.append(cmds.count('MEMCPY'))
        if i == 2:
            redrawn = {'Pattern 1', 'Live Rec', 'Perform', 'Project', '120'} & set(texts)
            check('a knob turn redraws neither top bar nor soft keys', not redrawn, str(sorted(redrawn)))
    check('a knob turn copies fewer widget caches than stock (19 on the Play+ Volume page)', max(copies) <= 12, str(copies))
    texts.clear()
    s.tap(8, after_ms=400)                      # Play
    check('Play: the bar redraws by itself (Project, Pattern 1, 120), the middle key says Stop',
          {'Project', 'Pattern 1', '120', 'Stop'} <= set(texts), str(texts))
    s.shot(os.path.join(out, 'chrome_playing.png'))
    s.tap(8, after_ms=400)
    texts.clear()
    flows.open_menu(s)
    flows.enter_item(s, 7 if vp.profile['name'].startswith('playplus') else 6, after_ms=600)
    check('menu: the bar shows the menu path', 'Settings' in texts, str(texts[:12]))
    s.shot(os.path.join(out, 'chrome_menu.png'))
    flows.close_menu(s)
    s.tap(9, after_ms=600)                      # Perform
    p = s.shot(os.path.join(out, 'chrome_perform.png'))
    from PIL import Image
    im = Image.open(p).convert('RGB')
    px = im.getpixel((300 * im.width // 320, 235 * im.height // 240))
    check('Perform: the right soft key is amber', abs(px[0] - 0xff) < 30 and abs(px[1] - 0xb0) < 40 and px[2] < 80, str(px))
    s.tap(9, after_ms=400)
    # the tempo pill shows whole BPM only (user, 2026-11-19): set 120.4 in the project, the bar redraws by itself
    import struct
    proj = vp.r32(vp.profile['app'] + boards.of(vp).APP_PATMGR)                                       # pm[0] = the project
    vp.mu.mem_write(proj + 0x1f0, struct.pack('<f', 120.4))                         # PROJ_TEMPO
    texts.clear()
    s.run_ms(300)
    # 120.4 rounds to the "120" already shown: the pill is unchanged, so nothing may be redrawn at all
    check('tempo 120.4: pill unchanged ("120"), no redraw, no decimals', not any(t.startswith('120') for t in texts),
          str(texts))
    vp.mu.mem_write(proj + 0x1f0, struct.pack('<f', 98.6))
    texts.clear()
    s.run_ms(300)
    check('tempo 98.6 rounds to "99"', '99' in texts and not any('98' in t for t in texts), str(texts))

    # the screensaver (saver.c, chrome.c): Settings > Screensaver (1 Life by default) after Screensaver After (1 = 2 min)
    # without input while stopped -- here the last input set back -- its own full-screen widget, every other one quiet,
    # a frame per display frame; Off never; playback holds the idle clock (and Screen Dim's); a key only wakes it (Play
    # does not start), a pad only wakes it (press and release eaten, its trig as it was)
    B = boards.of(vp)
    ram = vp.profile['cfw_ram']
    LAST_INPUT, DIM, DIMMED, KT_DROPPED, SAVER, WAIT, SAVER_ON = 0x50, 0x48, 0x58, 0x5c, 0x64, 0x68, 0x80000000  # cfw_ram.screen
    seq = vp.r32(vp.profile['app'] + 0x10)
    playing = lambda: vp.call_fn(vp.r32(vp.r32(seq) + 0x28), seq) & 0xff   # noqa: E731  (SEQ_VT_PLAYING)
    now = lambda: vp.r32(B.sym('fw_millis'))   # noqa: E731
    up = lambda: vp.r32(ram + KT_DROPPED) & SAVER_ON   # noqa: E731
    idle = lambda ms: vp.w32(ram + LAST_INPUT, now() - ms)   # noqa: E731
    from vdev_stress import symbols
    sym, faults, frames = symbols(a.ppf, vp.profile['name']), [0], []
    vp.hook_addr(sym['cfw_fault'] & ~1, lambda *_: faults.__setitem__(0, faults[0] + 1))
    e.on_swap = getattr(e, 'on_swap', []) + [lambda ev: frames.append((ev.dl_ptr, hash(ev.last_dl[:ev.dl_ptr])))]
    check('defaults: Screensaver Life, after 2 min', vp.r32(ram + SAVER) == 1 and vp.r32(ram + WAIT) == 1,
          f'{vp.r32(ram + SAVER)} {vp.r32(ram + WAIT)}')
    idle(110000)
    s.run_ms(500)
    check('110 s idle: not yet', not up())
    for style, name in ((1, 'Life'), (2, 'Cascade'), (3, 'Pipes')):
        vp.w32(ram + SAVER, style)
        if style == 1:                          # the page under it, to compare after the wake (its kept picture)
            pre = Image.open(s.shot(os.path.join(out, 'chrome_presaver.png'))).convert('RGB').crop((0, 50, 640, 430))
        idle(125000)
        s.run_ms(300)
        texts.clear()
        frames.clear()
        s.run_ms(2000)
        n, dl = len(frames), max((f[0] for f in frames), default=0)
        check(f'screensaver {name}: up after the wait, ~60 frames a second, each new, display list under 8 KB, no stock '
              f'text, no fault', up() and n >= 100 and len({f[1] for f in frames}) >= n - 2 and dl < 8192 and
              not ({'Pattern 1', 'Project', '120'} & set(texts)) and not faults[0],
              f'up {up():#x} frames {n} distinct {len({f[1] for f in frames})} DL max {dl} texts {texts[:4]} faults {faults[0]}')
        print(f'  {name}: {n / 2:.0f} frames/s, display list max {dl} bytes', flush=True)
        s.shot(os.path.join(out, f'chrome_saver_{name.lower()}.png'))
        texts.clear()
        s.tap(8, after_ms=400)                  # Play: eaten
        check(f'screensaver {name}: a key wakes it and does nothing else', not up() and not playing(),
              f'{vp.r32(ram + KT_DROPPED):#x} playing {playing()}')
        if style == 1:
            s.run_ms(300)
            ws = [w for (w,) in struct.iter_unpack('<I', e.last_dl[:e.dl_ptr or 8192])]
            post = Image.open(s.shot(os.path.join(out, 'chrome_postsaver.png'))).convert('RGB').crop((0, 50, 640, 430))
            check('after the wake: the page as before the screensaver (its kept picture not mixed with the blank one), '
                  'contexts balanced', post.tobytes() == pre.tobytes() and ws.count(0x23000000) <= ws.count(0x22000000),
                  f'same {post.tobytes() == pre.tobytes()} save {ws.count(0x22000000)} restore {ws.count(0x23000000)}')
    check('screensaver gone: the chrome drawn again', {'Pattern 1', 'Project'} <= set(texts), str(texts[:8]))
    cur = lambda: vp.r32(flows.ui_manager(vp) + vp.profile['ui_cur'])   # noqa: E731  (the UI's current screen)
    for k, kn in ((flows.BTN_MENU, 'the encoder click (stock: the Menu on its release)'), (flows.BTN_BACK, 'Back')):
        idle(125000)
        s.run_ms(300)
        was, scr = up(), cur()
        s.tap(k, after_ms=600)
        check(f'screensaver: {kn} wakes it and does nothing else (its release eaten too)', was and not up() and cur() == scr,
              f'up {was:#x} -> {up():#x}, screen {scr:#x} -> {cur():#x} ({flows.current_screen(s)})')
        flows.close_menu(s)
    vp.w32(ram + SAVER, 0)
    idle(40 * 60000)
    s.run_ms(1000)
    check('Screensaver Off: never', not up())
    vp.w32(ram + SAVER, 2)
    vp.w32(ram + WAIT, 0)                       # 1 min
    idle(55000)
    s.run_ms(500)
    was = up()
    idle(62000)
    s.run_ms(500)
    check('Screensaver After 1 min: not at 55 s, up at 62 s', not was and up(), f'{was:#x} {up():#x}')
    s.tap(8, after_ms=400)                      # (eaten: wakes it)
    vp.w32(ram + WAIT, 1)
    vp.w32(ram + DIM, 1)                        # Screen Dim 30 s
    s.tap(8, after_ms=400)                      # Play
    idle(300000)
    s.run_ms(2500)
    check('playing: the idle clock held (no screensaver, no Screen Dim)', playing() and not up() and
          not vp.mu.mem_read(ram + DIMMED, 1)[0] and now() - vp.r32(ram + LAST_INPUT) < 1500,
          f'playing {playing()} up {up():#x} dimmed {vp.mu.mem_read(ram + DIMMED, 1)[0]} idle {now() - vp.r32(ram + LAST_INPUT)}')
    s.tap(8, after_ms=400)                      # Stop
    idle(125000)
    s.run_ms(500)
    check('stopped: the screensaver and Screen Dim come again', not playing() and up() and vp.mu.mem_read(ram + DIMMED, 1)[0],
          f'playing {playing()} up {up():#x} dimmed {vp.mu.mem_read(ram + DIMMED, 1)[0]}')
    vp.w32(ram + DIM, 0)
    vp.w32(ram + SAVER, 1)
    s.tap(8, after_ms=400)                      # (eaten: wakes it)
    idle(125000)
    s.run_ms(500)
    was_up = up()
    nm = vp.profile['name']
    APP = 0x1fff44a8 if nm.endswith('k66') else 0x2000aa68 if nm.startswith('play-') else 0x20018c18

    def trig00():  # track 1, step 1 (pad 0, 0) has a trig
        tr = vp.call_fn(sym['cfw_app_track'] | 1, APP, 0, 0)
        st = tr and vp.call_fn(vp.r32(vp.r32(tr)), tr, 0)
        return bool(st) and bool(vp.call_fn(vp.r32(vp.r32(st) + 0x0c), st) & 0xff)
    before = trig00()
    s.pad(0, 0, hold_ms=40, after_ms=300)
    check('screensaver: a pad wakes it and does nothing else (press and release eaten: the trig as it was)',
          was_up and not up() and trig00() == before and not vp.r32(ram + KT_DROPPED) & 0xff0000,
          f'up {was_up:#x} now {vp.r32(ram + KT_DROPPED):#x} trig {before} -> {trig00()}')
    s.pad(0, 0, hold_ms=40, after_ms=300)
    check('screensaver: after the wake the same pad toggles its trig again', trig00() != before, f'{before}')
    s.pad(0, 0, hold_ms=40, after_ms=300)
    # a pad held from before the screensaver: its release wakes it and goes on to stock (no step left held)
    import unicorn.arm_const as A
    rel = []
    FW_IN_PAD = 0x2a6b0 if nm.endswith('k66') else 0x600502fc if nm.startswith('play-') else 0x600d9cd4   # symbols.ld
    vp.hook_addr(FW_IN_PAD, lambda v: rel.append(v.mu.reg_read(A.UC_ARM_REG_R2)))
    vp.inputs.pad(1, 3, 0)
    s.run_ms(400)
    idle(125000)
    s.run_ms(500)
    was, n0 = up(), len(rel)
    vp.inputs.pad(1, 3, 1)
    s.run_ms(600)
    check('screensaver: a pad held from before it, its release wakes it and goes on to stock (the step let go)',
          was and not up() and rel[n0:] == [1], f'up {was:#x} -> {up():#x}, stock got {rel}')
    s.pad(1, 3, hold_ms=40, after_ms=300)
    keys = []   # a key that wakes it: its press and its release eaten (stock's Back release on the grid: Live Rec)
    FW_IN_BUTTON = 0x2a774 if nm.endswith('k66') else 0x600503bc if nm.startswith('play-') else 0x600d9d94   # symbols.ld
    vp.hook_addr(FW_IN_BUTTON, lambda v: keys.append((v.mu.reg_read(A.UC_ARM_REG_R1), v.mu.reg_read(A.UC_ARM_REG_R2))))
    idle(125000)
    s.run_ms(500)
    was = up()
    s.tap(flows.BTN_BACK, hold_ms=300, after_ms=400)
    check('screensaver: Back wakes it, stock sees neither its press nor its hold or release',
          was and not up() and not [k for k in keys if k[0] == flows.BTN_BACK], f'up {was:#x}, stock got {keys}')

    # the ms counter wraps after 49.7 days up: time going "backwards" by a wrap is not a reboot (cfw_ram kept)
    vp.w32(B.sym('fw_millis'), 0xFFFFF000)          # (as on a device up that long: the last pass's time with it, cfw_ram +4)
    vp.w32(ram + 4, 0xFFFFF000)
    vp.w32(ram + LAST_INPUT, 0xFFFFF000)
    s.run_ms(6000)
    check('the ms counter wraps (49.7 days up): FreePlay\'s RAM kept (not taken for a reboot), no fault, no screensaver',
          vp.r32(ram + LAST_INPUT) == 0xFFFFF000 and now() < 0x10000 and not faults[0] and not up(),
          f'last input {vp.r32(ram + LAST_INPUT):#x} now {now():#x} faults {faults[0]} up {up():#x}')

    # a warm reset keeps the RAM: the image starts again over the last boot's FreePlay state (cfw_ram, cfw_ui_ram,
    # the state arena), the display manager and its widgets built anew by stock
    import stage
    k66 = vp.profile['name'].endswith('k66')
    ram = [(0x1FFF0000, 0x40000), (0x70000000, 0x2000000)] if k66 else \
        [(b, e + 1 - b) for b, e, _ in vp.mu.mem_regions() if b in (0, 0x20000000, 0x20200000, 0x80000000)]
    kept = [(b, bytes(vp.mu.mem_read(b, n))) for b, n in ram]
    warm = os.path.join(work, 'warm.snap')
    _, why = stage.stage(a.ppf, None, warm, insns=BOOT_MS * 100_000, seconds=3600, quiet=True, keep_sd=True,
                         setup=lambda v: [v.mu.mem_write(b, x) for b, x in kept])
    check('warm reset: the boot runs through', why is None, str(why))
    s = Session(warm, ppf=a.ppf)
    vp, e = s.vp, s.vp.eve
    hle.enable_audio(vp)
    texts.clear()
    ot = e.text
    e.text = lambda x, y, f, o, t: (texts.append(t), ot(x, y, f, o, t))[1]
    s.run_ms(1500)
    s.touch(6, after_ms=600)
    ui = flows.ui_manager(vp)
    disp = vp.r32(vp.r32(ui) + 4)
    tab = vp.r32(disp + 8)
    vt = {k: vp.r32(w(o)) for k, o in UIM.items()}
    check('warm reset: the chrome widgets run FreePlay vtable copies again', all(in_ram(v) for v in vt.values()),
          str({k: hex(v) for k, v in vt.items()}))
    texts.clear()
    s.tap(8, after_ms=400)                      # Play
    check('warm reset: Play, the bar redraws (Project, Pattern 1), the middle key says Stop',
          {'Project', 'Pattern 1', 'Stop'} <= set(texts), str(texts))
    s.shot(os.path.join(out, 'chrome_warm.png'))
    s.tap(8, after_ms=400)
    print(f'{sum(results)}/{len(results)} passed; screenshots in {out}')
    return 0 if all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
