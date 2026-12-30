/* The redesign's top bar and soft keys on every stock screen (port step 2; PORT_PLAN rules: replace stock drawing,
 * never draw over it; redraw only on change).
 *
 * Stock keeps its "chrome" in shared display widgets whose slots the UI manager holds (RE_NOTES "What stock
 * redraws"): two header sets (A: menus, B: knob pages), each a bar + title text + right text, and three soft keys,
 * each a tile + text. Stock goes on setting their texts and colours exactly as before; FreePlay only changes how
 * they are drawn, by pointing each widget at a copy of its own class vtable (built here, in cfw_ui_ram) with
 * [0] render / [1] append / [2] cache replaced:
 *   bar widgets     render the whole kit top bar from their set's texts + the engine (project, play, tempo)
 *   key tiles       render one kit soft key from its text widget's label and the tile's colours
 *   title / right / key texts   draw nothing (their text is shown by the bar / tile)
 * A render whose content hash equals the last one drawn while the display chip still holds it does nothing, and so
 * does the cache copy after it: the slot's display list in RAM_G stays and is appended to every frame as before.
 * Stock re-renders every widget on any change (a knob turn), so this alone stops the header and keys being redrawn
 * for nothing. What stock doesn't refresh (play state, tempo) is watched here and asks for a redraw itself.
 *
 * Top bar states (user, 2026-11-19): nothing selected = "Project" + the project name; menus = the menu path (cut
 * from the left with ".." when long); right: the pattern + a play / stop and tempo pill. */
#include "ui.h"

extern u32 fw_eve_rd32(u32 addr);

/* UI manager: display slots of the shared chrome widgets (Play+ offsets; RT / K66 4 lower: UIM_CHROME_SHIFT) */
#define UIM_HDR_A_BAR (0xa8 - UIM_CHROME_SHIFT)
#define UIM_HDR_A_TITLE (0xac - UIM_CHROME_SHIFT)
#define UIM_HDR_A_RIGHT (0xb0 - UIM_CHROME_SHIFT)
#define UIM_HDR_B_BAR (0x5c - UIM_CHROME_SHIFT)
#define UIM_HDR_B_RIGHT (0x60 - UIM_CHROME_SHIFT)
#define UIM_HDR_B_TITLE (0x64 - UIM_CHROME_SHIFT)
#define UIM_KEY_TILE (0xec - UIM_CHROME_SHIFT) /* three, 4 apart */
#define UIM_KEY_TEXT (0xf8 - UIM_CHROME_SHIFT) /* three, 4 apart */
#define VT_WORDS 10
#define TICK_MS 25
#define CH_BAR_A 0
#define CH_BAR_B 1
#define CH_KEY0 2 /* .. 4 */
#define CH_TOAST 5 /* the toast / progress box (no content hash: stock shows it rarely, it is drawn each time) */
#define CH_LKEY 6  /* a stock left-key tile (a question's Yes / No and the like): drawn as the kit's tile */
#define CH_NONE 0xff

static struct cfw_chrome *ch(void) { return &ui_state()->chrome; }

static void *disp_of(void *ui) { return cfw_ptr_ok(ui) ? PTR(PTR(ui, UI_PARAM_SCREEN), SCR_DISP) : 0; }
static void **ui_tab(void) /* the display table the main loop last saw (0: none yet) */
{
    void *d = disp_of(ch()->ui);
    return d ? PTR(d, DISP_TABLE) : 0;
}

void *cfw_slot_w(void *disp, u32 slot)
{
    void **tab = cfw_ptr_ok(disp) ? PTR(disp, DISP_TABLE) : 0;
    return tab && slot < DISP_SLOTS ? tab[slot] : 0;
}

static void *uiw(void *ui, u32 off) { return cfw_slot_w(disp_of(ui), U32(ui, off)); }

const char *cfw_wtext(void *w)
{
    const char *t = w ? PTR(w, W_TEXT) : 0;
    return cfw_ptr_ok(t) ? t : "";
}

/* stock's left-key tiles and their labels, by their boxes (the same on every screen that has them) */
static int lkey_tile(void *w) { return (s32)U32(w, W_X) == -6 && U32(w, W_W) == 29 && U32(w, W_H) == 94; }
/* the left-key tiles drawn again (the name keyboard came up after stock drew them: its own tiles under stock's, browser.c) */
void cfw_lkeys_refresh(void *disp)
{
    void **tab = PTR(disp, DISP_TABLE);
    for (u32 i = 0; tab && i < DISP_SLOTS; i++)
        if (tab[i] && lkey_tile(tab[i]))
            VFN(disp, DISP_REFRESH, void, u32)(disp, i);
}
static int lkey_text(void *w) { return U32(w, W_X) == 2 && U32(w, W_W) == 0 && U32(w, W_Y) > 24 && U32(w, W_Y) < 216; }

/* which chrome widget this is (CH_*), CH_NONE for a silenced one */
static u32 role(void *w)
{
    struct cfw_chrome *c = ch();
    void *ui = c->ui;
    if (w == uiw(ui, UIM_HDR_A_BAR))
        return CH_BAR_A;
    if (w == uiw(ui, UIM_HDR_B_BAR))
        return CH_BAR_B;
    for (u32 k = 0; k < 3; k++)
        if (w == uiw(ui, UIM_KEY_TILE + 4 * k))
            return CH_KEY0 + k;
    if (w == uiw(ui, UI_TOAST + TOAST_BOX))
        return CH_TOAST;
    if (lkey_tile(w))
        return CH_LKEY;
    return CH_NONE;
}

/* ---- what the bar shows ----------------------------------------------------------------------------------- */
/* states (approved mockups, HeaderStates): trigs held (dark bar, line in the track colour or neutral for several
 * tracks: "3 trigs" Track 3 sample + n, steps / tracks on the right); one track selected (bar in the track colour,
 * black text: "Track 1" + its sample or "n samples"); else the stock title: "Project" + the project name, or a menu
 * path. Always: the pattern + the play / tempo pill on the right. Track / trig states only on the knob-page header
 * (set B) with the stock title "Project": menus keep their path. */
#define DOT "\x7f"         /* the fonts' middle dot (mkfont.py: char 127) */
struct bar_view {
    char title[48], track[12], sub[32], right[28], pattern[12], tempo[8];
    u32 bg, line, title_c, track_c, sub_c, chips[3];
    u32 playing;
    u32 rec; /* Live Rec on (the step mode's flag): the REC pill (canvas 35) */
};

static void *sel_of(void *app) { return (char *)app + APP_CTRL + CTRL_SEL; }

/* the trig's sample (pool index), -1 for none / not a sample track */
s32 cfw_step_sample(void *st)
{
    s16 idx = -1;
    if (!cfw_ptr_ok(st) || VFN(st, STEP_VT_TRACK_TYPE, u32)(st) != 0)
        return -1;
    if (!(VFN(st, STEP_VT_GET_PARAM, u32, int, s16 *)(st, SP_SAMPLE, &idx) & 0xff))
        return -1;
    return idx;
}

/* the pool entry's name (no audio needed: the name is there as soon as the sample is in the pool) */
static const char *sample_name(void *app, s32 idx)
{
    void *pool = cfw_app_pool(app);
    char *ents = pool ? PTR(pool, POOL_ENTRIES) : 0;
    if (idx < 0 || idx >= POOL_SLOTS || !cfw_ptr_ok(ents))
        return 0;
    const char *nm = ents + idx * POOL_ENTRY_SIZE + ENT_NAME;
    return nm[0] >= 32 && nm[0] < 127 ? nm : 0;
}

/* "name", "name + 2", "3 samples" */
static void samples_text(void *app, char *out, u32 n, s32 first, u32 count, int plus_form)
{
    const char *nm = count ? sample_name(app, first) : 0;
    char *p = out;
    *p = 0;
    if (!count)
        return;
    if (count > 1 && !plus_form) {
        ui_put_s(ui_put_u(p, count), " samples");
        return;
    }
    if (nm) {
        p = cfw_put_strn(p, nm, n - 6);
    }
    if (count > 1)
        ui_put_u(ui_put_s(p, " + "), count - 1);
}

/* sample idx counted in, each pool slot once (seen: the first 4 different ones, then SEEN_BITS words, a bit per slot;
 * zeroed to start): the new count */
