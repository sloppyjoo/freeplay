/* Knob page v4: the home overview (approved layout, adapted to the hardware's 12 px minimum).
 *
 * Shown by pages.c on the parameter screen while no knob view is open: touching / turning a knob opens that knob's
 * view, Back comes home (pages.c, in_view). The track: cfw_home_track_now (user, 2026-11-19 / 20). Its values are its
 * trigs' values (RE_NOTES "Groundwork for knob page v4"): one value, or the lowest..highest when trigs differ.
 *
 *   Filter tile (curve, LP / HP, amount)      Envelope tile (attack / decay shape)
 *   Start..End waveform of the track's sample (largest)          NOTE / PAN
 *   VOL bar (bank 2: VEL)                      FX strip: REV DLY DRV BIT in shades of the track colour
 * Left keys: LFO (Menu > LFO) / SAMPLE (the sample view; a synth track: PATCH). Scales from the stock pages: Filter /
 * Resonance / sends / Drive / Attack / Decay 0..10000 = 0..100 % (Filter signed: LP < 0 < HP), Start / End 0..32767 of
 * the sample, Note 60 = C4 (as trigs hold it: stock's Note page shows it 12 lower), Bit Depth in bits. */
#include "ui.h"


#define HOME_PARAMS 15 /* step params 0..14 */
extern char fw_app_obj[];
#define SCAN_MS 200
#define MAX_CUTS SE_SLICES /* (as many slices as the Slicer makes: past 32 the count stopped and the playhead hid) */
#define WAVE_W 200
#define HW_X0 (UI_LKEY_W + 4) /* the waveform box (draw() and the playhead layer, cfw_home_heads) */
#define HW_Y0 100
#define HW_Y1 172

struct home {
    u32 magic, ms;
    u8 track, ntrig, have_smp, last_sel; /* last_sel: the last single selected track + 1, 0 = none yet */
    s16 lo[HOME_PARAMS], hi[HOME_PARAMS];
    struct sample smp;
    s8 mm[2 * WAVE_W]; /* the waveform's min / max columns for the shown Start..End */
    s16 mm_start, mm_end;
    s32 mm_sample;
    u32 mm_gen; /* streamed waveforms done when the columns were made (stream.c) */
    const s16 *mm_x; /* the sample's data and length then (another project's or a replaced sample in the same slot) */
    u32 mm_n;
    char dev[2][24];        /* a bank-2 track: its device's kind (MIDI / the synth's engine) and name */
    u32 vals_hash;          /* the scanned values' hash (every SCAN_MS); the playhead is added on every call */
    void *held0;            /* the first held trig when scanned (another one, or another track: scanned at once) */
    /* the track's parts in step order: each distinct (sample, Start) with its End. Slices made with Slice > To Folder
     * are separate samples, one part each; a sample sliced by Start gives a part per Start */
    u8 nparts;
    s16 part_smp[MAX_CUTS];
    u16 part_at[MAX_CUTS], part_end[MAX_CUTS];
    void *pool;
    /* what the waveform shows: the playing part (zoomed to it), else the trigs' first sample Start..End */
    s8 play;                /* the part playing now, -1 none */
    struct sample vsmp;     /* its sample */
    u16 va, vz;             /* its region, 0..32767 */
    s16 mo[HOME_PARAMS];    /* what the LFOs add to each value right now (the tiles move with them) */
};
_Static_assert(__builtin_offsetof(struct home, hi) == __builtin_offsetof(struct home, lo) + sizeof(s16) * HOME_PARAMS,
               "lo and hi next to each other (the scan's hash, cfw_home_draw)");
#define HOME_MAGIC 0x484f4d31u /* "HOM1" */

/* track t of the pattern on screen, 0 when the view is not there; *len (if asked) its steps */
void *cfw_app_track(void *app, int t, u32 *len)
{
    void *pv = PTR((char *)app + APP_CTRL + CTRL_SEL, SEL_PVIEW);
    void *trk = cfw_ptr_ok(pv) ? VFN(pv, PV_VT_TRACK, void *, int)(pv, t) : 0;
    trk = cfw_ptr_ok(trk) ? trk : 0;
    if (len)
        *len = trk ? VFN(trk, TRACK_VT_LEN, u32)(trk) : 0;
    return trk;
}

/* a step object of the pattern on screen, 0 if none */
void *cfw_app_step(void *app, int track, int step)
{
    void *trk = cfw_app_track(app, track, 0);
    return trk ? VFN(trk, TRACK_VT_STEP, void *, int)(trk, step) : 0;
}

/* the step a step pad shows (pad: row * LED_COLS + column; the grid's bank and the track's page), 0 if none */
void *cfw_pad_step(void *app, u32 pad)
{
    void *ctrl = (char *)app + APP_CTRL, *mode = PTR(ctrl, CTRL_MODE);
    u32 row = pad / LED_COLS, col = pad % LED_COLS, t = row + (U8(mode, MODE_BANK) ? PAD_ROWS : 0u);
    if (row >= PAD_ROWS || col >= PAD_COLS)
        return 0;
    u32 s = col + U32(ctrl, CTRL_TRACK_PAGE + 4 * t) * PAD_COLS;
    return s < NUM_STEPS ? cfw_app_step(app, (int)t, (int)s) : 0;
}

/* one waveform column: both channels' lowest and highest sample of frames [a, b) (at most ~48 read each), in 8 bits */
__attribute__((noinline)) static void mm_col(const struct sample *sm, u32 a, u32 b, s8 *o)
{
    if (cfw_st_minmax(sm->ch[0], a, b, o)) /* streamed past the pool's start: its waveform parts */
        return;
    u32 step = (b - a) / 48 + 1;
    s32 lo = 0, hi = 0;
    for (u32 c = 0; c < 2; c++) /* (mono: the same channel twice) */
        for (u32 i = a; i < b && i < sm->frames; i += step) {
            s32 v = sm->ch[c][i] >> 8;
            lo = v < lo ? v : lo;
            hi = v > hi ? v : hi;
        }
    o[0] = (s8)(lo < -127 ? -127 : lo);
    o[1] = (s8)(hi > 127 ? 127 : hi);
}

