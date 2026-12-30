/* The Menu, redrawn (canvas step 15, approved 2026-11-21): two columns over the stock menu screen.
 *
 * Left: the categories (the root menu's rows), the one open marked with a bar. Right: that category's rows with
 * their values ("Clock In  Internal"); rows that open something end in ">". Editing a value (stock makes the option
 * row the current item; turning changes it live, a click or Back leaves) outlines the row and shows "< value >".
 * At the root the left column is the list (the right one says what a click does). Stock's Master FX menu (Shift +
 * View: values at its root) is one list across the screen, as in stock. Nothing here decides anything:
 * stock keeps the menu (its rows, cursor, values, edits, pages); this file only draws what stock has.
 * Keys: the two keys left of the screen confirm (stock: buttons 0 / 3 / 6 enter in menus), Back is Back. Number and
 * model rows (types 4 / 5: synth Gain, Model) edit the same way; stock's own editor widgets stay hidden under ours.
 * Offsets (the same C++ menu classes on every board): an item has +0x04 parent, +0x08 type (0 submenu, 1 text,
 * 2 action, 3 option, 4 / 5 numbers), a submenu +0x28 / +0x2c its rows (begin / end), +0x34 their labels,
 * +0x54 the highlighted row; the menu screen +0x30 the root. An option's vtable +0x0c gives its value text. */
#include "slice.h"
#include "dlw.h"
#include "ui.h"
extern char fw_app_obj[];

#ifdef CFW_GUARD /* the K66: stock's pointer to the Menu's root builder is its guard stub (build.py guard_stubs) */
extern void cfw_g_cfw_menu_build_root(void *ctx, void *menu);
#define MENU_ROOT_BUILDER cfw_g_cfw_menu_build_root
#else
#define MENU_ROOT_BUILDER cfw_menu_build_root
#endif
#define EDITABLE(t) ((t) >= IT_OPTION && (t) <= IT_MODEL)

/* the whole area between the top bar and the soft keys (no key tiles: the left keys confirm, unlabelled; user,
 * 2026-11-21) */
#define CAT_X0 4
#define CAT_X1 90
#define ROW_X0 96
#define ROW_X1 311
#define TXT_DY 4 /* 12 px text, centred in a row */

static u32 nrows(void *sub)
{
    void **a = PTR(sub, SUB_ROWS), **e = PTR(sub, SUB_ROWS + 4);
    return cfw_ptr_ok(a) && e > a && e - a < 64 ? (u32)(e - a) : 0;
}
static void *row(void *sub, u32 i) { return ((void **)PTR(sub, SUB_ROWS))[i]; }
static const char *label(void *sub, u32 i)
{
    const char **l = PTR(sub, SUB_LABELS);
    const char *s = cfw_ptr_ok((void *)l) ? l[i] : 0;
    return cfw_ptr_ok((void *)s) ? s : "";
}
static const char *value(void *it)
{
    u32 t = cfw_ptr_ok(it) ? U8(it, IT_TYPE) : 0;
    if (t < IT_ACTION || t > IT_MODEL) /* actions can show a value too (a synth's Patch name) */
        return 0;
    u32 vt = U32(it, 0), fn = vt && !(vt & 3) ? U32((void *)vt, IT_VT_VALUE) : 0;
    if (!(fn & 1) || !CFW_IS_CODE(fn))
        return 0;
    const char *s = VFN(it, IT_VT_VALUE, const char *)(it);
    return cfw_ptr_ok((void *)s) && *s ? s : 0;
}

static u32 lead_u(const char *s) /* the number s starts with (0: none) */
{
    u32 v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (u32)(*s++ - '0');
    return v;
}

/* a note name ("C1", "F#-1") -> its MIDI number (C-1 = 0), else -1: Fill Config shows both (canvas 46) */
static int note_no(const char *s)
{
    static const u8 st[7] = {9, 11, 0, 2, 4, 5, 7};
    if (!s || *s < 'A' || *s > 'G')
        return -1;
    int n = st[*s++ - 'A'], neg;
    if (*s == '#')
        n++, s++;
    neg = *s == '-';
    s += neg;
    if (*s < '0' || *s > '9' || s[1])
        return -1;
    n += ((neg ? -1 : 1) * (*s - '0') + 1) * 12;
    return n < 128 ? n : -1;
}