#define SEEN_BITS 8
static u32 add_sample(s32 *seen, u32 n, s32 idx)
{
    u32 *w = (u32 *)seen + 4 + (((u32)idx >> 5) & (SEEN_BITS - 1)), b = 1u << (idx & 31);
    if (*w & b)
        return n;
    *w |= b;
    if (n < 4)
        seen[n] = idx;
    return n + 1;
}

/* one selected track: its trigs' samples, recounted at most every 300 ms (a scan of up to 64 steps) */
static void track_samples(void *app, u32 t, s32 *first, u32 *count)
{
    struct cfw_chrome *c = ch();
    if (c->sum_track == t + 1 && fw_millis - c->sum_ms < 300) {
        *first = c->sum_idx;
        *count = c->sum_n;
        return;
    }
    u32 len;
    void *trk = cfw_app_track(app, (int)t, &len);
    s32 seen[4 + SEEN_BITS];
    u32 n = 0;
    cfw_zero(seen, sizeof seen);
    for (u32 i = 0; i < len && i < NUM_STEPS; i++) {
        void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
        if (!cfw_step_on(st))
            continue;
        s32 idx = cfw_step_sample(st);
        if (idx >= 0)
            n = add_sample(seen, n, idx);
    }
    c->sum_track = (u8)(t + 1);
    c->sum_ms = fw_millis;
    c->sum_idx = (s16)seen[0];
    c->sum_n = (u8)(n > 255 ? 255 : n);
    *first = seen[0];
    *count = n;
}

/* the held trigs (Start / End edits them): up to max step objects, their track / step in tt / ss (may be 0).
 * Trigs latched with Shift + pad count as held (user, 2026-11-20: selected trigs act as held ones). */
static int held_scan(void *app, void **out, u8 *tt, u8 *ss, int max)
{
    void *ctrl = (char *)app + APP_CTRL, *mode = PTR(ctrl, CTRL_MODE);
    if (!cfw_is_step_grid(mode))
        return 0;
    const u32 *pressed = (const u32 *)((char *)mode + MODE_PRESSED);
    int latched = !(pressed[0] | pressed[1] | pressed[2] | pressed[3]);
    const u8 *pairs = 0;
    u32 cnt = PAD_ROWS * PAD_COLS, bank = U8(mode, MODE_BANK) ? PAD_ROWS : 0u; /* (pressed: a bit per pad, row by row) */
    if (latched) {
        /* none held: the steps Shift + pad selected (stock keeps those selected after the pad is let go); not a whole
         * track's selection (its select pad: every step) */
        pairs = PTR((char *)ctrl + CTRL_SEL, SEL_PAIRS);
        cnt = cfw_ptr_ok((void *)pairs) ? U32(pairs, PAIRS_COUNT) : 0;
        if (U32((char *)ctrl + CTRL_SEL, SEL_TRACKS) & 0xffffu)
            return 0;
    }
    int n = 0;
    for (u32 i = 0; i < cnt && i < 1024 && n < max; i++) {
        u32 t, st;
        if (latched) {
            t = pairs[2 * i];
            st = pairs[2 * i + 1];
        } else {
            if (!((pressed[i >> 5] >> (i & 31)) & 1))
                continue;
            t = i / PAD_COLS + bank;
            st = i % PAD_COLS + (t < NUM_TRACKS ? U32(ctrl, CTRL_TRACK_PAGE + 4 * t) * PAD_COLS : 0);
        }
        if (t >= NUM_TRACKS || st >= NUM_STEPS)
            continue;
        void *step = cfw_app_step(app, (s32)t, (s32)st);
        if (!cfw_step_on(step))
            continue;
        if (tt)
            tt[n] = (u8)t;
        if (ss)
            ss[n] = (u8)st;
        out[n++] = step;
    }
    return n;
}

int cfw_held_steps(void *app, void **out, u8 *tt, int max) { return held_scan(app, out, tt, 0, max); }

#define TRIG_BG 0x1d1d22 /* the bar while trigs are held */
static int held_view(void *app, struct bar_view *b)
{
    void *list[NUM_STEPS];
    u8 tt[NUM_STEPS], ss[NUM_STEPS];
    int nh = held_scan(app, list, tt, ss, NUM_STEPS);
    if (!nh)
        return 0;
    u32 trigs = (u32)nh, tracks = 0, nsamp = 0, first_t = tt[0];
    s32 samp[4 + SEEN_BITS]; /* (add_sample) */
    u8 steps[4];
    u32 nsteps = 0;
    cfw_zero(samp, sizeof samp);
    for (int i = 0; i < nh; i++) {
        u32 t = tt[i];
        tracks |= 1u << t;
        if (nsteps < 4 && t == first_t)
            steps[nsteps++] = ss[i];
        s32 idx = cfw_step_sample(list[i]);
        if (idx >= 0)
            nsamp = add_sample(samp, nsamp, idx);
    }
    u32 ntracks = (u32)__builtin_popcount(tracks);
    char *p = ui_put_u(b->title, trigs);
    ui_put_s(p, trigs == 1 ? " trig" : " trigs");
    b->bg = TRIG_BG;
    if (ntracks == 1) {
        u32 col = ui_track_color(first_t);
        ui_put_track(b->track, first_t);
        b->track_c = col;
        b->line = col;
        samples_text(app, b->sub, sizeof b->sub, samp[0], nsamp, 1);
        p = ui_put_s(b->right, trigs == 1 ? "step " : "steps ");
        for (u32 k = 0; k < nsteps; k++) {
            if (k)
                p = ui_put_s(p, " " DOT " ");
            p = ui_put_u(p, steps[k] + 1u);
        }
        if (trigs > nsteps)
            ui_put_s(p, " ..");
    } else {
        ui_put_s(ui_put_u(b->track, ntracks), " tracks");
        b->track_c = UI_TEXT;
        b->line = 0x6a6a72;
        if (nsamp)
            ui_put_s(ui_put_u(b->sub, nsamp), nsamp == 1 ? " sample" : " samples");
        p = ui_put_s(b->right, "tracks ");
        u32 k = 0;
        for (u32 t = 0; t < NUM_TRACKS && k < 4; t++)
            if ((tracks >> t) & 1) {
                if (k++)
                    p = ui_put_s(p, " " DOT " ");
                p = ui_put_u(p, t + 1);
            }
        if (ntracks > 4)
            ui_put_s(p, " ..");
    }
    for (u32 k = 0; k < 3 && k < nsamp; k++) {
        u32 fc = cfw_colors_sample_rgb(samp[k]); /* the sample's folder colour (approved mockup) */
        b->chips[k] = fc ? fc : ui_tint(ui_track_color(ntracks == 1 ? first_t : k));
    }
    return 1;
}