static void wave_for(struct home *h, const struct sample *smp, s32 si, s16 a, s16 z)
{
    const s16 *x = smp->ch[0];
    u32 n = smp->frames;
    if (h->mm_sample == si && h->mm_start == a && h->mm_end == z && h->mm_gen == ST_GEN() && h->mm_x == x && h->mm_n == n)
        return;
    h->mm_gen = ST_GEN();
    h->mm_sample = si;
    h->mm_start = a;
    h->mm_end = z;
    h->mm_x = x, h->mm_n = n;
    u32 f0 = (u32)((u64)(u16)h->mm_start * n / 32768u), f1 = (u32)((u64)(u16)h->mm_end * n / 32768u);
    if (f1 <= f0 + WAVE_W)
        f1 = f0 + WAVE_W < n ? f0 + WAVE_W : n;
    u32 span = f1 > f0 ? f1 - f0 : 1;
    for (u32 c = 0; c < WAVE_W; c++)
        mm_col(smp, f0 + span * c / WAVE_W, f0 + span * (c + 1) / WAVE_W, h->mm + 2 * c);
}

static void waveform(struct home *h) { wave_for(h, &h->smp, h->lo[SP_SAMPLE], h->lo[SP_START], h->hi[SP_END]); }

/* the part playing now: the home track's voice, the part whose Start it began at (the last at or before it, of the
 * voice's sample; by the start, not the position: a voice ending at its slice's end is at the next one's Start).
 * *pos = where the voice is (0 .. 32768), *sm = the part's sample. -1 = nothing playing. */
static s32 find_play(const struct home *h, u32 *pos, struct sample *sm)
{
    s32 best = -1, ls = -2;
    u32 from = 0, ok = 0;
    struct sample t;
    for (u32 k = 0; h->pool && h->track < MOD_TRACKS && k < h->nparts; k++) {
        if (h->part_smp[k] != ls) { /* (a sliced track's parts share one sample: looked up once) */
            ls = h->part_smp[k];
            ok = cfw_pool_sample(h->pool, (u32)ls, &t) && cfw_track_voice(h->track, &t, &from, pos);
        }
        if (ok && h->part_at[k] <= from && (best < 0 || h->part_at[k] > h->part_at[best]))
            best = (s32)k;
    }
    return best >= 0 && cfw_pool_sample(h->pool, (u32)h->part_smp[best], sm) ? best : -1;
}

/* the track's parts are one sample's slices (the Slicer, or Starts set by hand): it is shown whole */
static int one_sample(const struct home *h)
{
    for (u32 k = 1; k < h->nparts; k++)
        if (h->part_smp[k] != h->part_smp[0])
            return 0;
    return h->nparts > 1 && h->part_smp[0] >= 0;
}

/* a sliced home's count: one sample on a Slice track: the Slicer's slices (*k: the one part p starts in, 1-based), else its
 * parts (*k: p + 1) */
static u32 slice_n(const struct home *h, s32 p, u32 *k)
{
    const struct mod_save *ms = one_sample(h) && h->track < MOD_TRACKS && cfw_slicer_on(h->track) ? cfw_mod_save_data() : 0;
    const u16 *c = ms ? ms->cut[h->track] : 0;
    u32 n = c && c[0] && c[0] <= MOD_SLICES ? c[0] : h->nparts, j = 1;
    if (c && n == c[0])
        while (j < n && p >= 0 && c[j] <= h->part_at[p])
            j++;
    *k = c && n == c[0] ? j : (u32)p + 1;
    return n;
}

/* the part shown: the one playing (*pos, *sm: find_play), else between two trigs while the sequencer runs the last
 * one shown (*pos 0; hardware 2026-12-14: the lit slice and its chip went off between steps, the picture drawn again
 * each time) */
static s32 shown(const struct home *h, u32 *pos, struct sample *sm)
{
    s32 k = h->nparts ? find_play(h, pos, sm) : -1;
    if (k < 0 && h->play >= 0 && h->play < (s32)h->nparts && cfw_seq_playing(fw_app_obj))
        k = h->play, *pos = 0;
    return k;
}

/* pages.c, before each frame of the home: the waveform shows the playing part, zoomed to it, else the trigs' first
 * sample Start..End; one sample's slices: the whole sample, still, its playing slice lit on the layer (cfw_home_heads;
 * user, 2026-12-07: the zoom to each slice jumped every step). Returns a key of what it shows (a change: drawn again). */
u32 cfw_home_view(void *st)
{
    struct home *h = st;
    if (!h || h->magic != HOME_MAGIC)
        return 0;
    u32 pos;
    s32 k = shown(h, &pos, &h->vsmp);
    h->play = (s8)k;
    if (one_sample(h) && (k >= 0 || cfw_pool_sample(h->pool, (u32)h->part_smp[0], &h->vsmp))) {
        h->va = 0, h->vz = 32767;
        wave_for(h, &h->vsmp, h->part_smp[0], 0, 32767);
        return 0x51ed270bu ^ (u32)(k >= 0); /* (playing or not: the chip's place; the slice itself is the layer's) */
    }
    if (k >= 0) {
        u32 a = h->part_at[k], z = h->part_end[k];
        if (z <= a) /* End before Start (reverse) or not set: to the end */
            z = 32767;
        h->va = (u16)a;
        h->vz = (u16)z;
        wave_for(h, &h->vsmp, h->part_smp[k], (s16)a, (s16)z);
    } else if (h->have_smp) {
        cfw_copy(&h->vsmp, &h->smp, sizeof h->smp);
        h->va = (u16)h->lo[SP_START];
        h->vz = (u16)h->hi[SP_END];
        waveform(h);
    }
    return (u32)(k + 2) * 0x9e3779b1u;
}

/* the playhead layer's trigger: the part shown and where its voice is (0 = none: a Stop between two trigs draws a
 * frame, the view lets the part go) */
u32 cfw_home_head_key(void *st)
{
    struct home *h = st;
    u32 pos = 0;
    struct sample sm;
    s32 k = h && h->magic == HOME_MAGIC ? shown(h, &pos, &sm) : -1;
    return k < 0 ? 0 : (u32)(k + 1) << 16 | (pos & 0xffff);
}

