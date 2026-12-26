/* The knob pages' panel: while the parameter screen shows a knob page (no menu open), a FreePlay panel replaces its
 * stock widgets and draws the page as a full view; the home overview (home.c) when no knob was touched. Stock keeps
 * the page itself: knobs, keys and values work as stock, the panel reads what the page shows (its title and value
 * texts, the raw values its bars hold) and adds a Shift layer on the two keys left of the screen.
 *
 * Every page-specific behaviour hangs on this one panel (one lifecycle, one input path, one draw), so the pages'
 * glue lives here and each feature's own work in its file: the Fill screen's scale fills (fill.c), the Chance page's
 * conditions (chance.c), a MIDI track's Repeat page (midifx.c), the synth editor (synthed.c), the Slicer (slicer.c),
 * the pattern view's colours (here and colors.c).
 *   - the output meter: the audio DMA buffer's peak, from the main loop
 *   - panel lifecycle (cfw_pages_tick): which page is up, its titles and values, open / close, the panel's state
 *   - drawing helpers: rows, pictures, the v3 value boxes and LFO badges
 *   - presets and names (reverb / delay / limiter, drive type, scale, root), the FX page's editors
 *   - input (cfw_pages_input): pattern colours, the Fill screen's encoder, every key / knob / encoder the panel sees
 *   - the full views, one per page, and cfw_pages_render
 * Past the image end on the Play+ (ext), in freed flash on the Play RT, in the K66's appended block; reached only
 * after cfw_ext_ok(). */
#include "slice.h"
#include "dlw.h"
#include "ui.h"
#define V3_X0 (UI_LKEY_W + 4)
#define V3_Y0 28
#define V3_Y1 146
#define V3_X1 316
static int pat_mode(void *app)
{
    void *ctrl = (char *)app + APP_CTRL;
    return PTR(ctrl, CTRL_MODE) == PTR(ctrl, CTRL_PAT_MODE);
}

extern void fw_toast_show(void *toast, const char *msg);
extern void fw_in_encoder(void *l, u32 a, u32 b, u32 c);
extern void fw_in_track(void *l, u32 a, u32 b, u32 c);
extern void fw_in_button(void *l, u32 a, u32 b, u32 c);
extern void fw_in_pad(void *l, u32 a, u32 b, u32 c);
static void press(void *l, u32 id) /* a stock key pressed and let go */
{
    fw_in_button(l, id, IN_PRESS, 0);
    fw_in_button(l, id, IN_RELEASE, 0);
}

extern const volatile s16 fw_audio_out[]; /* audio DMA buffer (symbols.ld) */

#define PG_MAGIC 0x50414731u /* "PAG1" */
enum { OPEN_NONE, OPEN_LFO, OPEN_BROWSER };
enum { PG_NONE, PG_MASTER, PG_NOTE, PG_VOLUME, PG_FILTER, PG_TEMPO, PG_FX, PG_DRIVE, PG_ENV, PG_ROWS, PG_HOME, PG_SE, PG_SMPV, PG_SMPK, PG_PERF, PG_PAT, PG_SYNTH };

/* the preset / name tables (pk_*) */
enum { PK_NONE, PK_REVERB, PK_DELAY, PK_LIMITER, PK_SAT, PK_SCALE, PK_ROOT };
#define HIST 100
extern u32 fw_eve_rd32(u32 addr);
extern float fw_sinf(float);
#define SK_X0 (UI_LKEY_W + 10) /* the Sample / Folder view's waveform */
#define SK_X1 310
#define SK_Y0 34
#define SK_Y1 140
#define HEAD_MS 16   /* the playhead layer: a frame per display frame (60 Hz) while a voice moves */
#define TICK_MS 4    /* the panels' upkeep: 250 times a second is plenty, the loop runs thousands */
#define SHIFT_SHOW_MS 1000 /* after Shift + encoder the page itself shows this long, not the Shift layer */

struct pg {
    u32 magic;
    u8 page, active, hpos, slv; /* slv: the page shows the Slicer (the last tick's) */
    s16 lvl[2], hold[2]; /* meter, -10 x dB below full scale (0 .. -480) */
    u32 hold_ms[2], last_ms, drawn_ms, hist_ms;
    u32 key;
    s32 raw[2];          /* the stock bars' values */
    const char *title[2], *val[2];
    s16 thr;             /* limiter threshold, -10 x dB */
    u8 hist[2][HIST];    /* level history per channel, -dB x 2 (0 = full scale .. 96) */
    void *heap[PS_N];    /* other features' heap state (cfw_pages_slot): colors.c, mod.c, ccpreset.c, slicer.c, browser.c */
    void *app;
    u8 xsel;             /* the latched extra value (Shift + key): 0 none, 1 / 2 the top / bottom key's (x_turn) */
    u8 fxe, fxrow, fxon; /* FX page, Shift + key: the Reverb (1) / Delay (2) editor open, its row, the row being edited */
    u8 layer;            /* the Shift layer is what the page shows now */
    u8 env_x;            /* its playhead, for the redraw */
    u32 lim_ms;          /* Master: the limiter last seen working (LIMIT holds 1.5 s: no flashing) */
    u8 mod_on[2];        /* an LFO moves this row's parameter on the current track */
    u32 enc_ms;          /* last Shift + encoder turn: the page itself shows for a moment */
    u32 controls;        /* Settings > Controls row's value (settings.c keeps the saved copy) */
    u32 tc[2];             /* Settings > Track Colors (tcol.c) */
    u32 tick_ms;         /* the panels' last upkeep (cfw_tick_due) */
    void *home;          /* knob page v4's state (home.c), heap */
    u8 in_view, eat_back; /* a knob's view is open (until Back; 0 = the home overview); Back's hold / release are ours */
    u8 se_was;            /* the Start / End view was up at the last tick (entering it puts its cursor at Start) */
    u8 smpview;           /* the sample view is open (SAMPLE clicked on the home; until Back) */
    u8 sed, sed_slot, sed_page, sed_lit; /* the synth patch editor (synthed.c): open, synth, page, knob turned last */
    u8 sed_mx, sed_src;   /* its mod matrix is up (the MATRIX key), the source shown there */
    u32 sed_ms;           /* when that knob was turned / touched (its value in the header a while) */
    u8 open_scr;          /* open on the next tick, by stock's own keys: OPEN_LFO / OPEN_BROWSER */
    u8 trail;             /* the pool opened from a knob page: Back out of the menu again once the user leaves it */
    u8 trail_seen;        /* the screen it opened was reached */
    u32 trail_ms;
    struct ui_layer pic;  /* home / Start / End: the still picture under the playhead layer */
    struct se_state se;
    u32 heads_ms, heads_pos, heads_frame, heads_poll;
    u16 mixm;             /* Volume with several tracks selected: the mixer's tracks (mask) */
    u8 mix_sel;           /* the highlighted fader's track (the top key moves it, the encoder sets its volume) */
    u16 mix_mute;         /* the stock mute mask (step mode +0x11c) as last seen: a change redraws */
    s16 mix[16];          /* their volume, from each track's first trig (-32768: no trig) */
    s16 mlev[MOD_TRACKS]; /* their meters, -10 x dB (FLOOR10 .. 0), falling 24 dB/s */
    u32 mlev_ms, mix_edit_ms;
    s16 b2v[2];           /* canvas 48, a bank-2 (synth / MIDI) track: the page's two values as its trigs hold them */
    s8 b2id[2];           /* their step parameter ids (-1 none) */
    u8 b2;                /* B2_TRACK; bit k: b2v[k] read */
    u8 mfx;               /* a MIDI track's Repeat page: its channel + 1 (MIDI FX on the Shift layer, midifx.c); 0 not */
    u8 pc_held, pc_turned; /* pattern mode: the pattern pad held back (pad + 1), the encoder turned in that hold */
    u8 cxp, cx_ed;          /* the Chance page (knob 4); the pair its boxes show (0..2; chance.c) */
    u8 cxh;                 /* the step pad held + 1: the encoder click makes it a lock trig (chance.c hold_input) */
    u8 cxc;                 /* that click's press was ours: its release too (the pad let go first or Shift down) */
    u8 fx_type;           /* the Fill screen: a scale fill past Random+ (fill.c, 1..FILLX_N), 0 stock's type */
    s8 fx_val;            /* its second row */
    char fx_txt[8];
    s32 rhi[2];           /* a row whose trigs differ (rng bit k): their highest, raw[k] their lowest (mixed_rows) */
    u8 rng;
    char rtx[2][16];      /* its range text */
};
_Static_assert(__builtin_offsetof(struct pg, page) == 4 && __builtin_offsetof(struct pg, lvl) == 8 &&
                   __builtin_offsetof(struct pg, raw) == 40 && PG_PERF == 14 && PG_PAT == 15,
               "tests: vdev_pages.py state() (page +4, lvl +8, raw +40), vdev_perform.py PG_PERF / PG_PAT");
#ifndef CFW_MEASURE /* (the timing build's heap slot PS_MEAS moves what follows heap[]; no test drives that build) */
_Static_assert(__builtin_offsetof(struct pg, mix_sel) == 706 && __builtin_offsetof(struct pg, mix) == 710,
               "tests: vdev_perform.py PG_MIX_SEL / PG_MIX");
#endif
#define FILL_TYPE 0x108 /* the Fill screen: stock's type (0 .. FILL_RANDOM_PLUS); +0x10c its second row */
#define FILL_RANDOM_PLUS 9 /* stock's last type */
#define B2_TRACK 4

#define FLOOR10 (-480) /* meter floor: -48 dB */

/* the heap state, if cfw_ram's pointer to it is sane (cfw_ram survives resets: never trust it blindly) */
static struct pg *pg_valid(void)
{
    struct pg *g = cfw_ram.pages;
    u32 a = (u32)g;
    int ram = CFW_IS_RAM(a);
    return ram && !(a & 3) && g->magic == PG_MAGIC ? g : 0;
}

/* a Slice track's Start / End page: the Slicer view (slicer.c; trigs held, one or more: the encoder picks their slice,
 * user 2026-12-25). Its Sample page stays Sample / Folder (hardware 2026-12-12: the Slicer there took the Folder row). The
 * track: the home's (held / selected / last selected) */
static int slicer_view(void *app, void *home, u32 page)
{
    u32 t = cfw_home_track(home);
    return app && t < MOD_TRACKS && page == PG_SE && cfw_slicer_on(t);
}
/* the menu's highlighted row reads `want` (its label: menu tree, RE_NOTES) */
static int menu_row_is(void *ms, const char *want)
{
    void *sub = PTR(ms, SCR_SUBMENU);
    if (!cfw_ptr_ok(sub))
        return 0;
    const char **lab = PTR(sub, SUB_LABELS);
    void **b = PTR(sub, SUB_ROWS), **e = PTR(sub, SUB_ROWS + 4);
    u32 cur = U32(sub, SUB_CURSOR);
    if (!cfw_ptr_ok((void *)lab) || !b || cur >= (u32)(e - b))
        return 0;
    const char *t = lab[cur];
    return cfw_ptr_ok((void *)t) && cfw_str_eq(t, want);
}

static struct pg *pg(void)
{
    struct pg *g = pg_valid();
    if (!g) {
        g = cfw_state_new(sizeof *g);
        if (!g)
            return 0;
        cfw_zero(g, sizeof *g);
        g->lvl[0] = g->lvl[1] = g->hold[0] = g->hold[1] = FLOOR10;
        for (u32 i = 0; i < 2 * HIST; i++)
            g->hist[0][i] = 96; /* empty history (0 would be full scale: a red block on first show) */
        g->magic = PG_MAGIC;
        cfw_ram.pages = g;
    }
    return g;
}

/* the A / D page's track: the one whose Attack / Decay it shows (the home's; the page is on sample tracks only) */
static u32 env_track(const struct pg *g)
{
    u32 t = cfw_home_track(g->home);
    return t < MOD_TRACKS ? t : cfw_mod_track();
}

/* -10 x dB of a 16-bit peak (32767 = 0 dB), from log2 with a 16-step table */
static s32 db10(u32 p)
{
    static const u8 l2[16] = {0, 6, 11, 16, 21, 25, 29, 34, 37, 41, 45, 48, 52, 55, 58, 61}; /* 64 log2(1+k/16) */
    if (p < 4)
        return FLOOR10;
    s32 e = 31 - __builtin_clz(p);
    u32 f = e >= 4 ? (p >> (e - 4)) & 15 : (p << (4 - e)) & 15;
    s32 d = (e * 64 + l2[f] - 957) * 602 / 640;
    return d > 0 ? 0 : d < FLOOR10 ? FLOOR10 : d;
}

/* canvas 48: step parameter id of bank-2 track t as the page shows it: the held trig's, else its first trig's, else the
 * track's own (stock leaves many of these values blank) */
static int b2_value(void *app, u32 t, u32 id, s16 *v)
{
    void *st[1];
    u8 ht;
    u32 len;
    void *trk = cfw_app_track(app, (int)t, &len);
    if (cfw_held_steps(app, st, &ht, 1) && ht == t && cfw_param(st[0], id, v))
        return 1;
    for (u32 i = 0; i < len && i < NUM_STEPS; i++) {
        void *s = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
        if (cfw_step_on(s) && cfw_param(s, id, v))
            return 1;
    }
    return cfw_param(trk, id, v);
}

/* "-6 dB", "0.0 dB", "+3 dB" -> -10 x dB (0 if no number) */
static s32 parse_db10(const char *s)
{
    s32 sign = 1, v = 0, frac = 0, seen = 0;
    if (!cfw_ptr_ok(s))
        return 0;
    while (*s == ' ')
        s++;
    if (*s == '-' || *s == '+')
        sign = *s++ == '-' ? -1 : 1;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (*s++ - '0'), seen = 1;
    if (*s == '.' && s[1] >= '0' && s[1] <= '9')
        frac = s[1] - '0';
    return seen ? sign * (v * 10 + frac) : 0;
}

/* ---- the output meter (main loop): peak of the DMA buffer, fast attack, 150 dB/s release (units: 0.1 dB) ---- */
static void meter(struct pg *g, u32 now)
{
    const volatile s16 *b = fw_audio_out;
    u32 pk[2] = {0, 0}, dt = now - g->last_ms;
    for (u32 i = 0; i < AUDIO_OUT_FRAMES * 2; i++) {
        s32 x = b[i];
        u32 a = (u32)(x < 0 ? -x : x);
        if (a > pk[i & 1])
            pk[i & 1] = a;
    }
    g->last_ms = now;
    if (dt > 200)
        dt = 200;
    for (u32 c = 0; c < 2; c++) {
        s32 d = db10(pk[c]), l = g->lvl[c] - (s32)(dt * 3 / 2); /* falls 150 dB/s (1.5 tenths a ms) */
        if (d > g->lvl[c])
            l = g->lvl[c] + (d - g->lvl[c] + 1) / 2; /* rises fast but eased: no jumping */
        g->lvl[c] = (s16)(l < FLOOR10 ? FLOOR10 : l > 0 ? 0 : l);
        if (g->lvl[c] >= g->hold[c]) {
            g->hold[c] = g->lvl[c];
            g->hold_ms[c] = now;
        } else if (now - g->hold_ms[c] > 1000) {
            s32 h = g->hold[c] - (s32)(dt * 12 / 5); /* (after its 1 s hold: falls 240 dB/s) */
            g->hold[c] = (s16)(h < g->lvl[c] ? g->lvl[c] : h);
        }
    }
    if (now - g->hist_ms >= 30) { /* 100 x 30 ms = 3 s of history */
        g->hist_ms = now;
        for (u32 c = 0; c < 2; c++)
            g->hist[c][g->hpos] = (u8)(-g->lvl[c] / 5);
        g->hpos = (u8)((g->hpos + 1) % HIST);
    }
}

/* ---- panel lifecycle ------------------------------------------------------------------------- */

static void read_page(struct pg *g, void *pscr, void *disp)
{
    for (u32 k = 0; k < 2; k++) {
        void *wb = cfw_slot_w(disp, U32(pscr, PSCR_SLOTS + 4 * (k + 4)));
        g->title[k] = cfw_wtext(cfw_slot_w(disp, U32(pscr, PSCR_SLOTS + 4 * k)));
        g->val[k] = cfw_wtext(cfw_slot_w(disp, U32(pscr, PSCR_SLOTS + 4 * (k + 2))));
        g->raw[k] = wb ? (s32)U32(wb, W_BAR_VALUE) : 0;
    }
    g->active = U8(pscr, PSCR_ACTIVE) ? 1 : 0;
}

/* stock writes "~" (its bar at 0) when the trigs a page edits differ: their lowest .. highest instead, in the page's
 * units (hardware 2026-12-12: Volume showed nothing). The trigs are stock's (cfw_sel_each: held, else the selected
 * tracks'); raw[k] the lowest, rhi[k] the highest, val[k] the range. */
enum { MX_PCT, MX_DB, MX_PAN, MX_NOTE, MX_INT, MX_RATE };
struct span { s8 p[2]; s16 lo[2], hi[2]; };
static void span_of(void *trk, void *st, u32 t, u32 k, void *arg)
{
    struct span *x = arg;
    (void)k;
    if (t >= MOD_TRACKS || !cfw_step_on(st))
        return;
    for (u32 i = 0; i < 2; i++) {
        s16 v = 0;
        if (x->p[i] < 0)
            continue;
        if (!cfw_param(st, (u32)x->p[i], &v)) /* (as the home scan reads them) */
            cfw_param(trk, (u32)x->p[i], &v);
        x->lo[i] = v < x->lo[i] ? v : x->lo[i];
        x->hi[i] = v > x->hi[i] ? v : x->hi[i];
    }
}
static u32 dec_hz(u32 d) /* the decimator's rate d steps down from 44.1 kHz (each 1 / sqrt 2; svf.c) */
{
    return ((d & 1 ? 46341u : 65536u) >> (d >> 1)) * 44100u >> 16;
}
static char *mx_one(char *b, u32 kind, s32 v)
{
    if (kind == MX_NOTE) {
        cfw_note_name(b, v, 0);
        while (*b)
            b++;
        return b;
    }
    if (kind == MX_RATE) { /* 0..12 = 4..16 bits: the decimator's rate in kHz (dec_text's) */
        u32 hz = dec_hz((u32)(12 - v));
        b = ui_put_u(b, hz / 1000);
        *b++ = '.';
        return ui_put_u(b, hz / 100 % 10);
    }
    if (kind == MX_DB)
        v = (v - 7600) / 200;
    if (kind == MX_PAN && v)
        *b++ = v < 0 ? 'L' : 'R';
    if (kind == MX_PAN && !v)
        return ui_put_s(b, "C");
    if (kind == MX_DB || kind == MX_INT) {
        if (v)
            *b++ = v < 0 ? '-' : '+';
    } else {
        v = (v + (v < 0 ? -50 : 50)) / 100;
    }
    return ui_put_u(b, (u32)(v < 0 ? -v : v));
}
static void mixed_rows(struct pg *g)
{
    static const u8 rows[PG_ENV - PG_NOTE + 1][2] = { /* each row's step parameter + 1, its text << 4 */
        {SP_NOTE + 1 | MX_NOTE << 4, SP_MICROTUNE + 1 | MX_INT << 4}, {SP_VOLUME + 1 | MX_DB << 4, SP_PAN + 1 | MX_PAN << 4},
        {SP_FILTER + 1, SP_RESO + 1}, {0, 0}, {SP_REVERB + 1, SP_DELAY + 1}, {SP_DRIVE + 1, SP_BITS + 1 | MX_RATE << 4},
        {SP_ATTACK + 1, SP_DECAY + 1}};
    struct span x = {{-1, -1}, {32767, 32767}, {-32768, -32768}};
    const u8 *r = g->page >= PG_NOTE && g->page <= PG_ENV ? rows[g->page - PG_NOTE] : 0;
    g->rng = 0;
    for (u32 k = 0; k < 2; k++) {
        g->rhi[k] = g->raw[k];
        if (r && r[k] && g->val[k] && cfw_str_eq(g->val[k], "~"))
            x.p[k] = (s8)((r[k] & 15) - 1);
    }
    if (x.p[0] < 0 && x.p[1] < 0)
        return;
    cfw_sel_each(span_of, &x);
    for (u32 k = 0; k < 2; k++) {
        if (x.p[k] < 0 || x.lo[k] > x.hi[k])
            continue;
        u32 kind = r[k] >> 4;
        s32 lo = x.lo[k] - (kind == MX_NOTE ? 12 : kind == MX_RATE ? 4 : 0), hi = lo + x.hi[k] - x.lo[k];
        g->raw[k] = lo, g->rhi[k] = hi, g->rng |= (u8)(1u << k);
        if (kind == MX_PCT) /* (Filter: LP < 0 < HP, the amount) */
            lo = lo < 0 ? -lo : lo, hi = hi < 0 ? -hi : hi;
        char z[8], *b = g->rtx[k], *p = mx_one(b, kind, lo < hi ? lo : hi);
        mx_one(z, kind, lo < hi ? hi : lo);
        if (!cfw_str_eq(b, z))
            p = ui_put_s(ui_put_s(p, kind == MX_DB || kind == MX_INT ? ".." : "-"), z);
        ui_put_s(p, kind == MX_PCT ? "%" : kind == MX_DB ? " dB" : "");
        g->val[k] = b;
    }
}

/* a per-track byte of FreePlay's settings (mod_save + off, n tracks) for the track the page shows (its colour, not the
 * last step pad's): the Filter TYPE, the decimator's BITS (Shift + BITS), the drive's TYPE (svf.c), the scale */
static u8 *trk_u8(const struct pg *g, u32 off, u32 n)
{
    u8 *ms = (u8 *)cfw_mod_save_data();
    u32 t = cfw_home_track(g->home);
    return ms && t < n ? ms + off + t : 0;
}
#define MS_AT(f) __builtin_offsetof(struct mod_save, f)
#define ftype_of(g) trk_u8(g, MS_AT(ftype), MOD_TRACKS)
#define crush_of(g) trk_u8(g, MS_AT(crush), MOD_TRACKS)
#define sat_of(g) trk_u8(g, MS_AT(sat), MOD_TRACKS) /* 0 Overdrive+ (stock's drive), 1.. type - 1 */
#define tk_of(g, k) trk_u8(g, (k) == PK_SCALE ? MS_AT(tsc) : MS_AT(trt), NUM_TRACKS)
static u32 pk_get(const struct pg *g, u32 k);
static u32 hash_str(u32 h, const char *s)
{
    for (u32 i = 0; i < 24 && s[i]; i++)
        h = h * 31 + (u8)s[i];
    return h;
}

/* The parameter screen's own widgets (two names, two values, two bars) are drawn above ours (the frame is composed from
 * slot 49 down to 0 and ours gets a higher slot), so they are hidden while the panel is up and shown again after */