static void bar_view(u32 set, struct bar_view *b)
{
    void *ui = ch()->ui, *app = ch()->app;
    cfw_zero(b, sizeof *b);
    b->bg = UI_CARD;
    b->line = UI_GRID;
    b->title_c = UI_TEXT;
    b->sub_c = UI_SUB;
    const char *t = cfw_wtext(uiw(ui, set == CH_BAR_A ? UIM_HDR_A_TITLE : UIM_HDR_B_TITLE));
    cfw_put_strn(b->pattern, cfw_wtext(uiw(ui, set == CH_BAR_A ? UIM_HDR_A_RIGHT : UIM_HDR_B_RIGHT)), sizeof b->pattern);
    void *pm = app ? (char *)app + APP_PATMGR : 0;
    void *proj = pm ? PTR(pm, PM_PROJECT) : 0;
    /* the home pages' stock title is the open project's name ("Project" until saved): then the bar shows the selection */
    const char *pn = cfw_ptr_ok(proj) ? (const char *)proj + PROJ_NAME : "Project";
    int project = cfw_str_eq(t, pn), home = project && set == CH_BAR_B;
    if (home && app && held_view(app, b)) {
        /* trigs held */
    } else {
        u32 mask = app ? U32(sel_of(app), SEL_TRACKS) & 0xffffu : 0, n = (u32)__builtin_popcount(mask),
            tr = mask ? (u32)__builtin_ctz(mask) : 0;
        struct cfw_view *lv = &cfw_ram.view;
        const struct mod_ui *mu = lv->wmode == WMODE_LFO && cfw_view_alive(lv) ? cfw_mod_ui() : 0;
        if (mu && mu->focus) { /* the LFO / Matrix screen: "LFO" and the track it edits, in that track's colour */
            u32 ft = cfw_first_track(mu->focus), col = ui_track_color(ft), cnt = (u32)__builtin_popcount(mu->focus);
            ui_put_s(b->title, "LFO");
            if (cnt > 1)
                ui_put_s(ui_put_u(b->sub, cnt), " tracks");
            else
                ui_put_track(b->sub, ft);
            b->bg = col;
            b->line = col;
            b->title_c = 0;
            b->sub_c = 0;
        } else
        if (home && n == 1) {
            u32 col = ui_track_color(tr), cnt;
            s32 first;
            ui_put_track(b->title, tr);
            b->bg = col;
            b->line = col;
            b->title_c = 0;
            b->sub_c = 0; /* black on the track colour (user: the tinted text was unreadable) */
            track_samples(app, tr, &first, &cnt);
            samples_text(app, b->sub, sizeof b->sub, first, cnt, 0);
        } else if (home && n > 1) {
            ui_put_s(ui_put_u(b->title, n), " tracks");
            char *p = b->sub;
            u32 k = 0;
            for (u32 q = 0; q < NUM_TRACKS && k < 5; q++)
                if ((mask >> q) & 1) {
                    if (k++)
                        p = ui_put_s(p, " " DOT " ");
                    p = ui_put_u(p, q + 1);
                }
        } else {
            char *e = cfw_put_strn(b->title, t, sizeof b->title); /* on the home pages: the project's name */
            if (ui_state()->favs && cfw_ram.view.wmode == WMODE_BROWSER) /* (in the top folder: "SD/") */
                cfw_put_strn(e, "Favourites", sizeof b->title - (u32)(e - b->title));
        }
    }
    b->playing = app && cfw_seq_playing(app);
    void *grid = app ? PTR((char *)app + APP_CTRL, CTRL_STEP_MODE) : 0;
    if (cfw_ptr_ok(grid))
        b->rec = U8(grid, MODE_LIVE_REC);
    if (cfw_ptr_ok(proj)) {
        float bpm = fw_tempo((char *)app + APP_CTRL); /* (an external clock's too: GitHub issue 19) */
        /* whole BPM only, rounded (user, 2026-11-19: the tempo pill never shows decimals); no clock arriving: "-", as stock's
         * Tempo page */
        if (bpm > 0)
            ui_put_u(b->tempo, (u32)(bpm + 0.5f));
        else
            ui_put_s(b->tempo, "-");
    }
}

static u32 bar_hash(u32 set, struct bar_view *b)
{
    bar_view(set, b);
    return ui_fnv(FNV_BASIS ^ set, b, sizeof *b) | 1; /* never 0: 0 = not drawn yet */
}

static u32 key_fill16(u32 k, u32 p); /* (below) */
static u32 key_hash(u32 k)
{
    void *ui = ch()->ui, *tile = uiw(ui, UIM_KEY_TILE + 4 * k), *tw = uiw(ui, UIM_KEY_TEXT + 4 * k);
    const char *s = ch()->key_label[k] ? ch()->key_label[k] : cfw_wtext(tw);
    const u32 *cs = tile ? PTR(tile, WG_COLORS) : 0;
    u32 h = ui_fnv(FNV_BASIS ^ (k + 7), s, slen(s));
    if (cfw_ptr_ok(cs))
        h = ui_fnv(h, cs, 16); /* text, fill, -, the progress colour */
    if (tw)
        h = ui_fnv(h, (char *)tw + WG_FLAGS, 4); /* the label shown or not */
    if (tile) {
        u32 f = key_fill16(k, U32(tile, W_FILL_W)); /* stock's progress fill, to the 1/16 px (f >> 4: its pixels) */
        h = ui_fnv(h, &f, 4);
    }
    return h | 1;
}

/* ---- drawing ------------------------------------------------------------------------------------------------ */
static void draw_bar(const struct bar_view *b)
{
    const int h = UI_TOP_H - 2, ty_m = (h - (int)ui_font_h(UI_M)) / 2 + 1, ty_s = (h - (int)ui_font_h(UI_S)) / 2 + 1;
    ui_rect(b->bg, 0, 0, 320, UI_TOP_H, 0);
    ui_rect(b->line, 0, h, 320, UI_TOP_H, 0);
    int light = b->title_c == 0; /* a track-coloured bar: dark marks on it */
    /* right: the play / tempo pill, then the pattern, then the steps / tracks text (gives way first) */
    int pw = ui_text_w(UI_S, b->tempo) + 24, px1 = 314, px0 = px1 - pw;
    ui_rect(light ? 0x101014 : b->bg == TRIG_BG ? 0x2a2a30 : UI_CELL, px0, 3, px1, h - 2, 7); /* a dark pill on any bar
                                                                                                * (the mockup's on the trig
                                                                                                * bar): white tempo */
    int cy = (h + 1) / 2;
    if (b->playing) { /* a play triangle: one vertical line per pixel column, shorter to the right */
        dl(DL_COLOR_RGB(UI_GREEN));
        dl(DL_LINE_WIDTH(8));
        dl(DL_BEGIN(PRIM_LINES));
        for (int i = 0; i < 7; i++) {
            int hh = 4 * (7 - i) / 7;
            dl(DL_VERTEX2F((px0 + 7 + i) * SUB + 8, (cy - hh) * SUB));
            dl(DL_VERTEX2F((px0 + 7 + i) * SUB + 8, (cy + hh + 1) * SUB));
        }
        dl(DL_END);
    } else {
        ui_rect(UI_SUB, px0 + 7, cy - 3, px0 + 13, cy + 3, 1);
    }
    ui_text(px1 - 6, ty_s, UI_S, UI_TEXT, OPT_RIGHTX, b->tempo);
    int rx = px0 - 6;
    if (b->rec) { /* REC: outlined while armed, solid red while recording (playing) */
        int w = ui_text_w(UI_S, "REC") + 20, x0 = rx - w;
        ui_rect(UI_RED, x0, 3, rx, h - 2, 7);
        if (!b->playing)
            ui_rect(light ? 0x101014 : UI_BG, x0 + 1, 4, rx - 1, h - 3, 6);
        ui_rect(b->playing ? 0 : UI_RED, x0 + 6, cy - 2, x0 + 10, cy + 2, 2);
        ui_text(rx - 6, ty_s, UI_S, b->playing ? 0 : UI_RED, OPT_RIGHTX, "REC");
        rx = x0 - 6;
    }
    u32 sub_c = b->sub_c;
    if (b->pattern[0] && !b->right[0]) {
        ui_text(rx, ty_s, UI_S, sub_c, OPT_RIGHTX, b->pattern);
        rx -= ui_text_w(UI_S, b->pattern) + 8;
    }
    /* left: chips, title, track, sub */
    int x = 8;
    for (u32 k = 0; k < 3 && b->chips[k]; k++, x += 9)
        ui_rect(b->chips[k], x, 7, x + 7, 15, 2);
    if (b->chips[0])
        x += 3;
    char buf[48];
    int room = rx - x - 8;
    if (ui_text_w(UI_M, b->title) > room) { /* a long menu path: cut from the left */
        const char *t = b->title;
        while (*t && ui_text_w(UI_M, t) + ui_text_w(UI_M, "..") > room)
            t++;
        buf[0] = buf[1] = '.';
        cfw_put_strn(buf + 2, t, sizeof buf - 2);
    } else {
        cfw_put_strn(buf, b->title, sizeof buf);
    }
    ui_text(x, ty_m, UI_M, b->title_c, 0, buf);
    x += ui_text_w(UI_M, buf) + 7;
    if (b->track[0] && x + 30 < rx) {
        ui_fit(buf, sizeof buf, b->track, UI_S, rx - x - 6);
        ui_text(x, ty_s, UI_S, b->track_c, 0, buf);
        x += ui_text_w(UI_S, buf) + 7;
    }
    /* the steps / tracks text right-aligned, only where the sub leaves room (it gives way first) */
    int sub_w = b->sub[0] ? ui_text_w(UI_S, b->sub) : 0;
    if (b->right[0]) {
        int rw = ui_text_w(UI_S, b->right);
        if (x + sub_w + rw + 16 < rx) { /* the sub (samples) keeps its full width; the steps list gives way */
            ui_text(rx, ty_s, UI_S, sub_c, OPT_RIGHTX, b->right);
            rx -= rw + 8;
        }
    }
    if (b->sub[0] && x + 20 < rx) {
        ui_fit(buf, sizeof buf, b->sub, UI_S, rx - x - 6);
        ui_text(x, ty_s, UI_S, sub_c, 0, buf);
    }
}