/* a bank-2 track's device (trig param 9, where a sample track has its Sample): Jack / USB Channel n = MIDI; Synth n
 * (Play+): stock's own "Synth 1 (VAP)" and the patch name. dev[0] the kind, dev[1] the name; both empty otherwise */
#ifdef APP_SYNTHMGR
extern void fw_synth_title(void *str, void *mgr, u32 slot); /* std::string out: "Synth {} ({})" */
static void str_cut(char *d, const char *s, u32 n)
{
    n = n > 23 ? 23 : n;
    cfw_copy(d, s, n);
    d[n] = 0;
}
#endif
static void dev_names(void *app, struct home *h)
{
    s32 d = h->lo[SP_DEVICE];
    char *a = h->dev[0], *b = h->dev[1];
    a[0] = b[0] = 0;
    (void)app;
    if (h->track < MOD_TRACKS || d < 0)
        return;
    if (d < DEV_SYNTH0) {
        ui_put_s(a, h->hi[SP_DEVICE] != d ? "MIDI, several" : "MIDI");
        ui_put_u(ui_put_s(b, d < DEV_USB0 ? "Jack Channel " : "USB Channel "), (u32)(d & 15) + 1);
        return;
    }
#ifdef APP_SYNTHMGR
    if (d >= DEV_SYNTH0 + DEV_SYNTH_N)
        return;
    char *mgr = (char *)app + APP_SYNTHMGR, *sl = mgr + (u32)(d - DEV_SYNTH0) * SYNTH_SLOT_SIZE;
    std_string s;
    fw_synth_title(&s, mgr, (u32)(d - DEV_SYNTH0));
    str_cut(a, s.p, s.n);
    cfw_str_free(&s);
    if (cfw_ptr_ok(PTR(sl, SLOT_PATCH_NAME)))
        str_cut(b, PTR(sl, SLOT_PATCH_NAME), U32(sl, SLOT_PATCH_NAME + 4));
#endif
}

/* the knob pages' track now (stock's formatters ask before the home's next scan): held trigs' (or the Shift-selected
 * ones', user 2026-11-20 / 21: they act as held), else the one selected track, else the last one selected
 * (remembered), else the last touched */
u32 cfw_home_track_now(void *st)
{
    struct home *h = st;
    if (!h || h->magic != HOME_MAGIC)
        return 0;
    u32 mask = U32(fw_app_obj + APP_CTRL + CTRL_SEL, SEL_TRACKS) & 0xffffu, t;
    if (mask && !(mask & (mask - 1))) /* exactly one track selected */
        h->last_sel = (u8)(__builtin_ctz(mask) + 1);
    if (h->last_sel)
        t = h->last_sel - 1u;
    else
        t = cfw_mod_track() < NUM_TRACKS ? cfw_mod_track() : 0;
    void *o;
    u8 ht;
    return cfw_held_steps(fw_app_obj, &o, &ht, 1) && ht < NUM_TRACKS ? ht : t;
}

/* the track and its trigs' values; recomputed every SCAN_MS, at once on another track or held trig. Returns the view's
 * hash (redraw on change). */
u32 cfw_home_update(void *app, void **slot)
{
    struct home *h = *slot;
    if (!h || h->magic != HOME_MAGIC) {
        if (!(h = cfw_state_make(slot, sizeof *h, HOME_MAGIC)))
            return 0;
        h->mm_sample = -2;
        h->ms = fw_millis - SCAN_MS;
    }
    u32 t = cfw_home_track_now(h); /* with trigs held, the values are theirs */
    void *held[NUM_STEPS];
    int nheld = cfw_held_steps(app, held, 0, NUM_STEPS);
    if (fw_millis - h->ms < SCAN_MS && t == h->track && (nheld ? held[0] : 0) == h->held0)
        goto heads; /* (stock's own texts change at once: its values and ours stay one) */
    h->ms = fw_millis;
    h->track = (u8)t;
    h->held0 = nheld ? held[0] : 0;
    u32 len, trigs = 0, locks = 0;
    void *trk = cfw_app_track(app, (int)t, &len);
    for (u32 p = 0; p < HOME_PARAMS; p++)
        h->lo[p] = 32767, h->hi[p] = -32768;
    u32 npairs = 0;
    /* the track object answers getParam too (its own values, which a trig without its own plays) */
    for (u32 i = 0; i < len && i < NUM_STEPS; i++) {
        void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
        if (!cfw_step_on(st))
            continue;
        if (nheld) {
            int k = 0;
            while (k < nheld && held[k] != st)
                k++;
            if (k == nheld)
                continue; /* not one of the held trigs */
        }
        trigs++;
        locks += !cfw_step_plays(st);
        s16 pv_[HOME_PARAMS];
        for (u32 p = 0; p < HOME_PARAMS; p++) {
            s16 v = p == SP_END ? SP_POS_MAX : 0;
            if (!cfw_param(st, p, &v))
                cfw_param(trk, p, &v); /* not set on the trig: the track's */
            pv_[p] = v;
            h->lo[p] = v < h->lo[p] ? v : h->lo[p];
            h->hi[p] = v > h->hi[p] ? v : h->hi[p];
        }
        /* the parts: the distinct (sample, Start) pairs on this track, each with its first trig's End */
        u32 k = 0;
        while (k < npairs && !(h->part_smp[k] == pv_[SP_SAMPLE] && h->part_at[k] == (u16)pv_[SP_START]))
            k++;
        if (k == npairs && npairs < MAX_CUTS) {
            h->part_smp[npairs] = pv_[SP_SAMPLE];
            h->part_end[npairs] = (u16)pv_[SP_END];
            h->part_at[npairs++] = (u16)pv_[SP_START];
        }
    }
    if (t >= MOD_TRACKS)
        npairs = 0; /* (param 9 is the Device there: no samples) */
    h->nparts = (u8)npairs;
    if (!trigs) { /* no trigs: what the first step holds if it says so, else what a new trig starts with */
        static const s16 dflt[HOME_PARAMS] = {7600, 0, 0, 0, 16, 0, 60, 0, 0, -1, 0, 32767, 0, 0, 0};
        void *st = cfw_app_step(app, (int)t, 0);
        for (u32 p = 0; p < HOME_PARAMS; p++) {
            s16 v = 0;
            if (!cfw_param(st, p, &v))
                v = dflt[p];
            h->lo[p] = h->hi[p] = v;
        }
    }
    h->ntrig = (u8)(trigs > 255 ? 255 : trigs);
    void *pool = cfw_app_pool(app);
    h->pool = pool;
    dev_names(app, h);
    if (nheld && locks == trigs && trigs) /* held lock trigs: what they are in the sample's place, no sample (hardware
                                          * 2026-12-12) */
        ui_put_s(h->dev[0], "LOCK TRIG"), ui_put_s(h->dev[1], "P-Lock");
    h->have_smp = (u8)(!h->dev[0][0] && t < MOD_TRACKS && cfw_pool_sample(pool, (u32)h->lo[SP_SAMPLE], &h->smp));
    if (h->have_smp)
        waveform(h);
    u32 hv = ui_fnv(FNV_BASIS, &h->track, 4);
    hv = ui_fnv(hv, h->lo, sizeof h->lo + sizeof h->hi);
    hv = ui_fnv(hv, &h->nparts, 1);
    hv = ui_fnv(hv, h->dev, sizeof h->dev); /* (a patch renamed or switched; a held trig made a lock trig: its values the
                                             * same) */
    hv = ui_fnv(hv, h->part_smp, sizeof h->part_smp[0] * npairs);
    hv = ui_fnv(hv, h->part_at, sizeof h->part_at[0] * npairs);
    h->vals_hash = ui_fnv(hv, h->part_end, sizeof h->part_end[0] * npairs);
heads:
    { /* the LFOs on the home track: the tiles show the moving value (a hash of it: redraw while it moves) */
        static const s8 tg[HOME_PARAMS] = {MT_VOLUME, MT_PAN, MT_FILTER, MT_RESO, MT_BITS, MT_DRIVE, MT_NOTE, MT_DELAY, MT_REVERB,
                                           -1, -1, -1, -1, MT_ATTACK, MT_DECAY}; /* by step parameter (SP_*) */
        u32 mh = 0;
        for (u32 p = 0; p < HOME_PARAMS; p++) {
            s32 o = tg[p] >= 0 && h->track < MOD_TRACKS ? cfw_mod_live_t((u32)tg[p], h->track) : 0;
            if (p == SP_NOTE)
                o /= 100; /* cents -> notes */
            h->mo[p] = (s16)o;
            mh = mh * 31 + (u32)(o >> 3);
        }
        return (h->vals_hash ^ mh * 0x9e3779b1u) | 1; /* (the playhead and the playing part: the layer's) */
    }
}