#define stock_widgets(scr, disp, show) cfw_slots_show(scr, disp, PSCR_SLOTS, 6, show)

static void fix_titles(struct pg *g, void *pscr, void *disp);
/* Perform's held-effect screen (ui + UI_PERF_SCREEN) when it is up: its name / value / bar widgets kept hidden, the
 * name and value read into g (when given) */
static void *perf_screen(void *ui, struct pg *g, void *disp)
{
    void *f = PTR(ui, UI_PERF_SCREEN), *m = PTR(ui, UI_MENU_SCREEN);
    if (!cfw_ptr_ok(f) || PTR(ui, UI_CUR_SCREEN) != f || !cfw_ptr_ok(m) || U8(m, SCR_VISIBLE) || !disp)
        return 0;
    if (g)
        g->title[0] = cfw_wtext(cfw_slot_w(disp, U32(f, PERF_SLOTS))), g->val[0] = cfw_wtext(cfw_slot_w(disp, U32(f, PERF_SLOTS + 4)));
    cfw_slots_show(f, disp, PERF_SLOTS, 3, 0);
    return f;
}
#define LIM_HOLD_MS 1500

void cfw_pages_tick(void *app)
{
    struct cfw_view *v = cfw_view_state();
    struct pg *g = pg();
    void *ui = PTR((char *)app + APP_LISTENER, LISTENER_UI);
    if (!g || !ui)
        return;
    if (cfw_ram.screen.kt_dropped & SAVER_ON) /* the screensaver's blank is in the panel's slot cache now (sliceview.c) */
        g->pic.n = 0;
    void *mscr = PTR(ui, UI_MENU_SCREEN), *pscr = cfw_param_screen(ui);
    void *disp = mscr ? PTR(mscr, SCR_DISP) : 0;
    const char *t = cfw_page_title(app);
    if (g->trail) { /* opened from a knob page: once that screen is left, Back out of the menu to the knob page */
        void *cur = PTR(ui, UI_CUR_SCREEN);
        int in_menu = cfw_ptr_ok(mscr) && cur == mscr && U8(mscr, SCR_VISIBLE);
        int there = cur == PTR(ui, UI_BROWSER_SCREEN);
        g->trail_seen |= there;
        if (g->trail_seen && !in_menu && !there) {
            /* out of the menu: back on the knob page. Stock's Back from the pool goes to its main screen (the Tempo
             * page), so the Sample page is opened again by its knob, as a touch would */
            void *l = (char *)app + APP_LISTENER;
            fw_in_track(l, SAMPLE_KNOB, 0, 0);
            fw_in_track(l, SAMPLE_KNOB, 1, 0);
            g->trail = 0;
        } else if (g->trail_seen && in_menu && !there && fw_millis - g->trail_ms > 60) {
            void *l = (char *)app + APP_LISTENER;
            g->trail_ms = fw_millis;
            press(l, BTN_BACK);
        } else if (!g->trail_seen && !in_menu) {
            g->trail = 0; /* it never got there */
        }
    }
    /* Sample Attack / Decay: stock moves 10 of 10000 per click, the other pages 100 */
    char *ptab = PTR((char *)app + APP_CTRL, CTRL_PARAM_TABLE);
    if (cfw_ptr_ok(ptab))
        for (u32 p = SP_ATTACK; p <= SP_DECAY; p++)
            if (U32(ptab, p * PTAB_ROW + PTAB_STEP) == 10)
                U32(ptab, p * PTAB_ROW + PTAB_STEP) = 100;
    /* pattern mode (key 2) keeps Shift for stock (Shift + Fill deletes, copy / paste): no Shift layer there */
    g->layer = cfw_ram.view.shift && fw_millis - g->enc_ms >= SHIFT_SHOW_MS && !pat_mode(app);
    void *fs = cfw_fill_screen(ui); /* (the Fill screen up: stock's, below) */
    /* a knob page with no name yet (after the Fill screen, until a knob is touched: stock shows it empty): home */
    int untitled = !t && pscr && !fs && mscr && !U8(mscr, SCR_VISIBLE);
    if (untitled)
        g->in_view = 0;
    int page = untitled ? PG_ROWS
               : !t ? PG_NONE
               : cfw_str_is(t, "Master Volume") ? PG_MASTER
               : cfw_str_eq(t, "Note")              ? PG_NOTE
               : cfw_str_eq(t, "Volume")            ? PG_VOLUME
               : cfw_str_is(t, "Filter Cutoff") ? PG_FILTER
               : cfw_str_is(t, "Reverb")        ? PG_FX
               : cfw_str_is(t, "Overdrive")     ? PG_DRIVE
               : cfw_str_is(t, "Sample Attack") ? PG_ENV
               : cfw_str_is(t, "Sample Start") ? PG_SE /* the waveform editor (startend.c) */
               : cfw_str_eq(t, "Sample")             ? PG_SMPK /* Sample / Folder: the sample's waveform + its name */
               /* every other knob page: the kit's two-row layout */
               : PG_ROWS
        ;
    if (perf_screen(ui, 0, disp))
        page = PG_PERF, pscr = PTR(ui, UI_PERF_SCREEN);
    g->app = app;
    u32 ht = cfw_home_track_now(g->home); /* (now: the last tick's drew a sample view on a synth page for a tick) */
    g->b2 = ht >= MOD_TRACKS && ht < NUM_TRACKS ? B2_TRACK : 0;
    if (g->b2 && (page == PG_FILTER || page == PG_FX || page == PG_DRIVE || page == PG_ENV || page == PG_SE ||
                  page == PG_SMPK)) /* a synth / MIDI track: no sample views, the two-row page (canvas 48) */
        page = PG_ROWS;
    if (page != PG_FX) /* (another page: the editor shut; Drive kept it from its old editor, then Back was stock's) */
        g->fxe = 0;
    if (t && pscr && disp)
        fix_titles(g, pscr, disp);
    int mine = v->wmode == WMODE_PAGE && cfw_view_alive(v);
    u32 now = fw_millis;
    if (!page || !disp || !pscr) {
        if (mine) {
            if (pscr)
                stock_widgets(pscr, v->disp, 1);
            cfw_view_close(mscr, v);
            ui_state()->chrome.key_label[0] = 0; /* (its Back label goes with it) */
        }
        g->page = PG_NONE;
        return;
    }
    if (!mine) { /* (another panel up: the Slice or Start / End one) */
        if (cfw_view_alive(v) || !cfw_view_open(disp, v, WMODE_PAGE, 0, UI_TOP_H, 320, UI_KEYS_Y - UI_TOP_H))
            return;
        g->key = 0;
        g->pic.n = 0; /* a new panel: nothing kept in its slot's cache is ours */
        VFN(disp, DISP_SHOW, void, u32)(disp, (u32)v->slot);
    }
    u32 prev = g->page; /* (last tick's page as shown: below) */
    g->page = (u8)page;
    if (page == PG_PERF) {
        g->slv = g->cxp = g->mfx = 0; /* (the page under the card: not drawn, its layers' inputs off) */
        perf_screen(ui, g, disp);
        u32 key = hash_str(hash_str(0x50455246u, g->title[0]), g->val[0]);
        if (key != g->key)
            g->key = key, g->drawn_ms = now, ui_anim(disp, (u32)v->slot);
        return;
    }
    stock_widgets(pscr, disp, 0); /* also when the stock code showed one again */
    read_page(g, pscr, disp);
    mixed_rows(g);
    if (fs && U32(pscr, FILL_TYPE) != FILL_RANDOM_PLUS) /* stock's type moved off Random+: no scale fill */
        g->fx_type = 0;
    if (fs && g->fx_type) { /* a scale fill (fill.c): its name, its second row */
        s32 fv = g->fx_val;
        const char *nm = cfw_fillx_text(g->fx_type, &fv, &g->title[1], &g->val[1], g->fx_txt);
        g->fx_val = (s8)fv;
        if (nm)
            g->val[0] = nm, g->raw[1] = 0;
    }
    { /* a parameter an LFO moves: the visual follows the value the sound has now */
        static const s8 mt[][2] = {{-1, -1}, {-1, -1}, {MT_NOTE, MT_MICROTUNE}, {MT_VOLUME, MT_PAN}, {MT_FILTER, MT_RESO}, {-1, -1}, {MT_REVERB, MT_DELAY}, {MT_DRIVE, MT_BITS}, {MT_ATTACK, MT_DECAY}, {-1, -1}, {-1, -1}, {MT_START, MT_END}, {-1, -1}, {-1, -1}}; /* by PG_* (.. PG_ROWS, PG_HOME, PG_SE, PG_SMPV, PG_SMPK) */
        for (u32 k = 0; k < 2; k++) {
            s32 i = mt[page][k];
            g->mod_on[k] = i >= 0 ? (u8)cfw_mod_mapped((u32)i) : 0;
            s32 d = !g->mod_on[k] ? 0 : i == MT_NOTE ? cfw_mod_live(MT_NOTE) / 100 : cfw_mod_live((u32)i); /* Note: cents -> notes */
            g->raw[k] += d, g->rhi[k] += d;
            if (i == MT_BITS) { /* (bar 0..12 = 4..16 bits: the sound stops at its ends, svf.c cfw_crush_bits) */
                g->raw[k] = g->raw[k] < 0 ? 0 : g->raw[k] > 12 ? 12 : g->raw[k];
                g->rhi[k] = g->rhi[k] < 0 ? 0 : g->rhi[k] > 12 ? 12 : g->rhi[k];
            }
        }
    }
    if (g->b2) { /* canvas 48: the knob's two step parameters on a bank-2 track (the LFOs are the sample tracks') */
        static const s8 b2map[13][2] = {{-1, -1}, {6, 12}, {-1, 15}, {8, 7}, {-1, -1}, {-1, -1}, {0, 1}, {SP_CHORD, -1},
                                        {5, 4},   {-1, -1}, {-1, -1}, {2, 3}, {13, 14}}; /* RE_NOTES "Knob pages" */
        u32 kn = U32((char *)app + APP_CTRL, CTRL_KNOB);
        for (u32 k = 0; k < 2; k++) {
            s32 id = kn < 13 ? b2map[kn][k] : -1;
            g->b2id[k] = (s8)id;
            g->mod_on[k] = 0;
            if (id >= 0 && b2_value(app, ht, (u32)id, &g->b2v[k]))
                g->b2 |= (u8)(1u << k);
        }
    }
    /* knob page v4 (user, 2026-11-19): touching / turning a knob opens its view, which stays until Back; Back = the
     * home overview. No timer. */
    if (g->b2) /* (a synth / MIDI track now: no sample view, its encoder would turn the Device) */
        g->smpview = 0;
    if (g->smpview && pscr && !fs) { /* the sample view: over whatever knob page is under it */
        page = PG_SMPV;
        g->page = PG_SMPV;
    }
#ifdef SYNTH_ED
    if (g->sed && pscr && !fs) /* the synth patch editor (SAMPLE on a synth track's home) */
        page = PG_SYNTH, g->page = PG_SYNTH;
#endif
    /* the home's state stays current inside a view too (Start / End reads its track and slices) */
    u32 home_key = cfw_home_update(app, &g->home);
    if (!g->in_view && !g->layer && !fs && home_key) {
        page = PG_HOME; /* (first: the Chance pair and the MIDI FX are the knob page's, not the home's) */
        g->page = PG_HOME;
        if (pat_mode(app)) /* pattern mode (key 2): the pattern view instead */
            page = PG_PAT, g->page = PG_PAT;
    }
    if (g->page != prev) /* another page shown: a latched extra value is its page's */
        g->xsel = 0, cfw_slicer_unlatch();
    /* the Chance page (knob 4): conditions 2 and 3 on the Shift layer */
    g->cxp = page == PG_ROWS && U32((char *)app + APP_CTRL, CTRL_KNOB) == 4 && !fs;
    if (!g->cxp)
        g->cx_ed = 0;
    u32 cxk = 0; /* (pairs 2 / 3: their values come from the trigs, not stock's widgets: the redraw key's part) */
    if (g->cxp) { /* the Chance page (user, 2026-12-05): its boxes show pair cx_ed + 1 (Shift + PAIR: picked by the encoder) */
        static const char *const ct[3] = {"Chance 1", "Chance 2", "Chance 3"}, *const at[3] = {"Action 1", "Action 2", "Action 3"};
        g->title[0] = ct[g->cx_ed], g->title[1] = at[g->cx_ed];
        if (g->cx_ed) {
            u8 c[8];
            u32 n = cfw_chance_peek(app, c); /* (cfw_cx_get keeps a condition below 43, an action below 8) */
            int on = n && (c[g->cx_ed] || c[3 + g->cx_ed]); /* an empty pair is off: it read "Always", as if it played the
                                                            * trig (hardware 2026-12-12: all three set to 80 %) */
            g->val[0] = !n ? "-" : on ? fw_chance_names[c[g->cx_ed]] : "Off";
            g->val[1] = on ? cfw_act_name(c[7], c[3 + g->cx_ed]) : "-";
            cxk = ui_fnv(n * 0x9e3779b1u ^ g->cx_ed, c, 8);
        }
    }
    g->mfx = 0;
/* a MIDI track's Repeat page (user, 2026-12-01): MIDI FX on its Shift layer; a Play+ synth track's too (0x21..0x23) */
    if (page == PG_ROWS && g->b2 && !fs && U32((char *)app + APP_CTRL, CTRL_KNOB) == 13) { /* knob 13: Repeat Type / Grid */
        g->mfx = (u8)(cfw_home_midi(g->home) + 1);
#ifdef SYNTH_MFX
        if (!g->mfx && cfw_home_synth(g->home) >= 0)
            g->mfx = (u8)(0x21 + cfw_home_synth(g->home));
#endif
    }
    if (!g->mfx)
        cfw_mfx_close();
    u32 key = (u32)page * 0x9e3779b9u ^ (u32)g->active ^ ((u32)g->raw[0] << 8) ^ ((u32)g->raw[1] << 20) ^
              ((u32)g->rhi[0] * 0x85ebca6bu) ^ ((u32)g->rhi[1] * 0xc2b2ae35u);
    key = hash_str(hash_str(hash_str(key, g->title[1]), g->val[0]), g->val[1]);
    key ^= (u32)g->layer << 30 ^ (u32)g->xsel << 26 ^ (u32)(cfw_ram.view.shift & 1) << 12;
    key ^= (cfw_home_track(g->home) + 1) * 0x85ebca6bu; /* (the views' colour: another track, its values the same) */
    key ^= (g->b2 | ((u32)(u16)g->b2v[0] << 3 ^ (u32)(u16)g->b2v[1] << 17)) * 0x27d4eb2fu;
    if (page == PG_DRIVE) { /* TYPE and BITS (Shift) */
        const u8 *cr = crush_of(g);
        key ^= pk_get(g, PK_SAT) << 8 ^ (cr ? (u32)*cr * 0x9e3779b9u : 0);
    }
    if (page == PG_FX && g->fxe) { /* the FX editor: its row, the presets and the custom values */
        void *pr = PTR((char *)app + APP_PATMGR, PM_PROJECT);
        key ^= (u32)g->fxe << 20 ^ (u32)g->fxrow << 16;
        if (cfw_ptr_ok(pr))
            key = ui_fnv(ui_fnv(key, (char *)pr + PROJ_DELAY_PRESET, 8) /* (and the reverb preset) */, (char *)pr + PROJ_FX_CUSTOM, 9 * 4);
    }
    if (g->mfx && (g->layer || cfw_mfx_open()))
        key ^= cfw_mfx_key(g->mfx - 1u) * 0x2545f491u ^ 0x4d465831u;
    key ^= cxk;
    if (page == PG_ROWS && g->layer) /* Tempo + Shift: the tap dots */
        key ^= (fw_millis - cfw_ram.tap.last < 2000 ? cfw_ram.tap.taps : 0) * FNV_PRIME;
    if (page == PG_FILTER && ftype_of(g)) /* TYPE comes from mod_save, not the stock widgets */
        key ^= (u32)(*ftype_of(g) + 1) * FNV_PRIME;
    if (page == PG_HOME)
        key = home_key * 0x9e3779b9u ^ 0x484f4d45u;
    if (page == PG_PAT) {
        const u8 *u = cfw_pat_used();
        const struct mod_save *ms = cfw_mod_save_data();
        void *pm = (char *)app + APP_PATMGR;
        key = U32(pm, PM_PLAYING) * 0x9e3779b9u ^ U32(pm, PM_QUEUED) << 8 ^ 0x50415454u;
        for (u32 i = 0; u && i < 16; i++)
            key = key * 31u ^ u[i];
        if (ms) /* the pattern colours, the one being set */
            key = ui_fnv(key ^ (u32)g->pc_held << 8 ^ g->pc_turned, ms->pcol, sizeof ms->pcol);
    }
    if (page == PG_SMPV)
        key = (u32)(cfw_home_sample_now(app) + 7) * 0x85ebca77u ^ 0x534d5056u;
#ifdef SYNTH_ED
    if (page == PG_SYNTH)
        key = (g->sed_mx ? cfw_sed_mx_key(app, g->sed_slot, g->sed_src, g->sed_lit)
                         : cfw_sed_key(app, g->sed_slot, g->sed_page, g->sed_lit) ^ (cfw_ram.view.shift & 1) << 30) ^
              (fw_millis - g->sed_ms < 1500u) << 31;
#endif
    if (page == PG_VOLUME) { /* several tracks selected: the mixer (canvas 43), each track's own values */
        u32 m = U32((char *)app + APP_CTRL + CTRL_SEL, SEL_TRACKS) & 0xffffu;
        u32 was = g->mixm;
        g->mixm = (u16)(m & (m - 1) ? m : 0);
        if (g->mixm && !was) /* the mixer opens on its first track */
            g->mix_sel = (u8)__builtin_ctz(g->mixm);
        for (u32 t = 0; g->mixm && t < 16; t++) {
            s16 *o = &g->mix[t];
            *o = -32768;
            u32 len = 0;
            void *trk = m >> t & 1 ? cfw_app_track(app, (int)t, &len) : 0;
            for (u32 i = 0; trk && i < len && i < NUM_STEPS; i++) { /* the first trig's (not set on it: the track's) */
                void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
                if (!cfw_step_on(st))
                    continue;
                if (!cfw_param(st, SP_VOLUME, o))
                    cfw_param(trk, SP_VOLUME, o);
                break;
            }
            key = key * 31u ^ (u32)(u16)*o;
        }
        if (g->mixm) { /* the meters: the voice's peak at the track's volume (7600 = 0 dB, 200 a dB) */
            if (!(g->mixm >> g->mix_sel & 1))
                g->mix_sel = (u8)__builtin_ctz(g->mixm);
            u32 dt = now - g->mlev_ms;
            s32 fall = (s32)((dt < 100000u ? dt : 100000u) * 24u / 100u); /* (first shown after a day up: no s32 overflow) */
            g->mlev_ms = now;
            void *grid = PTR((char *)app + APP_CTRL, CTRL_STEP_MODE);
            g->mix_mute = cfw_ptr_ok(grid) ? (u16)U32(grid, MODE_MUTE) : 0;
            key ^= (u32)g->mix_mute * FNV_PRIME;
            for (u32 t = 0; t < MOD_TRACKS; t++) {
                s32 lv = FLOOR10;
                u32 pk = g->mixm >> t & 1 && g->mix[t] != -32768 ? cfw_track_peak(t) : 0;
                if (pk)
                    lv = db10(pk) + (g->mix[t] - 7600) / 20;
                lv = lv > 0 ? 0 : lv < FLOOR10 ? FLOOR10 : lv;
                s32 was = g->mlev[t] - fall;
                g->mlev[t] = (s16)(lv > was ? lv : was < FLOOR10 ? FLOOR10 : was);
                key = key * 31u ^ (u32)(g->mlev[t] / 15) ^ (u32)g->mix_sel << 24;
            }
        }
    }
    if (page == PG_NOTE) { /* the pitch view follows the note playing */
        s32 pn = -1;
        u32 sc[2], track = cfw_home_track(g->home); /* ROOT / SCALE boxes (hardware: no redraw), the track's own or not */
        cfw_track_playing_note(app, track, &pn);
        const u8 *tr = tk_of(g, PK_ROOT), *ts = tk_of(g, PK_SCALE);
        cfw_scale_of(track, sc);
        key ^= (u32)(pn + 2) * 0x27d4eb2fu ^ (sc[1] << 4 | sc[0] << 8 | (tr ? *tr : 0u) << 16 | (ts ? (u32)*ts : 0u) << 21) * 0x9e3779b9u;
    }
    if (g->open_scr) { /* a screen asked for from the home / a knob page, by stock's own keys: Menu, back up to its
                        * root (stock reopens where it was left), the row, Enter; each row is checked by its label
                        * first (a wrong one would run, e.g. Samples > Delete Unused Samples), else the menu closes.
                        * LFO: Menu > LFO; Browser: Samples > View Sample Pool (user, 2026-11-21: Shift + SAMPLE / FOLDER on the Sample page) */
        void *l = (char *)app + APP_LISTENER;
        u32 what = g->open_scr;
        g->open_scr = OPEN_NONE;
        press(l, BTN_CLICK);
        void *ms = PTR(ui, UI_MENU_SCREEN), *root = cfw_ptr_ok(ms) ? PTR(ms, SCR_ROOT) : 0;
        /* only into an open menu: a turn that reached a knob page instead would move its value by 64 */
        for (u32 k = 0; k < 4 && cfw_ptr_ok(ms) && U8(ms, SCR_VISIBLE) && PTR(ms, SCR_SUBMENU) != root; k++) {
            press(l, BTN_BACK);
        }
        int ok = cfw_ptr_ok(ms) && U8(ms, SCR_VISIBLE) && cfw_ptr_ok(root) && PTR(ms, SCR_SUBMENU) == root;
        if (ok) {
            fw_in_encoder(l, 0, (u32)-64, 0);
            fw_in_encoder(l, 0, what == OPEN_LFO ? 2u : 1u, 0);
            ok = menu_row_is(ms, what == OPEN_LFO ? "LFO" : "Samples");
        }
        if (ok) {
            press(l, BTN_CLICK);
        }
        if (ok && what == OPEN_BROWSER) { /* View Sample Pool: the first row of Samples */
            fw_in_encoder(l, 0, (u32)-64, 0);
            ok = U8(ms, SCR_VISIBLE) && menu_row_is(ms, "View Sample Pool");
            if (ok) {
                press(l, BTN_CLICK);
            }
        }
        if (!ok) { /* not what was expected: leave the menu, run nothing */
            for (u32 k = 0; k < 5 && cfw_ptr_ok(ms) && U8(ms, SCR_VISIBLE); k++) {
                press(l, BTN_BACK);
            }
        } else if (what == OPEN_BROWSER) {
            g->trail = 1;
            g->trail_seen = 0;
        }
    }
    int sv = slicer_view(app, g->home, (u32)page);
    if (sv)
        key = cfw_slicer_key(app, cfw_home_track(g->home)) * 0x2545f491u ^ 0x534c4943u;
    else if (page == PG_SE) /* (Shift: other key labels) */
        key = cfw_se_update(app, !g->se_was) * 0x9e3779b9u ^ 0x53452f45u ^ (u32)cfw_ram.view.shift << 31 ^
              cfw_slicer_state() << 29;
    g->se_was = page == PG_SE && !sv; /* (the Slicer on that page is not the Start / End view: entering it starts fresh) */
    g->slv = (u8)sv;
    /* a view is open: the left soft key says Back (chrome.c draws it) */
    ui_state()->chrome.key_label[0] = g->in_view ? "Back" : 0;
    if (page == PG_ENV) {
        struct mod_save *ms = cfw_mod_save_data();
        u32 tr = env_track(g);
        float pr = cfw_voice_progress(tr);
        g->env_x = pr < 0.0f ? 255 : (u8)(pr * 254.0f);
        key ^= (u32)cfw_ram.view.shift << 29 ^ (u32)g->xsel << 28 ^ tr << 22; /* (env_x: the playhead layer) */
        if (ms)
            key ^= (u32)ms->sus[tr] * 0x10001u ^ (u32)ms->rel[tr] * 0x1000193u;
    }
    if (page == PG_MASTER) {
        meter(g, now);
        g->thr = (s16)parse_db10(g->val[1]);
        s32 thr = g->thr > 0 ? 0 : g->thr, lv = g->lvl[0] > g->lvl[1] ? g->lvl[0] : g->lvl[1];
        if (lv >= thr - 5 && lv > FLOOR10 + 10)
            g->lim_ms = now | 1;
        key ^= (u32)(g->lim_ms && now - g->lim_ms < LIM_HOLD_MS) << 27 ^ pk_get(g, PK_LIMITER) << 9;
        key ^= ((u32)(u16)g->lvl[0] * 7u) ^ ((u32)(u16)g->lvl[1] << 16) ^ ((u32)(u16)g->hold[0] << 3) ^
              (u32)g->hpos << 24;
        if (now - g->drawn_ms < 50)
            return; /* the meter redraws at most 20 times a second */
    }
    if (key != g->key) { /* the frame: with stock's next one (chrome.c ui_anim), else our own every 33 ms */
        g->key = key;
        g->drawn_ms = now;
        ui_anim(disp, (u32)v->slot);
    }
}