/* Scales (user, 2026-11-24: like the FX editor): a one-octave keyboard with the scale lit and the root in blue, three
 * boxes ROOT / SCALE / FILTER under it. The encoder moves along the boxes (the menu's own cursor), a click edits the box
 * (stock's own option edit: turning changes it live, a click or Back leaves; framed meanwhile), a click on FILTER flips
 * it. FILTER goes through stock's option step (fw_menu_change = FUN_60105528, its change callback runs). */
extern void fw_menu_change(void *scr, void *item, int d, int accel);
extern const u16 fw_scale_masks[]; /* bit i = i semitones above the root (39 scales) */
static int find_row(void *sub, const char *l)
{
    for (u32 i = 0, n = nrows(sub); i < n; i++)
        if (cfw_str_eq(label(sub, i), l))
            return (int)i;
    return -1;
}
/* the Scales list's rows in box order (root, type, filter): their row numbers in r */
static int scales(void *list, int *r)
{
    static const char lab[3][16] = {"Scale Root Note", "Scale Type", "Scale Filter"};
    if (!cfw_ptr_ok(list) || U8(list, IT_TYPE) != IT_SUBMENU)
        return 0;
    for (u32 k = 0; k < 3; k++)
        if ((r[k] = find_row(list, lab[k])) < 0)
            return 0;
    return 1;
}
static u32 opt(void *it) { return VFN(it, IT_VT_INDEX, u32)(it); }
static void scales_draw(void *list, const int *r, int editing)
{
    void *it[3];
    const char *val[3];
    s32 act = -1;
    for (u32 k = 0; k < 3; k++) {
        it[k] = row(list, (u32)r[k]);
        val[k] = value(it[k]);
        if (!val[k])
            val[k] = "";
        if ((u32)r[k] == U32(list, SUB_CURSOR))
            act = (s32)k;
    }
    /* the Note page's keyboard: in the scale lit, the rest dimmed, the root in the track colour */
    u32 root = opt(it[0]) % 12, ty = opt(it[1]), on = opt(it[2]) & 0xff, mask = on && ty < SCALES ? fw_scale_masks[ty] : 0xfff;
    u32 acc = ui_track_color(cfw_mod_track());
    const int gx0 = UI_LKEY_W + 4, gx1 = 316, kw = (gx1 - gx0 - 40) / 7, x0 = gx0 + 20, y0 = 38, y1 = 136; /* no hint line (user, 2026-11-29: obvious) */
    static const u8 wn[7] = {0, 2, 4, 5, 7, 9, 11};
    ui_rect(UI_PAGE, 0, UI_TOP_H, 320, UI_KEYS_Y, 0);
    ui_rect(UI_BG, gx0, 28, gx1, 146, 6);
    for (u32 b = 0; b < 2; b++) /* the white keys, then the black ones over them */
        for (u32 s = 0; s < 12; s++) {
            u32 blk = (0x54au >> s) & 1, w = 0;
            if (blk != b)
                continue;
            while (wn[w] < s - blk)
                w++;
            int in = (mask >> ((s + 12 - root) % 12)) & 1, xa = x0 + (int)w * kw;
            u32 c = s == root ? acc : blk ? (in ? 0x2c2c34 : 0x121216) : in ? UI_LIGHT : 0x8e8e96; /* canvas 44 */
            if (blk)
                ui_rect(c, xa + kw - kw / 3, y0, xa + kw + kw / 3, y0 + (y1 - y0) * 6 / 10, 3);
            else
                ui_rect(c, xa + 1, y0, xa + kw - 1, y1, 3);
        }
    static const char *const lab[3] = {"ROOT", "SCALE", "FILTER"};
    cfw_v3_boxes(lab, val, 0, act | (editing ? V3_EDIT : 0), acc, 3);
    ui_leftkeys(lab[0], lab[1], (u32)act, acc);
}
/* File > Export (canvas 38): what the highlighted export writes, before it does: how many files (stems: one bar each,
 * the tracks in their colours), about how big (a pattern: its longest track at its speed and the tempo + ~1.1 s tail,
 * 16-bit stereo 44.1 kHz), and where (/Export/<project>_P_<pattern>_<number>/, the number counts up per export) */