static s32 dev_of(const struct home *h) /* a bank-2 track's Device when all its trigs share it, else -1 */
{
    s32 d = h && h->magic == HOME_MAGIC && h->track >= MOD_TRACKS ? h->lo[SP_DEVICE] : -1;
    return d >= 0 && h->hi[SP_DEVICE] == d ? d : -1;
}
/* the home track's synth (0..2: its trigs' Device is Synth n, all the same), -1 none */
s32 cfw_home_synth(const void *st)
{
    s32 d = dev_of(st);
    return d >= DEV_SYNTH0 && d < DEV_SYNTH0 + DEV_SYNTH_N ? d - DEV_SYNTH0 : -1;
}
/* the home track's MIDI channel (0..15: its trigs' Device is Jack / USB Channel n, all the same), -1 none */
s32 cfw_home_midi(const void *st)
{
    s32 d = dev_of(st);
    return d >= 0 && d < DEV_SYNTH0 ? d & 15 : -1; /* (Jack or USB: the channel) */
}
u32 cfw_home_track(const void *st) { const struct home *h = st; return h && h->magic == HOME_MAGIC ? h->track : 0; }

/* the playhead layer (pages.c, every frame): where the voice is right now, at 1/16 px, inside the waveform box; one
 * sample's slices: the playing slice lit and its number (k / n), the picture under it stays */
void cfw_home_heads(void *st)
{
    struct home *h = st;
    u32 pos = 0;
    struct sample sm;
    if (!h || h->magic != HOME_MAGIC || h->play < 0)
        return;
    s32 v = find_play(h, &pos, &sm), one = one_sample(h); /* (-1: between two trigs, the part held) */
    const int wx0 = HW_X0, wy0 = HW_Y0, wy1 = HW_Y1;
    if (one) { /* the whole sample: the voice's part lit (the view key's part may be a frame behind) */
        s32 p = v >= 0 ? v : h->play;
        u32 a = h->part_at[p], z = h->part_end[p] > a ? h->part_end[p] : 32767u, k;
        char b[12];
        dl(DL_COLOR_A(48));
        ui_rect(UI_TEXT, wx0 + 4 + (int)(a * (u32)WAVE_W / 32768u), wy0 + 2, wx0 + 4 + (int)(z * (u32)WAVE_W / 32768u), wy1 - 2, 0);
        dl(DL_COLOR_A(255));
        u32 n = slice_n(h, p, &k);
        ui_put_u(ui_put_s(ui_put_u(b, k), " / "), n);
        ui_chip(wx0 + 4, wy0 + 4, UI_S, 0, ui_track_color(h->track), b);
    }
    if (v < 0 || (!one && v != h->play))
        return; /* (no voice; or another part started: the next frame shows its view) */
    float u = (float)pos, a = (float)h->va, z = (float)h->vz;
    if (!(z > a && u >= a && u <= z))
        return;
    dl(DL_COLOR_RGB(UI_AMBER));
    dl(DL_LINE_WIDTH(20));
    dl(DL_BEGIN(PRIM_LINES));
    vline((wx0 + 4) * SUB + (int)((u - a) / (z - a) * (float)((WAVE_W - 1) * SUB)), wy0 + 2, wy1 - 2);
    dl(DL_END);
}

/* ---- the SAMPLE key (approved step 17): held = the sample's folder as a list over the waveform; the encoder steps
 * through it on the home track's trigs. With that track selected the step goes through stock's own Sample knob, so
 * stock edits, undoes and auditions it (Settings > Knob Preview); else FreePlay sets the trigs (no audition). */