/* where feature k's state pointer lives, inside this heap state (alloc: create this state if missing) */
void **cfw_pages_slot(u32 k, int alloc)
{
    struct pg *g = alloc ? pg() : pg_valid();
    return g ? &g->heap[k] : 0;
}

int cfw_tick_due(void)
{
    struct pg *g = pg();
    u32 now = fw_millis;
    if (g && now - g->tick_ms < TICK_MS)
        return 0;
    if (g)
        g->tick_ms = now;
    return 1;
}

/* the playhead layer's position now, by page (0: none) */
static u32 head_p(struct pg *g)
{
    u32 pos[1];
    struct sample sm;
    if (g->page == PG_HOME) /* the playing part (high half) and its position */
        return cfw_home_head_key(g->home);
    if (g->page == PG_ENV) /* the voice through the envelope */
        return g->env_x == 255 ? 0 : g->env_x + 1u;
    if (g->slv) /* the Slicer (on Start / End) */
        return cfw_slicer_heads(g->app, cfw_home_track(g->home), 0);
    if (g->page == PG_SE) {
        const struct sample *smp = cfw_se_sample();
        return smp && cfw_voice_heads(smp, pos, 1) > 0 ? pos[0] + 1 : 0;
    } /* the sample views: an audition, or the track playing it */
    return cfw_home_cur_sample(g->app, &sm) && cfw_voice_heads(&sm, pos, 1) > 0 ? pos[0] + 1 : 0;
}

void cfw_pages_keep_hidden(void *app)
{
    struct cfw_view *v = &cfw_ram.view;
    if (v->wmode != WMODE_PAGE || !cfw_view_alive(v))
        return;
    void *ui = PTR((char *)app + APP_LISTENER, LISTENER_UI);
    void *pscr = cfw_ptr_ok(ui) ? cfw_param_screen(ui) : 0;
    if (pscr)
        stock_widgets(pscr, v->disp, 0);
    else if (cfw_ptr_ok(ui))
        perf_screen(ui, 0, v->disp);
    /* the playhead layer: a frame as soon as a voice starts (it shows at the trig's start), then every HEAD_MS while
     * it moves (only the playhead is drawn: ui_layer_reuse) */
    struct pg *g = pg_valid();
    if (!g || (g->page != PG_HOME && g->page != PG_SE && g->page != PG_SMPV && g->page != PG_SMPK && g->page != PG_ENV))
        return;
    u32 now = fw_millis, p = head_p(g);
    if (p == g->heads_pos) /* the last frame drew it (cfw_pages_render notes what it draws) */
        return;
    u32 last = ui_anim_ms();
    if (last && last != g->heads_ms) { /* a frame since (stock's carried the layer: the ui_anim below): the next one is
                                        * paced from it. It drew what it found then, which may be older than p (a Stop just
                                        * after it): then p still gets its frame */
        g->heads_ms = last;
        g->heads_frame = fw_eve_rd32(REG_FRAMES);
        if (p == g->heads_pos)
            return;
    }
    int onset = p && (!g->heads_pos || p < g->heads_pos || (p >> 16) != (g->heads_pos >> 16)), due = onset || !p;
    /* in step with the display's own refresh (REG_FRAMES, 60 Hz): one new position per refresh, due once the counter
     * has moved on from the frame before (a fixed 16 ms clock beat against its 16.7 ms: a frame shown twice, twice a
     * second; comparing with the last poll instead made a frame every 12 ms) */
    if (!due && now - g->heads_ms >= HEAD_MS - 4 && now != g->heads_poll) {
        g->heads_poll = now; /* one register read per ms while waiting */
        due = fw_eve_rd32(REG_FRAMES) != g->heads_frame || now - g->heads_ms >= HEAD_MS + 8;
    }
    /* Stock makes a frame of its own every 34 ms while playing. Until the layer's next frame is due it asks to ride on
     * stock's (the want bit, flushed in the same update), and a frame that carried it counts as its frame for that
     * display refresh (above): no second frame of ours in the same refresh. It never waits for stock's: a refresh
     * without a new position shows as a hitch (the home page made 90 frames a second, 2026-11-28) */
    if (!due) {
        ui_anim(v->disp, (u32)v->slot);
        return;
    }
    g->heads_pos = p;
    g->heads_ms = now;
    ui_anim_now(v->disp, (u32)v->slot);
    g->heads_frame = fw_eve_rd32(REG_FRAMES);
}

struct se_state *cfw_pages_se(void) /* 0 before the block exists (startend.c checks) */
{
    struct pg *g = pg();
    return g ? &g->se : 0;
}

u32 *cfw_pages_tc(void) /* Settings > Track Colors (tcol.c): [0] the track being set, [1] the colours on entry */
{
    struct pg *g = pg();
    return g ? g->tc : 0;
}

u32 *cfw_pages_controls(void)
{
    struct pg *g = pg();
    return g ? &g->controls : 0;
}

/* a knob was touched (hooks.c, before stock sees it): its view opens */
void cfw_pages_knob_touch(void)
{
    struct pg *g = pg_valid();
    if (g) {
        g->in_view = 1;
        g->smpview = 0; /* another knob's view */
    }
}

void *cfw_pages_home_state(void)
{
    struct pg *g = pg_valid();
    return g ? g->home : 0;
}

/* ---- drawing ---------------------------------------------------------------------------------- */
/* the LFO badge: which LFOs move it (bit l = LFO l + 1): "LFO1", "LFO1+3", ... */
static const char *lfo_tag(u32 m, char *b)
{
    char *p = cfw_put_str(b, "LFO");
    for (u32 l = 0, first = 1; l < MOD_LFOS; l++)
        if (m & (1u << l)) {
            if (!first)
                *p++ = '+';
            *p++ = (char)('1' + l);
            first = 0;
        }
    *p = 0;
    return b;
}

/* PG_ROWS: the redesign's two-row page (stock layout, kit look; approved on the Display Test): per row a card, the
 * name in 12 px caps, the value right-aligned as big as fits (26 / 20 / 16 px), the active row in the accent, and the
 * two left-key tiles named after the parameters. Accent: the held trigs' track's colour, else the one selected
 * track's, else neutral. */
static void upper(char *d, const char *s, u32 n)
{
    u32 i = 0;
    for (; s[i] && i + 1 < n; i++)
        d[i] = s[i] >= 'a' && s[i] <= 'z' ? (char)(s[i] - 32) : s[i];
    d[i] = 0;
}

/* the row's one small picture (PORT_PLAN: label + big value + one picture), from what the page shows; it stays in a
 * 24 px band under the name, never under the value (legibility rule) */
static int num_at(const char *s, int *n) /* leading decimal number of s, if any */
{
    int v = 0, any = 0;
    while (*s == ' ')
        s++;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (*s++ - '0'), any = 1;
    *n = v;
    return any;
}

static int picture(const char *lab, const char *val, int x, int y, int on, u32 accent)
{
    u32 lit = on ? accent : UI_SUB, dim = UI_CELL;
    int n = 0;
    if (cfw_str_is(lab, "TRACK LENGTH") && num_at(val, &n) && n > 0) {
        /* the 16-step row, lit up to the length; past 16, four rows of 16 */
        int rowsn = n > 16 ? 4 : 1, cw = 8, ch = rowsn > 1 ? 4 : 14; /* inside the 24 px band under the name */
        for (int r = 0; r < rowsn; r++)
            for (int i = 0; i < 16; i++) {
                int k = r * 16 + i, xx = x + i * (cw + 1), yy = y + (rowsn > 1 ? 2 + r * 5 : 5);
                ui_rect(k < n ? lit : dim, xx, yy, xx + cw, yy + ch, 1);
            }
        return 0;
    }
    if (cfw_str_is(lab, "REPEAT GRID")) {
        /* "N Hits | M Steps": M step boxes, the N hits spread over them */
        int hits = 0, steps = 1;
        const char *q = val;
        if (!num_at(q, &hits))
            return 0;
        while (*q && *q != '|')
            q++;
        if (*q)
            num_at(q + 1, &steps);
        if (steps < 1 || steps > 8 || hits < 1 || hits > 32)
            return 0;
        int w = 140 / steps;
        for (int i = 0; i < steps; i++)
            ui_rect(dim, x + i * w, y + 2, x + (i + 1) * w - 3, y + 22, 2);
        for (int h = 0; h < hits; h++) {
            int xx = x + h * (steps * w - 3) / hits + 2;
            ui_rect(lit, xx, y + 4, xx + 2, y + 20, 0);
        }
        return 0;
    }
    /* Chance (canvas 28): "N% Chance" a ring filled to N (in the middle of the card's free space), "Play a | Skip b" a
     * repeating row of dots (lit = plays), Group With Last two linked dots; Action: its pixel icon (below) */
    const int cy = y + 14;
    if ((ui_has(val, "% Chance") && num_at(val, &n)) || (cfw_str_eq(val, "Always") && (n = 100))) {
        s16 p[82];
        float c = 1, s = 0;
        for (int i = 0; i <= 40; i++) { /* a circle from the top, clockwise, in 9 degree steps */
            p[2 * i] = (s16)((x + 40 + 19 * s) * 16), p[2 * i + 1] = (s16)((y + 28 - 19 * c) * 16);
            float t = c * 0.98768834f - s * 0.15643447f;
            s = s * 0.98768834f + c * 0.15643447f, c = t;
        }
        ui_curve(p, 41, dim, 56);
        if (n > 0)
            ui_curve(p, (u32)(n * 40 / 100) + 1, lit, 56);
        return 0;
    }
    if ((cfw_str_is(val, "Play ") || cfw_str_is(val, "Skip ")) && ui_has(val, "|")) {
        int a = 0, b = 0;
        const char *q = val;
        num_at(q + 5, &a);
        while (*q && *q != '|')
            q++;
        while (*q && (*q < '0' || *q > '9'))
            q++;
        num_at(q, &b);
        if (a < 1 || b < 1)
            return 0;
        for (int i = 0; i < 12; i++) {
            int j = i % (a + b), plays = (j < a) == (val[0] == 'P'), xx = x + 4 + i * 11;
            ui_rect(plays ? lit : UI_DIM, xx - 4, cy - 4, xx + 4, cy + 4, 4);
        }
        return 0;
    }
    if (cfw_str_is(val, "Group With")) {
        ui_rect(dim, x, cy - 7, x + 14, cy + 7, 7);
        ui_rect(lit, x + 14, cy - 1, x + 40, cy + 2, 0);
        ui_rect(lit, x + 40, cy - 7, x + 54, cy + 7, 7);
        return 0;
    }
    /* Repeat Type: the type's pixel icon (below, user 2026-12-01); Off has none: a dim line */
    if (cfw_str_is(lab, "REPEAT TYPE") && cfw_str_eq(val, "Off")) {
        ui_rect(UI_DIM, x, y + 27, x + 100, y + 28, 0);
        return 0;
    }
    /* Randomize (canvas 29): seven dots wandering off their line as far as the amount says; Type: its pixel icon */
    if (cfw_str_eq(lab, "RANDOMIZE") && num_at(val, &n)) {
        static const s8 wob[7] = {-9, 6, -3, 10, -7, 4, -10};
        ui_rect(UI_DIM, x, cy, x + 100, cy + 1, 0);
        for (int i = 0; i < 7; i++) {
            int xx = x + 4 + i * 15, yy = cy + wob[i] * (n > 100 ? 100 : n) / 100;
            ui_rect(lit, xx - 3, yy - 3, xx + 3, yy + 3, 3);
        }
        return 0;
    }
    /* Action, Play Mode, Randomize Type: a pixel icon per value (user, 2026-11-24: friendly pictures by the name, not
     * drawings of what they do) */
    if (cfw_icon(val, x, y - 2, 2, lit)) /* 24 x 24 at 2 px: 48 px */
        return 56;
    /* a percentage: a level bar */
    int len = (int)slen(val);
    if (len > 1 && val[len - 1] == '%' && num_at(val, &n))
        ui_bar(x, y + 8, 130, 8, n > 100 ? 100 : n, 100, lit, dim);
    return 0;
}

/* canvas 48 (approved 2026-11-26): a bank-2 row's label, value text (when stock leaves it blank) and small picture. A MIDI
 * device's CC rows say what the CC Mapping menu calls the slot ("CUTOFF \x7f CC 74"); values as stock writes the ones it
 * shows: a CC 0..127, a synth's send in % of 127, a macro from its centre (v - 64), Note Length in steps (60 a step),
 * Pitchbend +-100 */
static int b2_cc(s32 id) { return (u32)id < 16 && (0x61bcu >> id & 1); } /* ids 2..5, 7, 8, 13, 14 */
static int b2_kind(const struct pg *g, u32 k) /* 0 plain, 1 a synth's send, 2 a synth's macro */
{
    s32 id = g->b2id[k];
    return !b2_cc(id) || cfw_str_is(g->title[k], "CC ") ? 0 : id == 7 || id == 8 ? 1 : 2;
}
#ifdef PATCH_STEP
/* the synth trig whose Patch lock the PATCH box names: the held one, else with one whole track selected (the edit goes
 * to every trig) its first trig with a lock (hardware 2026-12-17: four trigs on Synth 2, the track selected, PATCH
 * turned: each trig's lock changed and played, the box kept stock's "Init") */
static void *b2_patch_trig(void *app)
{
    void *o;
    s16 ix;
    if (cfw_held_steps(app, &o, 0, 1))
        return o;
    u32 m = U32((char *)app + APP_CTRL + CTRL_SEL, SEL_TRACKS) & 0xffffu, len = 0;
    void *trk = m && !(m & (m - 1)) ? cfw_app_track(app, __builtin_ctz(m), &len) : 0;
    for (u32 i = 0; trk && i < len && i < NUM_STEPS; i++)
        if (cfw_step_on(o = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i)) && cfw_param(o, SP_PATCH, &ix))
            return o;
    return 0;
}
#endif
static void b2_row(const struct pg *g, u32 k, const char *lab, char *cl, char *vb, const char **card, const char **val)
{
    /* each id's role, packed: one string and the offsets */
    static const char rs[] = "\0CUTOFF\0RESO\0BIT DEPTH\0DRIVE\0DELAY\0REVERB\0ATTACK\0DECAY";
    static const u8 role[15] = {0, 0, 1, 8, 13, 23, 0, 29, 35, 0, 0, 0, 0, 42, 49};
    s32 id = g->b2id[k], v = g->b2v[k], midi = cfw_str_is(g->title[k], "CC ");
    if (b2_cc(id) && midi)
        ui_put_s(ui_put_s(ui_put_s(cl, rs + role[id]), " \x7f "), lab), *card = cl;
#ifdef PATCH_STEP
    void *o;
    s16 d = -1, ix = -1; /* a synth trig's Patch lock: its patch's name (stock's text is the synth's own patch) */
    const char *pn;
    if (id == SP_PATCH && (o = b2_patch_trig(g->app)) != 0 &&
        (cfw_param(o, SP_DEVICE, &d), d >= DEV_SYNTH0) && /* (d read even unlocked: the track's) */
        d < DEV_SYNTH0 + DEV_SYNTH_N && cfw_param(o, SP_PATCH, &ix) && ix >= 0 &&
        (pn = cfw_psw_name((u32)(d - DEV_SYNTH0), (u32)ix))) {
        *val = pn;
        return;
    }
#endif
    if (!(g->b2 >> k & 1) || (*val)[0])
        return; /* stock's own text wins */
    char *p = vb;
    *val = vb;
    if (id == 6) {
        cfw_note_name(vb, v, 1);
    } else if (id == 1) {
        cfw_len_text(vb, v);
    } else if (id == SP_CHORD && !v) {
        ui_put_s(vb, "None");
    } else {
        int kind = b2_kind(g, k);
        v = kind == 2 ? v - 64 : kind == 1 ? (v * 100 + 63) / 127 : v;
        if (v < 0 || (id == 12 && v))
            *p++ = v > 0 ? '+' : '-';
        ui_put_s(ui_put_u(p, (u32)(v < 0 ? -v : v)), kind == 1 ? "%" : "");
    }
}
static void b2_picture(s32 id, s32 v, int kind, int x, int y, u32 lit, u32 dim)
{
    if (id == 12 || kind == 2) { /* Pitchbend, a macro: from the centre */
        ui_bipolar(x, y + 8, 130, 8, kind ? v - 64 : v, kind ? 64 : 100, lit, dim);
    } else if (id == 1 || id == 15) { /* Note Length: a gate over its 64 steps, 4 a box; Program: a row of slots, its own lit */
        u32 n = id == 1 ? 16 : 8, w = 136 / n, on = id == 1 ? ((u32)(v < 0 ? 0 : v) + 239) / 240 : (u32)v & 7;
        for (u32 i = 0; i < n; i++)
            ui_rect(id == 1 ? (i < on ? lit : dim) : i == on ? lit : dim, x + (int)(i * w), y + 4, x + (int)(i * w + w) - 2,
                    y + 20, 1);
    } else if (id == SP_CHORD) { /* Chord: its notes stacked */
        for (int i = 0; v && i < 4; i++)
            ui_rect(lit, x + i * 16, y + 16 - i * 4, x + i * 16 + 12, y + 22 - i * 4, 1);
    } else if (id != 6) { /* Velocity, a CC, a macro or a send: 0..127 */
        ui_bar(x, y + 8, 130, 8, v, 127, lit, dim);
    }
}

static void rows_kit(const struct pg *g)
{
    u32 mask = U32((char *)g->app + APP_CTRL + CTRL_SEL, SEL_TRACKS) & 0xffffu, accent = UI_SUB;
    void *o;
    u8 ht;
    if (cfw_held_steps(g->app, &o, &ht, 1) && ht < NUM_TRACKS)
        accent = ui_track_color(ht);
    else if (mask && !(mask & (mask - 1)))
        accent = ui_track_color((u32)__builtin_ctz(mask));
    char lab[2][24];
    const struct cfw_tap *tp = &cfw_ram.tap; /* Tempo + Shift: Shift + top key taps (tap.c) */
    int tap = g->layer && cfw_str_eq(g->title[0], "Tempo") ? 1 + (int)(fw_millis - tp->last < 2000 ? (tp->taps > 4 ? 4 : tp->taps) : 0) : 0;
    for (u32 k = 0; k < 2; k++) {
        const int x0 = UI_LKEY_W + 3, x1 = 316, y = k ? 122 : 28, h = 90;
        int on = g->active == k;
        upper(lab[k], g->title[k], sizeof lab[k]);
        char cl[40], vb[24];
        const char *card = lab[k], *val = g->val[k];
        if (g->b2) /* a synth / MIDI track (canvas 48) */
            b2_row(g, k, lab[k], cl, vb, &card, &val);
        else if (!g->val[0][0] && !g->val[1][0] && *card) /* stock shows no value (a track without trigs): "-" */
            val = "-";
        ui_rect(on ? ui_shade(accent, 200) : UI_CARD, x0, y, x1, y + h, 4);
        if (on)
            ui_rect(accent, x0, y, x0 + 3, y + h, 0);
        ui_text(x0 + 8, y + 6, UI_S, on ? UI_TEXT : UI_SUB, 0, card); /* (no LFO chip: the pages an LFO moves have views) */
        int pw = 0; /* an icon: the value stays right of it */
        if ((g->b2 >> k & 1) && (g->b2id[k] != 15 || cfw_str_eq(g->title[k], "Program"))) /* (a synth's Patch: none) */
            b2_picture(g->b2id[k], g->b2v[k], b2_kind(g, k), x0 + 8, y + 24, on ? accent : UI_SUB, UI_CELL);
        else if (k || !g->fx_type || !cfw_fill_screen(PTR((char *)g->app + APP_LISTENER, LISTENER_UI)))
            /* (a scale fill's name on the Fill screen: no picture, Randomize's "Melodic Walk" icon is not its) */
            pw = picture(lab[k], val, x0 + 8, y + 24, on, accent);
        u32 f = UI_XL;
        while (f > UI_M && ui_text_w(f, val) > x1 - x0 - 20 - pw)
            f--;
        ui_text(x1 - 8, y + h - (int)ui_font_h(f) - (!k && tap ? 12 : 6), f, on ? UI_TEXT : UI_DIM, OPT_RIGHTX, val);
        if (!k && tap) /* Tempo with Shift held: four dots under the BPM, one lit per tap of the series */
            for (int i = 0; i < 4; i++)
                ui_rect(i < tap - 1 ? UI_TEXT : UI_GRID, x1 - 37 + i * 8, y + h - 9, x1 - 32 + i * 8, y + h - 4, 2);
    }
    /* a key tile is ~90 px tall: a name that doesn't fit shows its last word (LENGTH / MODE, TYPE / GRID); "REVERB (BIG
     * ROOM)" its name, "DECAY/RELEASE" its first part */
    const char *key[2];
    for (u32 k = 0; k < 2; k++) {
        key[k] = lab[k];
        for (char *q = lab[k]; *q; q++)
            if ((q[0] == ' ' && q[1] == '(') || q[0] == '/')
                *q = 0;
        if (ui_text_w(UI_S, lab[k]) > 80) {
            const char *sp = 0;
            for (const char *q = lab[k]; *q; q++)
                if (*q == ' ')
                    sp = q;
            if (sp && sp[1])
                key[k] = sp + 1;
        }
    }
    if (tap)
        key[0] = "TAP TEMPO";
    int pair = g->cxp && (cfw_ram.view.shift & 1); /* the Chance page, Shift: the previous / next pair (user, 2026-12-07) */
    if (pair)
        key[0] = "PREV", key[1] = "NEXT";
    ui_leftkeys(key[0], key[1], pair ? 2u : g->active, accent);
}