static void export_preview(void *list, u32 n, u32 hl)
{
    void *pm = fw_app_obj + APP_PATMGR, *pr = PTR(pm, PM_PROJECT), *ctrl = fw_app_obj + APP_CTRL;
    void *pv = PTR((char *)ctrl + CTRL_SEL, SEL_PVIEW);
    if (n != 4 || hl > 3 || !cfw_str_eq(label(list, 0), "Current Pattern Master") || !cfw_ptr_ok(pr) || !cfw_ptr_ok(pv))
        return;
    u32 stems = hl & 1, files = stems ? EXPORT_STEMS : 1;
    float steps = 0.0f; /* in 16ths: the longest track, each at its speed (all 16, as stock's export works it out) */
    for (u32 t = 0; t < NUM_TRACKS; t++) {
        u32 l = 0;
        void *trk = cfw_app_track(fw_app_obj, (int)t, &l);
        s32 den = trk && l <= 128 ? VFN(trk, TRACK_VT_SPEED_DEN, s32)(trk) : 0;
        float e = den ? (float)l * (float)VFN(trk, TRACK_VT_SPEED_NUM, s32)(trk) / (float)den : 0.0f;
        steps = e > steps ? e : steps;
    }
    float bpm = AT(pr, PROJ_TEMPO, float);
    u32 kb = bpm > 20 && bpm < 400 ? (u32)((steps * 15.0f / bpm + 1.1f) * 172.27f) : 0; /* KB per file */
    const int y0 = UI_LIST_Y + 4 * UI_ROW_H + 10;
    char b[64], *p = cfw_put_uint(b, files);
    p = cfw_put_str(p, files > 1 ? " files" : " file");
    if (!(hl >> 1)) /* a pattern: about how big (a chain: as long as the chain) */
        p = cfw_put_str(cfw_put_mb(cfw_put_str(p, ", about "), kb * files), " MB");
    *p = 0;
    ui_text(ROW_X0 + 4, y0, UI_M, UI_TEXT, 0, b);
    for (u32 i = 0; stems && i < files; i++) /* one bar per file: the tracks in their colours, synths / FX grey */
        ui_rect(i < 8 ? ui_track_color(i) : UI_SUB, ROW_X0 + 4 + (int)i * 16, y0 + 24, ROW_X0 + 16 + (int)i * 16, y0 + 40, 2);
    p = cfw_put_str(cfw_put_str(b, "/Export/"), (const char *)pr + PROJ_NAME);
    ui_put_s(cfw_put_uint(cfw_put_str(p, "_P_"), U32(pm, PM_PLAYING) + 1), stems ? "_S.../" : "_.../");
    char f[64];
    ui_fit(f, sizeof f, b, UI_S, ROW_X1 - ROW_X0 - 8);
    ui_text(ROW_X0 + 4, y0 + (stems ? 48 : 26), UI_S, UI_SUB, 0, f);
}

/* MIDI > CC Mapping (canvas 37): the 32 channels as two rows of 16 (Jack, USB), the highlighted one white, the ones
 * mapped away from stock's numbers brighter; under it the highlighted channel and the CC each parameter sends (project
 * + 0x201 + channel * 8, ccpreset.c). The encoder and click stay stock's (the cursor, open the channel). */
static int cc_grid(void *list)
{
    static const u8 dflt[8] = {74, 71, 22, 75, 17, 19, 12, 13};
    static const char pn[8][10] = {"Cutoff", "Resonance", "Attack", "Decay", "Reverb", "Delay", "Drive", "Bit Depth"};
    const u8 *cc = PTR(fw_app_obj + APP_MENU_CTX, MENU_CTX_PROJ);
    if (!cfw_ptr_ok(list) || nrows(list) != 32 || !cfw_str_eq(label(list, 0), "Jack Channel 1") || !cfw_ptr_ok((void *)cc))
        return 0;
    cc += PROJ_CC;
    u32 hl = U32(list, SUB_CURSOR) & 31;
    const int cw = (ROW_X1 - ROW_X0) / 16, gx = ROW_X0 + (ROW_X1 - ROW_X0 - 16 * cw) / 2;
    for (u32 c = 0; c < 32; c++) {
        u32 mapped = 0;
        for (u32 i = 0; i < 8; i++)
            mapped |= cc[c * 8 + i] != dflt[i];
        int x = gx + (int)(c & 15) * cw, y = UI_LIST_Y + 18 + (int)(c >> 4) * 40;
        ui_rect(c == hl ? UI_LIGHT : mapped ? 0x6a6a72 : UI_CELL, x + 1, y, x + cw - 1, y + 22, 3);
    }
    ui_text(gx, UI_LIST_Y + 2, UI_S, UI_SUB, 0, "JACK 1-16");
    ui_text(gx, UI_LIST_Y + 43, UI_S, UI_SUB, 0, "USB 1-16");
    char b[24];
    ui_put_u(cfw_put_str(b, hl < 16 ? "Jack channel " : "USB channel "), (hl & 15) + 1);
    ui_text(ROW_X0 + 4, UI_LIST_Y + 84, UI_M, UI_TEXT, 0, b);
    for (u32 i = 0; i < 8; i++) { /* the parameters and their CCs, two columns */
        int x = ROW_X0 + 4 + (int)(i >> 2) * 108, y = UI_LIST_Y + 110 + (int)(i & 3) * 19;
        ui_text(x, y, UI_S, UI_SUB, 0, pn[i]);
        ui_put_u(cfw_put_str(b, "CC "), cc[hl * 8 + i]);
        ui_text(x + 100, y, UI_S, cc[hl * 8 + i] != dflt[i] ? UI_TEXT : UI_DIM, OPT_RIGHTX, b);
    }
    return 1;
}