extern void fw_in_knob(void *l, u32 a, u32 b, u32 c);

/* the project's sample pool, 0 without a project (also colors.c) */
void *cfw_app_pool(void *app)
{
    void *proj = PTR((char *)app + APP_PATMGR, PM_PROJECT);
    void *pool = cfw_ptr_ok(proj) ? PTR(proj, PROJ_POOL) : 0;
    return cfw_ptr_ok(pool) ? pool : 0;
}

s32 cfw_pool_folder(void *pool, s32 si)
{
    void *meta = PTR(pool, POOL_META);
    if (!cfw_ptr_ok(meta) || si < 0 || si >= POOL_SLOTS)
        return -1;
    u32 fo = U32(meta, 4 * (u32)si);
    return fo < U32(meta, POOL_FOLDERS) ? (s32)fo : -1;
}

/* the next loaded sample of the same folder from si in direction dir (+1 / -1), -1 none */
static s32 folder_next(void *pool, s32 si, s32 dir)
{
    s32 fo = cfw_pool_folder(pool, si);
    struct sample sm;
    for (s32 k = si + dir; k >= 0 && k < POOL_SLOTS; k += dir)
        if (cfw_pool_folder(pool, k) == fo && cfw_pool_sample(pool, (u32)k, &sm))
            return k;
    return -1;
}

/* the home track's first trig, else its first step */
static void *home_step(void *app)
{
    const struct home *h = cfw_pages_home_state();
    u32 t = h && h->magic == HOME_MAGIC ? h->track : 0, len; /* the track the home shows (selected / last selected) */
    void *trk = cfw_app_track(app, (int)t, &len);
    for (u32 i = 0; i < len && i < NUM_STEPS; i++) {
        void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
        if (cfw_step_on(st))
            return st;
    }
    return trk ? VFN(trk, TRACK_VT_STEP, void *, int)(trk, 0) : 0;
}

s32 cfw_home_sample_now(void *app)
{
    void *st = home_step(app);
    s16 v = -1;
    cfw_param(st, SP_SAMPLE, &v);
    return v;
}

void cfw_home_sample_step(void *app, s32 d)
{
    struct home *h = cfw_pages_home_state();
    void *pool = cfw_app_pool(app);
    if (!h || h->magic != HOME_MAGIC || !pool || !d || h->track >= MOD_TRACKS)
        return;
    u32 mask = U32((char *)app + APP_CTRL + CTRL_SEL, SEL_TRACKS) & 0xffffu;
    if (mask == 1u << h->track) { /* that track selected: stock's Sample knob (its edit, undo and audition) */
        fw_in_knob((char *)app + APP_LISTENER, SAMPLE_KNOB, (u32)d, 0);
        return;
    }
    s32 si0 = cfw_home_sample_now(app), si = si0, dir = d > 0 ? 1 : -1;
    for (s32 n = d > 0 ? d : -d; n > 0; n--) {
        s32 k = folder_next(pool, si, dir);
        if (k < 0)
            break;
        si = k;
    }
    if (si < 0 || si == si0)
        return;
    u32 len;
    void *trk = cfw_app_track(app, (int)h->track, &len);
    cfw_edit_begin((char *)app + APP_CTRL, "Sample");
    cfw_edit_lock();
    for (u32 i = 0; i < len && i < NUM_STEPS; i++) {
        void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)i);
        if (cfw_step_on(st))
            VFN(st, STEP_VT_SET_PARAM, void, int, int)(st, SP_SAMPLE, (int)si);
    }
    cfw_edit_unlock();
    h->ms = fw_millis - SCAN_MS; /* the home reads its trigs again now */
}

/* the home track's sample (its first trig's, else step 1's), 0 = none loaded */
int cfw_home_cur_sample(void *app, struct sample *sm)
{
    void *pool = cfw_app_pool(app);
    s32 si = cfw_home_sample_now(app);
    return cfw_pool_sample(pool, (u32)si, sm); /* (no pool, a negative index, no frames: 0) */
}

#define SW_MAX 300 /* waveform columns at most */

/* The Start / End page's waveform: the window [v0, v0 + sp) of the sample (positions 0..32768) in x0..x1, the columns
 * xa..xb in `in`, the rest in `out`. Each column is fixed to its own part of the sample (column g of the whole zoom
 * level), so moving a point only recolours and scrolling moves whole columns: no jitter (user, 2026-11-21). */
void cfw_home_wave_cols(const struct sample *sm, u32 v0, u32 sp, int x0, int y0, int x1, int y1, int xa, int xb,
                        u32 out, u32 in)
{
    s8 mm[2 * SW_MAX];
    u32 w = (u32)(x1 - x0), n = sm->frames;
    if (x1 <= x0 || !sp)
        return;
    w = w > SW_MAX ? SW_MAX : w;
    u32 g0 = v0 * w / sp;
    for (u32 c = 0; c < w; c++) {
        u32 g = g0 + c, fa = (u32)(((u64)(g * sp * 16u / w) * n) >> 19), fb = (u32)(((u64)((g + 1) * sp * 16u / w) * n) >> 19);
        mm_col(sm, fa, fb > fa ? fb : fa + 1, mm + 2 * c);
    }
    s32 ca = xa - x0, cb = xb - x0;
    ca = ca < 0 ? 0 : ca > (s32)w ? (s32)w : ca;
    cb = cb < ca ? ca : cb > (s32)w ? (s32)w : cb;
    int cy = (y0 + y1) / 2, hh = (y1 - y0) / 2 - 2;
    if (ca)
        ui_wave(x0, cy, hh, mm, (u32)ca, out);
    if (cb > ca)
        ui_wave(x0 + ca, cy, hh, mm + 2 * ca, (u32)(cb - ca), in);
    if ((s32)w > cb)
        ui_wave(x0 + cb, cy, hh, mm + 2 * cb, w - (u32)cb, out);
}

/* a sample's whole waveform between x0..x1, centred in y0..y1, in colour acc */
void cfw_home_wave(const struct sample *sm, int x0, int y0, int x1, int y1, u32 acc)
{
    cfw_home_wave_cols(sm, 0, 32768u, x0, y0, x1, y1, x0, x1, acc, acc);
}