/* a page's left keys under the control rules: Shift held shows both extra values; a latched one (Shift + key) stays
 * shown and lit until its key is tapped again or Back; else the main values, the active one lit */
static void x_keys(const struct pg *g, const char *m0, const char *m1, const char *e0, const char *e1, u32 acc)
{
    ui_leftkeys(g->layer || g->xsel == 1 ? e0 : m0, g->layer || g->xsel == 2 ? e1 : m1,
                g->xsel ? g->xsel - 1u : g->layer ? 2u : g->active, acc);
}

/* log2 for the filter curve (no libm): exponent + quadratic on the mantissa, ~0.01 off */
static float flog2(float x)
{
    union {
        float f;
        u32 i;
    } u = {x};
    float e = (float)((s32)((u.i >> 23) & 255) - 128);
    u.i = (u.i & 0x007fffffu) | 0x3f800000u;
    return e + (-0.33582878f * u.f + 2.0f) * u.f - 0.65871759f;
}

/* the value boxes of a v3 full view (n of them): a label, the value as big as fits (then shortened with "."), an
 * optional small unit after it; the active one in the track colour. No caption lines (user, 2026-11-20). */
void cfw_v3_boxes(const char *const *lab, const char *const *val, const char *const *unit, s32 active, u32 acc, int n)
{
    const int gx0 = V3_X0, gx1 = V3_X1, bw = (gx1 - gx0 - 3 * (n - 1)) / n, by0 = 150, by1 = UI_KEYS_Y - 3;
    if (active < 0) /* none active (-1: every flag bit set, V3_SMALL too) */
        active = 0xff;
    const u32 f0 = active & V3_SMALL ? UI_L : UI_XL; /* each value its own size (user, 2026-11-29: one long value
                                                      * shrank the whole row): smaller down to 12 px, then shortened */
    for (int k = 0; k < n; k++) {
        int bx = gx0 + k * (bw + 3), on = k == (active & 0xff);
        if (on && (active & V3_EDIT)) /* being edited: framed */
            ui_rect(acc, bx - 2, by0 - 2, bx + bw + 2, by1 + 2, 6);
        ui_rect(on ? ui_shade(acc, 210) : UI_CARD, bx, by0, bx + bw, by1, 5);
        if (on)
            ui_rect(acc, bx, by0, bx + bw, by0 + 3, 0);
        ui_text(bx + 6, by0 + 8, UI_S, on ? acc : UI_SUB, 0, lab[k]);
        const char *u = unit ? unit[k] : 0;
        int uw = u && u[0] ? ui_text_w(UI_S, u) + 2 : 0, room = bw - 12 - uw;
        char v[24];
        u32 f = f0;
        while (f > UI_S && ui_text_w(f, val[k] ? val[k] : "") > room) /* (down to 12 px before it is cut: user, 2026-12-07) */
            f--;
        ui_fit(v, sizeof v, val[k], f, room); /* still too long: shortened, "Chromatic" -> "Chrom." */
        static const u8 vh[UI_FONTS] = {12, 16, 20, 26}, uy[UI_FONTS] = {0, 3, 7, 12}; /* the value's height, its unit's drop */
        int vy = by1 - 8 - vh[f];
        ui_text(bx + 6, vy, f, on ? UI_TEXT : 0xd8d8de, 0, v);
        if (uw)
            ui_text(bx + 6 + ui_text_w(f, v) + 2, vy + uy[f], UI_S, UI_SUB, 0, u);
    }
}

/* the value boxes with an LFO badge on the first two (the page's two parameters; every caller has n >= 2) when an LFO
 * moves them: right of the label, or in a narrow box under it (it ran into "CUTOFF"; the row's values then at most
 * 20 px, V3_SMALL) */
static void v3_boxes_mod(const struct pg *g, const char *const *lab, const char *const *val, const char *const *unit,
                         s32 active, u32 acc, int n)
{
    const int bw = (V3_X1 - V3_X0 - 3 * (n - 1)) / n;
    char tb[2][16];
    int tw[2] = {0, 0}, beside[2] = {0, 0};
    for (int k = 0; k < 2; k++)
        if (g->mod_on[k]) {
            tw[k] = ui_text_w(UI_S, lfo_tag(g->mod_on[k], tb[k]));
            beside[k] = ui_text_w(UI_S, lab[k]) + tw[k] + 24 <= bw;
            if (!beside[k])
                active |= V3_SMALL;
        }
    const char *v[4], *un[4];
    int none = !g->val[0][0] && !g->val[1][0]; /* stock shows no value (no track to edit: stress 602): "-", not a
                                                * value of ours made from its empty bar */
    for (int k = 0; k < n; k++)
        v[k] = none && k < 2 ? "-" : val[k], un[k] = (none && k < 2) || !unit ? 0 : unit[k];
    cfw_v3_boxes(lab, v, un, active, acc, n);
    for (int k = 0; k < 2; k++)
        if (g->mod_on[k]) {
            int bx = V3_X0 + k * (bw + 3);
            ui_chip(beside[k] ? bx + bw - 14 - tw[k] : bx + 6, beside[k] ? 155 : 173, UI_S, 0, UI_AMBER, tb[k]);
        }
}

/* ---- presets and names -----------------------------------------------------------------------
 * Presets go through the stock apply function (the one the firmware's own preset rows call); the project is marked
 * changed. */
extern void fw_fx_preset(void *fx, u32 type, u32 index);   /* type 0 reverb, 1 delay, 2 limiter */
extern const u32 fw_delay_presets[], fw_reverb_presets[], fw_limiter_presets[]; /* {params *, name *} */
extern const char *const fw_sat_names[], *const fw_scale_names[];

static void *project(const struct pg *g) { return PTR((char *)g->app + APP_PATMGR, PM_PROJECT); }

#ifdef CFW_SELFTEST
/* the self test's clean-up (selftest.c c_home): Back still has something to close (1: a knob view, the sample view, the
 * synth editor, an FX / MIDI FX editor, the Slicer's PLACE) or to let go of (2: a latched extra value, ENGINE) */
u32 cfw_pages_open(void)
{
    const struct pg *g = pg_valid();
    u32 sl = cfw_slicer_state();
    return g ? ((g->in_view | g->smpview | g->sed | g->fxe | cfw_mfx_open() | (sl & 1)) ? 1u : 0u) | (g->xsel || (sl & 2) ? 2u : 0u)
             : 0;
}
#endif

u32 cfw_pages_track(void)
{
    const struct pg *g = pg_valid();
    return g && g->home ? cfw_home_track(g->home) : NUM_TRACKS;
}
u32 cfw_pages_track_now(void) /* (stock's scale helpers ask before the home's next scan) */
{
    const struct pg *g = pg_valid();
    return g && g->home ? cfw_home_track_now(g->home) : NUM_TRACKS;
}

/* by PK_REVERB.. PK_ROOT: the choices, where the project keeps the choice (Saturation: a u8, the rest u32) and the names
 * (stock's preset tables are {params *, name *} pairs) */
static const u8 pk_n[6] = {11, 20, 18, 5, SCALES, 12}, pk_stride[6] = {2, 2, 2, 1, 1, 1};
_Static_assert(PK_REVERB == 1 && PK_DELAY == 2 && PK_LIMITER == 3, "pk_off, FX_PRESET, the FX editor's e");
static const u16 pk_off[6] = {PROJ_REVERB_PRESET, PROJ_DELAY_PRESET, PROJ_LIMITER_PRESET, 0, PROJ_SCALE, PROJ_ROOT}; /* (PK_SAT: sat_of) */
static const char *const *const pk_names[6] = {(const char *const *)fw_reverb_presets + 1, (const char *const *)fw_delay_presets + 1,
                                               (const char *const *)fw_limiter_presets + 1, fw_sat_names, fw_scale_names, cfw_note_names};
#define pk_count(k) ((u32)pk_n[(k) - 1])

static const char *pk_name(u32 k, u32 i) { return pk_names[k - 1][i * pk_stride[k - 1]]; }

static u32 pk_raw(const struct pg *g, u32 k) /* the stored index: pk_count(k) and up = the custom values ("User") */
{
    if (k == PK_SAT) { /* the track's drive TYPE (Overdrive+, stock's drive, stored 0) */
        const u8 *s = sat_of(g);
        return ((s ? *s : 0u) + 4u) % 5u;
    }
    void *pr = project(g);
    return cfw_ptr_ok(pr) ? U32(pr, pk_off[k - 1]) : 0;
}

static u32 pk_get(const struct pg *g, u32 k)
{
    u32 v = pk_raw(g, k);
    return v < pk_count(k) ? v : 0;
}

static void pk_set(const struct pg *g, u32 k, u32 v) /* k: PK_SAT or a stock preset (PK_REVERB, PK_DELAY, PK_LIMITER) */
{
    if (k == PK_SAT) { /* the track's drive TYPE (svf.c; stock's master Saturation stays in its Master FX menu) */
        u8 *s = sat_of(g);
        if (s) {
            *s = (u8)((v + 1) % 5);
            cfw_mod_touch();
        }
        return;
    }
    void *pr = project(g), *fx = PTR((char *)g->app + APP_MENU_CTX, MENU_CTX_FX);
    if (!cfw_ptr_ok(pr) || !cfw_ptr_ok(fx))
        return;
    U32(pr, pk_off[k - 1]) = v;
    fw_fx_preset(fx, k - 1, v); /* (stock's 0 reverb, 1 delay, 2 limiter) */
    CFW_DIRTY((char *)g->app + APP_CTRL, A);
}

/* The stock page titles name the current preset ("Reverb (Big Room)") but are only formatted when
 * the page is built, so after a pick the title would show the old one until the page is left. Each
 * title "<Reverb | Delay | Limiter | Overdrive> (<name>)" whose name is an entry of that list but not
 * the current one gets the current name (the text buffer is the stock 33-byte one). */
static int pk_from_title(const char *t, u32 *plen)
{
    static const char *const pre[4] = {"Reverb (", "Delay (", "Limiter (", "Overdrive ("};
    static const u8 kind[4] = {PK_REVERB, PK_DELAY, PK_LIMITER, PK_SAT};
    for (u32 i = 0; i < 4; i++)
        if (cfw_str_is(t, pre[i])) {
            *plen = slen(pre[i]);
            return kind[i];
        }
    return PK_NONE;
}

/* nm is the len characters at t, whole */
static int name_is(const char *nm, const char *t, u32 len)
{
    u32 j = 0;
    while (j < len && nm[j] == t[j])
        j++;
    return j == len && !nm[j];
}

static void fix_titles(struct pg *g, void *pscr, void *disp)
{
    void *pr = project(g);
    if (!cfw_ptr_ok(pr))
        return;
    for (u32 k = 0; k < 2; k++) {
        u32 st = U32(pscr, PSCR_SLOTS + 4 * k);
        char *t = (char *)cfw_wtext(cfw_slot_w(disp, st)); /* (written only when it names a preset) */
        u32 n;
        int pk = pk_from_title(t, &n);
        if (!pk)
            continue;
        u32 e = n; /* the name in the parentheses: t[n .. e) */
        while (e < 31 && t[e] && t[e] != ')')
            e++;
        if (t[e] != ')' || t[e + 1])
            continue;
        u32 ix = pk_raw(g, (u32)pk);
        const char *cur = ix < pk_count((u32)pk) ? pk_name((u32)pk, ix) : "User"; /* (as the editor names it) */
        u32 len = e - n, known = 0, cl = slen(cur);
        for (u32 i = 0; i < pk_count((u32)pk) && !known; i++)
            known = name_is(pk_name((u32)pk, i), t + n, len);
        if (!known || n + cl + 1 > 32 || name_is(cur, t + n, len))
            continue;
        cfw_copy(t + n, cur, cl);
        t[n + cl] = ')';
        t[n + cl + 1] = 0;
        VFN(disp, DISP_REFRESH, void, u32)(disp, st);
    }
}

/* Shift + encoder moves further, everywhere. On a knob page stock's Shift means fine adjustment on
 * some parameters (it would undo the speed-up), so the event goes on without its Shift flag. The page
 * itself shows for a moment, so the value that moved can be seen. */

static s32 shift_mult(void *app, void *pscr)
{
    u32 knob = U32((char *)app + APP_CTRL, CTRL_KNOB), bottom = U8(pscr, PSCR_ACTIVE) ? 1 : 0;
    if (knob == 1 && !bottom)
        return 12; /* Note: full octaves */
    /* short lists: Folder, Chance / Action, Bit Depth, Randomize, Track Length / Play Mode, Repeat, Move */
    if ((knob == 2 && bottom) || (knob == 8 && bottom) || knob == 4 || knob == 9 || knob == 10 || knob == 13 || knob == 14)
        return 4;
    return 10;
}

/* stock's encoder turn n with its Shift flag off (stock's Shift is fine adjustment on some parameters) */
static void enc_plain(void *l, u32 a, s32 n, u32 c)
{
    u8 flag = U8(l, LISTENER_SHIFT);
    U8(l, LISTENER_SHIFT) = 0;
    fw_in_encoder(l, a, (u32)n, c);
    U8(l, LISTENER_SHIFT) = flag;
}

void cfw_encoder_shift(void *l, u32 a, u32 b, u32 c)
{
    void *app = (char *)l - APP_LISTENER, *ui = PTR(l, LISTENER_UI);
    void *pscr = cfw_ptr_ok(ui) ? cfw_param_screen(ui) : 0;
    struct pg *g = pg_valid();
    if (!pscr) { /* menus and lists */
        fw_in_encoder(l, a, (u32)((s32)b * 5), c);
        return;
    }
    if (g)
        g->enc_ms = fw_millis;
    enc_plain(l, a, cfw_pages_filter_clamp((s32)b * shift_mult(app, pscr), KNOB_ENC), c);
}

/* Filter TYPE per track (mod_save ftype / famt, saved with the project): the stock filter is one bipolar cutoff (below 0
 * low-pass, above high-pass, 0 none). Bipolar = stock; LP / HP keep the cutoff on their side (knob and encoder clamped
 * there, cfw_pages_filter_clamp), the amount carried over; Off holds 0 and keeps the amount for the next type. Band-pass
 * and 24 dB come with the new filter engine. Changes go in as stock encoder clicks on the cutoff row (its edit, undo
 * and sound), stock's Shift flag off. */
static const char *const ft_name[5] = {"B.POL", "LP", "HP", "OFF", "BP"};
static const u8 ft_order[5] = {FT_LP, FT_HP, FT_BP, FT_BI, FT_OFF}; /* TYPE's order (user): LP, HP, BP, Bipolar, Off */

/* a track's kept Filter amount, beside its TYPE in mod_save (famt[t] from &ftype[t]) */
#define FAMT(ft) ((ft) + __builtin_offsetof(struct mod_save, famt) - __builtin_offsetof(struct mod_save, ftype))
static void cutoff_clicks(struct pg *g, s32 n)
{
    void *l = (char *)g->app + APP_LISTENER, *ui = PTR(l, LISTENER_UI), *pscr = cfw_ptr_ok(ui) ? cfw_param_screen(ui) : 0;
    if (!pscr || !n)
        return;
    u8 act = U8(pscr, PSCR_ACTIVE);
    U8(pscr, PSCR_ACTIVE) = 0;
    enc_plain(l, 0, n, 0);
    U8(pscr, PSCR_ACTIVE) = act;
    g->raw[0] += n * 100; /* until the page is read again */
}

/* stock's cutoff: raw[0] without the LFO's live offset (the visual shows what sounds; the clamps and the type change
 * work on stock's value, which the turns move) */
static s32 cutoff_of(const struct pg *g) { return g->raw[0] - (g->mod_on[0] ? cfw_mod_live(MT_FILTER) : 0); }

static void filter_type_step(struct pg *g, s32 d) /* TYPE d along ft_order (clamped at its ends) */
{
    u8 *ft = ftype_of(g);
    if (!ft)
        return;
    s32 i = 0;
    while (i < 4 && ft_order[i] != (*ft & 7))
        i++;
    i += d;
    u8 *am = FAMT(ft);
    s32 c = cutoff_of(g), a = c < 0 ? -c : c, ty = ft_order[i < 0 ? 0 : i > 4 ? 4 : i];
    if (a >= 100)
        *am = (u8)(a / 100);
    s32 amt = (*am ? *am : 50) * 100, want = ty == FT_LP ? -amt : ty == FT_HP || ty == FT_BP ? amt : ty == FT_OFF ? 0 : c ? c : amt; /* (Bipolar from Off: the kept amount, HP side) */
    *ft = (u8)(ty | (*ft & FT_24));
    cfw_mod_touch();
    cutoff_clicks(g, (want - c) / 100);
}

/* ---- the control rules (user, 2026-12-05), Shift's half: holding Shift relabels the left keys with the page's two
 * extra values, each in a box; Shift + a key latches one (its box lit, 2026-12-07), the encoder and the page's knob
 * turn it, Shift held or not, until the key is tapped again or Back (cfw_pages_input). Nothing latched: Shift + encoder
 * is stock's bigger steps (Note: octaves). Note ROOT / SCALE, Filter TYPE / SLOPE, Overdrive TYPE / BITS, Attack / Decay
 * SUSTAIN / RELEASE. */
static int x_page(u32 p) { return p == PG_NOTE || p == PG_FILTER || p == PG_DRIVE || p == PG_ENV; }
static u32 x_knob(u32 p) { return p == PG_NOTE ? 1 : p == PG_FILTER ? 11 : p == PG_DRIVE ? 8 : 12; }
static void x_turn(struct pg *g, u32 k, s32 d) /* k 0 the top key's value, 1 the bottom's; d the turn */
{
    struct mod_save *ms = cfw_mod_save_data();
    u8 *p;
    s32 m = 100;
    if (g->page == PG_FILTER && !k) {
        filter_type_step(g, d);
        return;
    }
    if (g->page == PG_DRIVE && !k) { /* the track's drive TYPE (svf.c) */
        s32 n = (s32)pk_get(g, PK_SAT) + d;
        pk_set(g, PK_SAT, (u32)(n < 0 ? 0 : n > 4 ? 4 : n));
        return;
    }
    if (g->page == PG_NOTE) { /* the track's root / scale ("Project" first; scale.c) */
        p = tk_of(g, k ? PK_SCALE : PK_ROOT);
        m = k ? SCALES : 12;
    } else if (g->page == PG_FILTER) { /* SLOPE: right 24 dB, left 12 */
        if ((p = ftype_of(g)) != 0)
            *p = (u8)(d > 0 ? *p | FT_24 : *p & ~FT_24);
        cfw_mod_touch();
        return;
    } else if (g->page == PG_DRIVE) {
        p = crush_of(g), m = 12;
    } else {
        p = ms ? (k ? ms->rel : ms->sus) + env_track(g) : 0;
    }
    if (!p)
        return;
    s32 n = (s32)*p + d;
    *p = (u8)(n < 0 ? 0 : n > m ? m : n);
    void *pr = project(g);
    if (g->page == PG_NOTE && k && *p > 1 && cfw_ptr_ok(pr)) /* a scale but Chromatic: the Scale Filter on (as before) */
        U8(pr, PROJ_SCALE_FILTER) = 1, CFW_DIRTY((char *)g->app + APP_CTRL, A);
    cfw_mod_touch();
}

/* encoder / knob clicks: the Filter page's cutoff kept on the track's type's side, Bit Depth turned round (hooks.c,
 * pages.c) */
s32 cfw_pages_filter_clamp(s32 d, u32 knob)
{
    struct pg *g = pg_valid();
    if (g && g->page == PG_DRIVE && g->active == 1 && (knob == 8 || knob == KNOB_ENC))
        return knob == KNOB_ENC ? -d : (d < 0) - (d > 0); /* Bit Depth is the decimator: turning right = more of it (16
                                                            * bits = off; hardware 2026-11-24); the knob one step a click
                                                            * (stock's knob sends the movement cubed: 1, 8, 27) */
    if (knob != 11 && knob != KNOB_ENC)
        return d;
    u8 *ft = g ? ftype_of(g) : 0;
    u32 ty = ft ? *ft & 7 : FT_BI;
    if (!ft || ty == FT_BI)
        return d;
    if (g->page != PG_FILTER) /* (Knob Touch Turn Only: the turn that opens the page, its cutoff not read yet: it opens
                               * the page only) */
        return knob == 11 && !g->b2 ? 0 : d;
    if (g->active)
        return d;
    if (ty == FT_OFF)
        return 0;
    s32 c = cutoff_of(g), lo = ty == FT_LP ? -10000 : 100, hi = ty == FT_LP ? -100 : 10000, n = c + d * 100;
    n = n < lo ? lo : n > hi ? hi : n;
    d = (n - c) / 100;
    g->raw[0] += d * 100;
    return d;
}

static void mix_next(struct pg *g) /* the highlight to the next selected track (wrapping) */
{
    for (u32 k = 1; k <= 16; k++) {
        u32 t = (g->mix_sel + k) & 15;
        if (g->mixm >> t & 1) {
            g->mix_sel = (u8)t;
            return;
        }
    }
}

/* the highlighted track's volume + d (0 .. 10000, 7600 = 0 dB) on all its trigs, as stock's Volume knob writes it;
 * one undo step per second of turning */