static void draw_key(u32 k)
{
    void *ui = ch()->ui, *tile = uiw(ui, UIM_KEY_TILE + 4 * k), *tw = uiw(ui, UIM_KEY_TEXT + 4 * k);
    if (!tile)
        return;
    const u32 *cs = PTR(tile, WG_COLORS);
    u32 txt = 0, fill = 0xffffff, bar = 0;
    if (cfw_ptr_ok(cs))
        txt = cs[0], fill = cs[1], bar = cs[3];
    if (((fill >> 16) & 255) > 200 && ((fill >> 8) & 255) > 150 && (fill & 255) < 100)
        fill = UI_AMBER; /* stock's yellow "on" (Perform): the kit's amber (the plain key stays white, as stock) */
    int x = AT(tile, W_X, s32), y = AT(tile, W_Y, s32), w = AT(tile, W_W, s32);
    if (y < UI_KEYS_Y)
        y = UI_KEYS_Y + 1;
    ui_rect(fill, x, y + 1, x + w, 246, 4);
    /* stock's progress fill, 1..w px (Play while playing: the playhead in the pattern), to the 1/16 px when its
     * fraction is known (ext_key_fill): whole pixels, then the edge column blended by the rest */
    u32 f = key_fill16(k, U32(tile, W_FILL_W));
    if ((U32(tile, WG_FLAGS) & WG_FILL) && f && f >> 4 <= (u32)w) {
        int e = x + (int)(f >> 4);
        ui_clip(x, y + 1, e, 240);
        ui_rect(bar, x, y + 1, x + w, 246, 4);
        ui_unclip();
        if (f & 15) {
            ui_clip(e, y + 1, e + 1, 240);
            ui_rect(ui_mix(fill, bar, (f & 15) * 16), x, y + 1, x + w, 246, 4);
            ui_unclip();
        }
    }
    if (tw && (U32(tw, WG_FLAGS) & WG_VISIBLE))
        ui_text(x + w / 2, y + 1 + (240 - y - 1 - (int)ui_font_h(UI_M)) / 2, UI_M, txt, OPT_CENTERX,
                ch()->key_label[k] ? ch()->key_label[k] : cfw_wtext(tw));
}

/* the vtable copies widgets point at and, per display slot, what it drew last: one heap block per boot (the RT's
 * fixed RAM window is too small for them) */
struct skip_rec {
    void *w;
    u32 h;
};
struct cls_silent {             /* another widget class (bars, lists): its vtable and a copy that draws nothing */
    u32 addr, silent[VT_WORDS];
};
#define DVT_WORDS 24    /* the display manager's vtable: +0x00 .. +0x40 used, a few words spare */
#define FRAME_MS 33     /* FreePlay's own frame when stock draws none (stock: 34 ms while playing) */
#define WAIT_MS 40      /* a panel waits at most this long for stock's frame */
#define SILENT_CLASSES 12 /* other widget classes silenced, each its own vtable copy: stock's 13 widget types (Play+
                           * FUN_600aafa4) less the text class (4 left the Settings > Firmware > Update list drawing
                           * over the screensaver: hardware 2026-12-17) */
struct chrome_heap {
    u32 own[VT_WORDS], silent[VT_WORDS], skip[VT_WORDS]; /* the text class vtable (stock's: stock_vt_addr): FreePlay-drawn, silent, skipping */
    struct skip_rec rec[DISP_SLOTS];
    struct cls_silent cls[SILENT_CLASSES];
    u32 dvt[DVT_WORDS]; /* the display manager's vtable with refresh wrapped (frame sync) */
    u32 want[2];        /* panels waiting for the next frame (bit per slot) */
    u32 owed[2];        /* hidden widgets whose refresh was left out (sync_refresh): refreshed once shown */
    u16 fill16[3];      /* the soft keys' progress fill in 1/16 px (ext_key_fill), 0 = none seen */
    u32 keys_ms, keys_poll, keys_frame; /* the soft keys' last update (ext_keys_due): ms, last poll, REG_FRAMES */
    u32 want_ms, stock_ms, ours_ms, stock_refresh, stock_destroy, stock_show, stock_commit;
    u32 pass_ms, free_ms;  /* the last pass's end (cfw_catch_up); the last pass with no frame due (sync_tick) */
    u8 in_flush, late; /* late: a commit came while a frame was held (sync_commit) */
    struct saver { /* the screensaver (below) */
        void *w, *st;     /* its widget; its styles' state (saver.c), made the first time it comes up */
        s32 slot;
        u32 ms, poll, frame; /* its last frame: fw_millis, the last REG_FRAMES poll, REG_FRAMES after the frame */
        u32 vt[VT_WORDS]; /* the panel vtable, render = saver_render */
        u32 covered[2]; /* the slots it silenced (bit per slot): only those come back */
    } sv;
};

/* Stock's soft-key fill setter (Play+ FUN_600d928c: key k's colours, shown, refreshed, its fill p x 104 px), from its
 * one caller, the keys' update (FUN_600d93ac; Play: the pattern position with stock's own estimate between steps), via
 * hooks.c cfw_key_fill: p kept to the 1/16 px for draw_key. Stock's whole pixels moved the Play key's fill in uneven
 * 1 - 3 px steps (hardware 2026-12-12: "jittery"). */
void ext_key_fill(float p, u32 k)
{
    struct chrome_heap *hb = ch()->h;
    if (hb && k < 3)
        hb->fill16[k] = (u16)(p <= 0 ? 0 : p >= 1 ? 104 * 16 : p * (104 * 16));
}

/* Stock's soft-key update (Play+ FUN_600d93ac: the keys' colours and fills, every 34 ms on its own clock) in step with
 * the display instead (hooks.c cfw_keys_update): due on every second frame (REG_FRAMES, polled once a ms from 29 ms on),
 * so the Play key's fill moves the same at each frame. On its own clock one frame in ten came a vsync late (vdev
 * 2026-12-13). */
#define KEYS_MS 33u
int ext_keys_due(void *keys)
{
    struct chrome_heap *hb = ch()->h;
    u32 now = fw_millis, f;
    if (!hb)
        return 1;
    if (now - hb->keys_ms < KEYS_MS - 4 || now == hb->keys_poll)
        return 0;
    hb->keys_poll = now;
    if ((f = fw_eve_rd32(REG_FRAMES)) - hb->keys_frame < 2 && now - hb->keys_ms < KEYS_MS + 8)
        return 0;
    hb->keys_frame = f, hb->keys_ms = now;
    U32(keys, 0x14) -= 0x22; /* (its last run 34 ms further back: it runs now) */
    return 1;
}

/* key k's fill in 1/16 px from stock's whole pixels p: its fraction while it matches (another writer: p as is) */
static u32 key_fill16(u32 k, u32 p)
{
    struct chrome_heap *hb = ch()->h;
    return hb && hb->fill16[k] >> 4 == p ? hb->fill16[k] : p << 4;
}

/* ---- the replaced vtable slots ------------------------------------------------------------------------------ */
typedef int (*render_fn)(void *w);
typedef int (*cache_fn)(void *w, u32 dst);
typedef int (*append_fn)(void *w, u32 a, u32 b, u32 c);

/* ---- the toast (canvas step 20): a slim dark pill above the soft keys, a stripe and icon for its kind (green
 * done, white undo / redo, red error); with the progress bar up, a dark card around stock's bar ---------------- */