/* Samples > Delete Unused Samples deletes at once in stock: the first press asks (a toast; press again within 3 s), the
 * second lets stock delete; hooks.c reports what went (canvas 38, user's cheap version) */
static int del_unused(void *list, u32 kind, u32 id, u32 val)
{
    struct cfw_state *r = &cfw_ram;
    u32 c = cfw_ptr_ok(list) && U8(list, IT_TYPE) == IT_SUBMENU ? U32(list, SUB_CURSOR) : ~0u;
    if (kind != IN_KEY || (id != BTN_TOP && id != BTN_BOT && id != BTN_CLICK) || c == ~0u || c >= nrows(list) ||
        !cfw_str_eq(label(list, c), "Delete Unused Samples"))
        return 0;
    if (r->du_ms && fw_millis - r->du_ms < 3000) { /* the second press: stock deletes, the pool noted for the report */
        if (val == IN_PRESS) {
            r->du_n = (u8)cfw_pool_stats(cfw_app_pool(fw_app_obj), &r->du_bytes);
            r->du_go = 1;
            r->du_ms = 0;
        }
        return 0;
    }
    if (val == IN_PRESS) {
        r->du_ms = fw_millis | 1;
        cfw_toast("Press again to delete");
    }
    return 1;
}

/* hooks.c: on the Scales list the encoder moves along the boxes, a click on FILTER flips it; the keys left of the
 * screen pick ROOT / SCALE and edit it (stock's enter) */
int cfw_menu_input(u32 kind, u32 id, u32 val)
{
    struct cfw_view *v = &cfw_ram.view;
    void *scr = v->wmode == WMODE_MENU ? v->ctx : 0, *list = cfw_ptr_ok(scr) ? PTR(scr, SCR_SUBMENU) : 0;
    if (!cfw_ptr_ok(scr) || !U8(scr, SCR_VISIBLE))
        return 0;
    if (del_unused(list, kind, id, val))
        return 1;
    int r[3];
    if (!scales(list, r))
        return 0; /* (editing a value: the current item is the option, not the list: stock's) */
    s32 k = 0;
    while (k < 2 && (u32)r[k] != U32(list, SUB_CURSOR))
        k++;
    if (kind == IN_ENC) {
        k += (s32)val;
        U32(list, SUB_CURSOR) = (u32)r[k < 0 ? 0 : k > 2 ? 2 : k];
    } else if (kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT)) {
        U32(list, SUB_CURSOR) = (u32)r[id != BTN_TOP];
        return 0;
    } else if (kind == IN_KEY && id == BTN_CLICK && k == 2) {
        if (val == IN_PRESS) {
            void *o = row(list, (u32)r[2]);
            fw_menu_change(scr, o, opt(o) & 0xff ? -1 : 1, 0);
        }
    } else {
        return 0;
    }
    VFN(scr, SCR_VT_UPDATE, void)(scr);
    return 1;
}

/* the menu screen shows a list we draw: a submenu, or an option being edited (its parent's list) */
int cfw_menu_ours(void *scr)
{
    void *cur = PTR(scr, SCR_SUBMENU);
    if (!U8(scr, SCR_VISIBLE) || !cfw_ptr_ok(cur))
        return 0;
    u32 t = U8(cur, IT_TYPE);
    return t == IT_SUBMENU ? nrows(cur) > 0 : EDITABLE(t) && cfw_ptr_ok(PTR(cur, IT_PARENT));
}