static void mix_set(struct pg *g, s32 d)
{
    u32 t = g->mix_sel;
    s32 nv = g->mix[t] + d;
    u32 len = 0;
    void *ctrl = (char *)g->app + APP_CTRL, *trk = g->mix[t] != -32768 ? cfw_app_track(g->app, (int)t, &len) : 0;
    if (!trk)
        return;
    nv = nv < 0 ? 0 : nv > 10000 ? 10000 : nv;
    if (fw_millis - g->mix_edit_ms > 1000)
        cfw_edit_begin(ctrl, "Volume");
    g->mix_edit_ms = fw_millis;
    cfw_edit_lock();
    for (u32 i = 0; i < len && i < NUM_STEPS; i++) {
        void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
        if (cfw_step_on(st))
            VFN(st, STEP_VT_SET_PARAM, void, int, int)(st, SP_VOLUME, (int)nv);
    }
    cfw_edit_unlock();
    g->mix[t] = (s16)nv;
}

/* ---- the FX page's Shift editors (2026-11-24): Shift + top key = Reverb, Shift + bottom key = Delay. Row 0 picks a stock
 * preset; the other rows are the effect's own parameters. Editing one copies the preset into stock's custom slot (the
 * project's custom values, saved with the project: RE_NOTES "Reverb / Delay") and selects it (index = the preset
 * count). Reverb slot order = ids [2,1,4,3]: damping, size, decay, pre-delay; Delay [2,1,3,4,5]: time (division),
 * feedback, ping-pong, line rate (lo-fi), low-pass Hz. */
#define FX_PRESET(e) pk_off[(e) - 1] /* editor e (1 reverb, 2 delay = PK_REVERB, PK_DELAY): its preset */
static const u8 fx_rev_ord[4] = {1, 2, 0, 3};                /* row 1.. -> slot index: SIZE, DIFFUSE, DAMP, PRE-DELAY (stock ids 1, 4, 2, 3: Size = the loop's decay, Diffusion = the allpasses; reverb RE 2026-12-15) */
static const char *const fx_lab[2][5] = {{"SIZE", "DIFFUSE", "DAMP", "PRE-DLY", 0}, {"TIME", "FDBK", "P-PONG", "LO-FI", "TONE"}};
static const char *put_hz(char *b, u32 hz) /* "689" Hz, "5.5" kHz: the number into b, its unit returned (drawn small) */
{
    char *q = ui_put_u(b, hz >= 1000 ? hz / 1000 : hz);
    if (hz >= 1000)
        *q++ = '.', ui_put_u(q, hz / 100 % 10);
    return hz >= 1000 ? "kHz" : "Hz";
}
/* the Bit Depth knob's value as the decimator's rate (svf.c: 16 off, each step down 1 / sqrt 2): into b ("5.5"), its
 * unit returned ("kHz") */
static const char *dec_text(char *b, s32 bits)
{
    u32 d = bits >= 4 && bits < 16 ? (u32)(16 - bits) : 0;
    if (!d)
        return ui_put_s(b, "Off"), (const char *)0;
    return put_hz(b, dec_hz(d));
}
static const char *const fx_div[19] = {"8", "6", "4", "3", "2", "3/2", "1", "3/4", "1/2", "3/8", "1/3", "1/4", "3/16", "1/6", "1/8", "1/12", "1/16", "1/24", "1/32"};

static s32 *fx_vals(const struct pg *g, u32 e) /* the custom values (s32 each) */
{
    void *pr = project(g);
    return cfw_ptr_ok(pr) ? (s32 *)((char *)pr + PROJ_FX_CUSTOM + (e == 2 ? 0x10 : 0)) : 0;
}

static void fx_edit(struct pg *g, s32 d, int knob)
{
    u32 e = g->fxe, k = e, cust = pk_count(k), r = g->fxrow;
    void *pr = project(g), *fxo = PTR((char *)g->app + APP_MENU_CTX, MENU_CTX_FX);
    s32 *cv = fx_vals(g, e);
    if (!cv || !cfw_ptr_ok(fxo))
        return;
    u32 cur = U32(pr, FX_PRESET(e));
    if (knob && (!r || (e == 2 && r == 1))) /* the knob on a list (the preset, Delay TIME): one entry a click (it
                                             * sends the movement cubed: 1, 8, 27) */
        d = (d > 0) - (d < 0);
    if (!r) { /* a stock preset (from Custom: the first) */
        s32 n = cur >= cust ? (d > 0 ? 0 : (s32)cust - 1) : (s32)cur + d;
        pk_set(g, k, (u32)(n < 0 ? 0 : n >= (s32)cust ? (s32)cust - 1 : n));
        return;
    }
    if (cur < cust) { /* first edit: the preset's values into the custom slot */
        const s16 *pv = (const s16 *)(e == 1 ? fw_reverb_presets : fw_delay_presets)[2 * cur];
        for (u32 i = 0; i < (e == 1 ? 4u : 5u); i++)
            cv[i] = pv[i];
    }
    s32 *p = &cv[e == 1 ? fx_rev_ord[r - 1] : r - 1], v = *p;
    if (e == 2 && r == 1)
        v = v - d < 0 ? 0 : v - d > 18 ? 18 : v - d; /* clockwise = longer (lower index) */
    else if (e == 2 && r == 3)
        v = d > 0;
    else if (e == 2 && r == 5)
        v = v + v * d / 16 + d, v = v < 100 ? 100 : v > 20000 ? 20000 : v; /* ~6 % a click */
    else
        v += (e == 2 && r == 4 ? -d : d) * 328, v = v < 0 ? 0 : v > 32767 ? 32767 : v; /* 1 % a click (LO-FI: the line
                                                                                     * rate shown inverted, row below) */
    *p = v;
    U32(pr, FX_PRESET(e)) = cust;
    U8(pr, PROJ_FX_CUSTOM_SET) = 1; /* the custom values are set (stock fills them from the presets otherwise) */
    fw_fx_preset(fxo, e - 1, cust);
    CFW_DIRTY((char *)g->app + APP_CTRL, A);
}

/* row r (1..) of the Reverb (e 1) / Delay (2) editor: the preset's own value, or the custom slot's */
static s32 fx_raw(const struct pg *g, u32 e, u32 r)
{
    u32 cur = U32(project(g), FX_PRESET(e)), i = e == 1 ? fx_rev_ord[r - 1] : r - 1;
    const s32 *cv = fx_vals(g, e);
    if (cur < pk_count(e))
        return ((const s16 *)(e == 1 ? fw_reverb_presets : fw_delay_presets)[2 * cur])[i];
    return cv ? cv[i] : 0;
}

static const char *fx_text(const struct pg *g, u32 e, u32 r, char *b) /* the value into b, its unit returned */
{
    if (e == 3) { /* BITS: those kept */
        const u8 *p = crush_of(g);
        u32 v = p ? *p : 0;
        return v ? (ui_put_u(b, 16 - v), "bits") : (ui_put_s(b, "Off"), (const char *)0);
    }
    u32 k = e, cur = U32(project(g), FX_PRESET(e));
    if (!r || !fx_vals(g, e))
        return ui_put_s(b, !r && cur < pk_count(k) ? pk_name(k, cur) : "User"), (const char *)0;
    s32 v = fx_raw(g, e, r);
    if (e == 2 && r == 1)
        return ui_put_s(b, fx_div[v < 0 ? 0 : v > 18 ? 18 : v]), v <= 5 ? "steps" : "step";
    if (e == 2 && r == 3)
        return ui_put_s(b, v ? "On" : "Off"), (const char *)0;
    if (e == 2 && r == 5)
        return put_hz(b, (u32)v);
    /* pre-delay: 0 .. 5000 samples at 44.1 kHz; the line rate 1 .. 0.5: shown as the lo-fi amount */
    ui_put_u(b, (u32)(e == 1 && r == 4 ? v * 113 / 32767 : e == 2 && r == 4 ? 100 - v * 100 / 32767 : (v * 100 + 16383) / 32767));
    return e == 1 && r == 4 ? "ms" : "%";
}

/* a reverb tail in the box (x0, y0) .. (x1, y1): from height d off the floor, times k every 64th of the width, filled */
static void tail(int x0, int y0, int x1, int y1, float d, float k, u32 c, u32 lw)
{
    s16 pts[2 * 65];
    for (u32 n = 0; n <= 64; n++, d *= k) {
        pts[2 * n] = (s16)((x0 + (int)n * (x1 - x0) / 64) * SUB);
        pts[2 * n + 1] = (s16)(((float)y1 - d) * SUB);
    }
    ui_fill_below(pts, 65, x0, y0, x1, y1, c, 60);
    ui_curve(pts, 65, c, lw);
}

/* the Reverb / Delay editor (user, 2026-11-24: like the Filter page): the effect's picture with the preset over it,
 * four boxes under it (Reverb SIZE DECAY DAMP PRE-DELAY, Delay TIME FEEDBACK LO-FI TONE; Delay's PING-PONG a chip in the
 * picture). The encoder moves along the rows (the preset first), a click edits the row (framed; turning changes it),
 * another click or Back stops; a click on PING-PONG flips it. Back again or the same key = the page. */
static void fx_draw(const struct pg *g)
{
    const u32 acc = UI_LIGHT, e = g->fxe, r = g->fxrow;
    const int gx0 = V3_X0, gx1 = 316, x0 = gx0 + 10, x1 = gx1 - 10, y0 = V3_Y0 + 30, y1 = V3_Y1 - 8;
    static const u8 row[2][4] = {{1, 2, 3, 4}, {1, 2, 4, 5}};
    char b[4][16], pn[24];
    ui_rect(UI_BG, gx0, V3_Y0, gx1, V3_Y1, 6);
    fx_text(g, e, 0, pn);
    int pw = ui_text_w(UI_S, "PRESET") + 8;
    if (!r) /* the preset row: highlighted (framed while being edited) */
        ui_rect(g->fxon ? acc : ui_shade(acc, 200), x0 - 5, V3_Y0 + 1, x0 + pw + ui_text_w(UI_M, pn) + 5, V3_Y0 + 22, 4);
    ui_text(x0, V3_Y0 + 6, UI_S, !r && g->fxon ? 0 : r ? UI_SUB : UI_TEXT, 0, "PRESET");
    ui_text(x0 + pw, V3_Y0 + 3, UI_M, !r && g->fxon ? 0 : r ? UI_DIM : UI_TEXT, 0, pn);
    float a1 = (float)fx_raw(g, e, 1) / 32767.0f, a2 = (float)fx_raw(g, e, 2) / 32767.0f;
    if (e == 1) { /* the tail: as high as SIZE, falling off slower with more DECAY */
        tail(x0, y0, x1, y1, (0.25f + 0.75f * a1) * (float)(y1 - y0), 0.86f + 0.135f * a2, acc, 24);
    } else { /* the echoes: spaced by TIME, each FEEDBACK of the one before, side to side with PING-PONG */
        s32 tv = fx_raw(g, 2, 1), pp = fx_raw(g, 2, 3), cy = (y0 + y1) / 2, sp = 10 + (18 - (tv < 0 ? 0 : tv > 18 ? 18 : tv)) * 3;
        float h = 1.0f;
        ui_line(UI_CELL, x0, cy, x1, cy, 12);
        for (int x = x0 + 4, i = 0; x < x1 && h > 0.04f; x += sp, i++, h *= 0.15f + 0.8f * a2) {
            int eh = (int)(h * (float)(y1 - y0) / 2);
            ui_rect(i ? ui_shade(acc, 200) : acc, x - 3, pp && (i & 1) ? cy : cy - eh, x + 3, pp && (i & 1) ? cy + eh : cy, 2);
        }
        ui_chip(x1 - ui_text_w(UI_S, "P-PONG") - 14, V3_Y0 + 3, UI_S, r == 3 ? 0 : pp ? UI_TEXT : UI_DIM, r == 3 ? acc : UI_CELL,
                "P-PONG"); /* (user, 2026-12-07: PING-PONG is 76 px, the row holds 64) */
    }
    const char *lb[4], *val[4], *un[4];
    s32 act = -1;
    for (u32 i = 0; i < 4; i++) {
        u32 rr = row[e - 1][i];
        lb[i] = fx_lab[e - 1][rr - 1];
        un[i] = fx_text(g, e, rr, b[i]);
        val[i] = b[i];
        if (rr == r)
            act = (s32)i;
    }
    cfw_v3_boxes(lb, val, un, act | (g->fxon ? V3_EDIT : 0), acc, 4);
    ui_leftkeys("REVERB", "DELAY", e - 1, acc);
}

/* ---- input: pattern colours, the Fill screen's encoder, then every input the panel sees (cfw_pages_input) ---- */

/* Pattern colours (user, 2026-12-01): in pattern mode, hold a pattern pad and turn the encoder. Stock switches (or
 * queues) a pattern on the pad's release and turns the tempo with the encoder, so the press is held back: a turn before
 * the release colours that pattern (None + the 12 palette colours, mod_save pcol) and stock sees none of the hold; a
 * release without a turn, or any other input meanwhile, gives stock the press first (then what came). */
static void pc_flush(struct pg *g)
{
    if (g->pc_held && !g->pc_turned)
        fw_in_pad((char *)g->app + APP_LISTENER, g->pc_held - 1u, 0, 0);
    if (g->pc_turned) /* (its release is still ours) */
        return;
    g->pc_held = 0;
}

static int pc_input(struct pg *g, u32 kind, u32 id, u32 val)
{
    if (!pat_mode(g->app)) {
        g->pc_held = 0;
        return 0;
    }
    u32 row = id / LED_COLS, col = id % LED_COLS, held = g->pc_held;
    if (kind == IN_PAD && held == id + 1) { /* the held pad: its release (a press again, pressure: nothing) */
        if (val != IN_RELEASE)
            return 1;
        g->pc_held = 0;
        if (g->pc_turned)
            return 1;
        fw_in_pad((char *)g->app + APP_LISTENER, id, 0, 0); /* a tap: the held-back press, then this release */
        return 0;
    }
    if (kind == IN_PAD && val == IN_PRESS && !held && row < PAD_ROWS && col < PAD_COLS) {
        g->pc_held = (u8)(id + 1), g->pc_turned = 0;
        return 1;
    }
    struct mod_save *ms = cfw_mod_save_data();
    if (kind == IN_ENC && held && ms) { /* (held: a pad of the grid, above) */
        u32 k = (held - 1u) / LED_COLS * PAD_COLS + (held - 1u) % LED_COLS;
        s32 n = ((s32)ms->pcol[k] + (s32)val) % (TRACK_PAL + 1);
        ms->pcol[k] = (u8)(n < 0 ? n + TRACK_PAL + 1 : n);
        cfw_mod_touch();
        g->pc_turned = 1;
        void *mode = PTR((char *)g->app + APP_CTRL, CTRL_MODE);
        if (cfw_ptr_ok(mode)) /* that pad, now */
            VFN(mode, MODE_VT_PAD_REFRESH, void, int, int)(mode, (int)(k / PAD_COLS), (int)(k % PAD_COLS));
        return 1;
    }
    if (held && kind != IN_ENC)
        pc_flush(g); /* anything else: stock gets the press first */
    return 0;
}

/* the Fill screen's encoder: TYPE turned on past Random+ = the scale fills (fill.c), stock stays on Random+ */
u32 cfw_pages_fillx(u32 *v)
{
    const struct pg *g = pg_valid();
    *v = g && g->fx_val > 0 ? (u32)g->fx_val : 0; /* (a turn below 0 is clamped at the next tick: a Fill first) */
    return g ? g->fx_type : 0;
}

static int fill_turn(struct pg *g, s32 d)
{
    void *ui = PTR((char *)g->app + APP_LISTENER, LISTENER_UI), *fs = cfw_ptr_ok(ui) ? cfw_fill_screen(ui) : 0;
    if (!fs)
        return 0;
    if (U8(fs, PSCR_ACTIVE)) { /* the second row */
        if (!g->fx_type)
            return 0;
        g->fx_val = (s8)(g->fx_val + d); /* (clamped by fill.c at the next tick) */
        return 1;
    }
    if (!g->fx_type && (U32(fs, FILL_TYPE) != FILL_RANDOM_PLUS || d <= 0))
        return 0;
    s32 e = (s32)g->fx_type + d;
    g->fx_type = (u8)(e < 0 ? 0 : e > FILLX_N ? FILLX_N : e), g->fx_val = 0;
    return 1;
}

static void redraw(struct cfw_view *v) { VFN(v->disp, DISP_REFRESH, void, u32)(v->disp, (u32)v->slot); }

int cfw_pages_input(u32 kind, u32 id, u32 val)
{
    struct cfw_view *v = &cfw_ram.view;
    struct pg *g = pg_valid();
    if (!(kind == IN_ENC && g && g->in_view) && cfw_iso_input(kind, id, val)) /* the isometric keyboard (iso.c); with a
                                       * knob's page open the encoder is the page's (a patch, a sample; GitHub issue 2) */
        return 1;
    if ((kind == IN_KNOB || kind == IN_TOUCH) && (cfw_slicer_state() & 4) && !(g && g->page == PG_SE && id == SE_KNOB))
        return 1; /* a slice pad held: no other knob edits the track behind it */
    if (!g || !g->app)
        return 0;
    if (g->eat_back && kind == IN_KEY && id == BTN_BACK && val != IN_PRESS) /* the hold / release of a Back press
                                                                           * FreePlay took (stock's: Live Rec) */
        return g->eat_back = val != IN_RELEASE, 1;
    /* the lock trig (chance.c hold_input): a step pad held (not the Slicer's pads), the encoder clicked. A pad: 0, stock's
     * after it; its release also with Shift down, or the hold stays set */
    if (kind == IN_KEY && id == BTN_CLICK && val == IN_PRESS)
        g->cxc = 0;
    else if (g->cxc && kind == IN_KEY && id == BTN_CLICK) /* (else stock's Menu on the release) */
        return g->cxc = val != IN_RELEASE, 1;
    if ((kind == IN_PAD ? !(val == IN_PRESS && slicer_view(g->app, g->home, g->page)) : kind == IN_KEY && id == BTN_CLICK) &&
        (!v->shift || (kind == IN_PAD && val == IN_RELEASE)) && cfw_chance_input(g->app, &g->cxh, 0, kind | 0x80, id, val)) {
        g->cxc = kind == IN_KEY && val == IN_PRESS;
        return 1;
    }
    if ((kind == IN_PAD || kind == IN_ENC || g->pc_held) && pc_input(g, kind, id, val))
        return 1;
    if (kind == IN_ENC && fill_turn(g, (s32)val))
        return 1;
#ifdef SYNTH_ED
    if (kind == IN_TOUCH && !(g->sed && g->page == PG_SYNTH)) /* a knob touch (hooks.c): only the synth editor's */
#else
    if (kind == IN_TOUCH)
#endif
        return 0;
    if (v->shift && pat_mode(g->app))
        return 0;
    /* Shift + a step pad selects that trig (and keeps it selected). Stock does that only with no track selected: with
     * one selected it takes the step out of the track's selection instead, so the trig never counted as selected
     * (hardware, 2026-11-20). The selected tracks are let go first, by their own select pads (Shift up meanwhile). */
    if (kind == IN_PAD && val == IN_PRESS && v->shift && id % LED_COLS < PAD_COLS && v->wmode != WMODE_LFO) {
        void *ctrl = (char *)g->app + APP_CTRL, *mode = PTR(ctrl, CTRL_MODE), *l = (char *)g->app + APP_LISTENER;
        u32 mask = U32((char *)ctrl + CTRL_SEL, SEL_TRACKS) & 0xffffu;
        if (mask && cfw_is_step_grid(mode)) {
            u32 bank = U8(mode, MODE_BANK) ? 8u : 0u;
            fw_in_button(l, BTN_SHIFT, IN_RELEASE, 0);
            mask = U32((char *)ctrl + CTRL_SEL, SEL_TRACKS) & 0xffffu; /* (a quick Shift: its release let go of them) */
            for (u32 r = 0; r < PAD_ROWS; r++)
                if ((mask >> (r + bank)) & 1) {
                    fw_in_pad(l, r * LED_COLS + SELECT_COL, 0, 0);
                    fw_in_pad(l, r * LED_COLS + SELECT_COL, 1, 0);
                }
            fw_in_button(l, BTN_SHIFT, IN_PRESS, 0);
            fw_in_button(l, BTN_SHIFT, IN_HOLD, 0); /* held again (stock acts on Shift held) */
        }
    }
    /* the home's left keys (approved step 17): LFO = tap: Menu > LFO; held + turn a knob: LFO 1's amount on that knob's
     * parameter for the home track (Shift: LFO 2). SAMPLE = held: the folder list, the encoder steps through it. */
    if (g->page == PG_HOME && v->wmode == WMODE_PAGE && cfw_view_alive(v)) {
        if (kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT)) {
            if (val == IN_PRESS && id == BTN_TOP)
                g->open_scr = OPEN_LFO; /* LFO: Menu > LFO (the next tick) */
#ifdef SYNTH_ED
            s32 syn = cfw_home_synth(g->home);
            if (val == IN_PRESS && id == BTN_BOT && syn >= 0) { /* a synth track: PATCH, the patch editor (synthed.c) until Back */
                g->sed = 1, g->sed_slot = (u8)syn, g->sed_page = 0, g->sed_lit = 15, g->sed_mx = 0;
                g->in_view = 1;
            } else
#endif
            if (val == IN_PRESS && id == BTN_BOT && cfw_home_track(g->home) < MOD_TRACKS) { /* SAMPLE: the sample view */
                g->smpview = 1;
                g->in_view = 1;
            }
            return 1;
        }
    }
    /* the mixer: the top key (NEXT) moves the highlight to the next selected track, the bottom key (0 DB) puts its volume
     * back to unity, the encoder sets its volume (mix_set; Shift: 10 x, the control rules); the click is stock's Menu */
    if (g->page == PG_VOLUME && g->mixm && v->wmode == WMODE_PAGE) {
        if (kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT) && !(v->shift & 1)) {
            if (val == IN_PRESS && id == BTN_TOP)
                mix_next(g);
            if (val == IN_PRESS && id == BTN_BOT) /* 0 dB: the highlighted track back to unity */
                mix_set(g, 7600 - g->mix[g->mix_sel]);
            return 1;
        }
        if (kind == IN_ENC) {
            mix_set(g, (s32)val * (v->shift & 1 ? 1000 : 100));
            return 1;
        }
    }