static void draw_toast(void *w)
{
    void *ui = ch()->ui, *bar = uiw(ui, UI_TOAST + TOAST_BAR);
    /* the text widget's text: stock sets it for every toast and for the power-off countdown ("Shutting down",
     * FUN_600d98b0), which leaves the message buffer (+0x19) holding the toast before it */
    const char *msg = cfw_wtext(uiw(ui, UI_TOAST + TOAST_TEXT));
    char m[34];
    cfw_put_strn(m, msg, sizeof m);
    if (bar && (U32(bar, WG_FLAGS) & WG_VISIBLE)) { /* progress (power-off countdown, exports): a card, the bar drawn here from
                                            * stock's value (0..1000 at +0x18; stock's own bar is kept silent) */
        u32 val = U32(bar, W_BAR_VALUE);
        val = val > 1000 ? 1000 : val;
        U32(w, W_X) = 46, U32(w, W_Y) = 96, U32(w, W_W) = 228, U32(w, W_H) = 50;
        ui_popup(46, 96, 274, 146, 6);
        ui_text(58, 104, UI_S, UI_TEXT, 0, m);
        char pc[8];
        ui_put_s(ui_put_u(pc, val / 10), "%");
        ui_text(262, 104, UI_S, UI_BLUE, OPT_RIGHTX, pc);
        ui_rect(0x26262c, 58, 126, 262, 132, 2);
        if (val)
            ui_rect(UI_BLUE, 58, 126, 58 + (int)(val * 204u / 1000u), 132, 2);
        return;
    }
    int err = ui_has_any(m, "rror\0ailed\0not \0Not \0No \0full\0an't\0"), undo = ui_has_any(m, "Undo\0Redo\0");
    u32 c = err ? UI_RED : undo ? UI_LIGHT : UI_GREEN;
    /* low on the screen, just above the soft keys (user, 2026-11-21: not in the middle; no border around it) */
    int tw = ui_text_w(UI_S, m), wd = tw + 44, h = 28, y0 = UI_KEYS_Y - 6 - h;
    wd = wd < 150 ? 150 : wd > 300 ? 300 : wd;
    int x0 = 160 - wd / 2, x1 = x0 + wd;
    U32(w, W_X) = (u32)x0, U32(w, W_Y) = (u32)y0, U32(w, W_W) = (u32)wd, U32(w, W_H) = (u32)h;
    ui_rect(0x1c1c22, x0, y0, x1, y0 + h, 5);
    ui_rect(c, x0, y0, x0 + 10, y0 + h, 5); /* the stripe, the pill's rounded corners (the mockup clips it) */
    ui_rect(0x1c1c22, x0 + 4, y0, x0 + 10, y0 + h, 0);
    int ix = x0 + 12, iy = y0 + h / 2;
    if (err) { /* ! */
        ui_line(c, ix + 4, iy - 6, ix + 4, iy + 1, 20);
        ui_line(c, ix + 4, iy + 5, ix + 4, iy + 6, 20);
    } else if (undo) { /* a turning arrow, simplified: <- */
        ui_line(c, ix, iy, ix + 9, iy, 20);
        ui_line(c, ix, iy, ix + 4, iy - 4, 20);
        ui_line(c, ix, iy, ix + 4, iy + 4, 20);
    } else { /* tick */
        ui_line(c, ix, iy, ix + 3, iy + 4, 22);
        ui_line(c, ix + 3, iy + 4, ix + 9, iy - 4, 22);
    }
    ui_text(ix + 16, y0 + (h - (int)ui_font_h(UI_S)) / 2, UI_S, UI_TEXT, 0, m);
}

static int own_render(void *w)
{
    struct cfw_chrome *c = ch();
    c->skip = 0;
    if (c->h->sv.w) { /* the screensaver is up: nothing */
        ui_begin(UI_NO_BG);
        ui_end();
        return 0;
    }
    u32 r = role(w);
    if (r == CH_TOAST || r == CH_LKEY) {
        ui_begin(UI_NO_BG);
        if (r == CH_TOAST) {
            draw_toast(w);
        } else if (cfw_ram.view.wmode == WMODE_KB && cfw_view_alive(&cfw_ram.view)) {
            /* the name keyboard draws its own tiles (CONFIRM / CAPS, browser.c): stock's would sit on top of them */
        } else { /* the kit's left-key tile, its label the stock text widget inside it (silenced) */
            int y0 = (int)U32(w, W_Y), y1 = y0 + (int)U32(w, W_H);
            const char *lab = "";
            void **tab = ui_tab();
            for (u32 i = 0; tab && i < DISP_SLOTS; i++)
                if (tab[i] && lkey_text(tab[i]) && (U32(tab[i], WG_FLAGS) & WG_VISIBLE) && (int)U32(tab[i], W_Y) > y0 &&
                    (int)U32(tab[i], W_Y) < y1)
                    lab = cfw_wtext(tab[i]);
            ui_rect(UI_CELL, -4, y0 + 2, UI_LKEY_W, y1 - 2, 3);
            ui_vtext(UI_LKEY_W / 2, y0 + 2, y1 - 2, UI_S, UI_TEXT, lab);
        }
        ui_end();
        return 0;
    }
    if (r == CH_NONE)
        return 0;
    struct bar_view b; /* (a bar: what it shows, hashed, then drawn) */
    u32 h = r <= CH_BAR_B ? bar_hash(r, &b) : key_hash(r - CH_KEY0); /* (CH_KEY0 .. +2 left) */
    if (h == c->drawn[r] && ui_chip_ok()) { /* same picture, the chip still has it: nothing to do */
        c->skip = w;
        return 0;
    }
    ui_begin(UI_NO_BG);
    if (r <= CH_BAR_B)
        draw_bar(&b);
    else
        draw_key(r - CH_KEY0);
    ui_end();
    c->drawn[r] = h;
    return 0;
}

static int own_cache(void *w, u32 dst)
{
    struct cfw_chrome *c = ch();
    if (c->skip == w) {
        c->skip = 0;
        return 0;
    }
    return ((cache_fn)((const u32 *)c->stock_vt_addr)[2])(w, dst);
}

static int silent_render(void *w)
{
    (void)w;
    return 0;
}

static int silent_cache(void *w, u32 dst)
{
    (void)dst;
    U32(w, 8) = 0; /* nothing to append */
    return 0;
}

static int silent_append(void *w, u32 a, u32 b, u32 c)
{
    (void)w, (void)a, (void)b, (void)c;
    return 0;
}

/* d: a copy of class vtable vt that draws nothing */
static void make_silent(u32 *d, const u32 *vt)
{
    for (u32 j = 0; j < VT_WORDS; j++)
        d[j] = vt[j];
    d[0] = (u32)silent_render;
    d[1] = (u32)silent_append;
    d[2] = (u32)silent_cache;
}

/* ---- every other stock text widget: skip the redraw when nothing changed ---------------------------------------
 * Stock re-renders every widget on any change. The text class's render reads only the widget's own fields (flags,
 * font, text, type, box, colours: +0x0c..+0x3f), the text it points to and its colour set, so a hash of those says
 * whether the picture would be the same; then the render and the cache copy are skipped and the slot's display list,
 * still in RAM_G, is appended as before. Kept per display slot with the widget's address, so a new widget in the
 * slot is always drawn. Without our fonts on the chip (the check that RAM_G survived) nothing is skipped. */

static u32 widget_hash(void *w)
{
    u32 h = ui_fnv(FNV_BASIS, (char *)w + WG_FLAGS, 0x40 - WG_FLAGS);
    const char *t = PTR(w, W_TEXT);
    if (cfw_ptr_ok(t))
        h = ui_fnv(h, t, slen(t) < 96 ? slen(t) : 96);
    const u32 *cs = PTR(w, WG_COLORS);
    if (cfw_ptr_ok(cs))
        h = ui_fnv(h, cs, 16);
    return h | 1;
}

static int skip_render(void *w)
{
    struct cfw_chrome *c = ch();
    if (!c->h)
        return 0; /* (cannot happen: this render is reached through c->h's own vtable copy) */
    struct skip_rec *r = c->h->rec;
    void **tab = ui_tab();
    int slot = -1;
    for (int i = 0; tab && i < DISP_SLOTS; i++)
        if (tab[i] == w) {
            slot = i;
            break;
        }
    c->skip = 0;
    if (slot >= 0) {
        u32 h = widget_hash(w);
        if (r[slot].w == w && r[slot].h == h && ui_chip_ok()) {
            c->skip = w;
            return 0;
        }
        r[slot].w = w;
        r[slot].h = h;
    }
    return ((render_fn)((const u32 *)c->stock_vt_addr)[0])(w);
}

/* ---- install and watch (main loop, from hooks.c's) ---------------------------------------------------- */
/* a widget with the stock vtable gets our copy (stock: the text class, c->stock_vt_addr, passed in: this runs for
 * every slot on every pass) */
static void take(void *w, const u32 *vt, u32 stock)
{
    if (w && *(u32 *)w == stock)
        *(const u32 **)w = vt;
}

static void refresh_if(void *disp, u32 slot, u32 r)
{
    void *w = cfw_slot_w(disp, slot);
    struct bar_view b;
    if (w && (U32(w, WG_FLAGS) & WG_VISIBLE) && /* a hidden bar (the other header set) waits, not even hashed */
        (r <= CH_BAR_B ? bar_hash(r, &b) : key_hash(r - CH_KEY0)) != ch()->drawn[r])
        VFN(disp, DISP_REFRESH, void, u32)(disp, slot);
}