/* the playhead layer over that waveform: every voice playing the sample now (an audition included), amber */
void cfw_home_wave_heads(const struct sample *sm, int x0, int y0, int x1, int y1)
{
    u32 pos[4];
    int n = cfw_voice_heads(sm, pos, 4), w = x1 - x0 > SW_MAX ? SW_MAX : x1 - x0;
    if (n <= 0)
        return;
    dl(DL_COLOR_RGB(UI_AMBER));
    dl(DL_LINE_WIDTH(20));
    dl(DL_BEGIN(PRIM_LINES));
    for (int i = 0; i < n; i++)
        if (pos[i] < 32768u)
            vline(x0 * SUB + (int)((float)pos[i] / 32768.0f * (float)(w * SUB)), y0, y1);
    dl(DL_END);
}

/* the sample view (SAMPLE clicked on the home, until Back): the home track's sample as a large waveform, its name
 * underneath, its folder and place in it; the encoder steps through the folder (cfw_home_sample_step). The playhead
 * of an audition: cfw_home_wave_heads on the layer (pages.c). */
void cfw_home_sample_view(void *app)
{
    const struct home *h = cfw_pages_home_state();
    void *pool = cfw_app_pool(app);
    s32 si = cfw_home_sample_now(app), fo = pool ? cfw_pool_folder(pool, si) : -1;
    u32 acc = h && h->magic == HOME_MAGIC ? ui_track_color(h->track) : UI_TEXT;
    struct sample sm;
    char b[40];
    ui_text(SV_X0, 30, UI_S, UI_SUB, 0, "SAMPLE");
    if (fo < 0 || !cfw_pool_sample(pool, (u32)si, &sm)) {
        ui_text(160, 110, UI_M, UI_SUB, OPT_CENTERX, h && h->ntrig ? "Sample not loaded" : "No trigs");
        return;
    }
    u32 pos = 1, cnt = 1; /* where it sits in its folder: n of m */
    for (s32 k = folder_next(pool, si, -1); k >= 0; k = folder_next(pool, k, -1))
        pos++, cnt++;
    for (s32 k = folder_next(pool, si, 1); k >= 0; k = folder_next(pool, k, 1))
        cnt++;
    ui_put_u(ui_put_s(ui_put_u(b, pos), " / "), cnt);
    ui_text(SV_X1, 30, UI_S, UI_SUB, OPT_RIGHTX, b);
    ui_rect(UI_BG, SV_X0 - 4, SV_Y0, SV_X1 + 4, SV_Y1, 4);
    cfw_home_wave(&sm, SV_X0, SV_Y0 + 4, SV_X1, SV_Y1 - 4, acc);
    ui_fit(b, sizeof b, sm.name, UI_L, SV_X1 - SV_X0); /* the name underneath, large; the folder small */
    ui_text(160, SV_Y1 + 8, UI_L, UI_TEXT, OPT_CENTERX, b);
    const char *fn = (const char *)PTR(pool, POOL_META) + POOL_NAMES + (u32)fo * POOL_NAME_LEN;
    ui_fit(b, POOL_NAME_LEN, fn, UI_S, SV_X1 - SV_X0);
    ui_text(160, SV_Y1 + 34, UI_S, UI_SUB, OPT_CENTERX, b[0] ? b : "Samples");
}

/* a trig that starts a note on step st: on, and not lock-only (chance.c's flag) */
int cfw_step_plays(void *st)
{
    return cfw_step_on(st) && !(((const u8 *)st)[STEP_MASK + 3] & (MASK_CXTL >> 24));
}

/* the trig track t's sounding voice started from: the last one at or before the sequencer's step; 0 = none */
void *cfw_track_playing_step(void *app, u32 t)
{
    void *seq = PTR(app, APP_SEQ_PTR);
    if (!cfw_ptr_ok(seq) || !cfw_ptr_ok(*(void **)seq))
        return 0;
    char *buf = VFN(seq, SEQ_VT_PLAY_BUF, void *)(seq);
    u32 len;
    void *trk = cfw_app_track(app, (int)t, &len);
    if (!cfw_ptr_ok(buf) || !len || len > NUM_STEPS)
        return 0;
    u32 ph = U32(buf, BUF_PLAYHEAD + t * BUF_TRACK_STRIDE) % len; /* the next step: the one playing is before it */
    for (u32 k = 1; k <= len; k++) {
        void *st = VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)((ph + len - k) % len));
        if (cfw_step_plays(st))
            return st;
    }
    return 0;
}

/* the note track t is playing now (the pitch view): its voice sounds, from that trig (its Note, else 60: the track
 * object answers no value). 0 = nothing playing. */
int cfw_track_playing_note(void *app, u32 t, s32 *note)
{
    s32 dummy;
    void *st = cfw_track_note(t, &dummy) ? cfw_track_playing_step(app, t) : 0;
    s16 v = 60;
    if (!st)
        return 0;
    cfw_param(st, SP_NOTE, &v);
    *note = v;
    return 1;
}


/* ---- text ------------------------------------------------------------------------------------------------ */
/* "40%" or the condensed range "40-60%" (legibility rule) */
static void pct(char *b, s32 lo, s32 hi, s32 div)
{
    lo = lo < 0 ? -lo : lo;
    hi = hi < 0 ? -hi : hi;
    s32 a = lo < hi ? lo : hi, z = lo < hi ? hi : lo;
    char *p = ui_put_u(b, (u32)((a + div / 2) / div));
    if ((z + div / 2) / div != (a + div / 2) / div)
        p = ui_put_u(ui_put_s(p, "-"), (u32)((z + div / 2) / div));
    ui_put_s(p, "%");
}

/* a bank-2 trig's Note Length (60 a step) as "1.00" steps */
void cfw_len_text(char *b, s32 v)
{
    u32 q = ((u32)(v < 0 ? 0 : v) * 100u + 30) / 60u;
    char *p = ui_put_s(ui_put_u(b, q / 100), ".");
    *p++ = (char)('0' + q / 10 % 10), *p++ = (char)('0' + q % 10), *p = 0;
}

