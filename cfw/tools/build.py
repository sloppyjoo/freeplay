#!/usr/bin/env python3
"""Build a CFW .ppf: compile patch C, link into the code cave, patch hook words, write report.

usage: build.py cfw/targets/<target>/target.json [--out DIR] [--no-verify]

Steps per image in target.json:
  1. check the input .ppf SHA-256 (refuse unknown firmware)
  2. clang -c each source (flags from CLAUDE.md + -ffunction-sections), link with link.py at
     the cave start, cross-check against ld.lld when it is installed
  3. check the cave holds only the expected fill byte and every hook word holds `expect`
  4. patch the cave bytes and hook words in place (ppf.PPF.patched) and save the output
  5. write <output>.md: SHA-256s, every changed byte run, hooks, symbols, relocations
  6. run verify.py on the result (disassembly + relocation re-check + Unicorn emulation)
"""
import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
INTER = os.path.join(HERE, '..', 'fonts', 'fonts.bin')  # FreePlay's fonts (mkfont.py), in flash (inter.c, ui.c)
FONT_HEAD = 256  # a stock font's first bytes stay where they were (bmp.c): stock reads its character widths there
CFW = os.path.dirname(HERE)
TOP = os.path.dirname(CFW)
sys.path.insert(0, HERE)
from link import Linker, load_symbols, decode_bl, encode_bl  # noqa: E402
from ppf import PPF, diff, runs  # noqa: E402

# (-fomit-frame-pointer: newer clangs' default; Apple clang 17 keeps one, and code in a fixed slot no longer fits)
CFLAGS = ['-mthumb', '-Oz', '-ffreestanding', '-fno-builtin', '-fno-pic', '-fno-exceptions',
          '-fno-unwind-tables', '-fno-asynchronous-unwind-tables', '-ffunction-sections',
          '-fdata-sections', '-fno-common', '-fshort-enums', '-fomit-frame-pointer', '-std=c11', '-Wall', '-Wextra',
          '-Werror'] + (['-DCFW_RELEASE'] if os.environ.get('CFW_RELEASE') == '1' else [])  # build_all.py
MEASURE = os.environ.get('CFW_MEASURE') == '1'  # the timing measurement build (src/measure.c, docs/DEBUG_PLAN.md step 0)
CFLAGS += ['-DCFW_MEASURE'] if MEASURE else []
TEST = os.environ.get('CFW_TEST') == '1'  # the on-device self test's image (src/selftest.c; target.json "test" keys)
if TEST and (os.environ.get('CFW_RELEASE') == '1' or MEASURE):
    raise SystemExit('CFW_TEST builds the self test\'s image: never with CFW_RELEASE or CFW_MEASURE')
CFLAGS += ['-DCFW_TEST', '-DCFW_SELFTEST'] if TEST else []


# Drawing-only files: inlining small helpers there only makes the code bigger (render runs on a change, not in the
# audio interrupt or on every pass). The size rule for the K66: measured 2026-11-21.
DRAW_FILES = {'pages', 'lfoui', 'home', 'menu', 'slicer', 'colors', 'ccpreset', 'startend', 'chrome', 'synthrand', 'patchedit'}
DRAW_FLAGS = os.environ.get('CFW_DRAW_FLAGS', '-mllvm -inline-threshold=-20').split()


def h(x):
    return int(x, 0) if isinstance(x, str) else x


def deflate(b):
    """raw deflate with a 512-byte window: back-references reach at most 250 bytes, inflate.c's 1 KB ring holds them"""
    c = zlib.compressobj(9, zlib.DEFLATED, -9, 9)
    z = c.compress(b) + c.flush()
    if zlib.decompress(z, -9) != b:
        raise SystemExit('deflate: the stream does not give the bytes back')
    return z


def c_bytes(name, b):
    return f'{name}[{len(b)}] = {{{",".join(map(str, b))}}};\n'


def stock_fonts(stock, fonts):
    """target.json "fonts": stock's font table {src, len, handle, RAM_G metrics, ...} x n (0x1c each); each font's
    first FONT_HEAD bytes stay, the rest is compressed (bmp.c sends both) and its flash freed (the pool)"""
    tab, n = h(fonts['table']), fonts.get('n', 5)
    ents = [struct.unpack('<2I', bytes(stock.read(tab + 0x1c * i, 8))) for i in range(n)]
    raw = b''.join(bytes(stock.read(a, ln)) for a, ln in ents)
    if hashlib.sha256(raw).hexdigest() != fonts['sha256']:
        raise SystemExit(f'fonts {tab:#x}: not the expected stock fonts')
    z = [deflate(bytes(stock.read(a + FONT_HEAD, ln - FONT_HEAD))) for a, ln in ents]
    off = [sum(len(x) for x in z[:i]) for i in range(n + 1)]
    text = (f'#define CFW_FONTS {n}u\n#define CFW_FONT_HEAD {FONT_HEAD}u\n'
            f'static const u32 cfw_font_src[{n}] = {{{",".join(f"{a:#x}" for a, _ in ents)}}};\n'
            f'static const u32 cfw_font_len[{n}] = {{{",".join(str(ln) for _, ln in ents)}}};\n'
            f'static const u32 cfw_font_zoff[{n + 1}] = {{{",".join(map(str, off))}}};\n'
            + c_bytes('static const u8 cfw_font_z', b''.join(z)))
    return text, [(a + FONT_HEAD, a + ln) for a, ln in ents], len(raw), off[-1]