/* a silent vtable copy's own class vtable (the text class: the skipping one), 0 = vt is not one of ours */
static u32 unsilent(const struct chrome_heap *hb, u32 vt)
{
    if (vt == (u32)hb->silent) /* the text class: stock's (this pass gives it its copy: own, silent or skip) */
        return ch()->stock_vt_addr;
    for (u32 i = 0; i < SILENT_CLASSES; i++)
        if (hb->cls[i].addr && vt == (u32)hb->cls[i].silent)
            return hb->cls[i].addr;
    return 0;
}

/* ---- stock widgets under a FreePlay panel: draw nothing while covered ---------------------------------------
 * Hiding them doesn't stick (stock shows them again on its next update, one frame flashes before the panel hides them
 * again). While a panel covers them they get a vtable copy of their class that draws nothing; when it goes, their own
 * again and one redraw. Covered: the knob page's six widgets under the knob-page / Start-End panels, the menu's item
 * list under the LFO / Slicer panels. */
static void cover(void *disp, u32 slot, int on)
{
    struct chrome_heap *hb = ch()->h;
    void *w = cfw_slot_w(disp, slot);
    if (!w || !hb)
        return;
    u32 vt = *(u32 *)w;
    if (on) {
        if (vt == (u32)hb->silent)
            return;
        if (vt == ch()->stock_vt_addr || vt == (u32)hb->skip) {
            *(u32 *)w = (u32)hb->silent;
            return;
        }
        if (!CFW_IS_CODE(vt))
            return; /* already one of our copies, or not a widget */
        for (u32 i = 0; i < SILENT_CLASSES; i++) {
            struct cls_silent *k = &hb->cls[i];
            if (!k->addr) { /* a class not seen yet: its silent copy */
                k->addr = vt;
                make_silent(k->silent, (const u32 *)vt);
            }
            if (k->addr == vt) {
                *(u32 *)w = (u32)k->silent;
                return;
            }
        }
        return;
    }
    u32 back = unsilent(hb, vt);
    if (!back)
        return;
    *(u32 *)w = back;
    if (slot < DISP_SLOTS)
        hb->rec[slot].w = 0; /* its cache was emptied: draw it for real */
    VFN(disp, DISP_REFRESH, void, u32)(disp, slot);
}

static void cover_all(void *ui, void *disp)
{
    struct cfw_view *v = &cfw_ram.view;
    int alive = cfw_view_alive(v);
    int page = alive && v->wmode == WMODE_PAGE;
    int menu = alive && v->wmode == WMODE_LFO;
    static const u8 scr_off[3] = {UI_PARAM_SCREEN, UI_PARAM_SCREEN2, UI_FILL_SCREEN};
    for (u32 s = 0; s < 3; s++) {
        void *pscr = PTR(ui, scr_off[s]);
        if (!cfw_ptr_ok(pscr) || PTR(pscr, SCR_DISP) != disp || (s == 2 && page && !cfw_fill_screen(ui)))
            continue; /* (another board's screen there: only uncovered, which touches only our silent copies) */
        for (u32 k = 0; k < 6; k++)
            cover(disp, U32(pscr, PSCR_SLOTS + 4 * k), page);
    }
    void *mscr = PTR(ui, UI_MENU_SCREEN);
    if (cfw_ptr_ok(mscr) && PTR(mscr, SCR_DISP) == disp)
        cover(disp, U32(mscr, SCR_LIST_SLOT), menu);
}

/* ---- frame sync ----------------------------------------------------------------------------------------------
 * Every refresh the display manager runs costs a frame (render, cache, compose, swap). While playing, stock refreshes
 * widgets every 34 ms; a FreePlay panel animating on its own clock made a second frame between them, so the
 * playhead / LFO moved in uneven steps (hardware, 2026-11-19: "stuttery"). Now an animating panel asks for a frame
 * (ui_anim) and is queued together with stock's next refresh: one frame, evenly spaced. When stock draws nothing it
 * gets its own frame every FRAME_MS, and it never waits longer than WAIT_MS. */
typedef void (*refresh_fn)(void *disp, u32 slot);
#define WANTED(hb) ((hb)->want[0] | (hb)->want[1])

static void flush_want(void *disp, struct chrome_heap *hb)
{
    refresh_fn f = (refresh_fn)hb->stock_refresh;
    u32 w[2] = {hb->want[0], hb->want[1]};
    void **tab = PTR(disp, DISP_TABLE);
    hb->want[0] = hb->want[1] = 0;
    hb->ours_ms = fw_millis;
    hb->in_flush = 1;
    /* only slots that still hold a widget: a refresh queued for an empty slot stalls the display manager's queue for
     * good (RE_NOTES: the screen froze, hardware 2026-11-20: Start / End opened after a track select) */
    for (u32 i = 0; i < DISP_SLOTS; i++)
        if (((w[i >> 5] >> (i & 31)) & 1) && cfw_ptr_ok(tab) && tab[i])
            f(disp, i);
    hb->in_flush = 0;
}

/* the heap block the display manager's vtable copy lives in (an older boot's block stays valid: never freed) */
static struct chrome_heap *heap_of(void *disp) { return (struct chrome_heap *)(*(u32 *)disp - __builtin_offsetof(struct chrome_heap, dvt)); }

/* a widget destroyed: its pending frame goes with it */
static void sync_destroy(void *disp, u32 slot)
{
    struct chrome_heap *hb = heap_of(disp);
    if (slot < DISP_SLOTS)
        hb->want[slot >> 5] &= ~(1u << (slot & 31)), hb->owed[slot >> 5] &= ~(1u << (slot & 31));
    ((refresh_fn)hb->stock_destroy)(disp, slot);
}

/* A refresh that would change nothing on screen is left out: the widget silent (under a FreePlay panel) with its cache
 * already empty, or hidden while a frame is coming anyway (the display manager's queue not empty; the compose skips
 * hidden widgets): that one is owed, refreshed when the widget is shown again (sync_show, sync_tick). Stock queues
 * every widget of a page on each knob click (a parameter page: 17, 13 of them hidden or silent), each a display
 * manager step of ~1.5 ms: a knob sweep held every frame back, the playheads stood still up to 0.86 s (vdev,
 * 2026-12-12; hardware: "jittery"). */
static int sync_skip(struct chrome_heap *hb, void *disp, u32 slot)
{
    void *w = cfw_slot_w(disp, slot);
    if (!w)
        return 0;
    if (unsilent(hb, *(u32 *)w))
        return !U32(w, 8); /* (its cached display-list size: silent_cache empties it) */
    if (U32(w, WG_FLAGS) & WG_VISIBLE || U32(disp, DISP_QHEAD) == U32(disp, DISP_QTAIL))
        return 0;
    hb->owed[slot >> 5] |= 1u << (slot & 31);
    return 1;
}

/* the owed refresh of a widget shown again (stock's show only sets its flag) */
static void sync_owed(void *disp, struct chrome_heap *hb, u32 slot)
{
    u32 *o = &hb->owed[slot >> 5], bit = 1u << (slot & 31);
    void *w = *o & bit ? cfw_slot_w(disp, slot) : 0;
    if (w && U32(w, WG_FLAGS) & WG_VISIBLE) {
        *o &= ~bit;
        VFN(disp, DISP_REFRESH, void, u32)(disp, slot);
    }
}

static void sync_show(void *disp, u32 slot)
{
    struct chrome_heap *hb = heap_of(disp);
    ((refresh_fn)hb->stock_show)(disp, slot);
    if (slot < DISP_SLOTS)
        sync_owed(disp, hb, slot);
}

/* A commit holds the frame until the queue reaches its head as it is now. Stock moves that mark on every commit, also
 * while an earlier one waits: with little time left for the main loop (a busy pattern, USB audio, a slow card) the next
 * commit, 34 ms on, always came first, and no frame was drawn until Stop (stock too; r/Polyend videos, 2026-12-25).
 * So it moves as stock's for the first 50 ms (a page change's own commits make one frame), then stays put until its frame
 * is out; what came since is committed right after it (sync_tick). */
#define FRAME_DUE(disp) (U8(disp, DISP_HOLD) || U8(disp, DISP_STATE) == 2) /* held, or ready to be composed */
static void sync_commit(void *disp)
{
    struct chrome_heap *hb = heap_of(disp);
    if (FRAME_DUE(disp) && fw_millis - hb->free_ms >= 50)
        hb->late = 1;
    else
        ((void (*)(void *))hb->stock_commit)(disp);
}