static void text_in(int x0, int x1, int y, u32 f, u32 c, u32 opts, const char *s)
{
    char b[40];
    ui_fit(b, sizeof b, s, f, x1 - x0);
    ui_text(opts & OPT_RIGHTX ? x1 : x0, y, f, c, opts, b);
}

#ifdef SYNTH_ED /* (the synth Model card: the Play has no Model row) */
/* the list's own name (its row label one level up) */
static const char *own_label(void *list)
{
    void *p = PTR(list, IT_PARENT);
    for (u32 i = 0, n = cfw_ptr_ok(p) ? nrows(p) : 0; i < n; i++)
        if (row(p, i) == list)
            return label(p, i);
    return "";
}
static void model_card(void *list, const char *cur)
{
    static const char m[] = "ACD\0Acid bass, mono\0FAT\0Fatness and brightness\0VAP\0Virtual analog, polyphonic\0"
                            "WTFM\0Wavetable and FM\0PERC\0Percussion\0DIRT\0"; /* name, line: the six engines */
    ui_dim(180);
    ui_rect(UI_GRID, 23, 29, 297, 213, 7);
    ui_rect(UI_CARD, 24, 30, 296, 212, 6);
    int x = ui_text_w(UI_S, own_label(list)) + 34;
    ui_text(32, 36, UI_S, UI_SUB, 0, own_label(list));
    ui_rect(UI_DIM, x + 2, 42, x + 4, 44, 1);
    ui_text(x + 9, 36, UI_S, UI_SUB, 0, "Model");
    const char *p = m;
    for (u32 i = 0; i < 6; i++) {
        const char *d = p + slen(p) + 1;
        int y = 54 + (int)i * 23, on = cfw_str_eq(p, cur);
        if (on)
            ui_rect(UI_TEXT, 30, y, 290, y + 21, 3);
        ui_text(38, y + 4, UI_S, on ? 0 : UI_TEXT, 0, p);
        ui_text(282, y + 4, UI_S, on ? 0x3a3a40 : UI_DIM, OPT_RIGHTX, d);
        p = d + slen(d) + 1;
    }
    ui_text(32, 194, UI_S, UI_DIM, 0, "Changing the model loads its init patch.");
}
#endif