def inter_header():
    """cfw/fonts/fonts.bin (mkfont.py: header, entries {handle, metric, first, height}, RAM_G image) as inter.c's data:
    each font's numbers and widths, the image compressed (ui.c inflates it into RAM_G)"""
    b = open(INTER, 'rb').read()
    magic, base, size, count = struct.unpack_from('<4I', b, 0)
    img = b[16 + 16 * count:]
    if magic != 0x31465046 or base != 0xE0000 or len(img) != size or size % 4 or base + size > 0xFF000:
        raise SystemExit(f'{INTER}: not a FreePlay font file for RAM_G 0xE0000..0xFF000')
    rows = []
    for i in range(count):
        handle, metric, first, height = struct.unpack_from('<4I', b, 16 + 16 * i)
        m = metric - base
        widths, cell_w = img[m + 32:m + 128], img[m + 136]
        if first != 32 or not cell_w or handle > 14:
            raise SystemExit(f'{INTER}: font {i} has no metrics FreePlay can use')
        rows.append(f'{{{metric:#x}, {handle}, {height}, {cell_w}, {{{",".join(map(str, widths))}}}}}')
    z = deflate(img)
    return (f'/* generated by build.py from cfw/fonts/fonts.bin ({size} -> {len(z)} bytes) */\n'
            f'_Static_assert({count} == UI_FONTS, "fonts.bin: one font per UI_FONTS");\n'
            f'const struct cfw_font cfw_inter[{count}] = {{{", ".join(rows)}}};\n'
            f'const u32 cfw_inter_zlen = {len(z)}, cfw_inter_size = {size};\n' + c_bytes('const u8 cfw_inter_z', z))


def logo_rle(b, w):
    """firmware.c's tokens: 1..64 bytes, kind in the top two bits: 0 literals follow, 1 as the row above, 2 zeros, 3 the
    next byte repeated (greedy; the stock logo's 10000 bytes -> ~1.1 KB)"""
    out, lit, i = bytearray(), bytearray(), 0

    def run(f):
        n = 0
        while i + n < len(b) and n < 64 and f(i + n):
            n += 1
        return n
    while i < len(b):
        best = max((run(lambda j: b[j] == 0), 2), (run(lambda j: j >= w and b[j] == b[j - w]), 1),
                   (run(lambda j: b[j] == b[i]), 3), key=lambda t: t[0])  # (ties: the first, one byte)
        if best[0] < 3:
            lit.append(b[i])
            i += 1
            continue
        for k in range(0, len(lit), 64):
            out += bytes([len(lit[k:k + 64]) - 1]) + lit[k:k + 64]
        lit = bytearray()
        n, kind = best
        out += bytes([kind << 6 | (n - 1)]) + (bytes([b[i]]) if kind == 3 else b'')
        i += n
    for k in range(0, len(lit), 64):
        out += bytes([len(lit[k:k + 64]) - 1]) + lit[k:k + 64]
    return bytes(out)


def compile_image(tdir, img, bdir, key='sources'):
    cc = os.environ.get('CC', 'clang')
    objs = []
    inc = [f'-I{os.path.join(CFW, "src")}'] + [f'-I{os.path.normpath(os.path.join(tdir, d))}'
                                               for d in img.get('include', ['.'])]
    for src in img.get(key, []):
        sp = os.path.normpath(os.path.join(tdir, src))
        op = os.path.join(bdir, f'{img["name"]}_{os.path.splitext(os.path.basename(sp))[0]}.o')
        base = os.path.splitext(os.path.basename(sp))[0]
        cmd = ([cc] + img['cpu'] + CFLAGS + (DRAW_FLAGS if base in DRAW_FILES else []) + img.get('defines', []) + inc +
               ['-c', sp, '-o', op])
        subprocess.run(cmd, check=True)
        objs.append(op)
    return objs


def build_id(tdir, inc=()):
    """a hash of every source and target file, the image's include folders too (the K66 target's are another target's):
    the build's name in crash.txt / status.txt (debug.c)"""
    import hashlib
    hs = hashlib.sha256(' '.join(CFLAGS).encode())  # (the flags too: a test / measure image has its own)
    t = os.path.realpath(tdir)
    for root in [os.path.join(CFW, 'src'), t] + [d for d in (os.path.realpath(os.path.join(tdir, i)) for i in inc)
                                                 if d != t and not d.startswith(t + os.sep)]:
        for dp, _, fs in sorted(os.walk(root)):
            for n in sorted(fs):
                if n.endswith(('.c', '.h', '.json', '.ld')):
                    hs.update(n.encode() + open(os.path.join(dp, n), 'rb').read())
    # 0x3....... : the ID cannot look like an address to the address check (tools/verify.py: windows 0x6......., 0x1fff....,
    # low flash)
    return (int.from_bytes(hs.digest()[:4], 'little') & 0x0fffffff) | 0x30000001


def undefined_globals(objs, defined_only=False):
    """names the objects use but do not define (defined_only: the names they define)"""
    from elftools.elf.elffile import ELFFile
    used, defined = set(), set()
    for o in objs:
        with open(o, 'rb') as f:
            for sym in ELFFile(f).get_section_by_name('.symtab').iter_symbols():
                if not sym.name or sym['st_info']['bind'] == 'STB_LOCAL':
                    continue
                (used if sym['st_shndx'] == 'SHN_UNDEF' else defined).add(sym.name)
    return defined if defined_only else used - defined


# Auto Name's word lists (stock: 1007 adjectives, 1023 nouns, 14.8 KB): kept short, the rest of their flash is a code
# region (user, 2026-11-22). Some stock words are the developers' Polish jokes and swearing: never kept.
WORDS_DROP = {b'ukiel', b'endrju', b'alna', b'fifucci', b'allenstein', b'shuler', b'ziejas', b'kurwa', b'dupa',
              b'jebacpis', b'fuckputin', b'piwo', b'wodka', b'bigos', b'pierogi', b'kielbasa', b'cycki', b'misanthropy',
              b'poison', b'hate', b'death', b'gun', b'rifle', b'war', b'blood', b'jail', b'slave', b'bomb', b'crime',
              b'punishment', b'stranger', b'cemetery', b'graveyard', b'ghost', b'wound', b'drug', b'shame', b'flesh'}