#ifdef SYNTH_ED
    /* the synth patch editor: every knob is a parameter of the page, the encoder pages; top key RANDOM (Shift: INIT),
     * bottom key MATRIX (VAP, WTFM), Shift + Back undo. Its mod matrix (as FreePlay's Matrix): the knobs are the
     * destinations, knob 13 / the top key (Shift: back) / the encoder the source, Shift + touch takes a mapping off;
     * MATRIX or Back: the pages again */
    if (g->page == PG_SYNTH && g->sed && v->wmode == WMODE_PAGE) {
        int knob = (kind == IN_KNOB || kind == IN_TOUCH) && id < NUM_KNOBS;
        if ((v->shift & 1) && kind == IN_TOUCH)
            v->shift |= 2; /* Shift + touch here is ours too (a knob / encoder / key: hooks.c taken): its release isn't a
                            * lone Shift tap to the pads (which would let go of the selected track) */
        if (knob && (kind == IN_KNOB || val == IN_PRESS))
            g->sed_lit = (u8)id, g->sed_ms = fw_millis;
        if (g->sed_mx) { /* the matrix */
            s32 dir = kind == IN_ENC ? (s32)val : 0;
            if (knob && kind == IN_KNOB && id == 13)
                dir = (s32)val;
            else if (knob && kind == IN_KNOB && cfw_sed_mx_knob(g->app, g->sed_slot, g->sed_src, id, (s32)val, v->shift & 1))
                fw_toast_show((char *)PTR((char *)g->app + APP_MENU_CTX, MENU_CTX_UI) + UI_TOAST, "All 6 slots in use");
            if (knob && kind == IN_TOUCH && val == IN_PRESS && (v->shift & 1))
                cfw_sed_mx_clear(g->app, g->sed_slot, g->sed_src, id);
            if (kind == IN_KEY && id == BTN_TOP && val == IN_PRESS)
                dir = v->shift & 1 ? -1 : 1;
            if (dir) {
                s32 sv = (s32)g->sed_src + (dir > 0 ? 1 : -1);
                g->sed_src = (u8)(sv < 0 ? 4 : sv > 4 ? 0 : sv);
            }
            if (kind == IN_KEY && (id == BTN_BOT || id == BTN_BACK)) {
                if (val == IN_PRESS)
                    g->sed_mx = 0, g->sed_lit = 15;
                g->eat_back = id == BTN_BACK && val == IN_PRESS;
                return 1;
            }
            if ((kind == IN_KEY && id == BTN_TOP) || knob || kind == IN_ENC)
                return 1; /* (the rest: as the pages, which take none of it) */
        }
        void *ctx = (char *)g->app + APP_MENU_CTX;
        if (knob) {
            if (kind == IN_KNOB)
                cfw_sed_knob(g->app, g->sed_slot, g->sed_page, id, (s32)val, v->shift & 1);
            return 1;
        }
        if (kind == IN_ENC) {
            s32 n = (s32)cfw_sed_pages(g->app, g->sed_slot), p = (s32)g->sed_page + ((s32)val > 0 ? 1 : -1);
            g->sed_page = (u8)(p < 0 ? 0 : p >= n ? (n > 0 ? n - 1 : 0) : p);
            g->sed_lit = 15;
            return 1;
        }
        if (kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT || (id == BTN_BACK && (v->shift & 1)))) {
            if (val == IN_PRESS) {
                U32(ctx, MENU_CTX_SYNTH_SLOT) = g->sed_slot; /* (synthrand.c reads the synth from the menu ctx) */
                if (id == BTN_BACK)
                    cfw_rand_undo(ctx);
                else if (id == BTN_TOP && (v->shift & 1))
                    cfw_rand_init(ctx);
                else if (id == BTN_TOP)
                    cfw_rand_do(ctx);
                else if (cfw_sed_has_mx(g->app, g->sed_slot))
                    g->sed_mx = 1, g->sed_lit = 15;
            }
            if (id == BTN_BACK)
                g->eat_back = val == IN_PRESS;
            return 1;
        }
    }
#endif
    /* the sample view: the encoder steps through the samples */
    if (g->page == PG_SMPV && kind == IN_ENC) {
        cfw_home_sample_step(g->app, (s32)val);
        return 1;
    }
    /* the knob views (any panel on the knob page, Start / End's included): a knob turn opens the view, Back goes home */
    void *ui = PTR((char *)g->app + APP_LISTENER, LISTENER_UI);
    int knob_page = cfw_ptr_ok(ui) && cfw_param_screen(ui) && !cfw_fill_screen(ui); /* (the Fill screen: Back is stock's,
                                                                                      * it leaves it) */
    if (kind == IN_KNOB && knob_page) {
        g->in_view = 1;
        g->smpview = 0;
        g->sed = 0;
    }
    /* an open FX / MIDI FX editor, the Slicer's PLACE take Back first (close it); a latched extra value or ENGINE (the
     * control rules): Back lets go of it, the view stays */
    if (kind == IN_KEY && id == BTN_BACK && val == IN_PRESS && knob_page && g->in_view && !g->fxe && !cfw_mfx_open() &&
        !(cfw_slicer_state() & 3) && !g->xsel) {
        g->in_view = 0;
        g->smpview = 0;
        g->sed = 0;
        g->eat_back = 1;
        return 1;
    }
    if (v->wmode != WMODE_PAGE || !cfw_view_alive(v))
        return 0;
    /* the sample view's left keys: nothing (the home's are handled above) */
    if (g->page == PG_SMPV && kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT))
        return 1;
    /* Shift layers: Start / End page, top key = ENGINE (One Shot / Slice on the encoder, slicer.c); Sample page, bottom
     * key = the Sample Pool (its top key: nothing) */
    if (g->page == PG_SE && cfw_slicer_engine(g->app, cfw_home_track(g->home), kind, id, val)) {
        g->eat_back |= kind == IN_KEY && id == BTN_BACK && val == IN_PRESS; /* (ENGINE let go: Back's release too) */
        return 1;
    }
    if (g->page == PG_SMPK && v->shift && kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT)) {
        if (val == IN_PRESS && id == BTN_BOT)
            g->open_scr = OPEN_BROWSER;
        return 1;
    }
    if (slicer_view(g->app, g->home, g->page)) /* a Slice track: the Slicer (its keys, knob 7, the pads); the other knobs
                                                * go on to stock: their turn changes the page */
        return cfw_slicer_input(g->app, cfw_home_track(g->home), kind, id, val);
    if (g->page == PG_SE) /* the Start / End view: encoder = cursor, the left keys set Start / End */
        return cfw_startend_input(kind, id, val);
    /* the control rules (user, 2026-12-07): Shift + a key latches that key's extra value, the encoder and the page's knob
     * turn it (x_turn) with Shift held or not, until the key is tapped again (stock's: its main value) or Back; Shift +
     * the encoder with nothing latched: stock's bigger steps */
    if (x_page(g->page)) {
        int key = kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT);
        if (key && (v->shift & 1)) {
            if (val == IN_PRESS)
                g->xsel = id == BTN_BOT ? 2 : 1;
        } else if (g->xsel && (key || (kind == IN_KEY && id == BTN_BACK))) {
            if (val == IN_PRESS)
                g->xsel = 0, g->eat_back = id == BTN_BACK; /* (Back's release ours too: stock's would be Live Rec) */
            redraw(v);
            return id == BTN_BACK; /* (a key: on to stock, its main value) */
        } else if (g->xsel && (kind == IN_ENC || (kind == IN_KNOB && id == x_knob(g->page)))) {
            x_turn(g, g->xsel - 1u, kind == IN_KNOB && g->page != PG_ENV ? ((s32)val > 0) - ((s32)val < 0) : (s32)val);
            /* (the knob on a list: TYPE, ROOT, SCALE, BITS one entry a click; it sends the movement cubed: 1, 8, 27) */
        } else {
            return 0;
        }
        redraw(v);
        return 1;
    }
    /* Shift pages, the new kind (user, 2026-11-24): holding Shift only renames the two keys; Shift + a key does its
     * job at once, the page stays. FX: Shift + REVERB / DELAY = that effect's editor (picture + 4 boxes; encoder click =
     * the next row, the same key or Back = back to the page). */
    if (g->page == PG_FX && (g->fxe || (v->shift && kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT)))) {
        s32 n = g->fxe == 1 ? 5 : 6;
        if ((kind == IN_ENC && g->fxon) || (kind == IN_KNOB && id == 3 && g->fxe)) { /* editing: the encoder changes the
                                                                                * row; knob 3 (the page's) always does */
            fx_edit(g, (s32)val, kind == IN_KNOB);
        } else if (kind == IN_ENC) { /* else it moves along the rows (the preset first) */
            s32 r = (s32)g->fxrow + (s32)val;
            g->fxrow = (u8)(r < 0 ? 0 : r >= n ? n - 1 : r);
        } else if (kind == IN_KEY && val == IN_PRESS) {
            if (id == BTN_TOP || id == BTN_BOT) {
                u8 e = id == BTN_BOT ? 2 : 1;
                g->fxe = g->fxe == e ? 0 : e, g->fxrow = 0, g->fxon = 0;
            } else if (id == BTN_CLICK && g->fxe == 2 && g->fxrow == 3) { /* PING-PONG: a click flips it */
                fx_edit(g, fx_raw(g, 2, 3) ? -1 : 1, 0);
            } else if (id == BTN_CLICK) { /* the encoder click: edit the row / done */
                g->fxon = !g->fxon;
            } else if (id == BTN_BACK) { /* Back: done editing, then the page (its release is ours too) */
                g->eat_back = 1;
                if (g->fxon)
                    g->fxon = 0;
                else
                    g->fxe = 0;
            } else {
                return 0;
            }
        } else if (kind == IN_KEY ? id != BTN_TOP && id != BTN_BOT && id != BTN_CLICK && id != BTN_BACK : kind != IN_KNOB) {
            return 0; /* (a key whose press was stock's: its release and hold too, Shift's above all) */
        }
        redraw(v);
        return 1;
    }
/* the Chance page (user, 2026-12-07): Shift + top key the previous pair, Shift + bottom key the next (1..3: the boxes
 * show it, it stays); on pair 2 / 3 knob 4 and the encoder edit its row (chance.c; pair 1 is stock's own) */
    if (g->cxp && (v->shift & 1) && kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT)) {
        if (val == IN_PRESS) {
            s32 n = (s32)g->cx_ed + (id == BTN_BOT ? 1 : -1);
            g->cx_ed = (u8)(n < 0 ? 0 : n > 2 ? 2 : n);
            redraw(v);
        }
        return 1;
    }
    if (g->cxp && g->cx_ed && (kind == IN_KNOB || kind == IN_ENC)) {
        if (!cfw_chance_input(g->app, &g->cx_ed, &g->active, kind, id, val))
            return 0;
        redraw(v);
        return 1;
    }
/* a MIDI track's Repeat page: Shift + ARP / ECHO = that editor, which then takes the keys (midifx.c) */
    if (g->mfx && (cfw_mfx_open() || (v->shift && kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT)))) {
        if (!cfw_mfx_input(g->mfx - 1u, kind, id, val))
            return 0;
        g->in_view = 1; /* (it stays when Shift is let go) */
        g->eat_back |= kind == IN_KEY && id == BTN_BACK && val == IN_PRESS; /* Back's release is ours too */
        redraw(v);
        return 1;
    }
    return 0;
}

/* ---- the full views (v3), one per page; cfw_pages_render (the end of the file) draws the current one ---- */

/* ---- the Filter full view, v3 (approved canvas layout): an inset response graph, four value boxes under it ----
 * CUTOFF and Q are the page's two parameters (the left keys pick the active one, as stock); TYPE is the cutoff's
 * side (LP below 0, HP above, OFF at 0); SLOPE is the stock 2-pole filter's. The active box in the track colour. */
/* a filter's response on a log axis, 20 Hz .. 20 kHz over w (10 octaves = 500 cutoff index steps), +15 .. -45 dB over
 * y0..y1 (filter_v3, Perform): the engine's own (svf.c). c = cutoff -10000 (LP) .. 10000 (HP), 0 off: index |c| x 477 /
 * 10000 as stock's param apply (LP counted from the top); res 0..10000: Q 0.7 .. 5 (stock); fv = the TYPE byte (FT_BP = 4;
 * 0x10 = 24 dB: svf_run's two stages, Q 0.54 and 1.85 x Q). The bilinear SVF's magnitude, W = tan(pi f / fs) /
 * tan(pi fc / fs); its peak is at most 14 dB, inside the axis at any setting. */
static float tanw(float w) { return fw_sinf(w) / fw_sinf(1.5707964f - w); }
void cfw_fcurve(s32 c, s32 res, u32 fv, int x0, int y0, int w, int y1, u32 acc, u32 line)
{
    const int zy = y0 + (y1 - y0) / 4, hp = c > 0, bp = (fv & 7) == FT_BP, i = (hp ? c : 10000 + c) * 477 / 10000;
    const float px_db = (float)(y1 - y0) / 60.0f, q = 0.7f + (float)res * 0.00043f, rq = 1.0f / (q * q),
                ra = fv & 0x10 ? 3.4142137f : rq, rb = 0.29289322f * rq; /* 1 / Q^2 of stage A, B */
    float wk = 0.0014247586f, gc = wk; /* pi x 20 Hz / 44100: the axis' start; the cutoff 2^(1/50) a step up from it */
    for (int j = 0; j < i; j++)
        gc *= 1.0139594f;
    gc = tanw(gc);
    s16 pts[2 * 101];
    for (int k = 0; k <= 100; k++, wk *= 1.0717735f) { /* 2^0.1: 10 octaves over 100 points */
        float W = tanw(wk) / gc, W2 = W * W, g2 = 1.0f, yv = (float)zy;
        for (u32 st = 0; st <= (fv >> 4 & 1); st++) {
            float r2 = st ? rb : ra, a = 1.0f - W2;
            g2 *= (bp ? r2 * W2 : hp ? W2 * W2 : 1.0f) / (a * a + r2 * W2);
        }
        if (c != 0)
            yv -= 3.0103f * flog2(g2 > 1e-9f ? g2 : 1e-9f) * px_db;
        yv = yv < (float)y0 ? (float)y0 : yv > (float)y1 ? (float)y1 : yv;
        pts[2 * k] = (s16)(((float)x0 + (float)k * (float)w / 100.0f) * SUB);
        pts[2 * k + 1] = (s16)(yv * SUB);
    }
    ui_fill_below(pts, 101, x0, y0, x0 + w, y1, acc, 60);
    ui_curve(pts, 101, line, 28);
    if (c != 0) {
        int k = (i + 2) / 5;
        ui_dot(UI_TEXT, pts[2 * k], pts[2 * k + 1], 72);
    }
}

/* a cutoff as the curve shows it: the side follows TYPE at once (the stock bar only catches up at the next turn: hardware,
 * 2026-11-24); the amount carried over (Off -> a type: the kept amount) */
static s32 fcut(const u8 *fp, s32 c)
{
    c = c < -10000 ? -10000 : c > 10000 ? 10000 : c;
    if (!fp || !(*fp & 7))
        return c;
    s32 a = c < 0 ? -c : c;
    a = a ? a : *FAMT(fp) * 100;
    return (*fp & 7) == FT_OFF ? 0 : (*fp & 7) == FT_LP ? -a : a; /* (HP / BP: above) */
}
static void filter_v3(const struct pg *g)
{
    const u32 acc = ui_track_color(cfw_home_track(g->home));
    const int gx0 = V3_X0, gx1 = V3_X1, gy0 = V3_Y0, gy1 = V3_Y1;
    ui_rect(UI_BG, gx0, gy0, gx1, gy1, 6);
    /* the response on a log axis, 20 Hz .. 20 kHz (10 octaves), +15 .. -45 dB */
    const int x0 = gx0 + 6, w = gx1 - gx0 - 12, y0 = gy0 + 6, y1 = gy1 - 18, zy = y0 + (y1 - y0) / 4;
    const float oct = (float)w / 10.0f;
    const u8 *fp = ftype_of(g);
    u32 fv = fp ? *fp : 0;
    s32 c = fcut(fp, g->raw[0]), res = g->raw[1] < 0 ? 0 : g->raw[1] > 10000 ? 10000 : g->raw[1];
    static const char *const fl[3] = {"100 Hz", "1 kHz", "10 kHz"};
    static const u8 foct10[3] = {23, 56, 90}; /* their octaves above 20 Hz, x10 */
    for (int i = 0; i < 3; i++) {
        int gx = x0 + (int)((float)foct10[i] * oct / 10.0f);
        ui_line(UI_CELL, gx, y0, gx, y1, 12);
        ui_text(gx, y1 + 3, UI_S, UI_DIM, OPT_CENTERX, fl[i]);
    }
    ui_line(UI_CELL, x0, zy, x0 + w, zy, 12);
    if (g->rng) /* the trigs differ: the highest values' curve dimmed behind the lowest's */
        cfw_fcurve(fcut(fp, g->rhi[0]), g->rhi[1] < 0 ? 0 : g->rhi[1] > 10000 ? 10000 : g->rhi[1], fv, x0, y0, w, y1,
                   ui_shade(acc, 80), ui_shade(acc, 120));
    cfw_fcurve(c, res, fv, x0, y0, w, y1, acc, g->active ? 0xb0b0b8 : acc);
    /* CUTOFF: the amount (TYPE says LP / HP; Bipolar: the side as its unit): stock's "High-Pass 35%" -> "35%", "No
     * Filter" -> "Off" */
    char nb[8];
    ui_put_u(nb, (u32)(c < 0 ? -c : c) / 100);
    const char *cv = g->rng & 1 ? g->val[0] : c == 0 ? "Off" : nb;
    const char *lab[4] = {"CUTOFF", "Q", "TYPE", "SLOPE"};
    const char *val[4] = {cv, g->val[1], fp ? ft_name[fv & 7] : c < 0 ? "LP" : c > 0 ? "HP" : "OFF", fv & 0x10 ? "24" : "12"};
    const char *unit[4] = {fp && !(fv & 7) && c && !(g->rng & 1) ? c < 0 ? "LP" : "HP" : 0, 0, 0, "dB"};
    v3_boxes_mod(g, lab, val, unit, g->xsel ? 1 + (s32)g->xsel : (s32)g->active, acc, 4);
    x_keys(g, "CUTOFF", "Q", "TYPE", "SLOPE", acc);
}

/* ---- the Attack / Decay full view, v3: the envelope (with FreePlay's Sustain and Release) in an inset, the voice
 * moving through it, four boxes: ATTACK, DECAY, SUSTAIN, RELEASE. Shift: the keys and the encoder set Sustain /
 * Release (as before). */
#define ENV_STEPS 70 /* points on the envelope as the audio path applies it (cfw_env_gain) */
static float u10k(s32 v) { return (float)(v < 0 ? 0 : v > 10000 ? 10000 : v) / 10000.0f; } /* Attack / Decay 0..1 */
#define ENV_GEOM const int x0 = V3_X0 + 8, w = V3_X1 - V3_X0 - 16, y0 = V3_Y0 + 10, y1 = V3_Y1 - 8, h = y1 - y0
/* the voice moving through the envelope (the playhead layer: heads) */
static void env_head(const struct pg *g)
{
    struct mod_save *ms = cfw_mod_save_data();
    u32 tr = env_track(g);
    ENV_GEOM;
    if (g->env_x == 255)
        return;
    float t = (float)g->env_x / 254.0f, su = ms ? (float)ms->sus[tr] / 100.0f : 0, re = ms ? (float)ms->rel[tr] / 100.0f : 0,
          a = u10k(g->raw[0]), dc = u10k(g->raw[1]);
    int px = x0 + (int)(t * (float)w), py = y1 - (int)(cfw_env_gain(t, a, dc, su, re) * (float)h);
    ui_line(UI_PLAYHEAD, px, y0, px, y1, 16);
    ui_dot(UI_TEXT, px * SUB, py * SUB, 64);
}

static void env_v3(const struct pg *g)
{
    struct mod_save *ms = cfw_mod_save_data();
    u32 tr = env_track(g), acc = ui_track_color(tr);
    float a = 0, dc = 0, su = ms ? (float)ms->sus[tr] / 100.0f : 0.0f, re = ms ? (float)ms->rel[tr] / 100.0f : 0.0f;
    ENV_GEOM;
    ui_rect(UI_BG, V3_X0, V3_Y0, V3_X1, V3_Y1, 6);
    s16 pts[2 * (ENV_STEPS + 1)];
    for (u32 e = g->rng ? 0 : 1; e <= 1; e++) { /* the trigs differ: the highest values' envelope dimmed behind (e 0) */
        const s32 *rv = e ? g->raw : g->rhi;
        a = u10k(rv[0]), dc = u10k(rv[1]);
        for (int i = 0; i <= ENV_STEPS; i++) {
            float t = (float)i / (float)ENV_STEPS;
            pts[2 * i] = (s16)((x0 + (int)(t * (float)w)) * SUB);
            pts[2 * i + 1] = (s16)((y1 - (int)(cfw_env_gain(t, a, dc, su, re) * (float)h)) * SUB);
        }
        if (e)
            ui_fill_below(pts, ENV_STEPS + 1, x0, y0, x0 + w, y1, acc, 60);
        ui_curve(pts, ENV_STEPS + 1, e ? acc : ui_shade(acc, 100), 28);
    }
    char sb[12], rb[12]; /* (the voice moving through it: env_head, on the playhead layer) */
    if (ms && ms->sus[tr])
        ui_put_s(ui_put_u(sb, ms->sus[tr]), "%");
    else
        ui_put_s(sb, "Off");
    ui_put_s(ui_put_u(rb, ms ? ms->rel[tr] : 0), "%");
    const char *lab[4] = {"ATTACK", "DECAY", "SUSTAIN", "RELEASE"};
    const char *val[4] = {g->val[0], g->val[1], sb, rb};
    v3_boxes_mod(g, lab, val, 0, g->xsel ? 1 + (s32)g->xsel : (s32)g->active, acc, 4);
    x_keys(g, "ATTACK", "DECAY", "SUSTAIN", "RELEASE", acc);
}

/* ---- the Sample Start / End view, v3 (user, 2026-11-21: the old page looked outdated): the waveform in the inset in
 * the track colour (the part that plays bright, the rest dim; sliced: the chosen slice bright and framed), the point
 * the knob moves as a white line, boxes START / END (ms) and TRACK or SLICE, the left keys START / END. The logic is
 * startend.c's (cfw_se_update); its playheads: cfw_se_heads. */
static u32 se_msv(u32 pos, const struct sample *smp) /* position 0..32768 -> ms into the sample */
{
    u32 f = (u32)(((u64)pos * smp->frames) >> 15);
    return smp->rate > 0.0f ? (u32)((float)f * 1000.0f / smp->rate + 0.5f) : 0;
}