int cfw_menu_render(void *w)
{
    struct cfw_view *v = &cfw_ram.view;
    void *scr = v->ctx; /* WMODE_MENU: the menu screen (sliceview.c) */
    (void)w;
    ui_begin(UI_PANEL | UI_BG);
    void *cur = scr ? PTR(scr, SCR_SUBMENU) : 0, *root = scr ? PTR(scr, SCR_ROOT) : 0;
    if (!cfw_ptr_ok(cur) || !cfw_ptr_ok(root)) {
        ui_end();
        return 0;
    }
    int editing = EDITABLE(U8(cur, IT_TYPE));
    void *list = editing ? PTR(cur, IT_PARENT) : cur; /* the rows on the right (at the root: none) */
    int at_root = list == root;
    int sc[3];
    if (scales(list, sc)) { /* Scales: the keyboard page, also while a box is being edited */
        scales_draw(list, sc, editing);
        ui_end();
        return 0;
    }
    /* the categories are the Menu's (its root: our builder); stock's other menu, Master FX (Shift + View), has values
     * at its root (Reverb / Delay ... options): one list across the screen, as stock (r/Polyend, 2026-12-21) */
    int flat = PTR(root, SUBMENU_BUILDER) != (void *)MENU_ROOT_BUILDER;
    if (!flat) {
        u32 nc = nrows(root), rc = U32(root, SUB_CURSOR);
        /* the category open: the root row on the path to this list */
        void *cat = list;
        while (cfw_ptr_ok(cat) && PTR(cat, IT_PARENT) != root && cat != root)
            cat = PTR(cat, IT_PARENT);
        int ch = (UI_ROWS * UI_ROW_H) / (int)(nc > 9 ? nc : 9); /* every board the Play+'s pitch: 9 categories' 20 px
                                                                 * (user 2026-12-14); 10: 18 (12 px text fits) */
        ch = ch < 18 ? 18 : ch;
        for (u32 i = 0; i < nc && UI_LIST_Y + ((int)i + 1) * ch <= UI_KEYS_Y; i++) {
            int y = UI_LIST_Y + (int)i * ch, dy = (ch - UI_ROW_H) / 2, on = at_root ? i == rc : row(root, i) == cat;
            if (on)
                ui_rect(at_root ? UI_BLUE : UI_CELL, CAT_X0, y, CAT_X1, y + ch - 2, 3);
            if (on && !at_root)
                ui_rect(UI_BLUE, CAT_X0 + 4, y + 5 + dy, CAT_X0 + 6, y + ch - 7 - dy, 0);
            text_in(CAT_X0 + 10, CAT_X1 - 3, y + TXT_DY + dy, UI_S, on ? (at_root ? 0 : UI_TEXT) : UI_SUB, 0,
                    label(root, i));
        }
        ui_rect(UI_GRID, CAT_X1 + 2, UI_LIST_Y, CAT_X1 + 3, UI_LIST_Y + UI_ROWS * UI_ROW_H - 2, 0);
        if (at_root) {
            ui_text((ROW_X0 + ROW_X1) / 2, UI_LIST_Y + 3 * UI_ROW_H, UI_S, UI_DIM, OPT_CENTERX, "Click to open");
            ui_end();
            return 0;
        }
    }
    if (!editing && cc_grid(list)) { /* MIDI > CC Mapping: the 32 channels as a grid (canvas 37) */
        ui_end();
        return 0;
    }
    u32 n = nrows(list), hl = U32(list, SUB_CURSOR), f = cfw_first_row(n, hl, UI_ROWS);
    char b[48], sx[16];
    const int x0 = flat ? CAT_X0 : ROW_X0;
    int dy = 0;
#ifdef SYNTH_ED
    char mb[8];
    int model = 0;
#endif
    for (u32 k = 0; k < UI_ROWS && f + k < n; k++) {
        u32 i = f + k;
        void *it = row(list, i);
        int y = UI_LIST_Y + (int)k * UI_ROW_H + dy, on = i == hl, ed = on && editing;
        if (y + UI_ROW_H - 2 > UI_KEYS_Y)
            break;
        u32 t = cfw_ptr_ok(it) ? U8(it, IT_TYPE) : IT_ACTION;
        const char *val = value(it);
        if (on)
            ui_rect(UI_BLUE, x0, y, ROW_X1, y + UI_ROW_H - 2, 3);
        if (ed) /* changing it: outlined, the value between arrows */
            ui_rect(UI_BG, x0 + 1, y + 1, ROW_X1 - 1, y + UI_ROW_H - 3, 2);
        char *p = b;
        if (ed)
            p = cfw_put_str(p, "< ");
        if (val) /* (bounded: a long patch name must not run past b; text_in cuts it to the row anyway) */
            for (u32 q = 0; val[q] && q < 40; q++)
                *p++ = val[q];
        else if (t == IT_SUBMENU)
            p = cfw_put_str(p, ">");
        if (ed)
            p = cfw_put_str(p, " >");
        *p = 0;
        /* extras (canvas 45 / 46): a note's number, clock arriving / going out, the voices, the models */
        const char *lb = label(list, i);
        int nn = note_no(val), xr = ROW_X1 - 7, gd = 0;
        sx[0] = 0;
        if (nn >= 0)
            ui_put_u(sx, (u32)nn);
        void *ctrl = fw_app_obj + APP_CTRL;
        float bpm = cfw_str_eq(lb, "Clock In") && U8(PTR(ctrl, CTRL_DIRTY_A), CTRL_EXT_TEMPO) ? fw_tempo(ctrl) : 0;
        if (bpm > 0)
            ui_put_s(cfw_put_uint(sx, (u32)(bpm + 0.5f)), " BPM");
        if (bpm > 0 || (cfw_str_eq(lb, "Clock Out") && val && !cfw_str_eq(val, "Off")))
            gd = 1;
        if (gd && !sx[0])
            ui_put_s(sx, "sending");
        int sw = sx[0] ? ui_text_w(UI_S, sx) + 10 : 0, vw = (b[0] ? ui_text_w(UI_S, b) : 0) + sw + gd * 10;
        u32 lc = on && !ed ? 0 : UI_TEXT, vc = ed ? UI_BLUE : on ? 0x10203a : UI_SUB, dc = on && !ed ? 0x2f4f8a : UI_DIM;
        text_in(x0 + 7, ROW_X1 - 10 - vw, y + TXT_DY, UI_S, lc, 0, lb);
        if (sw) {
            text_in(xr - sw + 10, xr, y + TXT_DY, UI_S, dc, OPT_RIGHTX, sx);
            xr -= sw;
            ui_rect(dc, xr + 3, y + UI_ROW_H / 2 - 2, xr + 5, y + UI_ROW_H / 2, 1);
        }
        if (b[0])
            text_in(x0 + 40, xr, y + TXT_DY, UI_S, vc, OPT_RIGHTX, b);
        if (gd) {
            xr -= ui_text_w(UI_S, b) + 10;
            ui_rect(on && !ed ? 0x1e8a4a : UI_GREEN, xr + 1, y + 8, xr + 7, y + 14, 3);
        }
        if (ed && cfw_str_eq(lb, "Polyphony") && val) { /* the voices under the row, as many lit as it has */
            u32 nv = lead_u(val), w = ROW_X1 - x0 - 14;
            for (u32 c = 0; c < 16; c++) {
                int x = x0 + 7 + (int)(c * w / 16);
                ui_rect(c < nv ? UI_BLUE : UI_CELL, x, y + UI_ROW_H, x + (int)(w / 16) - 3, y + UI_ROW_H + 6, 1);
            }
            dy = 11;
        }
        u32 l = val ? slen(val) : 0;
        if (ed && !dy && l > 1 && val[l - 1] == '%' && val[0] >= '0' && val[0] <= '9') { /* a percentage being set
                                                                                          * (canvas 39): a slim bar opens under its row (0%: empty) */
            u32 pc = lead_u(val);
            int w = ROW_X1 - x0 - 14;
            ui_rect(UI_CELL, x0 + 7, y + UI_ROW_H, ROW_X1 - 7, y + UI_ROW_H + 5, 2);
            ui_rect(UI_BLUE, x0 + 7, y + UI_ROW_H, x0 + 7 + (int)((pc > 100 ? 100 : pc) * (u32)w / 100), y + UI_ROW_H + 5, 2);
            dy = 10;
        }
#ifdef SYNTH_ED
        if (ed && t == IT_MODEL && cfw_str_eq(lb, "Model"))
            model = 1, ui_fit(mb, sizeof mb, val ? val : "", UI_S, 200);
#endif
    }
#ifdef SYNTH_ED
    if (model) /* choosing the model: the engines, one line each */
        model_card(list, mb);
#endif
    export_preview(list, n, hl);
    if (n > UI_ROWS) { /* the scroll bar */
        int h = UI_ROWS * UI_ROW_H - 4, bh = h * UI_ROWS / (int)n, by = UI_LIST_Y + (h - bh) * (int)f / (int)(n - UI_ROWS);
        ui_rect(UI_CARD, 314, UI_LIST_Y, 316, UI_LIST_Y + h, 1);
        ui_rect(UI_DIM, 314, by, 316, by + bh, 1);
    }
    ui_end();
    return 0;
}