static void sync_refresh(void *disp, u32 slot)
{
    struct chrome_heap *hb = heap_of(disp);
#ifdef CFW_SELFTEST
    cfw_stest_alive(); /* (the self test: alive through stock's long operations, which refresh their progress) */
#endif
    void *ui = ch()->ui;
    /* the toast's bar (silent): its card redrawn instead, from the new value (hardware 2026-12-04: stock refreshes only
     * the bar while it works, so the card stayed at "0%" through a minute's project load) */
    if (ui && slot == U32(ui, UI_TOAST + TOAST_BAR))
        slot = U32(ui, UI_TOAST + TOAST_BOX);
    if (slot < DISP_SLOTS && sync_skip(hb, disp, slot))
        return;
    if (slot < DISP_SLOTS)
        hb->owed[slot >> 5] &= ~(1u << (slot & 31));
#ifdef CFW_MEASURE
    u32 t = MEAS_CYC();
    ((refresh_fn)hb->stock_refresh)(disp, slot);
    cfw_meas_show(MEAS_CYC() - t);
#else
    ((refresh_fn)hb->stock_refresh)(disp, slot);
#endif
    if (hb->in_flush || hb != ch()->h)
        return;
    hb->stock_ms = fw_millis;
    if (slot < DISP_SLOTS)
        hb->want[slot >> 5] &= ~(1u << (slot & 31));
    if (WANTED(hb))
        flush_want(disp, hb);
}

/* the slot marked as wanting a frame: its chrome heap, or 0 when nothing is to be done (no widget there (any more):
 * nothing to draw, and a queued empty slot would stall the display) or the frame was made at once (a display manager
 * not wrapped yet: refreshed directly) */
static struct chrome_heap *want_slot(void *disp, u32 slot)
{
    struct chrome_heap *hb = ch()->h;
    void **tab = cfw_ptr_ok(disp) ? PTR(disp, DISP_TABLE) : 0;
    if (slot >= DISP_SLOTS || !cfw_ptr_ok(tab) || !tab[slot])
        return 0;
    if (!hb || *(u32 *)disp != (u32)hb->dvt) {
        VFN(disp, DISP_REFRESH, void, u32)(disp, slot);
        return 0;
    }
    if (!WANTED(hb))
        hb->want_ms = fw_millis;
    hb->want[slot >> 5] |= 1u << (slot & 31);
    return hb;
}

void ui_anim(void *disp, u32 slot)
{
    struct chrome_heap *hb = want_slot(disp, slot);
    u32 now = fw_millis;
    if (hb && now - hb->stock_ms > WAIT_MS && now - hb->ours_ms >= FRAME_MS) /* stock is drawing nothing: our own frame */
        flush_want(disp, hb);
}

/* the playhead layer (pages.c): its frames between stock's, in step with them */
u32 ui_anim_ms(void) { struct chrome_heap *hb = ch()->h; return hb ? hb->ours_ms : 0; }  /* the last frame FreePlay made or rode on */
void ui_anim_now(void *disp, u32 slot) /* a frame of our own at once (as ui_anim's, without the wait) */
{
    struct chrome_heap *hb = want_slot(disp, slot);
    if (hb)
        flush_want(disp, hb);
}

static void sync_tick(void *disp)
{
    struct chrome_heap *hb = ch()->h;
    u32 vt = *(u32 *)disp;
    if (vt != (u32)hb->dvt) { /* a display manager with the stock vtable: wrap its refresh */
        if (!CFW_IS_CODE(vt))
            return;
        for (u32 i = 0; i < DVT_WORDS; i++)
            hb->dvt[i] = ((const u32 *)vt)[i];
        hb->stock_refresh = hb->dvt[DISP_REFRESH / 4];
        hb->dvt[DISP_REFRESH / 4] = (u32)sync_refresh;
        hb->stock_destroy = hb->dvt[DISP_DESTROY / 4];
        hb->dvt[DISP_DESTROY / 4] = (u32)sync_destroy;
        hb->stock_show = hb->dvt[DISP_SHOW / 4];
        hb->dvt[DISP_SHOW / 4] = (u32)sync_show;
        hb->stock_commit = hb->dvt[DISP_COMMIT / 4];
        hb->dvt[DISP_COMMIT / 4] = (u32)sync_commit;
        hb->late = 0;
        hb->want[0] = hb->want[1] = hb->owed[0] = hb->owed[1] = 0;
        *(u32 *)disp = (u32)hb->dvt;
        return;
    }
    if (!FRAME_DUE(disp)) {
        hb->free_ms = fw_millis;
        if (hb->late) /* the held frame is out */
            hb->late = 0, ((void (*)(void *))hb->stock_commit)(disp);
    }
    for (u32 k = 0; k < 2; k++) /* shown another way (a widget's setFlags): the owed slots only (one stays owed while
                                 * its widget is hidden: a scan of every slot was a tenth of each idle pass) */
        for (u32 m = hb->owed[k]; m; m &= m - 1)
            sync_owed(disp, hb, 32 * k + (u32)__builtin_ctz(m));
    u32 now = fw_millis;
    if (WANTED(hb) && now - hb->want_ms >= WAIT_MS && now - hb->ours_ms >= FRAME_MS)
        flush_want(disp, hb);
}

/* The end of a pass that took 1 ms or more (~0.3 ms while playing, as a rule). The display manager does one step a pass
 * and a frame takes dozens; the scanner reads one knob or key a pass, 29 for all of them: with a busy pattern, USB audio
 * or a slow card the screen stood still and the keys missed presses. So the scanner's next read here (stock's own, 1 ms
 * between two; its events come in as at the start of the next pass), from 3 ms on a few rounds of both,
 * 10 ms of them at most (MIDI, USB and the card wait for the next pass), and none after an event (the next pass covers
 * the widgets of stock's it may have shown before a frame is made). */
extern void fw_disp_step(void *disp);
extern void fw_in_scan(void *scanner);
#ifdef USB_AUDIO_K66
#define SCANNER -0xb84 /* from the display manager, both in the hardware object */
#else
#define SCANNER 0x3b4
#endif
void cfw_catch_up(void)
{
    struct chrome_heap *hb = ch()->h;
    if (!hb)
        return;
    u32 t0 = fw_millis, ms = t0 - hb->pass_ms, in = cfw_ram.screen.last_input;
    for (u32 k = ms >= 3 ? 8 : !!ms; k && fw_millis - t0 < 10 && in == cfw_ram.screen.last_input; k--) {
        void *disp = disp_of(ch()->ui); /* (again: an event may change it) */
        if (!cfw_ptr_ok(disp))
            break;
        if (ms >= 3 && FRAME_DUE(disp))
            fw_disp_step(disp);
        fw_in_scan((char *)disp + SCANNER);
    }
    hb->pass_ms = fw_millis;
}

/* ---- the screensaver (saver.c: its styles and the rules): after Settings > Screensaver After without input while
 * stopped (hooks.c holds the idle clock while playing), one full-screen widget of its own, every other widget silent
 * (stock ones covered, FreePlay's draw nothing) while it is up; a frame per display frame (REG_FRAMES, ~60 Hz). Any
 * input takes it down: keys, knobs, the encoder and pads are eaten (hooks.c). */
#define SAVER_FRAME_MS 16u
static const u16 saver_wait_k[5] = {59, 117, 293, 586, 1758}; /* 1 / 2 / 5 / 10 / 30 min, x 1024 ms (no 120000 literal:
                                                               * verify.py reads it as an address) */

static int saver_render(void *w)
{
    (void)w;
    ui_begin(UI_BG);
    cfw_saver_draw(ch()->h->sv.st);
    ui_end();
    return 0;
}

