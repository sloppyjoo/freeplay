#!/usr/bin/env python3
"""Settings > Firmware > Version: FreePlay's page (firmware.c, bootanim.c; user, 2026-12-01), real firmware end to end.

  * the Firmware list keeps stock's rows; its "Version: ..." row is a submenu row in the same place
  * a click opens the page (view wmode 17): the animation runs (the picture changes), then stays on the whole logo
    centred, nothing else on the page (no version number, user 2026-12-05)
  * any key leaves: a pad, and (opened again) the encoder's click; the encoder's turn does not
  * stock's Build row and the rest stay
  * the screensaver over one screen after another, then over Update Firmware's file list (five .ppf files on the card):
    every other widget silent, none of stock's classes left drawing (hardware 2026-12-17: room for four classes, filled
    by the first met; after a long session the list stayed over the pipes)

usage: vdev_fwpage.py <patched.ppf> [--snap BOOT.snap] [--out DIR]   (exit status 0 = all pass)
"""
VERSION = '1.0.4'  # FreePlay's version in the Firmware list (target.h CFW_VERSION_STRING)
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'vdev'))
sys.path.insert(0, HERE)
from vdev_slice import Device, boot_snapshot  # noqa: E402
from PIL import Image  # noqa: E402

WMODE = 0x08 + 0x29  # cfw_state.view.wmode
ABOUT = 17
BTN_CLICK = 6


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('ppf')
    ap.add_argument('--snap')
    ap.add_argument('--out')
    a = ap.parse_args()
    work = os.environ.setdefault('VPLAY_DIR', os.path.join('/tmp', 'vplay-' + str(os.getuid())))
    os.makedirs(work, exist_ok=True)
    snap = a.snap or os.path.join(work, os.path.basename(a.ppf) + '.fw.boot.snap')
    if not os.path.exists(snap):  # (the card's /Firmware as the user's: five firmware files for Update Firmware's list)
        import hle  # (stock's filter: the board's name first)
        pre = 'PlayPlus' if (os.environ.get('VPLAY_PROFILE') or hle.detect_profile(a.ppf)).startswith('playplus') else \
            'PolyendPlay'
        boot_snapshot(a.ppf, snap, sd_files={f'/Firmware/{pre}_{n}.ppf': b':00000001FF\r\n' for n in
                                             ('v1', 'FP_Test9', 'FP_Test', 'FP_1217', 'FP_1214b')})
    out = a.out or os.path.join(work, 'shots')
    os.makedirs(out, exist_ok=True)
    results = []

    def check(name, ok, detail=''):
        results.append(ok)
        print(f"{'PASS' if ok else 'FAIL'} {name}" + (f': {detail}' if detail and not ok else ''))

    import flows
    d = Device(a.ppf, snap)
    s, vp = d.s, d.vp
    ram = vp.profile['cfw_ram']
    wmode = lambda: vp.mu.mem_read(ram + WMODE, 1)[0]  # noqa: E731
    settings = 7 if vp.profile['name'].startswith('playplus') else 6
    s.run_ms(300)

    def rows():
        scr = vp.r32(vp.r32(d.listener + 8) + 0x10)
        sub = vp.r32(scr + 0x2c)
        n, it, lab = vp.r32(sub + 0x0c), vp.r32(sub + 0x28), vp.r32(sub + 0x34)
        return [(bytes(vp.mu.mem_read(vp.r32(lab + 4 * i), 40)).split(b'\0')[0].decode('latin1'),
                 vp.mu.mem_read(vp.r32(it + 4 * i) + 8, 1)[0]) for i in range(n)]

    def open_page():
        flows.open_menu(s)
        flows.enter_item(s, settings)
        names = [r[0] for r in rows()]
        flows.enter_item(s, names.index('Firmware') if 'Firmware' in names else 0)
        fw = rows()
        ver = [i for i, (t, _) in enumerate(fw) if t.startswith('Version: ')]
        flows.enter_item(s, ver[0] if ver else 0, after_ms=100)
        return fw, ver

    def shot(name):
        p = os.path.join(out, name)
        s.shot(p)
        return Image.open(p).convert('L').resize((320, 240))

    fw, ver = open_page()
    check('the Firmware list: stock rows, Version second, as a submenu row',
          len(ver) == 1 and ver[0] == 1 and fw[1][1] == 0 and fw[0][0] == 'Update Firmware' and
          fw[2][0].startswith('Build: ') and 'FreePlay' in fw[1][0], str(fw))
    check('a click opens the page', wmode() == ABOUT, str(wmode()))
    pics = []
    for k in range(6):  # the first ~0.6 s: the animation's early frames
        pics.append(list(shot(f'fwpage_{k}.png').crop((53, 58, 266, 182)).getdata()))
        s.run_ms(100)
    check('the animation runs (its picture changes)', len({tuple(p) for p in pics}) >= 3,
          str(len({tuple(p) for p in pics})))
    s.run_ms(1500)
    end = shot('fwpage_end.png')
    lit = sum(1 for v in end.crop((53, 58, 266, 182)).getdata() if v > 60)
    check('then the whole logo stays, centred', lit > 1500, str(lit))
    num = fw[1][0].split('FreePlay')[-1]
    # (what is seen: the top bar's place dark; texts() logs every text ever drawn, the header's title included, which
    # the page covers)
    bar = max(end.crop((0, 0, 320, 28)).getdata())
    check('nothing else on the page (no version number, no title)', num == VERSION and num not in d.texts() and
          bar < 40, f'{num} bar {bar}')
    s.run_ms(500)
    check('it holds (still the page, the same picture)', wmode() == ABOUT and
          list(shot('fwpage_hold.png').getdata()) == list(end.getdata()))
    s.turn(1, after_ms=300)
    check('an encoder turn does not leave', wmode() == ABOUT, str(wmode()))
    s.pad(2, 3, after_ms=500)
    names = [r[0] for r in rows()]
    check('a pad leaves: back on the Firmware list', wmode() != ABOUT and 'Update Firmware' in names, str(names))
    flows.enter_item(s, 1, after_ms=300)
    check('opened again', wmode() == ABOUT, str(wmode()))
    s.tap(BTN_CLICK, after_ms=500)
    check('the encoder click leaves too', wmode() != ABOUT and 'Update Firmware' in [r[0] for r in rows()],
          str(wmode()))
    # the screensaver over one screen after another, then over Update Firmware's file list: every widget but the
    # saver's runs one of FreePlay's vtable copies, so nothing of stock's draws over it (hardware 2026-12-17: the copies'
    # table, filled by the classes met first, had room for 4; after a long session the list's class was left drawing)
    import boards
    LAST_INPUT, KT_DROPPED, SAVER_ON = 0x50, 0x5c, 0x80000000   # cfw_ram.screen
    ui = flows.ui_manager(vp)
    in_ram = lambda v: 0x1FFF0000 <= v < 0x20280000 or 0x80000000 <= v < 0x82000000  # noqa: E731

    from vdev_sliceview import link_symbol
    wave_vt = link_symbol(a.ppf, 'cfw_wave_vt')              # (FreePlay's own class: drawn empty under the saver)

    def stock_vts():
        tab = vp.r32(vp.r32(vp.r32(ui) + 4) + 8)
        return [v for v in (vp.r32(w) for w in (vp.r32(tab + 4 * i) for i in range(50)) if w)
                if not in_ram(v) and v != wave_vt]
    met = set()

    def saver(wake=True):
        met.update(stock_vts())
        vp.w32(ram + LAST_INPUT, vp.r32(boards.of(vp).sym('fw_millis')) - 125000)
        s.run_ms(600)
        up, left = vp.r32(ram + KT_DROPPED) & SAVER_ON, stock_vts()
        if wake:
            s.tap(flows.BTN_BACK, after_ms=400)              # (eaten: it only wakes the screen)
        return up, left
    covered = [saver()]                                      # the Firmware list
    flows.close_menu(s)
    covered.append(saver())                                  # home
    for k in (0, 3):                                         # the keys left of the screen: FreePlay's pages
        s.tap(k, after_ms=400)
        covered.append(saver())
        s.tap(flows.BTN_BACK, after_ms=400)
    flows.close_menu(s)
    flows.open_menu(s)
    flows.enter_item(s, settings)
    names = [r[0] for r in rows()]
    flows.enter_item(s, names.index('Firmware') if 'Firmware' in names else 0)
    flows.enter_item(s, 0, after_ms=1000)                    # Update Firmware: the card's .ppf files
    listed = [t for t in d.texts() if t.endswith('.ppf')]
    up, left = saver(wake=False)
    check('the screensaver over screens one after another, then over Update Firmware\'s file list: every other widget '
          'silent', len(listed) >= 5 and up and not left and all(c[0] and not c[1] for c in covered),
          f'listed {listed} up {up:#x} left drawing {[hex(v) for v in left]}, before {covered}; stock classes met '
          f'{len(met)}')
    print(f'(stock widget classes met: {len(met)})')
    s.shot(os.path.join(out, 'fw_update_saver.png'))
    print(f'{sum(results)}/{len(results)} passed')
    sys.exit(0 if all(results) else 1)


if __name__ == '__main__':
    main()