def words_region(stock, w):
    """the short name lists written over stock's, their nouns pointers moved; returns (patches, code region)"""
    adj, nouns, end = h(w['adjectives']), h(w['nouns']), h(w['end'])
    keep = int(w.get('keep', 128))
    a = bytes(stock.read(adj, nouns - adj))
    n = bytes(stock.read(nouns, end - nouns))
    if not (a.startswith(b'_') and a.endswith(b'_\0\xff') and n.startswith(b'_') and b'_\0' in n):
        raise SystemExit(f'name lists at {adj:#x} / {nouns:#x}: not the stock layout')
    ne = n.index(b'_\0') + 2
    if any(b != 0xff for b in n[ne:]):
        raise SystemExit(f'name lists: {end - nouns - ne} bytes after the nouns are not all 0xff')
    def short(lst):
        words = [x for x in lst.strip(b'_\0\xff').split(b'_') if x and x not in WORDS_DROP]
        return b'_' + b'_'.join(words[:keep]) + b'_\0'
    sa, sn = short(a), short(n[:ne])
    patches = {adj: sa + sn}
    for r in w['noun_refs']:
        old = struct.unpack('<I', stock.read(h(r), 4))[0]
        if old != nouns:
            raise SystemExit(f'nouns pointer at {r}: {old:#x}, expected {nouns:#x}')
        patches[h(r)] = struct.pack('<I', adj + len(sa))
    start = (adj + len(sa) + len(sn) + 3) & ~3
    return patches, (start, end), len(sa) + len(sn)


def lld_crosscheck(base, syms, objs, image, fixed=None, roots=()):
    """Link the same objects with ld.lld -O0 and compare the main blob and every fixed section."""
    lld, objcopy = shutil.which('ld.lld'), shutil.which('llvm-objcopy')
    if not lld or not objcopy:
        return 'skipped (ld.lld not installed)'
    fixed = fixed or {}
    ld = os.path.join(os.path.dirname(objs[0]), 'crosscheck.ld')
    with open(ld, 'w') as f:
        for n, v in syms.items():
            f.write(f'{n} = {v:#x};\n')
        f.write('SECTIONS {\n')
        for k, (name, (addr, _)) in enumerate(sorted(fixed.items())):
            f.write(f'  .fixed{k} {addr:#x} : {{ KEEP(*({name})) }}\n')
        f.write(f'  . = {base:#x}; .text : {{ *(.text .text.*) }} .rodata : {{ *(.rodata .rodata.*) }}\n'
                f'  /DISCARD/ : {{ *(.ARM.exidx*) *(.comment) }} }}\n')
    elf, binp = ld[:-3] + '.elf', ld[:-3] + '.bin'
    subprocess.run([lld, '-O0', '--gc-sections', '-T', ld, '-e', '0', '-o', elf]
                   + [a for r in sorted(roots) for a in ('-u', r)] + objs, check=True)
    subprocess.run([objcopy, '-O', 'binary', '--only-section=.text', '--only-section=.rodata', elf, binp],
                   check=True)
    theirs = open(binp, 'rb').read()
    if theirs != image:
        raise SystemExit(f'link.py output differs from ld.lld ({len(image)} vs {len(theirs)} bytes)')
    return f'identical to ld.lld ({len(image)} bytes)'


def lld_crosscheck_fixed(objs, lk):
    lld, objcopy = shutil.which('ld.lld'), shutil.which('llvm-objcopy')
    if not lld or not lk.fixed_out:
        return ''
    ld = os.path.join(os.path.dirname(objs[0]), 'crosscheck.ld')
    elf = ld[:-3] + '.elf'
    out = []
    for k, (name, (addr, blob)) in enumerate(sorted(lk.fixed_out.items())):
        binp = ld[:-3] + f'.fixed{k}.bin'
        subprocess.run([objcopy, '-O', 'binary', f'--only-section=.fixed{k}', elf, binp], check=True)
        if open(binp, 'rb').read() != blob:
            raise SystemExit(f'fixed section {name} differs from ld.lld')
        out.append(f'{name} identical')
    return '; ' + ', '.join(out)


def guard_stubs(img, syms, out_dir):
    """target.json "guard" (the K66; guard.c): one stub per hooked FreePlay function, written as assembly into a C file
    in the words region: `push {lr}; bl cfw_guard_common; b.w <function>` and then `b.w <stock target>` or the stock
    instructions themselves. cfw_guard_common asks cfw_guard_ok and returns, with every register, the flags and the stack
    as the hook had them, to the first branch or, without the appended block, to what follows it. The stock target: the
    hook's stock callee or pointer (its `expect`, by its symbols.ld name), or `guard_stock`: a symbol, or the stock
    instructions an `entry` / `call` hook replaced (the function cfw_s_<symbol>; they end in a jump back). Hooks with
    "guard": "data" (a pointer to data) or "self" (the function checks itself) get no stub."""
    names = {}
    for n, v in sorted(syms.items()):
        names.setdefault(v, n)
    stubs = {}
    for hk in img['hooks']:
        sym = hk.get('symbol')
        if not sym or hk.get('kind') == 'bytes' or hk.get('guard') in ('data', 'self'):
            continue
        st = hk.get('guard_stock')
        if st is None:
            if hk.get('kind') in ('entry', 'call'):
                raise SystemExit(f'guard: hook {hk["what"]} needs guard_stock (the stock instructions it replaced)')
            st = names.get(h(hk['expect']) | 1)
            if st is None:
                raise SystemExit(f'guard: hook {hk["what"]}: stock target {hk["expect"]} has no symbols.ld name')
        key = json.dumps(st)
        if stubs.setdefault(sym, key) != key:
            raise SystemExit(f'guard: the hooks of {sym} differ in their stock target')
    lines = ['.syntax unified', '.thumb']
    for sym, key in stubs.items():
        st, g = json.loads(key), 'cfw_g_' + sym
        lines += [f'.section .text.{g},"ax",%progbits', '.p2align 1', f'.global {g}', f'.type {g}, %function',
                  '.thumb_func', f'{g}:', 'push {lr}', 'bl cfw_guard_common', f'b.w {sym}']
        if isinstance(st, list):  # (nothing between: cfw_guard_common returns to the halfword after b.w)
            lines += [f'.global cfw_s_{sym}', f'.type cfw_s_{sym}, %function', '.thumb_func', f'cfw_s_{sym}:'] + st
        else:
            lines += [f'b.w {st}']
    path = os.path.join(out_dir, f'{img["name"]}_guard_stubs.c')
    with open(path, 'w') as f:
        f.write('/* written by build.py (guard_stubs) from target.json hooks: a guard stub per hooked function */\n__asm__(\n')
        for l in lines:
            f.write(f'    "{l.replace(chr(34), chr(92) + chr(34))}\\n"\n')
        f.write(');\n')
    return path, {s: 'cfw_g_' + s for s in stubs}


