#!/usr/bin/env python3
"""The full regression: every vdev suite on each board's built image, a fresh VPLAY_DIR per suite, N at a time.
Writes <work>/summary.txt (one line per suite: PASS / FAIL, its "n/m passed" line, minutes) and each suite's log.
usage: run_all.py <work dir> [--jobs 8] [--boards playplus-1.3.0,play-1.6.0,play-1.6.0-k66] [--only a,b] [--skip a,b]
                  [--images DIR] [--resume]  (--resume: not the suites with a PASS in <work>/summary.txt; DIR/<board>/<output .ppf>, default cfw/build: dev builds stay in a scratch dir)
Not run here: vdev_audio / vdev_svfaudio / latency / emu_slice (tools, no pass / fail), lld_crosscheck (build tool),
vdev_slice / vdev_sliceview (the suites' shared Device and helpers), vdev_measure (the timing images).
"""
import argparse
import json
import os
import re
import subprocess
import sys
import time
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
CFW = os.path.dirname(HERE)
PY = os.path.join(CFW, '..', '.venv', 'bin', 'python')
COMMON = ['bootanim', 'fwpage', 'browser', 'chrome', 'colors', 'decimate', 'delproj', 'projdir', 'export', 'midifx', 'masterfx', 'midiviews', 'mod', 'packs', 'pages', 'patcol', 'scale', 'fill', 'chance', 'chance_deep', 'bounds', 'trigless', 'iso',
          'perform', 'rnd', 'rowmenus', 'safestart', 'screen', 'shift', 'slicer',
          'startend', 'stream', 'streamplay', 'stereo', 'longname', 'busy', 'loadfast', 'drivetype', 'tap', 'extclock', 'tcol', 'preview', 'smpview', 'stockaudio', 'stockmidi', 'stockleds', 'stockfiles', 'menutree', 'svfclick', 'reverb',
          'noext', 'noextaudio', 'uikit']
PLAYPLUS = ['patchsw', 'synthrand', 'synthed', 'usbaudio', 'usbhw', 'patchedit', 'shiftside', 'heap']
PLAY_RT = ['usbaudio', 'usbdev', 'usbhw', 'heap']  # the Play RT image: FreePlay's USB audio device
PLAY_K66 = ['usbaudio', 'usbk66', 'usbhw']  # the K66 image: its stereo USB audio (usbk66.c)


def tree(board):
    """the stock menu tree menutree compares with (the Play's: RT = K66)"""
    return os.path.join(CFW, '..', 'docs', f"menu_tree_{'playplus' if board.startswith('playplus') else 'play'}_stock.json")


def job(work, board, ppf, suite):
    d = os.path.join(work, board, suite)
    os.makedirs(d, exist_ok=True)
    env = dict(os.environ, VPLAY_DIR=d, VPLAY_PROFILE={'play-1.6.0': 'play-1.6.0-rt'}.get(board, board))
    log = os.path.join(d, 'log.txt')
    t0 = time.time()
    with open(log, 'w') as f:
        if suite == 'menutree':
            snap = os.path.join(d, 'boot.snap')
            cmds = [[PY, '-c', f'import sys; sys.path[:0]=[{HERE!r}, {os.path.join(CFW, "vdev")!r}]; '
                     f'from vdev_slice import boot_snapshot; boot_snapshot({ppf!r}, {snap!r})'],
                    [PY, os.path.join(HERE, 'vdev_menutree.py'), 'walk', ppf, '--snap', snap, '--out',
                     os.path.join(d, 'tree.json')],
                    [PY, os.path.join(HERE, 'vdev_menutree.py'), 'diff',
                     tree(board), os.path.join(d, 'tree.json')]]
        else:
            # noextaudio: the stock-audio cases with the appended records missing (vdev_noext.py: the rest of that state)
            script = {'noextaudio': 'stockaudio'}.get(suite, suite)
            if suite == 'noextaudio':
                env['VPLAY_DROP_APPENDED'] = '1'
            cmds = [[PY, os.path.join(HERE, f'vdev_{script}.py'), ppf]]
        rc = 0
        for c in cmds:
            try:
                rc = subprocess.run(c, stdout=f, stderr=subprocess.STDOUT, env=env, cwd=CFW,
                                    timeout=(7200 if suite == "menutree" else 3600) * (2 if env.get("CFW_COV_DIR") else 1)).returncode
            except subprocess.TimeoutExpired:
                rc = 'timeout'
            except OSError as e:  # (could not start it, e.g. the interpreter gone: a FAIL, never a silent loss)
                rc = f'not started: {e}'[:80]
                f.write(f'FAIL {rc}\n')
            if rc != 0:
                break
    txt = open(log, errors='replace').read()
    m = re.findall(r'(\d+)/(\d+) (?:passed|pass)', txt)
    fails = [ln for ln in txt.splitlines() if ln.startswith('FAIL')]
    line = (f"{'PASS' if rc == 0 else 'FAIL'} {board:16} {suite:10} {m[-1][0] + '/' + m[-1][1] if m else '-':7} "
            f"{(time.time() - t0) / 60:4.1f} min rc={rc}" + (f"  first: {fails[0][:120]}" if fails else ''))
    with open(os.path.join(work, 'summary.txt'), 'a') as f:
        f.write(line + '\n')
    if rc == 0:  # its SD cards and snapshots (~130 MB a suite, 20 GB a full run) are no use now; a failed suite keeps its own
        for r, _, fs in os.walk(d):
            for n in fs:
                if n.endswith(('.img', '.snap')):
                    os.remove(os.path.join(r, n))
    return rc == 0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('work')
    ap.add_argument('--jobs', type=int, default=8)
    ap.add_argument('--boards', default='playplus-1.3.0,play-1.6.0,play-1.6.0-k66')
    ap.add_argument('--only')
    ap.add_argument('--skip', default='')
    ap.add_argument('--images', default=os.path.join(CFW, 'build'))
    ap.add_argument('--resume', action='store_true')
    a = ap.parse_args()
    os.makedirs(a.work, exist_ok=True)
    todo, done = [], set()
    old = os.path.join(a.work, 'summary.txt')
    if a.resume and os.path.exists(old):
        done = {tuple(ln.split()[1:3]) for ln in open(old) if ln.startswith('PASS')}
    for b in a.boards.split(','):
        out = json.load(open(os.path.join(CFW, 'targets', b, 'target.json')))['output']
        ppf = [os.path.join(os.path.abspath(a.images), b, out)]
        if not os.path.exists(ppf[0]):
            print('no image for', b)
            continue
        for s in COMMON + (PLAYPLUS if b.startswith('playplus') else PLAY_RT if b == 'play-1.6.0' else PLAY_K66 if b == 'play-1.6.0-k66' else []):
            if s == 'menutree' and not os.path.exists(tree(b)):  # (made from the stock file: not in the public repository)
                print(f'menutree skipped on {b}: no {os.path.relpath(tree(b), CFW)} (vdev_menutree.py walk, on the stock file)')
                continue
            if (not a.only or s in a.only.split(',')) and s not in a.skip.split(',') and (b, s) not in done:
                todo.append((b, os.path.abspath(ppf[0]), s))
    with ThreadPoolExecutor(a.jobs) as ex:
        ok = list(ex.map(lambda t: job(a.work, *t), todo))
    print(f'{sum(ok)}/{len(ok)} suites passed')
    sys.exit(0 if all(ok) else 1)


if __name__ == '__main__':
    main()