/* a duration for a quarter box: below a second in ms, else seconds with two decimals ("2000 ms" does not fit); its unit */
const char *cfw_se_dur(char *p, u32 pos, const struct sample *smp)
{
    u32 ms = se_msv(pos, smp);
    if (ms < 1000) {
        ui_put_u(p, ms);
        return "ms";
    }
    u32 cs = (ms + 5) / 10;
    p = cfw_put_str(cfw_put_uint(p, cs / 100), ".");
    *p++ = (char)('0' + cs / 10 % 10), *p++ = (char)('0' + cs % 10), *p = 0;
    return "s";
}

static int se_x(u32 pos, u32 v0, u32 sp) /* a position in the window [v0, v0 + sp) -> x, -1 outside */
{
    return pos < v0 || pos > v0 + sp ? -1 : SE_WX0 + (int)((pos - v0) * (u32)(SE_WX1 - SE_WX0) / sp);
}

static void se_v3(const struct pg *g)
{
    struct se_state *S = cfw_pages_se();
    struct cfw_pts *t = cfw_pts();
    u32 acc = ui_track_color(S ? S->track : 0), dim = ui_shade(acc, 150), eng = cfw_slicer_state() & 2;
    char b0[24], b1[24], b2[24], b3[24];
    ui_rect(UI_BG, V3_X0, SE_IY0, V3_X1, SE_IY1, 6); /* the Slicer's frame (ui.h): a switch changes only the slices */
    if (cfw_ram.view.shift || eng) /* Shift: the top key latches ENGINE (the encoder: One Shot / Slice, slicer.c) */
        ui_leftkeys("ENGINE", "END", eng ? 0 : 2, acc);
    else
        ui_leftkeys("START", "END", S ? S->which & 1 : 0, acc);
    if (!S || !t || !S->have) {
        char *p = ui_put_s(b0, S && S->why == 2 ? "Sample not loaded" : "No trigs on Track ");
        if (!S || S->why != 2)
            ui_put_u(p, (S ? S->track : 0) + 1u);
        ui_text(168, (SE_IY0 + SE_IY1) / 2 - 8, UI_M, UI_SUB, OPT_CENTERX, b0);
        return;
    }
    const struct sample *smp = &S->smp;
    u32 v0 = S->nsl ? 0 : t->view0, sp = S->nsl ? 32768u : cfw_pts_span(t);
    u32 lo = (u16)S->a, hi = (u16)S->b, rev = hi < lo;
    if (rev)
        lo = (u16)S->b, hi = (u16)S->a;
    hi = hi + 1 > 32768u ? 32768u : hi + 1;
    /* the waveform: the region bright, outside it dim (cfw_home_wave_cols: fixed columns, no jitter) */
    {
        s32 W = SE_WX1 - SE_WX0, ca = lo <= v0 ? 0 : lo >= v0 + sp ? W : (s32)((lo - v0) * (u32)W / sp),
            cb = hi <= v0 ? 0 : hi >= v0 + sp ? W : (s32)((hi - v0) * (u32)W / sp);
        cfw_home_wave_cols(smp, v0, sp, SE_WX0, SE_WY0, SE_WX1, SE_WY1, SE_WX0 + ca, SE_WX0 + cb, dim, acc);
    }
    int xa = se_x(lo, v0, sp), xe = se_x(hi, v0, sp);
    if (S->nsl) { /* slice starts (the trigs' own Starts): thin lines, their numbers under the wave as the Slicer's */
        s16 x[SE_SLICES];
        for (u32 k = 0; k < S->nsl; k++)
            x[k] = (s16)se_x(S->sl_at[k], 0, 32768u);
        ui_vlines(x, S->nsl, UI_DIM, 10, SE_WY0, SE_WY1, ~0u, 0);
        cfw_se_numbers(x, S->nsl, S->slice, acc);
        ui_line(acc, xa, SE_WY0, xe, SE_WY0, 16);
        ui_line(acc, xa, SE_WY1, xe, SE_WY1, 16);
    }
    /* Start and End lines in the track's light tint (the one knob 7 moves thick), the cursor white with a cap */
    for (u32 k = 0; k < 2; k++) {
        int x = se_x(k ? (u16)S->b : (u16)S->a, v0, sp), act = k == (S->which & 1u);
        if (x >= 0)
            ui_line(ui_tint(acc), x, SE_WY0 - (act ? 4 : 0), x, SE_WY1 + (act ? 4 : 0), act ? 24 : 12);
    }
    int xc = S->nsl ? -1 : se_x(t->cursor, v0, sp);
    if (xc >= 0) {
        ui_line(UI_TEXT, xc, SE_WY0 - 4, xc, SE_WY1 + 4, 10);
        ui_rect(UI_TEXT, xc - 3, SE_WY0 - 6, xc + 4, SE_WY0 - 2, 0);
        ui_put_s(cfw_put_uint(b2, se_msv(t->cursor, smp)), " ms");
        ui_rect(UI_BG, SE_WX1 - ui_text_w(UI_S, b2) - 2, SE_IY0 + 1, SE_WX1 + 1, SE_WY0 - 2, 0); /* (the lines under it) */
        ui_text(SE_WX1, SE_IY0 + 1, UI_S, UI_TEXT, OPT_RIGHTX, b2); /* the cursor's time, top right (the Slicer: zoom) */
    }
    ui_fit(b3, sizeof b3, smp->name, UI_S, 150);
    ui_rect(UI_BG, SE_WX0 - 3, SE_IY0 + 1, SE_WX0 + ui_text_w(UI_S, b3) + 2, SE_WY0 - 2, 0); /* the marker and cursor
                                                                * tops under the name, not through it (N6; the cap
                                                                * reaches SE_WX0 - 3) */
    ui_text(SE_WX0, SE_IY0 + 1, UI_S, UI_TEXT, 0, b3); /* the sample, top left as the Slicer's */
    if (rev) /* played backwards (End before Start): a chip after the name */
        ui_chip(SE_WX0 + ui_text_w(UI_S, b3) + 6, SE_IY0 + 1, UI_S, UI_BG, acc, "REV");
    { /* the track's steps under it (the Slicer's strip: there the slice each plays): a trig lit */
        u32 len = 0;
        u8 on[NUM_STEPS];
        void *trk = cfw_app_track(g->app, (int)S->track, &len);
        len = !trk ? 0 : len > NUM_STEPS ? NUM_STEPS : len;
        for (u32 s = 0; s < len; s++)
            on[s] = (u8)cfw_step_on(VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)s));
        cfw_se_steps(on, len, acc, 0);
    }
    const char *u0 = cfw_se_dur(b0, (u16)S->a, smp), *u1 = cfw_se_dur(b1, (u16)S->b, smp), *u2 = 0;
    if (S->nsl)
        ui_put_u(cfw_put_str(cfw_put_uint(b2, (u32)S->slice + 1u), "/"), S->nsl);
    else
        u2 = cfw_se_dur(b2, hi - lo, smp);
    const char *lab[4] = {"START", "END", "ENGINE", S->nsl ? "SLICE" : "LENGTH"};
    const char *val[4] = {b0, b1, "1-Shot", b2}, *unit[4] = {u0, u1, 0, u2}; /* (the user's word, 2026-12-07) */
    v3_boxes_mod(g, lab, val, unit, eng ? 2 : (s32)(S->which & 1), acc, 4);
}

/* ---- the Sample / Folder knob's view: the sample's waveform in the inset (its playhead on the layer), boxes SAMPLE
 * and FOLDER with the page's own values */
static void smpk_v3(const struct pg *g)
{
    u32 acc = ui_track_color(cfw_home_track(g->home));
    struct sample sm;
    ui_rect(UI_BG, V3_X0, V3_Y0, V3_X1, V3_Y1, 6);
    if (cfw_home_cur_sample(g->app, &sm))
        cfw_home_wave(&sm, SK_X0, SK_Y0, SK_X1, SK_Y1, acc);
    else
        ui_text(168, 80, UI_M, UI_SUB, OPT_CENTERX, "No sample");
    const char *lab[2] = {"SAMPLE", "FOLDER"}, *val[2] = {g->val[0], g->val[1]};
    cfw_v3_boxes(lab, val, 0, g->active, acc, 2);
    if (cfw_ram.view.shift) /* the Shift layer: the Sample Pool browser */
        ui_leftkeys(0, "BROWSER", 2, acc);
    else
        ui_leftkeys("SAMPLE", "FOLDER", g->active, acc);
}

/* ---- the Volume / Pan full view, v3 ("mix"): the level as a wide bar with the 0 dB mark, the pan as a dot on a
 * L..R line; boxes VOLUME and PAN (PEAK / CLIP of the mockup need per-track metering: later) */
static u32 seg_col(int k); /* (below: the Master meter's colours) */
/* the mixer (canvas 43, user 2026-11-24): Volume with several tracks selected: a strip per track, 2..8: its number in
 * its colour, the volume fader (0 dB marked) and the live meter beside it, the volume in dB under them; the highlighted
 * strip (top key: the next one) is the one the encoder sets. No pan. */
static void mixer_v3(const struct pg *g)
{
    u32 m = g->mixm, n = (u32)__builtin_popcount(m);
    const int X0 = V3_X0, W = V3_X1 - X0, sw = W / (int)n > 96 ? 96 : W / (int)n, fy0 = 56, fy1 = 172;
    int x = X0 + (W - sw * (int)n) / 2;
    char b[12];
    for (u32 t = 0; t < 16; t++) {
        if (!(m >> t & 1))
            continue;
        const u32 c = ui_track_color(t), sel = t == g->mix_sel;
        const s32 v0 = g->mix[t];
        const int cx = x + sw / 2, fw = sw / 7 < 5 ? 5 : sw / 7 > 13 ? 13 : sw / 7;
        const int mu = g->mix_mute >> t & 1;
        if (sel)
            ui_rect(UI_CARD, x + 1, 27, x + sw - 1, 196, 5);
        ui_rect(mu ? ui_shade(c, 90) : c, x + 4, 30, x + sw - 4, 48, 3);
        ui_put_u(b, t + 1);
        ui_text(cx, 33, UI_S, UI_BG, OPT_CENTERX, b);
        if (v0 == -32768) {
            ui_text(cx, 100, UI_S, UI_DIM, OPT_CENTERX, "-");
            x += sw;
            continue;
        }
        s32 vol = v0 < 0 ? 0 : v0 > 10000 ? 10000 : v0;
        int fy = fy1 - (fy1 - fy0) * vol / 10000, zy = fy1 - (fy1 - fy0) * 76 / 100, f0 = cx - fw - 2, m0 = cx + 2;
        ui_rect(UI_CELL, f0, fy0, f0 + fw, fy1, 2);
        ui_rect(mu ? UI_DIM : sel ? c : ui_shade(c, 150), f0, fy, f0 + fw, fy1, 2);
        ui_rect(UI_TEXT, f0 - 2, zy, f0 + fw + 2, zy + 1, 0);
        int lit = (g->mlev[t < MOD_TRACKS ? t : 0] - FLOOR10) * 16 / -FLOOR10; /* -48 .. 0 dB over 16 segments */
        for (int k = 0; k < 16; k++) {
            int sy = fy1 - (k + 1) * (fy1 - fy0) / 16;
            ui_rect(t < MOD_TRACKS && k < lit && !mu ? seg_col(k * 20 / 16) : UI_CELL, m0, sy + 1, m0 + fw, sy + (fy1 - fy0) / 16, 0);
        }
        int db = (v0 - 7600) / 200;
        char *p = b;
        if (db)
            *p++ = db > 0 ? '+' : '-';
        ui_put_u(p, (u32)(db < 0 ? -db : db)); /* (user, 2026-12-07: no "dB", "M" for muted) */
        ui_text(cx, fy1 + 4, UI_S, mu ? UI_RED : sel ? UI_TEXT : UI_DIM, OPT_CENTERX, mu ? "M" : b);
        x += sw;
    }
    ui_leftkeys("NEXT", "0 dB", 2, ui_track_color(g->mix_sel));
}

static void mix_v3(const struct pg *g)
{
    if (g->mixm) {
        mixer_v3(g);
        return;
    }
    u32 acc = ui_track_color(cfw_home_track(g->home));
    const int gx0 = V3_X0, gx1 = V3_X1, gy0 = V3_Y0, gy1 = V3_Y1, x0 = gx0 + 14, x1 = gx1 - 14;
    ui_rect(UI_BG, gx0, gy0, gx1, gy1, 6);
    s32 v = g->raw[0] < 0 ? 0 : g->raw[0], vmax = 10000; /* the stock bar's range */
    if (v > vmax)
        v = vmax;
    s32 vh = g->rhi[0] < v ? v : g->rhi[0] > vmax ? vmax : g->rhi[0];
    int vx = x0 + (int)((s32)(x1 - x0) * v / vmax), zx = x0 + (x1 - x0) * 76 / 100; /* 7600 = 0 dB */
    ui_rect(UI_CELL, x0, gy0 + 22, x1, gy0 + 52, 4);
    if (vh > v) /* the trigs differ: the lowest full, up to the highest dimmer */
        ui_rect(ui_shade(acc, 80), x0, gy0 + 22, x0 + (int)((s32)(x1 - x0) * vh / vmax), gy0 + 52, 4);
    ui_rect(g->active == 0 ? acc : ui_shade(acc, 120), x0, gy0 + 22, vx, gy0 + 52, 4);
    ui_line(UI_TEXT, zx, gy0 + 17, zx, gy0 + 58, 16); /* (3 px under its label's baseline) */
    ui_text(zx, gy0 + 2, UI_S, UI_SUB, OPT_CENTERX, "0 dB");
    s32 pn = g->raw[1] < -10000 ? -10000 : g->raw[1] > 10000 ? 10000 : g->raw[1];
    int cx = (x0 + x1) / 2, px = cx + (int)((s32)(x1 - x0) / 2 * pn / 10000), py = gy1 - 34;
    ui_line(UI_CELL, x0, py, x1, py, 24);
    ui_line(UI_SUB, cx, py - 8, cx, py + 8, 12);
    ui_text(x0, py + 10, UI_S, UI_DIM, 0, "L");
    ui_text(x1, py + 10, UI_S, UI_DIM, OPT_RIGHTX, "R");
    if (g->rng & 2) { /* the trigs differ: a dot at each end, joined */
        s32 ph = g->rhi[1] > 10000 ? 10000 : g->rhi[1];
        int hx = cx + (int)((s32)(x1 - x0) / 2 * ph / 10000);
        ui_line(g->active == 1 ? acc : UI_TEXT, px, py, hx, py, 64);
        ui_dot(g->active == 1 ? acc : UI_TEXT, hx * SUB, py * SUB, 120);
    }
    ui_dot(g->active == 1 ? acc : UI_TEXT, px * SUB, py * SUB, 120);
    const char *lab[2] = {"VOLUME", "PAN"}, *val[2] = {g->val[0], g->val[1]};
    v3_boxes_mod(g, lab, val, 0, g->active, acc, 2);
    ui_leftkeys("VOLUME", "PAN", g->active, acc);
}

/* ---- Master, v3 (canvas 27): 3 s of the output in an inset, L above the centre line and R below, the threshold
 * dashed at both sides and red where the level reaches it; two 20-segment meters beside it (green / yellow / orange /
 * red, the unlit ones a hint of their colour, peak hold); boxes VOLUME, LIMITER (preset), CUT (the limiter working), PEAK (3 s) */
static u32 seg_col(int k) { return k >= 18 ? UI_RED : k >= 16 ? UI_MTR_LOUD : k >= 13 ? UI_MTR_HOT : UI_MTR_OK; }

static void master_v3(const struct pg *g)
{
    const u32 acc = UI_LIGHT;
    const int x0 = V3_X0, x1 = 274, y0 = V3_Y0 + 1, y1 = V3_Y1 - 1, mid = y0 + 58, half = 54;
    s32 thr = g->thr > 0 ? 0 : g->thr < FLOOR10 ? FLOOR10 : g->thr;
    int tf = (int)((thr - FLOOR10) * half / -FLOOR10), pk = 96, limiting = g->lim_ms && fw_millis - g->lim_ms < LIM_HOLD_MS;
    ui_rect(0x101014, x0, y0, x1, y1, 4);
    for (int red = 0; red < 2; red++) { /* the kept level grey, the part at the threshold red */
        dl(DL_LINE_WIDTH(SUB));
        dl(DL_COLOR_RGB(red ? UI_RED : 0xd6d6dc));
        dl(DL_BEGIN(PRIM_RECTS));
        for (u32 i = 0; i < HIST; i++)
            for (int c = 0; c < 2; c++) {
                int v = g->hist[c][(g->hpos + i) % HIST], l = (96 - v) * half / 96, d = c ? 1 : -1, a, b;
                pk = v < pk ? v : pk;
                if (red) {
                    if (l < tf - 1 || v >= 96)
                        continue;
                    a = tf - 1, b = l > tf + 1 ? l : tf + 1;
                } else {
                    a = 0, b = l < tf ? l : tf;
                    if (b <= 0) /* (silence: no bar, the centre line covers it; 400 words of the list at rest) */
                        continue;
                }
                int x = x0 + (int)i * 5 / 2;
                dl(DL_VERTEX2F(x * SUB, (mid + d * a) * SUB));
                dl(DL_VERTEX2F((x + 2) * SUB, (mid + d * b) * SUB));
            }
        dl(DL_END);
    }
    dl(DL_COLOR_RGB(0x8c8c90)); /* the threshold, dashed, both sides */
    dl(DL_LINE_WIDTH(8));
    dl(DL_BEGIN(PRIM_LINES));
    for (int x = x0; x < x1; x += 5)
        for (int d = -1; d <= 1; d += 2) {
            dl(DL_VERTEX2F(x * SUB, (mid + d * tf) * SUB));
            dl(DL_VERTEX2F((x + 3) * SUB, (mid + d * tf) * SUB));
        }
    dl(DL_END);
    ui_line(0, x0, mid, x1, mid, 16);
    ui_text(x0 + 4, y0 + 3, UI_S, 0x8a8a94, 0, "L");
    ui_text(x0 + 4, y1 - 19, UI_S, 0x8a8a94, 0, "R"); /* (as far from the bottom as L from the top) */
    char tb[12], pb[12], *p = cfw_put_str(tb, thr ? "-" : "");
    ui_put_s(cfw_put_uint(p, (u32)(-thr / 10)), " dB");
    int ly = mid - tf - 15;
    ui_text(x1 - 4, ly < y0 + 2 ? y0 + 2 : ly, UI_S, 0xc8c8d0, OPT_RIGHTX, tb);
    /* the meters: 20 segments over -48 .. 0 dB */
    dl(DL_LINE_WIDTH(SUB));
    dl(DL_BEGIN(PRIM_RECTS));
    for (int c = 0; c < 2; c++) {
        int lit = (g->lvl[c] - FLOOR10) * 20 / -FLOOR10, hk = (g->hold[c] - FLOOR10) * 20 / -FLOOR10 - 1, mx = 278 + c * 18;
        for (int k = 0; k < 20; k++) {
            int yt = y0 * SUB + (19 - k) * (y1 - y0) * SUB / 20;
            dl(DL_COLOR_RGB(k < lit || (k == hk && hk > 0) ? seg_col(k) : ui_shade(seg_col(k), 222)));
            dl(DL_VERTEX2F(mx * SUB, yt));
            dl(DL_VERTEX2F((mx + 15) * SUB, yt + (y1 - y0) * SUB / 20 - 24));
        }
    }
    dl(DL_END);
    p = pb;
    if (pk < 96) {
        ui_put_s(cfw_put_uint(cfw_put_str(p, pk ? "-" : ""), (u32)pk / 2), pk & 1 ? ".5" : ".0");
    } else {
        ui_put_s(p, "-");
    }
    const char *lab[4] = {"VOLUME", "LIMITER", "CUT", "PEAK"},
               *val[4] = {g->val[0], pk_name(PK_LIMITER, pk_get(g, PK_LIMITER)), limiting ? "LIMIT" : "-", pb},
               *unit[4] = {0, 0, 0, pk < 96 ? "dB" : 0};
    v3_boxes_mod(g, lab, val, unit, g->active, acc, 4);
    if (limiting) /* CUT: the limiter is working (the output can't show by how much) */
    {
        const int bw = (316 - V3_X0 - 9) / 4, bx = V3_X0 + 2 * (bw + 3); /* the third box (cfw_v3_boxes geometry) */
        ui_rect(UI_RED, bx, 150, bx + bw, 153, 0);
    }
    ui_leftkeys("VOLUME", "LIMITER", g->active, acc);
}

/* ---- Reverb / Delay and Overdrive / Bit Depth, v3: a picture per parameter side by side (the reverb's decay, the
 * delay's ping-pong echoes, the drive's transfer curve, the ramp quantised to the bit depth), two boxes */
/* the FX / Drive pictures (fx_v3, Perform): kind 0 the reverb's tail, 1 the delay's echoes, 2 the drive: saturation type
 * b's curve after a gain by the amount a, 3 the decimator: a wave held at the rate of Bit Depth b & 31 (16 off) and cut
 * to the levels of 16 - (b >> 8) bits; a = the amount 0..1 */
static void fx_shape(int kind, float a, s32 b, int x0, int y0, int x1, int y1, u32 c)
{
    const int w = x1 - x0, h = y1 - y0, cy = (y0 + y1) / 2;
    s16 pts[2 * 66];
    u32 n = 0;
    if (kind == 1) { /* echoes, each 0.65 of the one before, alternating sides */
        ui_line(UI_CELL, x0, cy, x1, cy, 12);
        for (int e = 0; e < 7; e++, a *= 0.65f) {
            int x = x0 + 4 + e * (w - 8) / 6, eh = (int)(a * (float)h / 2);
            ui_rect(c, x - 3, e & 1 ? cy : cy - eh, x + 3, e & 1 ? cy + eh : cy, 2);
        }
        return;
    }
    if (kind == 0) { /* the reverb: up to the send's height, decaying */
        tail(x0, y0, x1, y1, a * (float)h, 0.935f, c, 28);
        return;
    }
    if (kind == 3) { /* 1.5 cycles held s times across (Bit Depth off: smooth), each held value cut to the BITS' levels */
        s32 db = (b & 31) < 4 ? 4 : (b & 31) > 16 ? 16 : b & 31, cb = (b >> 8) & 15;
        u32 st = db == 16 ? 32 : 32u >> ((17 - db) / 2), sm = db == 16 && !cb;
        float lv = (float)(1u << (16 - (cb > 12 ? 12 : cb))) / 2;
        st = st < 3 ? 3 : st;
        for (u32 i = 0; i <= (sm ? 64 : st - 1); i++) {
            float yv = 0.8f * fw_sinf(9.424778f * ((float)i + (sm ? 0 : 0.5f)) / (float)(sm ? 64 : st));
            yv = cb ? (float)(s32)(yv * lv + (yv < 0 ? -0.5f : 0.5f)) / lv : yv;
            for (u32 j = 0; j <= !sm; j++) {
                pts[2 * n] = (s16)((x0 + (int)((i + j) * (u32)w / (sm ? 64 : st))) * SUB);
                pts[2 * n++ + 1] = (s16)(((float)cy - yv * (float)h / 2) * SUB);
            }
        }
    } else if (kind == 2) { /* the type's own curve (svf.c, as it sounds), the input raised 1 .. 5 x by the amount (its
                             * flat top shows the clip) */
        float gn = 1.0f + 4.0f * a;
        ui_line(UI_CELL, x0, y1, x1, y0, 12);
        for (; n <= 64; n++) {
            float x = (float)n / 32.0f - 1.0f, y = cfw_sat_y((u32)b, gn * (x < 0 ? -x : x));
            y = x < 0 ? -y : y;
            pts[2 * n] = (s16)((float)(x0 + (int)n * w / 64) * SUB);
            pts[2 * n + 1] = (s16)(((float)cy - y * (float)h / 2) * SUB);
        }
    }
    ui_curve(pts, n, c, 28);
}