const char *const cfw_note_names[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
void cfw_note_name(char *b, s32 n, int trig)
{
    if (n < 0)
        n = 0;
    char *p = ui_put_s(b, cfw_note_names[n % 12]);
    s32 o = n / 12 - (trig != 0); /* stock's octaves: its Note page's 48 = C4 (FUN_6011bfa0), a trig's 60 (every track's;
                                   * 0x600da6e8; hardware 2026-12-12: C4 trigs named "C5") */
    if (o < 0)
        *p++ = '-', o = 1;
    ui_put_u(p, (u32)o);
}

/* ---- drawing --------------------------------------------------------------------------------------------- */
static void label_value(int x, int y, const char *lab, const char *val)
{
    ui_text(x, y, UI_S, UI_SUB, 0, lab);
    ui_text(x, y + 14, UI_M, UI_TEXT, 0, val);
}

static void draw(struct home *h);

/* the values as the LFOs move them right now: added for the drawing, taken off again after */
static void lfo_shift(struct home *h)
{
    /* each value kept inside its parameter's range: an LFO past the end draws the end, never outside the tile */
    static const s16 rlo[HOME_PARAMS] = {0, -10000, -10000, 0, 0, 0, 0, 0, 0, -32768, 0, 0, -32768, 0, 0};
    static const s16 rhi[HOME_PARAMS] = {10000, 10000, 10000, 10000, 16, 10000, 127, 10000, 10000, 32767, 32767, 32767,
                                         32767, 10000, 10000};
    for (u32 p = 0; p < HOME_PARAMS; p++) {
        if (!h->mo[p])
            continue;
        s32 lo = h->lo[p] + h->mo[p], hi = h->hi[p] + h->mo[p];
        h->lo[p] = (s16)(lo < rlo[p] ? rlo[p] : lo > rhi[p] ? rhi[p] : lo);
        h->hi[p] = (s16)(hi < rlo[p] ? rlo[p] : hi > rhi[p] ? rhi[p] : hi);
    }
}

void cfw_home_draw(void *st)
{
    struct home *h = st;
    if (!h || h->magic != HOME_MAGIC)
        return;
    s16 keep[2 * HOME_PARAMS]; /* lo and hi (next to each other) */
    cfw_copy(keep, h->lo, sizeof keep);
    lfo_shift(h);
    draw(h);
    cfw_copy(h->lo, keep, sizeof keep); /* (exactly as they were: no rounding left behind by a clamp) */
}

static void draw(struct home *h)
{
    const u32 acc = ui_track_color(h->track);
    char b[24];
    const int X0 = UI_LKEY_W + 4, X1 = 316;
    /* -- filter tile: the response shape, type and amount -- */
    int fx0 = X0, fx1 = 168, fy0 = 28, fy1 = 96;
    ui_rect(UI_BG, fx0, fy0, fx1, fy1, 4);
    s32 f = h->lo[SP_FILTER], q = h->lo[SP_RESO];
    int hp = f > 0, off = f == 0;
    s32 amt = f < 0 ? -f : f; /* 0..10000 */
    {
        s16 pts[2 * 17];
        int w = fx1 - fx0 - 8, top = fy0 + 26, bot = fy1 - 6;
        int corner = hp ? amt * w / 10000 : w - amt * w / 10000; /* where the slope starts */
        for (int i = 0; i <= 16; i++) {
            int x = i * w / 16, y = top;
            if (!off) {
                int dist = hp ? corner - x : x - corner; /* > 0: in the stop band */
                if (dist > 0)
                    y = top + dist * (bot - top) / (w / 3 + 1);
                else if (dist > -w / 8)
                    y = top - (int)(q * 8 / 10000) * (w / 8 + dist) / (w / 8); /* the resonance bump */
            }
            if (y > bot)
                y = bot;
            pts[2 * i] = (s16)((fx0 + 4 + x) * SUB);
            pts[2 * i + 1] = (s16)(y * SUB);
        }
        ui_fill_below(pts, 17, fx0, fy0, fx1, fy1, acc, 50);
        ui_curve(pts, 17, off ? UI_DIM : acc, 24);
    }
    ui_chip(fx0 + 4, fy0 + 4, UI_S, 0, off ? UI_SUB : acc, off ? "OFF" : hp ? "HP" : "LP");
    if (!off) {
        pct(b, h->lo[SP_FILTER], h->hi[SP_FILTER], 100);
        ui_text(fx1 - 6, fy0 + 4, UI_S, UI_TEXT, OPT_RIGHTX, b);
    }
    /* -- envelope tile: the attack / decay fades over the sound -- */
    int ex0 = 172, ex1 = X1, ey0 = 28, ey1 = 96;
    ui_rect(UI_BG, ex0, ey0, ex1, ey1, 4);
    {
        int w = ex1 - ex0 - 8, top = ey0 + 26, bot = ey1 - 6;
        int a = h->lo[SP_ATTACK] * w / 2 / 10000, dcy = h->lo[SP_DECAY] * w / 2 / 10000;
        s16 pts[8] = {(s16)((ex0 + 4) * SUB), (s16)(bot * SUB), (s16)((ex0 + 4 + a) * SUB), (s16)(top * SUB),
                      (s16)((ex1 - 4 - dcy) * SUB), (s16)(top * SUB), (s16)((ex1 - 4) * SUB), (s16)(bot * SUB)};
        ui_fill_below(pts, 4, ex0, ey0, ex1, ey1, acc, 50);
        ui_curve(pts, 4, acc, 24);
    }
    ui_text(ex0 + 6, ey0 + 4, UI_S, UI_SUB, 0, "A");
    pct(b, h->lo[SP_ATTACK], h->hi[SP_ATTACK], 100);
    ui_text(ex0 + 18, ey0 + 4, UI_S, UI_TEXT, 0, b);
    ui_text(ex0 + 70, ey0 + 4, UI_S, UI_SUB, 0, "D");
    pct(b, h->lo[SP_DECAY], h->hi[SP_DECAY], 100);
    ui_text(ex0 + 82, ey0 + 4, UI_S, UI_TEXT, 0, b);
    /* -- the Start..End waveform, largest -- */
    int wx0 = HW_X0, wx1 = HW_X0 + WAVE_W + 8, wy0 = HW_Y0, wy1 = HW_Y1;
    ui_rect(UI_BG, wx0, wy0, wx1, wy1, 4);
    if (h->dev[0][0]) { /* a synth / MIDI track: what plays it, in the sample's place (user, 2026-11-30) */
        char v[24];
        ui_text(wx0 + 8, wy0 + 10, UI_S, UI_SUB, 0, h->dev[0]);
        u32 f = ui_text_w(UI_XL, h->dev[1]) > wx1 - wx0 - 16 ? UI_L : UI_XL; /* one step smaller at most, then shortened */
        ui_fit(v, sizeof v, h->dev[1], f, wx1 - wx0 - 16);
        ui_text(wx0 + 8, wy0 + 30, f, UI_TEXT, 0, v);
    } else if (h->have_smp) {
        ui_clip(wx0 + 2, wy0 + 2, wx1 - 2, wy1 - 2); /* slices, wave and markers stay inside the box */
        ui_grid_v(wx0, wy0 + 2, wy1 - 2, wx1 - wx0, 8, UI_CELL);
        ui_wave(wx0 + 4, (wy0 + wy1) / 2 + 6, 22, h->mm, WAVE_W, acc); /* the view: the playing part, zoomed */
        int one = one_sample(h);
        for (u32 k = 0; one && k < h->nparts; k++) /* one sample's slices: where each starts */
            if (h->part_at[k])
                ui_line(UI_DIM, wx0 + 4 + (int)(h->part_at[k] * (u32)WAVE_W / 32768u), wy0 + 2,
                        wx0 + 4 + (int)(h->part_at[k] * (u32)WAVE_W / 32768u), wy1 - 2, 10);
        ui_unclip();
        u32 kk, ns = slice_n(h, h->play, &kk);
        if (h->nparts > 1) { /* sliced (one sample's Starts, or Slice > To Folder's samples): the part playing and its name */
            char *p = b;
            if (h->play >= 0)
                ui_put_u(ui_put_s(ui_put_u(p, one ? ns : kk), " / "), ns); /* (one: the layer's chip, this wide) */
            else
                ui_put_s(ui_put_u(p, ns), " slices");
            if (!one || h->play < 0)
                ui_chip(wx0 + 4, wy0 + 4, UI_S, 0, acc, b);
            int cw = ui_text_w(UI_S, b) + 12;
            char nm[28];
            ui_fit(nm, sizeof nm, h->vsmp.name, UI_S, WAVE_W - cw - 16);
            ui_text(wx0 + 4 + cw + 6, wy0 + 6, UI_S, UI_TEXT, 0, nm);
        }
        for (int e = 0; h->nparts < 2 && e < 2; e++) { /* Start / End as One Shot shows them ("0 ms", "2.00 s") */
            char t[12];
            const char *u = cfw_se_dur(t, e ? (u16)h->hi[SP_END] : (u16)h->lo[SP_START], &h->smp);
            ui_put_s(ui_put_s(ui_put_s(ui_put_s(b, e ? "E " : "S "), t), " "), u);
            ui_chip(e ? wx1 - 4 - ui_text_w(UI_S, b) - 12 : wx0 + 4, wy0 + 4, UI_S, 0, UI_LIGHT, b);
        }
    } else {
        ui_text((wx0 + wx1) / 2, (wy0 + wy1) / 2 - 7, UI_S, UI_SUB, OPT_CENTERX, h->ntrig ? "Sample not loaded" : "No trigs");
    }
    /* -- NOTE / PAN -- */
    int rx = wx1 + 8;
    cfw_note_name(b, h->lo[SP_NOTE], 1);
    if (h->hi[SP_NOTE] != h->lo[SP_NOTE]) {
        char c[8];
        cfw_note_name(c, h->hi[SP_NOTE], 1);
        ui_put_s(ui_put_s(b + slen(b), "-"), c);
    }
    label_value(rx, 102, "NOTE", b);
    s32 pan = h->lo[SP_PAN];
    if (h->track >= MOD_TRACKS) /* bank 2: param 1 is Note Length */
        cfw_len_text(b, pan);
    else if (!pan)
        ui_put_s(b, "C");
    else
        ui_put_u(ui_put_s(b, pan < 0 ? "L " : "R "), (u32)((pan < 0 ? -pan : pan) + 50) / 100);
    label_value(rx, 138, h->track >= MOD_TRACKS ? "LENGTH" : "PAN", b);
    /* -- VOL and the FX strip -- */
    int by = 180;
    int b2 = h->track >= MOD_TRACKS; /* (bank 2: param 0 is Velocity, 0..127) */
    ui_text(X0 + 2, by, UI_S, UI_SUB, 0, b2 ? "VEL" : "VOL");
    ui_bar(X0 + 34, by + 3, 168 - X0 - 38, 8, h->lo[SP_VOLUME], b2 ? 127 : 10000, acc, UI_CELL);
    static const char *const fxn[4] = {"REV", "DLY", "DRV", "BIT"};
    s32 fxv[4] = {h->lo[SP_REVERB], h->lo[SP_DELAY], h->lo[SP_DRIVE], (16 - h->lo[SP_BITS]) * 10000 / 12};
    for (u32 i = 0; i < 4; i++) {
        int x = 172 + (int)i * 36;
        s32 v = fxv[i] < 0 ? 0 : fxv[i] > 10000 ? 10000 : fxv[i];
        int hh = (int)(v * 20 / 10000);
        ui_rect(UI_CELL, x, by - 2, x + 32, by + 18, 3);
        if (hh)
            ui_rect(ui_shade(acc, 40 + i * 40), x, by + 18 - hh, x + 32, by + 18, 3);
        ui_text(x + 16, by + 20, UI_S, UI_SUB, OPT_CENTERX, fxn[i]);
    }
    ui_leftkeys("LFO", h->track < MOD_TRACKS ? "SAMPLE" : cfw_home_synth(h) >= 0 ? "PATCH" : 0, 2, acc); /* (MIDI: none) */
}