/* what the question screen's file list shows (browser.c list_rows): the cursor, the count, the names around the cursor */
static u32 list_key(void *qs)
{
    u32 cur = U32(qs, QS_LCUR), n = U32(qs, QS_LCOUNT), h = (FNV_BASIS ^ cur) * FNV_PRIME ^ n;
    const char *const *nm = PTR(qs, QS_LNAMES);
    for (u32 i = cur < UI_ROWS ? 0 : cur - UI_ROWS; i < n && i <= cur + UI_ROWS; i++)
        for (const char *s = cfw_ptr_ok(nm[i]) ? nm[i] : ""; *s; s++)
            h = (h ^ (u8)*s) * FNV_PRIME;
    return h | 1;
}

/* chrome.c, every main-loop pass: a stock question up -> a FreePlay card over its message (the left keys keep stock's
 * Yes / No); gone -> the card goes */
void cfw_dialog_tick(void *ui)
{
    struct cfw_view *v = cfw_view_state();
    void *qs = PTR(ui, UI_QUESTION);
    u32 nl = cfw_ptr_ok(qs) ? U32(qs, QS_NLINES) : 0;
    int want = nl && nl <= 4 && PTR(ui, UI_CUR_SCREEN) == qs;
    if (want) { /* answered: stock keeps the screen current with its message emptied while the next one draws (File > Open:
                 * the project list stayed under an empty card, hardware 2026-11-23) */
        void *qd = PTR(qs, SCR_DISP), **qt = cfw_ptr_ok(qd) ? PTR(qd, DISP_TABLE) : 0;
        u32 ms = U32(qs, QS_MSG_SLOT);
        const char *m = qt && ms < DISP_SLOTS && cfw_ptr_ok(qt[ms]) ? PTR(qt[ms], W_TEXT) : 0;
        want = cfw_ptr_ok((void *)m) && m[0];
    }
    /* the same screen as a file list (File > Open Project after the save question: the card's root, then /Projects):
     * our rows (browser.c), stock's keys and cursor. Its step tells (the list's fields stay from the last list: the
     * second Open Project's question was drawn over as that list, its Yes / No still waiting; K66 tester, 2026-12-17) */
    u32 list = !want && cfw_ptr_ok(qs) && PTR(ui, UI_CUR_SCREEN) == qs && PTR(qs, QS_STEP) == (char *)qs + QS_STEP_LIST &&
               U32(qs, QS_LCOUNT) - 1 < 4095 &&
               cfw_ptr_ok(PTR(qs, QS_LNAMES)) && U8(qs, QS_LTITLE) == 'S' && U8(qs, QS_LTITLE + 1) == 'D';
    want |= (int)list;
    int alive = cfw_view_alive(v);
    if (!want) {
        if (alive && v->wmode == WMODE_DIALOG)
            cfw_view_close(qs, v);
        return;
    }
    void *disp = PTR(qs, SCR_DISP);
    if (!cfw_ptr_ok(disp) || (alive && v->wmode != WMODE_DIALOG))
        return;
    if (!alive) {
        if (!cfw_view_open(disp, v, WMODE_DIALOG, UI_LKEY_W + 2, UI_TOP_H, 320 - UI_LKEY_W - 2, UI_KEYS_Y - UI_TOP_H))
            return;
        v->ctx = qs;
        VFN(disp, DISP_SHOW, void, u32)(disp, (u32)v->slot);
        VFN(disp, DISP_REFRESH, void, u32)(disp, (u32)v->slot);
    }
    v->mode = (u8)list; /* (1: the file list, browser.c draws it) */
    u32 key = list ? list_key(qs) : 0; /* the cursor moved, another folder, message <-> list: redraw */
    if (key != v->cursor) {
        v->cursor = key;
        VFN(disp, DISP_REFRESH, void, u32)(disp, (u32)v->slot);
    }
    void **tab = PTR(disp, DISP_TABLE);
    for (u32 o = QS_MSG_SLOT; o <= QS_MSG_SLOT + 4; o += 4) { /* stock's two message widgets (a line each): hidden */
        u32 ms = U32(qs, o);
        if (ms < DISP_SLOTS && tab[ms] && (U32(tab[ms], WG_FLAGS) & WG_VISIBLE))
            VFN(disp, DISP_HIDE, void, u32)(disp, ms);
    }
}