def test_image(img):
    """CFW_TEST: image "test" = {"sources": [files], "ext" | "words": [files] or {"sources": [files], key: value}}: the
    files appended to those source lists, other keys replaced (e.g. ext fill_to); e.g. "fonts": {"sources": [...]}
    adds the self test to the pool (the RT)"""
    img = dict(img)
    for k, v in img.get('test', {}).items():
        if k == 'sources':
            img[k] = img[k] + v
        else:
            v = v if isinstance(v, dict) else {'sources': v}
            img[k] = dict(img[k], **dict(v, sources=img[k].get('sources', []) + v.get('sources', [])))
    return img


def build(target_json, out_dir=None, verify=True):
    tdir = os.path.dirname(os.path.abspath(target_json))
    t = json.load(open(target_json))
    out_dir = os.path.abspath(out_dir or os.path.join(CFW, 'build', t['name']))  # (the compiler runs in the target's folder)
    os.makedirs(out_dir, exist_ok=True)
    if MEASURE:  # (its own file name: never mistaken for a release)
        if 'measure_output' not in t:
            raise SystemExit(f'{target_json}: no measurement build for this target (no "measure_output")')
        t['output'] = t['measure_output']
    if TEST:  # the self test's image: its own file name, selftest.c added where each image's "test" says
        if 'test_output' not in t:
            raise SystemExit(f'{target_json}: no self-test image for this target (no "test_output"; the K66: no unit)')
        t['output'] = t['test_output']
        t['images'] = [test_image(img) for img in t['images']]
    name = t['output']
    if len(name) > 24 or not name.startswith(t.get('update_prefix', '')) or not name.endswith('.ppf'):
        raise SystemExit(f'output name {name!r}: must start with {t.get("update_prefix")!r}, end in .ppf and be '
                         '<= 24 characters (the longest name proven to flash)')
    inp = os.path.join(TOP, t['input'])
    stock = PPF(inp)
    if stock.sha256() != t['input_sha256']:
        raise SystemExit(f'{inp}: SHA-256 {stock.sha256()} is not the expected stock file')

    from progress import Job
    job = Job(f'build {t["name"]}', len(t['images']) + 2)
    patches = {}
    report_imgs = []
    appends = []   # (after, {addr: bytes})

    def contiguous(after, at, blob):
        """An appended block as one run from the image end: the gap before it filled with 0xff. The Play RT's loader
        writes the records' data page after page and ignores address jumps: across the 156-byte gap before the ext
        block it put the whole block 256 bytes low and wrote over the image's last bytes (hardware flash dump,
        2026-11-29). Erased flash is 0xff, so the filler changes nothing for a loader that honours addresses."""
        if at < after:
            raise SystemExit(f'appended block {at:#x} starts before the image end {after:#x}')
        return after, {after: b'\xff' * (at - after) + blob}

    for img in t['images']:
        job.step(f'compile + link {img["name"]}')
        mode = 'append' if 'append' in img else 'cave'
        area = img['append'] if mode == 'append' else {'at': img['cave'][0], 'limit': img['cave'][1]}
        base, limit = h(area['at']), h(area['limit'])
        if mode == 'append' and 'magic' in area:
            base += 12  # the block starts with the guard's header {magic, length, sum} (guard.c); the code follows
        syms = {}
        for s in img['symbols']:
            syms.update(load_symbols(os.path.join(tdir, s)))
        bid = int(os.environ['CFW_BUILD_ID'], 0) if os.environ.get('CFW_BUILD_ID') else build_id(tdir, img.get('include', ()))  # (fixed: to byte-compare two trees)
        if 'module' in img or 'module2' in img:
            raise SystemExit('target.json: SD modules are gone (2026-12-15): their files go in "fonts" "sources" (the pool)')
        img = dict(img, defines=img.get('defines', []) + [f'-DCFW_BUILD_ID={bid:#x}u'])
        gdir = os.path.join(out_dir, f'gen_{img["name"]}')
        os.makedirs(gdir, exist_ok=True)
        with open(os.path.join(gdir, 'cfw_inter.h'), 'w') as f:
            f.write(inter_header())
        img = dict(img, include=img.get('include', ['.']) + [gdir])
        pool_regs, fonts_raw, fonts_z = [], 0, 0
        if img.get('logo'):  # stock's boot logo and fonts as compressed copies (bmp.c sends them): their flash holds FreePlay
            lg = img['logo']
            la, ln, lw = h(lg['at']), h(lg['len']), h(lg['w'])
            if syms.get('fw_logo_bmp') != la:
                raise SystemExit('symbols.ld fw_logo_bmp must be the logo (target.json logo.at)')
            raw = bytes(stock.read(la, ln))
            if hashlib.sha256(raw).hexdigest() != lg['sha256']:
                raise SystemExit(f'logo {la:#x}: not the expected stock bitmap')
            enc = logo_rle(raw, lw)
            if not img.get('fonts'):
                raise SystemExit('target.json: "logo" needs "fonts" (bmp.c sends both)')
            ftext, pool_regs, fonts_raw, fonts_z = stock_fonts(stock, img['fonts'])
            with open(os.path.join(gdir, 'cfw_bmp.h'), 'w') as f:
                f.write(f'/* generated by build.py from the stock image (target.json "logo": {ln} -> {len(enc)} bytes; '
                        f'"fonts": {fonts_raw} -> {fonts_z} bytes) */\n'
                        f'#define CFW_LOGO_SRC {la:#x}u\n#define CFW_LOGO_LEN {ln}u\n#define CFW_LOGO_W {lw}u\n'
                        + c_bytes('static const u8 cfw_logo_rle', enc) + ftext)
        objs = compile_image(tdir, img, out_dir)
        words = img.get('words')
        w_patches, w_region, w_len = words_region(stock, words) if words else ({}, None, 0)
        w_objs = compile_image(tdir, dict(img, sources=words['sources'], name=img['name'] + '_w'), out_dir) \
            if words and words.get('sources') else []
        g_map = {}  # "guard": every hooked FreePlay function is entered through a stub in the words region (guard.c)
        if img.get('guard'):
            g_src, g_map = guard_stubs(img, syms, out_dir)
            w_objs = w_objs + compile_image(tdir, dict(img, sources=[g_src], name=img['name'] + '_g'), out_dir)
        # "freed": stock bytes FreePlay stops using (e.g. bitmaps no longer uploaded), each region holding whole files
        freed = img.get('freed', [])
        f_objs = [compile_image(tdir, dict(img, sources=f['sources'], name=f'{img["name"]}_f{n}'), out_dir)
                  for n, f in enumerate(freed)]
        p_objs = compile_image(tdir, dict(img, sources=img['fonts']['sources'], name=img['name'] + '_p'), out_dir) \
            if pool_regs else []  # (the pool: the fonts' freed flash, stock's range: runs with or without the appended block)
        fixed = {fx['section']: (h(fx['addr']), h(fx['limit'])) for fx in img.get('fixed', [])}
        # "ext": whole sources linked past the image end as new HEX records (with a header the
        # cave code checks before using any of it: magic, length, sum of the words after it)
        ext = img.get('ext')
        ext_objs = compile_image(tdir, dict(img, sources=ext['sources'], name=img['name'] + '_ext'), out_dir) if ext else []
        # only code reachable from the hooks and entry points is placed (dead functions cost no flash)
        roots = {g_map.get(hk['symbol'], hk['symbol']) for hk in img['hooks'] if hk.get('symbol')} | \
            set(img.get('entry_points', []))
        lk = Linker(base, syms, limit, fixed,
                    (h(ext['at']), h(ext['limit']), set(ext_objs)) if ext else None, roots, merge_strings=True,
                    cave2=([(w_region[0], w_region[1], set(w_objs))] if words else []) +
                    [(h(f['at']), h(f['limit']), set(fo)) for f, fo in zip(freed, f_objs)],
                    pool=(pool_regs, set(p_objs)) if pool_regs else None)
        f_key = [f'__cave{2 + (1 if words else 0) + n}__' for n in range(len(freed))]
        for o in objs + ext_objs + w_objs + p_objs + [o for fo in f_objs for o in fo]:
            lk.add(o)
        code = lk.link()
        if ext:
            ea, eb = lk.ext_out
            if struct.unpack_from('<I', eb, 0)[0] != h(ext['magic']):
                raise SystemExit(f'ext region {ea:#x} does not start with the header (section .ext_hdr)')
            if 'fill_to' in ext:
                # space test: pad the block to fill_to bytes with a pseudo-random pattern (never all 00 / FF, so a
                # block the updater cut short or left erased fails the header sum and the CFW leaves it unused)
                eb = bytearray(eb)
                want, seed = h(ext['fill_to']), 0x2545F491
                if len(eb) > want:
                    raise SystemExit(f'ext code ({len(eb)} bytes) is past fill_to ({want})')
                while len(eb) % 4:
                    eb.append(0)
                while len(eb) < want:
                    seed = (seed * 1664525 + 1013904223) & 0xffffffff
                    eb += struct.pack('<I', seed)
                if ea + len(eb) > h(ext['limit']):
                    raise SystemExit('fill_to goes past the ext limit')
                lk.ext_out = (ea, eb)
            struct.pack_into('<I', eb, 4, len(eb))
            struct.pack_into('<I', eb, 8, sum(struct.unpack_from(f'<{len(eb) // 4 - 3}I', eb, 12)) & 0xffffffff)
            appends.append(contiguous(h(ext['after']), ea, bytes(eb)))
            objs = objs + ext_objs
        missing = set(fixed) - set(lk.fixed_out)
        if missing:
            raise SystemExit(f'fixed sections not produced by the sources: {missing}')
        # (ld.lld -O0 keeps every string: with merged strings the images differ by design)
        xcheck = ('skipped (strings merged)' if lk.merged else lld_crosscheck(base, syms, objs, code, fixed, roots) +
                  lld_crosscheck_fixed(objs, lk))
        if mode == 'cave':
            # cave must hold only the fill byte in the stock image
            fill = h(img.get('cave_fill', '0'))
            cur = stock.read(base, len(code))
            if any(b != fill for b in cur):
                raise SystemExit(f'cave {base:#x}+{len(code)} is not all {fill:#04x} in the stock image')
            patches[base] = code
        else:
            blob = code
            if 'magic' in area:  # the guard's header (guard.c cfw_guard_ok): magic, length in bytes, sum of the words after
                blob = bytes(code) + b'\0' * ((-len(code)) % 4)
                blob = struct.pack('<III', h(area['magic']), 12 + len(blob),
                                   sum(struct.unpack_from(f'<{len(blob) // 4}I', blob)) & 0xffffffff) + blob
            appends.append(contiguous(h(area['after']), h(area['at']), blob))
        if words:  # the short lists, their pointers, the code in the space they freed
            patches.update(w_patches)
            if '__cave2__' in lk.fixed_out:
                ca, cblob = lk.fixed_out['__cave2__']
                patches[ca] = cblob
        f_used = []
        for f, key in zip(freed, f_key):  # the stock bytes must be the expected ones; the rest of the region gets the fill
            fa, flim = h(f['at']), h(f['limit'])
            got = hashlib.sha256(bytes(stock.read(fa, flim - fa))).hexdigest()
            if got != f['stock_sha256']:
                raise SystemExit(f'freed {fa:#x}..{flim:#x}: stock SHA-256 {got}, expected {f["stock_sha256"]}')
            blob = lk.fixed_out.get(key, (fa, b''))[1]
            patches[fa] = bytes(blob) + bytes([h(f.get('fill', '0xff'))]) * (flim - fa - len(blob))
            f_used.append((fa, flim, len(blob), f['what']))
        for k, (pa, plim) in enumerate(pool_regs):  # the fonts' bodies (their stock bytes checked by stock_fonts)
            blob = lk.fixed_out.get(f'__pool{k}__', (pa, b''))[1]
            patches[pa] = bytes(blob) + b'\xff' * (plim - pa - len(blob))
            f_used.append((pa, plim, len(blob), f'stock font {k + 1} of {len(pool_regs)} past its first {FONT_HEAD} bytes '
                                                 f'(sent from a compressed copy, bmp.c)'))
        for fx in img.get('fixed', []):
            fa, blob = lk.fixed_out[fx['section']]
            fill = h(fx.get('fill', '0xff'))
            if 'stock_sha256' in fx:
                # in place of stock code: the whole stock range addr..limit must be the expected bytes; the rest of
                # the range after the new code is padded with the fill byte
                n = h(fx['limit']) - fa
                if hashlib.sha256(bytes(stock.read(fa, n))).hexdigest() != fx['stock_sha256'].lower():
                    raise SystemExit(f'fixed area {fa:#x}..{fa + n:#x} ({fx["what"]}): stock bytes differ from '
                                     'stock_sha256 (wrong board or firmware version?)')
                lk.fixed_code = dict(getattr(lk, 'fixed_code', {}), **{fx['section']: len(blob)})
                blob = blob + bytes([fill]) * (n - len(blob))
                lk.fixed_out[fx['section']] = (fa, blob)
            elif any(b != fill for b in stock.read(fa, len(blob))):
                raise SystemExit(f'fixed area {fa:#x}+{len(blob)} is not all {fill:#04x} in the stock image')
            if 'entry' in fx and lk.symbols[fx['entry']] & ~1 != fa:
                raise SystemExit(f'fixed area {fa:#x}: {fx["entry"]} is at {lk.symbols[fx["entry"]]:#x}, not first')
            patches[fa] = blob
        hooks = []
        for hk in img['hooks']:
            a = h(hk['addr'])
            if hk.get('kind') == 'bytes':
                # data / instruction bytes replaced in place (expect and value: hex of the same length), no CFW symbol
                old = bytes(stock.read(a, len(hk['expect']) // 2))
                if old.hex() != hk['expect'].lower():
                    raise SystemExit(f'hook {hk["what"]} at {a:#x}: found {old.hex()}, expected {hk["expect"]}')
                patches[a] = bytes.fromhex(hk['value'])
                assert len(patches[a]) == len(old)
                hooks.append(dict(hk, old=int.from_bytes(old, 'little'), new=int.from_bytes(patches[a], 'little')))
                continue
            if hk.get('kind') == 'call':
                # code hook: 4 stock bytes of any instructions (expect = their hex) become `bl` to a CFW function,
                # which must do their job (e.g. an indirect call it makes itself)
                old = bytes(stock.read(a, 4))
                if old.hex() != hk['expect'].lower():
                    raise SystemExit(f'hook {hk["what"]} at {a:#x}: found {old.hex()}, expected {hk["expect"]}')
                new = lk.symbols[g_map.get(hk['symbol'], hk['symbol'])]
                buf = bytearray(4)
                encode_bl(buf, 0, (new & ~1) - (a + 4), True)
                patches[a] = bytes(buf)
                hooks.append(dict(hk, old=int.from_bytes(old, 'little'), new=new))
                continue
            if hk.get('kind') == 'entry':
                # code hook: the stock function's first 4 bytes (expect = their hex) become `b.w` to a CFW function,
                # which then does the whole job (it must not run the replaced instructions)
                old = bytes(stock.read(a, 4))
                if old.hex() != hk['expect'].lower():
                    raise SystemExit(f'hook {hk["what"]} at {a:#x}: found {old.hex()}, expected {hk["expect"]}')
                new = lk.symbols[g_map.get(hk['symbol'], hk['symbol'])]
                buf = bytearray(4)
                encode_bl(buf, 0, (new & ~1) - (a + 4), False)
                patches[a] = bytes(buf)
                hooks.append(dict(hk, old=int.from_bytes(old, 'little'), new=new))
                continue
            if hk.get('kind') in ('bl', 'bw'):
                # code hook: retarget one stock `bl` / tail-call `b.w` (expect = its stock callee) to a CFW function
                bl = hk['kind'] == 'bl'
                buf = bytearray(stock.read(a, 4))
                if (buf[1] & 0xF8) != 0xF0 or (buf[3] & 0xD0) != (0xD0 if bl else 0x90):
                    raise SystemExit(f'hook {hk["what"]} at {a:#x}: not a {hk["kind"]} instruction')
                old = a + 4 + decode_bl(buf, 0)
                if old != h(hk['expect']) & ~1:
                    raise SystemExit(f'hook {hk["what"]} at {a:#x}: calls {old:#x}, expected {hk["expect"]}')
                new = lk.symbols[g_map.get(hk['symbol'], hk['symbol'])]
                encode_bl(buf, 0, (new & ~1) - (a + 4), bl)
                patches[a] = bytes(buf)
                hooks.append(dict(hk, old=old, new=new))
                continue
            old = struct.unpack('<I', stock.read(a, 4))[0]
            if old != h(hk['expect']):
                raise SystemExit(f'hook {hk["what"]} at {a:#x}: found {old:#x}, expected {hk["expect"]}')
            new = lk.symbols[g_map.get(hk['symbol'], hk['symbol'])]
            patches[a] = struct.pack('<I', new)
            hooks.append(dict(hk, old=old, new=new))
        for hk in hooks:
            if hk.get('symbol') in g_map:
                hk['symbol'] = f'{g_map[hk["symbol"]]} (guard) -> {hk["symbol"]}'
        for ep in img.get('entry_points', []):
            if not lk.symbols[ep] & 1:
                raise SystemExit(f'entry point {ep} is not a Thumb function')
        with open(os.path.join(out_dir, f'{img["name"]}.bin'), 'wb') as f:
            f.write(code)
        mapname = 'link.map' if len(t['images']) == 1 else f'link_{img["name"]}.map'
        with open(os.path.join(out_dir, mapname), 'w') as f:
            for n, v in sorted(lk.symbols.items(), key=lambda kv: kv[1]):
                f.write(f'{v:#010x} {n}\n')
            for addr, size, path, name in lk.sections:
                f.write(f'section {addr:#010x} {size:#x} {name} {os.path.basename(path)}\n')
            for e in lk.log:
                f.write(f'reloc {e["P"]:#010x} {e["type"]} {e["sym"]} {e["S"]:#x} {e["value"]:#x}\n')
        report_imgs.append(dict(img=img, base=base, limit=limit, code=code, lk=lk, hooks=hooks,
                                xcheck=xcheck, objs=objs + w_objs + p_objs + [o for fo in f_objs for o in fo], mode=mode, freed=f_used,
                                words=(w_patches, w_region, w_len), guard=g_map))

    out = stock.patched(patches)
    for after, blobs in appends:
        out = out.appended(after, blobs)
    out_path = os.path.join(out_dir, t['output'])
    out.save(out_path)
    # the patch package for the public patcher: only CFW bytes (hook words, our code, new records),
    # no Polyend data; the patcher replays patched() / appended() on the user's own stock file
    pkg = dict(target=t['name'], device=t.get('device', ''), input=t['input'], input_sha256=stock.sha256(),
               output=t['output'], output_sha256=out.sha256(),
               patches={f'{a:#x}': bytes(b).hex() for a, b in sorted(patches.items())},
               appends=[dict(after=f'{after:#x}', blobs={f'{a:#x}': bytes(b).hex() for a, b in sorted(blobs.items())})
                        for after, blobs in appends])
    pkg['sd'] = {}  # (the SD card's /FreePlay files the image needs: none since 2026-12-15, all of FreePlay is in flash)
    with open(out_path[:-4] + '.patch.json', 'w') as f:
        json.dump(pkg, f, indent=1)
    changed, lines, inserted = diff(stock, out)
    md = write_report(t, stock, out, out_path, changed, lines, inserted, report_imgs)
    print(f'wrote {out_path} ({len(changed)} bytes changed in {len(lines)} records, '
          f'{len(inserted)} records inserted)')
    print(f'wrote {md}')
    job.step('write image + report')
    if verify:
        import verify as V
        job.step('verify (disassembly, relocations, emulated tests)')
        ok = V.verify_build(target_json, out_path, report_imgs)
        if not ok:
            job.done('verification FAILED')
            raise SystemExit('verification FAILED')
    job.done('PASS' if verify else 'built (not verified)')
    return out_path


def write_report(t, stock, out, out_path, changed, lines, inserted, imgs):
    md = out_path[:-4] + '.md'
    allowed = []
    for r in imgs:
        allowed.append((r['base'], r['base'] + len(r['code'])))
        if r['lk'].ext_out:
            allowed.append((r['lk'].ext_out[0], r['lk'].ext_out[0] + len(r['lk'].ext_out[1])))
        for a, blob in r['lk'].fixed_out.values():
            allowed.append((a, a + len(blob)))
        for a, blob in r['words'][0].items():
            allowed.append((a, a + len(blob)))
        for a, lim, _, _ in r['freed']:
            allowed.append((a, lim))
        for hk in r['hooks']:
            a = h(hk['addr'])
            allowed.append((a, a + (len(hk['expect']) // 2 if hk.get('kind') == 'bytes' else 4)))
    unexpected = [a for a, o, n in changed if not any(lo <= a < hi for lo, hi in allowed)]
    with open(md, 'w') as f:
        f.write(f'# {t["output"]}: byte-level diff summary\n\n')
        f.write(f'| | |\n|---|---|\n')
        f.write(f'| Device | {t["device"]} |\n')
        f.write(f'| Input | `{t["input"]}` SHA-256 `{stock.sha256()}` |\n')
        f.write(f'| Output | `{t["output"]}` SHA-256 `{out.sha256()}` |\n')
        f.write(f'| File size | {len(stock.text)} -> {len(out.text)} bytes |\n')
        f.write(f'| Changed | {len(changed)} data bytes in {len(lines)} existing HEX records (data and checksum '
                f'only) |\n')
        f.write(f'| Inserted | {len(inserted)} new data records' +
                (f' at `{inserted[0][1].addr:#x}..{inserted[-1][1].addr + inserted[-1][1].count:#x}`, file lines '
                 f'{inserted[0][0] + 1}..{inserted[-1][0] + 1}' if inserted else '') + '; all other lines identical |\n')
        f.write(f'| Bytes outside cave+hooks | {len(unexpected)} |\n\n')
        if TEST:  # (target.json "test_note": what the self test's image does differently)
            f.write(f'**Self-test image (CFW_TEST), not a release.** {t.get("test_note", "")}\n\n')
        for r in imgs:
            img = r['img']
            f.write(f'## Image {img["name"]}\n\n')
            if r['mode'] == 'cave':
                f.write(f'- Code cave `{r["base"]:#x}..{r["base"] + len(r["code"]):#x}` ({len(r["code"])} bytes '
                        f'of {r["limit"] - r["base"]} available); stock content was all '
                        f'`{img.get("cave_fill", "0x00")}`\n')
            else:
                f.write(f'- Code in NEW records `{r["base"]:#x}..{r["base"] + len(r["code"]):#x}` ({len(r["code"])} '
                        f'bytes), inserted after the image end `{img["append"]["after"]}`\n')
            for name, (a, blob) in r['lk'].fixed_out.items():
                fx = next((x for x in img.get('fixed', []) if x['section'] == name), {})
                f.write(f'- In-place `{name}` at `{a:#x}..{a + len(blob):#x}` ({len(blob)} bytes), stock bytes '
                        + (f'replaced: {fx["what"]} (stock `{a:#x}..{fx["limit"]}` = {h(fx["limit"]) - a} bytes, '
                           f'new code {r["lk"].fixed_code[name]} bytes, rest `{fx.get("fill", "0xff")}`)'
                           if 'stock_sha256' in fx else 'were all padding') + '\n')
            f.write(f'- Link: {len(r["lk"].log)} relocations, {r["xcheck"]}\n')
            if r['words'][1]:
                (lo, hi), wl = r['words'][1], r['words'][2]
                used = len(r['lk'].fixed_out.get('__cave2__', (0, b''))[1])
                f.write(f'- Auto Name lists shortened to {wl} bytes; the freed flash `{lo:#x}..{hi:#x}` holds FreePlay code: '
                        f'{used} of {hi - lo} bytes used\n')
            if r.get('guard'):
                f.write(f'- Guard (CFW_GUARD, guard.c): {len(set(r["guard"].values()))} stubs in that room check the appended '
                        'block\'s header before every hooked entry; without the block the hooks run stock\n')
            for a, lim, used, what in r['freed']:
                f.write(f'- Freed stock bytes `{a:#x}..{lim:#x}` ({what}) hold FreePlay code: {used} of {lim - a} bytes '
                        f'used, the rest `0xff`\n')
            if r['lk'].merged:
                f.write(f'- Identical strings kept once: {r["lk"].merged} bytes saved\n')
            if r['lk'].dropped:
                f.write(f'- Unused code left out: {sum(d[0] for d in r["lk"].dropped)} bytes in '
                        f'{len(r["lk"].dropped)} sections\n')
            if img.get('ram'):
                f.write(f'- Scratch RAM `{img["ram"][0]}..{img["ram"][1]}` (unreferenced DTCM gap)\n')
            f.write('\n### Hooks (one 32-bit literal each; `bl` hooks: one retargeted call)\n\n| Address | What | Stock | CFW |\n'
                    '|---|---|---|---|\n')
            for hk in r['hooks']:
                f.write(f'| `{h(hk["addr"]):#x}` | {hk["what"]} | `{hk["old"]:#010x}` | '
                        f'`{hk["new"]:#010x}` = `{hk["symbol"]}` |\n')
            f.write('\n### Symbols\n\n| Address | Name |\n|---|---|\n')
            for n, v in sorted(r['lk'].symbols.items(), key=lambda kv: kv[1]):
                f.write(f'| `{v:#010x}` | `{n}` |\n')
            f.write('\n### Relocations\n\n| Place | Type | Symbol | Value |\n|---|---|---|---|\n')
            for e in r['lk'].log:
                f.write(f'| `{e["P"]:#x}` | {e["type"]} | `{e["sym"]}` = `{e["S"]:#x}` | `{e["value"]:#x}` |\n')
        f.write('\n## Changed byte runs\n\n| Start | Length | Stock (first 16) | CFW (first 16) |\n'
                '|---|---|---|---|\n')
        for s, o, n in runs(changed):
            f.write(f'| `{s:#x}` | {len(o)} | `{o[:16].hex()}` | `{n[:16].hex()}` |\n')
        f.write('\n## Recovery\n\n')
        f.write(RECOVERY.format(stock=os.path.basename(t['input'])))
        f.write(f'- {t["recovery_note"]}\n' if t.get('recovery_note') else '')
    if unexpected:
        raise SystemExit(f'{len(unexpected)} changed bytes outside the cave and hooks')
    return md


RECOVERY = """\
- Keep the stock `{stock}` in the SD card's `/Firmware` folder next to the CFW file.
- To go back: System Settings > Firmware > Update Firmware and pick the stock file.
- If the device does not boot to the UI: power off, press the hidden reset button on the back; the
  bootloader re-flashes from `/Firmware` (keep only the stock `.ppf` there for this).
"""


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('target')
    ap.add_argument('--out')
    ap.add_argument('--no-verify', action='store_true')
    a = ap.parse_args()
    build(a.target, a.out, not a.no_verify)