/* every pass: 1 while the saver is up (the rest of the chrome tick waits) */
static int saver_tick(struct cfw_chrome *c, void *disp)
{
    struct chrome_heap *hb = c->h;
    struct saver *sv = &hb->sv;
    struct cfw_screen *sc = &cfw_ram.screen;
    u32 now = fw_millis;
    void **tab = PTR(disp, DISP_TABLE);
    int idle = sc->magic == SCREEN_MAGIC && sc->saver - 1u < 3u &&
               (now - sc->last_input) >> 10 >= saver_wait_k[sc->saver_wait < 5 ? sc->saver_wait : 1];
    if (sv->w && (!idle || tab[sv->slot] != sv->w)) { /* woken (or the widget gone): everything back */
        if (tab[sv->slot] == sv->w) {
            VFN(disp, DISP_FLUSH, void)(disp);
            VFN(disp, DISP_DESTROY, void, u32)(disp, (u32)sv->slot);
        }
        sv->w = 0;
        sc->kt_dropped &= ~SAVER_ON;
        for (u32 i = 0; i < DISP_SLOTS; i++)
            if (tab[i]) {
                if (sv->covered[i >> 5] >> (i & 31) & 1)
                    cover(disp, i, 0);
                if (U32(tab[i], WG_FLAGS) & WG_VISIBLE)
                    VFN(disp, DISP_REFRESH, void, u32)(disp, i);
            }
        sv->covered[0] = sv->covered[1] = 0;
        cfw_zero(c->drawn, sizeof c->drawn);
        return 0;
    }
    if (!idle)
        return 0;
    if (!sv->st && (sv->st = cfw_state_new(cfw_saver_size())) != 0)
        cfw_zero(sv->st, cfw_saver_size()); /* (style 0 until started: the K66's module may load after it came up) */
    if (!sv->st)
        return 0;
    if (!sv->w) { /* up: its own full-screen widget */
        u32 desc[9]; /* {text, value, data, flags, colors, x, y, w, h} */
        cfw_zero(desc, 7 * sizeof desc[0]);
        desc[7] = 320;
        desc[8] = 240;
        s32 slot = VFN(disp, DISP_CREATE, s32, u32, u32 *)(disp, WIDGET_TYPE_RECT, desc);
        if (slot < 0 || slot >= DISP_SLOTS || !tab[slot])
            return 0;
        for (u32 i = 0; i < VT_WORDS; i++)
            sv->vt[i] = (u32)cfw_wave_vt[i];
        sv->vt[0] = (u32)saver_render;
        *(u32 *)tab[slot] = (u32)sv->vt;
        sv->w = tab[slot];
        sv->slot = slot;
        sv->ms = now;
        cfw_saver_start(sv->st, c->app, sc->saver, now);
        sc->kt_dropped |= SAVER_ON;
        VFN(disp, DISP_SHOW, void, u32)(disp, (u32)slot);
        for (u32 i = 0; i < DISP_SLOTS; i++) /* FreePlay's own widgets (bar, keys, toast, panel): drawn empty once */
            if (tab[i] && (s32)i != slot && (*(u32 *)tab[i] == (u32)hb->own || *(const void **)tab[i] == (const void *)cfw_wave_vt))
                VFN(disp, DISP_REFRESH, void, u32)(disp, i);
    }
    for (u32 i = 0; i < DISP_SLOTS; i++) /* every other widget quiet (again each pass: stock may make new ones) */
        if (tab[i] && (s32)i != sv->slot && *(const void **)tab[i] != (const void *)cfw_wave_vt) {
            u32 was = *(u32 *)tab[i];
            cover(disp, i, 1);
            if (*(u32 *)tab[i] != was)
                sv->covered[i >> 5] |= 1u << (i & 31);
        }
    /* in step with the display's refresh: due once REG_FRAMES moved on from the last frame (one read a ms from 12 ms on) */
    if (now - sv->ms < SAVER_FRAME_MS - 4 || now == sv->poll)
        return 1;
    sv->poll = now;
    if (fw_eve_rd32(REG_FRAMES) == sv->frame && now - sv->ms < SAVER_FRAME_MS + 8)
        return 1;
    sv->ms = now;
    cfw_saver_frame(sv->st, now);
    ui_anim_now(disp, (u32)sv->slot);
    sv->frame = fw_eve_rd32(REG_FRAMES);
    return 1;
}

void cfw_chrome_tick(void *app)
{
    struct cfw_chrome *c = ch();
    void *ui = cfw_ptr_ok(app) ? PTR(app, APP_LISTENER + LISTENER_UI) : 0, *disp = disp_of(ui);
    if (!cfw_ptr_ok(disp))
        return;
    c->app = app;
    c->ui = ui;
    void *bar = uiw(ui, UIM_HDR_A_BAR);
    if (!bar)
        return;
    if (!c->stock_vt_addr) { /* the class vtable the chrome widgets share: its copies built once per boot (the boot
                              * wipes this state: cfw_boot_display) */
        const u32 *vt = *(const u32 **)bar;
        if (!CFW_IS_CODE((u32)vt))
            return;
        struct chrome_heap *hb = cfw_state_new(sizeof *hb); /* this boot's heap: the old block went with it */
        if (!hb)
            return;
        cfw_zero(hb, sizeof *hb);
        c->h = hb;
        c->stock_vt_addr = (u32)vt;
        for (u32 i = 0; i < VT_WORDS; i++)
            c->h->own[i] = c->h->skip[i] = vt[i];
        c->h->own[0] = (u32)own_render;
        c->h->own[2] = (u32)own_cache;
        make_silent(c->h->silent, vt);
        c->h->skip[0] = (u32)skip_render;
        c->h->skip[2] = (u32)own_cache; /* skips the copy after a skipped render, else the stock copy */

        cfw_zero(c->drawn, sizeof c->drawn);
    }
    if (saver_tick(c, disp)) {
        sync_tick(disp);
        return;
    }
    /* (again every pass: a widget the firmware made anew gets the stock vtable back. Every pass, so cheap: the
     * display table once, one compare per slot, no lookups through the UI manager) */
    void **tab = PTR(disp, DISP_TABLE);
    u32 stock = c->stock_vt_addr;
    const u32 *own = c->h->own, *sil = c->h->silent;
#define TW(off) (U32(ui, off) < DISP_SLOTS ? tab[U32(ui, off)] : 0)
    static const u8 tk[12] = {UIM_HDR_A_BAR / 4, UIM_HDR_B_BAR / 4, UIM_KEY_TILE / 4, UIM_KEY_TILE / 4 + 1, UIM_KEY_TILE / 4 + 2, /* ours */
                              UIM_HDR_A_TITLE / 4, UIM_HDR_A_RIGHT / 4, UIM_HDR_B_TITLE / 4, UIM_HDR_B_RIGHT / 4, /* silent */
                              UIM_KEY_TEXT / 4, UIM_KEY_TEXT / 4 + 1, UIM_KEY_TEXT / 4 + 2}; /* (word offsets: 0x100 is one) */
    for (u32 i = 0; i < 12; i++)
        take(TW(4u * tk[i]), i < 5 ? own : sil, stock);
    { /* the toast: FreePlay draws its box, its text widget silent (the skip copy may have it already) */
        void *tb = TW(UI_TOAST + TOAST_BOX), *tt = TW(UI_TOAST + TOAST_TEXT);
        if (tb && *(u32 *)tb == (u32)c->h->skip)
            *(u32 *)tb = stock;
        if (tt && *(u32 *)tt == (u32)c->h->skip)
            *(u32 *)tt = stock;
        if (tb != tt) {
            take(tb, own, stock);
            take(tt, sil, stock);
        }
        cover(disp, U32(ui, UI_TOAST + TOAST_BAR), 1); /* its bar: drawn by the card (draw_toast; sync_refresh) */
    }
#undef TW
    /* everything else of the text class (the chrome is no longer stock-vtabled, so this leaves it alone): stock
     * left-key tiles in the kit's look (their labels silent), the rest skip unchanged renders */
    for (u32 i = 0; i < DISP_SLOTS; i++) {
        u32 *w = tab[i];
        if (w && *w == stock)
            *w = (u32)(lkey_tile(w) ? own : lkey_text(w) ? sil : c->h->skip);
    }
    cover_all(ui, disp);
    sync_tick(disp);
    cfw_dialog_tick(ui); /* a stock question: its card (menu.c, sliceview.c) */
    /* what stock doesn't refresh (play state, tempo, project name): redraw when it changes */
    if (fw_millis - c->tick_ms < TICK_MS)
        return;
    c->tick_ms = fw_millis;
    refresh_if(disp, U32(ui, UIM_HDR_A_BAR), CH_BAR_A);
    refresh_if(disp, U32(ui, UIM_HDR_B_BAR), CH_BAR_B);
    for (u32 k = 0; k < 3; k++) /* a label FreePlay sets (key_label) is no stock refresh: redraw on change */
        refresh_if(disp, U32(ui, UIM_KEY_TILE + 4 * k), CH_KEY0 + k);
}