/* ---- a stock question as a card (canvas step 20): an icon and the question; the answers
 * stay on the left keys (stock's Yes / No tiles, kit look), Back as stock; stock's own line breaks. Amber for a question that loses something. ---- */
int cfw_dialog_render(void *w)
{
    struct cfw_view *v = &cfw_ram.view;
    void *qs = v->ctx;
    if (v->mode)
        return cfw_browser_render(w);
    ui_begin(UI_NO_BG);
    ui_rect(UI_BG, UI_LKEY_W + 2, UI_TOP_H, 320, UI_KEYS_Y, 0);
    u32 nl = cfw_ptr_ok(qs) ? U32(qs, QS_NLINES) : 0;
    const char *line[4];
    u32 n = 0, warn = 0;
    for (u32 i = 0; i < nl && i < 4; i++) { /* stock's lines as they are (stock keeps them short) */
        const char *l = PTR(qs, QS_LINES + 4 * i);
        if (!cfw_ptr_ok((void *)l))
            continue;
        line[n++] = l;
        warn |= ui_has_any(l, "exist\0elete\0verwrite\0lose\0lear\0");
    }
    u32 acc = warn ? UI_AMBER : UI_BLUE;
    const int cx0 = 44, cx1 = 306;
    int lh = (int)ui_font_h(UI_M) + 6, ch = (int)n * lh + 28, cy0 = (UI_TOP_H + UI_KEYS_Y) / 2 - ch / 2;
    ui_popup(cx0, cy0, cx1, cy0 + ch, 7);
    ui_rect(acc, cx0 + 14, cy0 + 14, cx0 + 32, cy0 + 32, 4); /* the icon: ? or ! */
    ui_text(cx0 + 23, cy0 + 15, UI_S, 0, OPT_CENTERX, warn ? "!" : "?");
    for (u32 k = 0; k < n; k++)
        ui_text(cx0 + 44, cy0 + 14 + (int)k * lh, UI_M, UI_TEXT, 0, line[k]);
    ui_end();
    return 0;
}