static void fx_v3(const struct pg *g)
{
    const u32 acc = ui_track_color(cfw_home_track(g->home));
    const int mx = (V3_X0 + 316) / 2, drv = g->page == PG_DRIVE;
    char lab[2][16];
    ui_line(UI_CELL, mx, V3_Y0 + 6, mx, V3_Y1 - 6, 16);
    for (int k = 0; k < 2; k++) {
        const int x0 = (k ? mx : V3_X0) + 10, x1 = (k ? 316 : mx) - 10, y0 = V3_Y0 + 24, y1 = V3_Y1 - 8;
        const u32 c = g->active == k ? acc : ui_shade(acc, 120);
        upper(lab[k], g->title[k], sizeof lab[k]); /* "Reverb (Big Room)": REVERB in the box, the preset in the picture */
        char pn[24];
        const char *nm = drv && !k ? fw_sat_names[pk_get(g, PK_SAT)] : 0; /* Drive: the type's full name over its curve */
        for (char *q = lab[k]; *q; q++)
            if (q[0] == ' ' && q[1] == '(') {
                *q = 0;
                const char *ps = g->title[k] + (q - lab[k]) + 2;
                u32 i = 0;
                for (; ps[i] && ps[i] != ')' && i + 1 < sizeof pn; i++)
                    pn[i] = ps[i];
                pn[i] = 0;
                nm = pn;
                break;
            }
        if (drv) /* (user, 2026-12-07: stock's OVERDRIVE / BIT DEPTH are 73 / 67 px, a quarter box holds 58) */
            ui_put_s(lab[k], k ? "RATE" : "DRIVE");
        if (nm)
            ui_text(x0, V3_Y0 + 4, UI_S, UI_SUB, 0, nm);
        const u8 *cr = crush_of(g); /* Drive: the TYPE's curve; Bit Depth: the decimator's rate with the BITS kept */
        for (u32 i = g->rng >> k & 1; i <= 1; i++) { /* the trigs differ: the highest's dimmed behind (i 0), the lowest's */
            s32 rv = i ? g->raw[k] : g->rhi[k], ra = rv < 0 ? 0 : rv > 10000 ? 10000 : rv;
            fx_shape(drv ? 2 + k : k, (float)ra / 10000.0f, !drv ? 0 : k ? (rv + 4) | (cr ? *cr : 0) << 8 : (s32)pk_get(g, PK_SAT),
                     x0, y0, x1, y1, i ? c : ui_shade(c, 80));
        }
    }
    const int sh = cfw_ram.view.shift & 1, x = drv && g->xsel;
    static const char *const sat_short[5] = {"Hard", "Soft", "Sat", "Drive", "Drive+"}; /* (the box; the full name above) */
    char dv[16], bv[12];
    const char *du = 0, *bu = 0;
    if (drv) { /* Shift: TYPE (stock's saturation) and BITS beside the two rows (the control rules, x_turn) */
        du = dec_text(dv, g->raw[1] + 4); /* stock's bar is 0..12 = 4..16 bits (hardware 2026-11-24: 4 off) */
        if (g->rng & 2) /* (the trigs' rates: mixed_rows) */
            du = "kHz", ui_put_s(dv, g->val[1]);
        bu = fx_text(g, 3, 0, bv);
    }
    const char *lb[4] = {lab[0], lab[1], "TYPE", "BITS"}, *un[4] = {0, du, 0, bu},
               *val[4] = {g->val[0], drv ? dv : g->val[1], sat_short[pk_get(g, PK_SAT)], bv};
    v3_boxes_mod(g, lb, val, un, x ? 1 + (s32)g->xsel : (s32)g->active, acc, drv ? 4 : 2);
    if (drv)
        x_keys(g, lab[0], lab[1], "TYPE", "BITS", acc);
    else /* Reverb / Delay: Shift held, the keys open the editors */
        ui_leftkeys(sh ? "EDIT" : lab[0], sh ? "EDIT" : lab[1], sh ? 0 : g->active, acc);
}

/* ---- the Note / Microtune full view, v3 ("pitch"): one octave with the note lit and its octave, a needle for the
 * microtune; boxes NOTE, MICRO, ROOT, SCALE (the last two: Shift + left key, as before) */
static void pitch_v3(const struct pg *g)
{
    u32 acc = ui_track_color(cfw_home_track(g->home));
    const int gx0 = V3_X0, gx1 = V3_X1, gy0 = V3_Y0, gy1 = V3_Y1;
    ui_rect(UI_BG, gx0, gy0, gx1, gy1, 6);
    int b2 = g->b2 != 0; /* a synth / MIDI track (canvas 48): its note from the trigs, PITCHBEND in place of MICRO */
    s32 note = b2 && (g->b2 & 1) ? g->b2v[0] : g->raw[0], pn;
    int playing = cfw_track_playing_note(g->app, cfw_home_track(g->home), &pn); /* the note sounding now: shown live */
    if (playing)
        note = pn;
    s32 pc = ((note % 12) + 12) % 12, ph = g->rng & 1 && !playing ? ((g->rhi[0] % 12) + 12) % 12 : pc; /* (trigs differ) */
    static const u8 white_of[12] = {0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6}, is_black[12] = {0, 1, 0, 1, 0, 0, 1, 0, 1, 0, 1, 0};
    const int kx0 = gx0 + 20, kw = (gx1 - gx0 - 40) / 7, ky0 = gy0 + 10, ky1 = gy1 - 30;
    for (int k = 0; k < 7; k++) { /* white keys */
        int lit = (!is_black[pc] && white_of[pc] == k) || (!is_black[ph] && white_of[ph] == k);
        ui_rect(lit ? acc : UI_LIGHT, kx0 + k * kw + 1, ky0, kx0 + (k + 1) * kw - 1, ky1, 3);
    }
    static const u8 black_after[5] = {0, 1, 3, 4, 5};
    static const u8 black_pc[5] = {1, 3, 6, 8, 10};
    for (int k = 0; k < 5; k++) { /* black keys */
        int bx = kx0 + (black_after[k] + 1) * kw - kw / 3, lit = (s32)black_pc[k] == pc || (s32)black_pc[k] == ph;
        ui_rect(lit ? acc : 0x18181c, bx, ky0, bx + 2 * kw / 3, ky0 + (ky1 - ky0) * 6 / 10, 3);
    }
    /* the microtune needle: -100 .. +100 cents across the keyboard's width */
    s32 mc = b2 ? (g->b2 & 2 ? g->b2v[1] : 0) : g->raw[1];
    mc = mc < -100 ? -100 : mc > 100 ? 100 : mc;
    int cx = (gx0 + gx1) / 2, nx = cx + (int)((s32)(kw * 3) * mc / 100), ny = gy1 - 16;
    ui_line(UI_CELL, cx - kw * 3, ny, cx + kw * 3, ny, 16);
    ui_line(UI_SUB, cx, ny - 6, cx, ny + 6, 12);
    if (g->rng & 2) { /* the trigs differ: the highest's needle too */
        s32 mh = g->rhi[1] < -100 ? -100 : g->rhi[1] > 100 ? 100 : g->rhi[1];
        int hx = cx + (int)((s32)(kw * 3) * mh / 100);
        ui_line(g->active == 1 ? acc : UI_TEXT, hx, ny - 9, hx, ny + 9, 28);
    }
    ui_line(g->active == 1 ? acc : UI_TEXT, nx, ny - 9, nx, ny + 9, 28);
    /* NOTE "C4" (stock writes "C 4"), MICRO the number with a small "c" */
    char nt[12], mtx[12];
    u32 j = 0;
    if (playing) { /* the playing note's name, "D#4" */
        cfw_note_name(nt, note, 1); /* (a trig's: 60 = C4) */
    } else {
        for (const char *p = g->val[0]; p && *p && j < sizeof nt - 1; p++)
            if (*p != ' ')
                nt[j++] = *p;
        nt[j] = 0;
        if (!j && b2 && (g->b2 & 1)) /* (stock's text blank) */
            cfw_note_name(nt, note, 1);
        while (j && nt[--j] != '>')
            ;
        if (nt[j] == '>') { /* stock's "D#4 > E4" (Scale Filter: the note, the note it plays), cut by its own widget to
                             * "D#4 > .": the note it plays through the track's scale here, "D#>E4" (one octave: once) */
            s32 pl = (s32)cfw_scale_track(cfw_home_track(g->home), (u32)note);
            while (note / 12 == pl / 12 && j && (u8)(nt[j - 1] - '-') <= '9' - '-') /* (its octave: digits, "-") */
                j--;
            nt[j] = '>';
            cfw_note_name(nt + j + 1, pl, b2);
        }
    }
    j = 0;
    if (b2) { /* "+25" */
        if (mc)
            mtx[j++] = mc > 0 ? '+' : '-';
        ui_put_u(mtx + j, (u32)(mc < 0 ? -mc : mc));
    } else {
        for (const char *p = g->val[1]; p && *p && j < sizeof mtx - 1 && *p != ' ' && *p != 'c'; p++)
            mtx[j++] = *p;
        mtx[j] = 0;
    }
    u32 sc[2]; /* the track's scale; its own: TR on the box (TRK ran out), "Project" while its picker is on the project's */
    const u8 *tr = tk_of(g, PK_ROOT), *ts = tk_of(g, PK_SCALE);
    cfw_scale_of(cfw_home_track(g->home), sc);
    const char *lab[4] = {"NOTE", b2 ? "BEND" : "MICRO", tr && *tr ? "TR ROOT" : "ROOT", ts && *ts ? "TR SCL" : "SCALE"};
    const char *val[4] = {nt, mtx[0] ? mtx : "0",
                          g->xsel == 1 && tr && !*tr ? "Proj" : pk_name(PK_ROOT, sc[1] % 12),
                          g->xsel == 2 && ts && !*ts ? "Proj" : pk_name(PK_SCALE, sc[0] < SCALES ? sc[0] : 0)};
    const char *unit[4] = {0, b2 ? 0 : "c", 0, 0};
    v3_boxes_mod(g, lab, val, unit, g->xsel ? 1 + (s32)g->xsel : (s32)g->active, acc, 4);
    x_keys(g, "NOTE", b2 ? "PITCHBEND" : "MICRO", "ROOT", "SCALE", acc);
}

static void heads(struct pg *g)
{
    dl(DL_COLOR_A(255u)); /* opaque */
    struct sample sm;
    if (g->page == PG_HOME)
        cfw_home_heads(g->home);
    else if (g->page == PG_SMPV && cfw_home_cur_sample(g->app, &sm))
        cfw_home_wave_heads(&sm, SV_X0, SV_Y0 + 4, SV_X1, SV_Y1 - 4);
    else if (g->page == PG_SMPK && cfw_home_cur_sample(g->app, &sm))
        cfw_home_wave_heads(&sm, SK_X0, SK_Y0, SK_X1, SK_Y1);
    else if (g->slv)
        cfw_slicer_heads(g->app, cfw_home_track(g->home), 1);
    else if (g->page == PG_ENV)
        env_head(g);
    else if (g->page == PG_SE)
        cfw_se_heads();
}

/* Perform (canvas 25 v2 + 49): the held effect as one card in its pad group's colour: the name, the value big, and a
 * picture (Tune the semitones, Filter the curve, Overdrive / Bit Depth as on their knob pages, Rearrange / Repeat /
 * Delay / Reverb the name's pixel icon, Loop the repeated slice) */
static void perf_v3(const struct pg *g)
{
    static const char gn[] = "Tune\0Filter Cutoff\0Overdrive\0Bit Depth\0Rearrange\0Repeat\0Delay\0Reverb\0Loop\0";
    static const u32 gc[10] = {0xff1800, 0xf7911e, 0xffff61, 0xffff61, 0x6aff5d, 0x84fcdd, 0x5d3eff, 0xffb9ff, 0xff60a4, UI_AMBER};
    const char *v = g->val[0], *q = gn;
    int kind = 0, n = 0, d = 1, neg = *v == '-';
    for (; *q && !cfw_str_eq(g->title[0], q); q += slen(q) + 1)
        kind++;
    const u32 acc = gc[kind];
    const int x0 = 8, x1 = 312, y0 = 30, y1 = 212, px0 = x0 + 14, px1 = x1 - 14, py0 = y0 + 72, py1 = y1 - 12,
              w = px1 - px0, cy = (py0 + py1) / 2, cw = w / 16;
    char lab[24];
    upper(lab, g->title[0], sizeof lab);
    ui_rect(UI_CARD, x0, y0, x1, y1, 6);
    ui_rect(acc, x0, y0, x0 + 3, y1, 0);
    ui_text(px0, y0 + 8, UI_S, UI_SUB, 0, lab);
    u32 f = UI_XL;
    while (f > UI_M && ui_text_w(f, v) > w)
        f--;
    ui_text(px0, y0 + 28, f, UI_TEXT, 0, v);
    if (!num_at(v + (neg || *v == '+'), &n)) /* "Low-Pass 40": the number after the type */
        for (q = v; *q; q++)
            if (*q == ' ')
                num_at(q + 1, &n);
    for (q = v; *q && *q != '/'; q++)
        ;
    if (*q)
        num_at(q + 1, &d);
    if (kind == 0) { /* -12 .. +12 semitones, octaves taller; the bar from 0 to the value */
        const int st = w / 24, cx = px0 + w / 2, e = cx + (neg ? -n : n) * st;
        for (int i = -12; i <= 12; i++) {
            int hh = i == 0 ? 24 : i % 12 == 0 ? 16 : 8;
            ui_rect(UI_DIM, cx + i * st - 1, cy - hh, cx + i * st + 1, cy + hh, 0);
        }
        ui_rect(acc, e < cx ? e : cx, cy - 4, e < cx ? cx : e, cy + 4, 2);
        ui_rect(acc, e - 5, cy - 14, e + 5, cy + 14, 3);
    } else if (kind == 1) {
        cfw_fcurve(cfw_str_is(v, "High") ? n * 100 : -n * 100, 0, 0, px0, py0, w, py1, acc, acc);
    } else if (kind == 2 || kind == 3) {
        fx_shape(kind, (float)n / 100.0f, kind == 2 ? 2 : n, px0, py0, px1, py1, acc);
    } else if (kind >= 4 && kind <= 7) { /* Rearrange / Repeat / Delay / Reverb: the name's pixel icon, 72 px, centred */
        cfw_icon(v, (px0 + px1) / 2 - 36, py0 + (py1 - py0 - 72) / 2, 3, acc); /* (user, 2026-11-24; Repeat 2026-12-01) */
    } else { /* Loop: n / d steps played over and over (the first lit) */
        for (int s = 0; s < 16; s++)
            ui_rect(UI_DIM, px0 + s * cw, py1 - 6, px0 + s * cw + cw - 2, py1, 1);
        if (kind == 8 && n > 0 && d > 0)
            for (int i = 0, a = 0; a < 16 * cw && i < 128; i++) {
                int b = (i + 1) * n * cw / d;
                b = b > 16 * cw ? 16 * cw : b;
                ui_rect(i ? ui_shade(acc, i & 1 ? 110 : 160) : acc, px0 + a, cy - 16, px0 + b - 1, cy + 16, 0);
                a = b;
            }
    }
}

/* the pattern view (canvas 34): pattern mode (key 2) shows it in place of the overview: the pattern playing big, the
 * queued one in amber, and the 128 patterns as the pads show them (white playing, amber ring queued, grey with
 * content, dark empty) */
static char *pat_num(char *b, s32 n) /* 1-based, two digits at least */
{
    if (n < 10)
        *b++ = '0';
    return ui_put_u(b, (u32)n);
}

static void pat_v3(const struct pg *g)
{
    void *pm = (char *)g->app + APP_PATMGR;
    const s32 play = (s32)U32(pm, PM_PLAYING), q = (s32)U32(pm, PM_QUEUED);
    const u8 *used = cfw_pat_used();
    char b[8];
    pat_num(b, play + 1);
    const int X0 = 9, X1 = 311, cw = 19; /* the grid centred (16 x 19 - 2), the texts on its edges; no left keys:
                                         * Shift + Fill deletes (stock) */
    ui_text(X0, 28, UI_S, UI_SUB, 0, "PATTERN");
    ui_text(X0, 42, UI_XL, UI_TEXT, 0, b);
    if (q >= 0 && q < 128 && q != play) {
        pat_num(b, q + 1);
        ui_text(X0 + 80, 28, UI_S, UI_AMBER, 0, "NEXT");
        ui_text(X0 + 80, 42, UI_XL, UI_AMBER, 0, b);
    }
    const struct mod_save *ms = cfw_mod_save_data();
    const u8 *pc = ms ? ms->pcol : 0;
    const s32 h = g->pc_held && g->pc_turned ? (s32)((g->pc_held - 1u) / LED_COLS * PAD_COLS + (g->pc_held - 1u) % LED_COLS) : -1;
    if (h >= 0 && h < 128) { /* colouring: that pattern and its colour, right */
        u32 k = pc ? pc[h] : 0;
        pat_num(b, h + 1);
        ui_text(X1, 28, UI_S, UI_SUB, OPT_RIGHTX, "PATTERN");
        ui_text(X1 - 34, 42, UI_XL, UI_TEXT, OPT_RIGHTX, b);
        ui_rect(k ? ui_pal_rgb[k - 1] : UI_GRID, X1 - 26, 45, X1, 71, 4);
        ui_text(X1, 74, UI_S, k ? UI_TEXT : UI_SUB, OPT_RIGHTX, k ? ui_pal_name[k - 1] : "None");
    }
    for (s32 i = 0; i < 128; i++) {
        const int x = X0 + (i & 15) * cw, y = 94 + (i >> 4) * 14;
        const u32 k = pc ? pc[i] : 0, full = used && used[i >> 3] >> (i & 7) & 1;
        const u32 c = i == play ? UI_TEXT : k ? (full ? ui_pal_rgb[k - 1] : ui_shade(ui_pal_rgb[k - 1], 70))
                    : full ? 0x3a3a42 : UI_POPUP;
        if (i == q && q != play)
            ui_rect(UI_AMBER, x - 1, y - 1, x + cw, y + 13, 2);
        ui_rect(c, x, y, x + cw - 2, y + 12, 2);
    }
}

int cfw_pages_render(void *w)
{
    struct pg *g = pg_valid();
    dl_reset();
    /* home / Start / End: the picture is kept, a frame where only the playhead moved just draws the playhead */
    u32 slot = (u32)cfw_ram.view.slot;
    int slv = g && g->slv; /* (the tick's: as the key it made) */
    int lay = g && (g->page == PG_HOME || g->page == PG_SE || g->page == PG_SMPV || g->page == PG_SMPK || g->page == PG_ENV) &&
              !g->layer;
    u32 lkey = g ? g->key : 0;
    if (lay && g->page == PG_HOME)
        lkey ^= cfw_home_view(g->home); /* the home's waveform follows the playing part: a new part, a new picture */
    if (lay) /* the playhead this frame draws, as found before it draws (a change meanwhile gets a frame of its own) */
        g->heads_pos = head_p(g);
    if (lay && ui_layer_reuse(&g->pic, w, slot, lkey)) {
        heads(g);
        ui_end();
        return 0;
    }
    ui_begin(UI_PANEL); /* cover the stock page */
    if (g && g->page == PG_FX && g->fxe) {
        fx_draw(g); /* the Reverb / Delay editor */
    } else if (g && g->page == PG_HOME) {
        cfw_home_draw(g->home);
    } else if (g && g->page == PG_PAT) {
        pat_v3(g);

    } else if (g && g->page == PG_SMPV) {
        cfw_home_sample_view(g->app); /* SAMPLE clicked: the sample, its name, the encoder steps */
#ifdef SYNTH_ED
    } else if (g && g->page == PG_SYNTH) {
        if (g->sed_mx)
            cfw_sed_mx_draw(g->app, g->sed_slot, g->sed_src, g->sed_lit, fw_millis - g->sed_ms < 1500u);
        else
            cfw_sed_draw(g->app, g->sed_slot, g->sed_page, g->sed_lit, fw_millis - g->sed_ms < 1500u, cfw_ram.view.shift & 1);
#endif
    } else if (slv) {
        cfw_slicer_draw(g->app, cfw_home_track(g->home)); /* a Slice track: the Slicer */
    } else if (g && g->page == PG_SE) {
        se_v3(g);
    } else if (g && g->page == PG_ROWS && g->mfx && (g->layer || cfw_mfx_open()) && cfw_mfx_draw(g->mfx - 1u)) {
        /* (MIDI FX drawn: the Shift layer of a MIDI track's Repeat page) */
    } else if (g && g->page == PG_ENV) {
        env_v3(g); /* the v3 full view */
    } else if (g && g->page == PG_SMPK) {
        smpk_v3(g);
    } else if (g && g->page == PG_VOLUME) {
        mix_v3(g); /* the v3 full views */
    } else if (g && g->page == PG_NOTE) {
        pitch_v3(g);
    } else if (g && g->page == PG_FILTER) {
        filter_v3(g); /* the v3 full view */
    } else if (g && g->page == PG_MASTER) {
        master_v3(g);
    } else if (g && (g->page == PG_FX || g->page == PG_DRIVE)) {
        fx_v3(g);
    } else if (g && g->page == PG_PERF) {
        perf_v3(g);
    } else if (g) { /* PG_ROWS and every other knob page */
        rows_kit(g);
    }
    if (lay) {
        ui_layer_mark(&g->pic, w, slot, lkey);
        heads(g);
    } else if (g) {
        g->pic.n = 0; /* the slot's cache now holds another page */
    }
    ui_end();
    return 0;
}

