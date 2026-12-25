/* The Slicer (redesign, user 2026-12-05). A sample track is One Shot (stock) or Slice. A Slice track keeps its own cut
 * list (mod_save cut[], saved with the project); the sequence only changes when PLACE writes the slices to steps. On a
 * Slice track the Start / End page is the Slicer (the Sample page stays Sample / Folder); while it is up the pad grid is the slices, one pad each (4 rows of 16, the track's colour,
 * the selected one white).
 *
 *   top key           SLICES: encoder / knob 7 = the count (2 .. 64, equal cuts); Shift + click: 16 again
 *   bottom key        CUT: encoder / knob 7 = the selected slice's start (slice 1: its end), joined to its neighbour,
 *                     snapped to the nearest zero crossing; click = the slice split in two; Shift + click = that cut
 *                     removed (merged with the slice before)
 *   a pad             plays that slice on the track's voice and selects it; trigs held: they get it
 *   Shift + top       ENGINE (also a One Shot track's Start / End page), latched: the encoder / knob 7 pick One Shot /
 *                     Slice until a key or Back lets go (cfw_slicer_engine; the control rules, 2026-12-07)
 *   Shift + bottom    PLACE: a layer, the pads show where the
 *                     slices land (ghost); encoder / knob 7 = On my trigs / Like the sample / One per step; click writes them
 *                     (one undo step); Back cancels
 *   Shift + encoder   zoom
 *   trigs held        (held before the page came up) the encoder / knob 7 give them the next / previous slice (one that
 *                     plays no slice: the selected one)
 * Cut edits: the trigs playing an edited slice (Start / End = its old edges) follow, one undo step per gesture; a new
 * count is a new plan (the trigs stay). Back to One Shot: every trig plays the whole sample again; the cut list stays.
 * (Transient detection, not yet: a third way to fill the list, beside equal().) */
#include "slice.h"
#include "dlw.h"
#include "ui.h"

extern u32 fw_step_toggle(void *sel, int track, int step);

#define SL_MAGIC 0x534c4333u /* "SLC3" */
#define ENGINE_SLICE 2       /* mod_save lpon[t] (the parked loop byte; 0 / 1 there mean One Shot) */
#define SNAP 2048            /* frames a cut looks for a zero crossing, each way */
enum { PL_TRIGS, PL_TIME, PL_STEPS, PLACES };

static const u8 counts[] = {2, 3, 4, 6, 8, 12, 16, 24, 32, 48, 64};
#define COUNTS (sizeof counts / sizeof counts[0])
static const char *const way_name[PLACES] = {"On my trigs", "Like the sample", "One per step"}; /* (user, 2026-12-06) */

struct slicer {
    u32 magic;
    u8 track, sel, cut, eng; /* the track shown; the selected slice; CUT picked (else SLICES); ENGINE picked */
    u8 place, up, eat, play; /* PLACE open (its way + 1); the pads are ours (ticks left); Back held after closing it;
                              * the slice playing + 1 (sounding()) */
    u32 edit_ms;             /* the last trig edit (undo grouping) */
    u32 pads_key;            /* what the pads show */
    u32 down[4];             /* main pads pressed here (their release is ours too) */
    u8 lv[NUM_STEPS];        /* each pad: 0 dark, 1 dim, 2 the track's colour, 3 white */
    u8 rgb[3], pad;          /* the colour cfw_slicer_rgb hands the LED hook */
};

static struct slicer *state(int alloc)
{
    void **slot = cfw_pages_slicer(alloc);
    struct slicer *l = slot ? *slot : 0;
    if (l && l->magic == SL_MAGIC)
        return l;
    if (!alloc || !slot || !(l = cfw_state_make(slot, sizeof *l, SL_MAGIC))) /* (cfw_state_new: the pool arena) */
        return 0;
    l->track = 0xff;
    return l;
}

static void *ctrl_of(void *app) { return (char *)app + APP_CTRL; }
static struct mod_save *saved(u32 t) { return t < MOD_TRACKS ? cfw_mod_save_data() : 0; }

int cfw_slicer_on(u32 t)
{
    struct mod_save *ms = saved(t);
    return ms && ms->lpon[t] == ENGINE_SLICE;
}

static u32 track_len(void *app, u32 t)
{
    u32 len = 0;
    cfw_app_track(app, (int)t, &len);
    s32 n = (s32)len;
    return n < 1 ? 1 : n > NUM_STEPS ? NUM_STEPS : (u32)n;
}

static void *step(void *app, u32 t, u32 s) { return cfw_app_step(app, (int)t, (int)s); }

/* the track's trigs: steps[] in order (may be 0), how many */
static u32 trigs(void *app, u32 t, u8 *steps)
{
    u32 len = track_len(app, t), m = 0;
    for (u32 s = 0; s < len; s++)
        if (cfw_step_on(step(app, t, s))) {
            if (steps)
                steps[m] = (u8)s;
            m++;
        }
    return m;
}

/* the track's sample: the one its first trig plays. None without a trig: stock's Sample knob only changes trigs (the
 * track object's getParam answers yes but writes nothing; vdev, 2026-12-02); a new trig gets stock's current sample */
static int track_sample(void *app, u32 t, struct sample *smp, s16 *idx)
{
    s16 i = -1;
    for (u32 s = 0; i < 0 && s < NUM_STEPS; s++) {
        void *st = step(app, t, s);
        if (cfw_step_on(st))
            cfw_param(st, SP_SAMPLE, &i);
    }
    *idx = i;
    return i >= 0 && cfw_pool_sample(cfw_app_pool(app), (u32)i, smp);
}

/* ---- the cut list: c[0] = the slices n, c[1 .. n - 1] the cuts (0 .. SP_POS_MAX, rising) ---- */
static u32 lo(const u16 *c, u32 k) { return k ? c[k] : 0; }
static u32 hi(const u16 *c, u32 k) { return k + 1 < c[0] ? c[k + 1] : SP_POS_MAX; }

static void equal(u16 *c, u32 n)
{
    c[0] = (u16)n;
    for (u32 k = 1; k < n; k++)
        c[k] = (u16)((2u * k * SP_POS_MAX + n) / (2u * n));
}

/* track t's list; a track that never had one gets equal parts: an older file's Slice track (lps = its count index + 1,
 * lpe = its layout, until 2026-12-05) the ones its trigs play (as many as it had steps, On my trigs: trigs), else 16 */
static u16 *list(void *app, u32 t)
{
    struct mod_save *ms = saved(t);
    if (!ms)
        return 0;
    u16 *c = ms->cut[t];
    if (!c[0] || c[0] > MOD_SLICES) {
        u32 n = ms->lps[t] && ms->lps[t] <= COUNTS ? counts[ms->lps[t] - 1u] : 16;
        u32 m = ms->lpon[t] != ENGINE_SLICE ? 0 : ms->lpe[t] == 2 ? trigs(app, t, 0) : track_len(app, t);
        equal(c, m && n > m ? m : n);
        cfw_mod_touch();
    }
    return c;
}

/* trig st's Start / End (End 0 = not set: the whole sample); 0 = no trig there */
static int edges(void *st, u32 *a, u32 *b)
{
    s16 x = 0, y = SP_POS_MAX;
    if (!cfw_step_on(st))
        return 0;
    cfw_param(st, SP_START, &x);
    if (!cfw_param(st, SP_END, &y) || !y)
        y = SP_POS_MAX;
    *a = (u16)x, *b = (u16)y;
    return 1;
}

/* the slice trig st plays (its Start / End = that slice's edges): -1 none, -2 no trig */
static s32 slice_of(const u16 *c, void *st)
{
    u32 a, b;
    if (!edges(st, &a, &b))
        return -2;
    for (u32 k = 0; k < c[0]; k++)
        if (a == lo(c, k) && b == hi(c, k))
            return (s32)k;
    return -1;
}

/* the slice for a trig that plays none: the one it ends with if it starts about there too (the knob's first click, not
 * touched before, is stock's and moves its Start), else the selected one */
static s32 near_slice(const u16 *c, void *st, u32 sel)
{
    u32 a, b;
    if (edges(st, &a, &b))
        for (u32 k = 0; k < c[0]; k++)
            if (b == hi(c, k) && a + (b - lo(c, k)) / 2 >= lo(c, k))
                return (s32)k;
    return (s32)sel;
}

/* the slice track t's held trig plays (-3: none held) */
static s32 held_slice(void *app, u32 t, const u16 *c)
{
    void *h[1];
    u8 ht;
    return cfw_held_steps(app, h, &ht, 1) > 0 && ht == t ? slice_of(c, h[0]) : -3;
}

static void set_trig(void *st, u32 a, u32 b)
{
    cfw_edit_lock();
    VFN(st, STEP_VT_SET_PARAM, void, int, int)(st, SP_START, (int)a);
    VFN(st, STEP_VT_SET_PARAM, void, int, int)(st, SP_END, (int)b);
    cfw_edit_unlock();
}

/* one undo step per gesture, begun by the first trig it changes */
static void edit(struct slicer *l, void *app)
{
    if (fw_millis - l->edit_ms > GESTURE_MS)
        cfw_edit_begin(ctrl_of(app), "Slice");
    l->edit_ms = fw_millis;
}

/* the trigs of track t playing [a0, b0) play [a1, b1) */
static void retrig(struct slicer *l, void *app, u32 t, u32 a0, u32 b0, u32 a1, u32 b1)
{
    u32 len = track_len(app, t), a, b;
    for (u32 s = 0; s < len; s++) {
        void *st = step(app, t, s);
        if (edges(st, &a, &b) && a == a0 && b == b0)
            edit(l, app), set_trig(st, a1, b1);
    }
}

/* ---- zero crossings: frame = position x frames / 32767 (stock's Start / End, vdev) ---- */
static u32 frame_of(const struct sample *sm, u32 p) { return (u32)((float)p * (float)sm->frames / (float)SP_POS_MAX); }
static u32 pos_of(const struct sample *sm, u32 f)
{
    return (u32)((float)f * (float)SP_POS_MAX / (float)sm->frames + 0.5f);
}

/* p moved to the nearest zero crossing of the sample (its first channel) past old in the direction it moved, within
 * SNAP frames; only where the sample is in RAM (a streamed one: its first ST_RES frames); else p */
static u32 snap(const struct sample *sm, u32 p, u32 old)
{
    const s16 *x = sm->ch[0];
    u32 r = sm->frames && x ? ST_IN_RAM(x, sm->frames) : 0;
    s32 f = (s32)frame_of(sm, p), o = (s32)frame_of(sm, old), dir = p > old ? 1 : -1;
    for (s32 d = 0; d < SNAP; d++)
        for (s32 i = f - d; i <= f + d; i += 2 * d + !d) {
            if (i < 1 || (u32)i >= r || (i - o) * dir <= 0 || (x[i - 1] < 0) == (x[i] < 0))
                continue;
            u32 q = pos_of(sm, (u32)i);
            return q != old && q <= SP_POS_MAX ? q : p;
        }
    return p;
}

/* the cut the encoder moves: the selected slice's start, slice 1's end */
static u32 edited(const struct slicer *l, const u16 *c) { return l->sel ? l->sel : c[0] > 1; }

/* cut j to position v (between its neighbours); the trigs of the two slices it joins follow */
static void move_cut(struct slicer *l, void *app, u32 t, u16 *c, u32 j, u32 v)
{
    u32 a = lo(c, j - 1), b = hi(c, j), o = c[j];
    if (j >= c[0] || v <= a || v >= b || v == o) /* (j >= 1: edited()) */
        return;
    retrig(l, app, t, a, o, a, v);
    retrig(l, app, t, o, b, v, b);
    c[j] = (u16)v;
    cfw_mod_touch();
}

/* Click: the selected slice split in two (at its middle, snapped); its trigs play the first half */
static void split(struct slicer *l, void *app, u32 t, u16 *c, const struct sample *sm)
{
    u32 k = l->sel, a = lo(c, k), b = hi(c, k), m = snap(sm, (a + b) / 2, a);
    m = m > a && m < b ? m : (a + b) / 2; /* (the nearest zero crossing past the slice: its middle, as the encoder) */
    if (c[0] >= MOD_SLICES || m <= a || m >= b)
        return;
    retrig(l, app, t, a, b, a, m);
    for (u32 i = c[0]; i > k + 1; i--)
        c[i] = c[i - 1];
    c[k + 1] = (u16)m;
    c[0]++;
    cfw_mod_touch();
}

/* Shift + click on CUT: the edited cut removed, its two slices one (their trigs play it) */
static void merge(struct slicer *l, void *app, u32 t, u16 *c)
{
    u32 j = edited(l, c);
    if (!j)
        return;
    u32 a = lo(c, j - 1), m = c[j], b = hi(c, j);
    retrig(l, app, t, a, m, a, b);
    retrig(l, app, t, m, b, a, b);
    for (u32 i = j; i + 1 < c[0]; i++)
        c[i] = c[i + 1];
    c[0]--;
    l->sel = (u8)(j - 1);
    cfw_mod_touch();
}

/* the count: d steps through counts[] from n (equal cuts, the trigs stay: a new plan) */
static void count(struct slicer *l, u16 *c, s32 d)
{
    u32 n0 = c[0];
    for (; d; d += d > 0 ? -1 : 1) {
        u32 i = d > 0 ? 0 : COUNTS - 1;
        if (d > 0)
            while (i < COUNTS - 1 && counts[i] <= c[0])
                i++;
        else
            while (i > 0 && counts[i] >= c[0])
                i--;
        if (d > 0 ? counts[i] <= c[0] : counts[i] >= c[0]) /* at the end of the range (or one slice, below 2): the
                                                            * cuts as they are (equal() would undo moved ones) */
            break;
        equal(c, counts[i]);
    }
    if (c[0] == n0)
        return;
    if (l->sel >= c[0])
        l->sel = (u8)(c[0] - 1);
    cfw_mod_touch();
}

/* ---- PLACE: where the slices land. steps[i] gets slice i mod n; returns how many steps ---- */
static u32 plan(void *app, u32 t, const u16 *c, u32 way, u8 *steps)
{
    u32 len = track_len(app, t), m = 0;
    if (way == PL_TRIGS)
        return trigs(app, t, steps);
    s32 prev = -1;
    for (u32 k = 0; k < c[0]; k++) {
        s32 s = way == PL_STEPS ? (s32)k : (s32)((lo(c, k) * 2u * len + SP_POS_MAX) / (2u * SP_POS_MAX));
        if (s <= prev)
            s = prev + 1;
        if (s >= (s32)len)
            break;
        steps[m++] = (u8)s;
        prev = s;
    }
    return m;
}

/* Click in PLACE: the slices on the steps, one undo step (Like the sample / One per step: the track's trigs are the plan's) */
static void place(struct slicer *l, void *app, u32 t, const u16 *c, s16 sample)
{
    void *ctrl = ctrl_of(app);
    u8 steps[NUM_STEPS];
    u32 way = l->place - 1u, m = plan(app, t, c, way, steps), len = track_len(app, t), want[2] = {0, 0};
    cfw_edit_begin(ctrl, "Place");
    if (way != PL_TRIGS) { /* the trigs, as the pads do it */
        for (u32 k = 0; k < m; k++)
            want[steps[k] >> 5] |= 1u << (steps[k] & 31);
        for (u32 s = 0; s < len; s++)
            if ((u32)cfw_step_on(step(app, t, s)) != ((want[s >> 5] >> (s & 31)) & 1u))
                fw_step_toggle((char *)ctrl + CTRL_SEL, (int)t, (int)s);
    }
    for (u32 k = 0; k < m; k++) {
        void *st = step(app, t, steps[k]);
        u32 j = k % c[0];
        cfw_edit_lock(); /* (the sample with its Start / End: no voice starts between them) */
        VFN(st, STEP_VT_SET_PARAM, void, int, int)(st, SP_SAMPLE, sample);
        set_trig(st, lo(c, j), hi(c, j));
        cfw_edit_unlock();
    }
    l->place = 0;
    l->edit_ms = 0;
    cfw_refresh_pads(ctrl);
}

/* a pad: slice k plays on the track's voice, now (its reader set to the slice: its last note's pitch and level). Only
 * when that voice last played this sample (a voice that never played has no sample set up) */
static void audition(u32 t, const u16 *c, u32 k, const struct sample *sm)
{
    char *rd = cfw_mod_reader(t);
    if (!rd || PTR(rd, RD_DATA) != (const void *)sm->ch[0])
        return;
    u32 a = frame_of(sm, lo(c, k)), b = frame_of(sm, hi(c, k));
    cfw_edit_lock();
    U32(rd, RD_START) = a, U32(rd, RD_END) = b, U32(rd, RD_POS) = a;
    U32(rd, RD_BLOCK0) = a >> 7, U32(rd, RD_BLOCK1) = b >> 7;
    U32(rd, RD_ATTACK_END) = (a >> 7) + 1, U32(rd, RD_DECAY_START) = b >> 7 ? (b >> 7) - 1 : 0; /* (no
        * attack / decay: stock's one block against a click; a slice ending in block 0 must not wrap to 0xffffffff) */
    U8(rd, RD_REVERSE) = 0;
    U8(rd, RD_ACTIVE) = 1;
    cfw_edit_unlock();
}

/* the view follows track t: another track's starts unzoomed on slice 1, SLICES; the selection stays in the list
 * (a list loaded or reset since) */
static void follow(struct slicer *l, struct cfw_pts *pt, u32 t, const u16 *c)
{
    if (l->track != t) {
        l->track = (u8)t;
        l->sel = l->cut = l->place = 0;
        pt->zoom = 0;
        pt->view0 = 0;
    }
    if (l->sel >= c[0])
        l->sel = (u8)(c[0] - 1);
}

/* the Start / End page's Shift + top key, any track: ENGINE latched (the control rules, user 2026-12-07): the encoder
 * / knob 7 pick One Shot / Slice, Shift held or not, until a key is tapped or Back, which only let go (a One Shot
 * page's keys would set Start / End at the cursor). 1 = taken */
int cfw_slicer_engine(void *app, u32 t, u32 kind, u32 id, u32 val)
{
    struct slicer *l = state(1);
    struct mod_save *ms = saved(t);
    u32 shift = cfw_ram.view.shift & 1;
    if (!l || !ms)
        return 0;
    if (kind == IN_KEY && id == BTN_TOP && shift) {
        if (val == IN_PRESS)
            l->eng = 1;
        return 1;
    }
    if (l->eng && !shift && kind == IN_KEY && (id == BTN_TOP || id == BTN_BOT || id == BTN_BACK)) {
        if (val == IN_PRESS)
            l->eng = 0;
        return 1;
    }
    if (!l->eng || (kind != IN_ENC && (kind != IN_KNOB || id != SE_KNOB)))
        return 0;
    u32 on = (s32)val > 0;
    if (on == (u32)cfw_slicer_on(t))
        return 1;
    void *ctrl = ctrl_of(app);
    if (on) { /* Slice: nothing in the sequence changes (the list first: an older file's slices are read as One Shot) */
        ms->lpon[t] = 0;
        list(app, t);
        ms->lpon[t] = ENGINE_SLICE;
    } else { /* One Shot: every trig the whole sample again; the list stays */
        u32 len = track_len(app, t), any = 0;
        ms->lpon[t] = 0;
        for (u32 s = 0; s < len; s++) {
            void *st = step(app, t, s);
            if (!cfw_step_on(st))
                continue;
            if (!any++)
                cfw_edit_begin(ctrl, "One Shot");
            set_trig(st, 0, SP_POS_MAX);
        }
        l->place = 0;
    }
    cfw_mod_touch();
    return 1;
}

/* bit 0: Back is the Slicer's (PLACE open, or the Back that closed it still down); bit 1: ENGINE latched (pages.c) */
void cfw_slicer_unlatch(void) /* (pages.c: the page changed) */
{
    struct slicer *l = state(0);
    if (l)
        l->eng = 0;
}

u32 cfw_slicer_state(void)
{
    struct slicer *l = state(0);
    return l ? (u32)(l->place || l->eat) | (u32)l->eng << 1 |
                   (u32)(l->up && (l->down[0] | l->down[1] | l->down[2] | l->down[3])) << 2 : 0;
}

/* the held trigs on track t (others' left alone) play slice `pick`, or (-1) the next / previous one by d's sign; 0 = none
 * held */
static int give_held(struct slicer *l, void *app, u32 t, const u16 *c, s32 pick, s32 d)
{
    void *h[NUM_STEPS];
    u8 tt[NUM_STEPS];
    int nh = cfw_held_steps(app, h, tt, NUM_STEPS), on_t = 0;
    for (int i = 0; i < nh; i++) {
        if (tt[i] != t)
            continue;
        s32 k = slice_of(c, h[i]);
        k = pick >= 0 ? pick : k < 0 ? near_slice(c, h[i], l->sel) : k + (d > 0 ? 1 : -1);
        k = k < 0 ? 0 : k >= (s32)c[0] ? (s32)c[0] - 1 : k;
        edit(l, app);
        set_trig(h[i], lo(c, (u32)k), hi(c, (u32)k));
        l->sel = (u8)k;
        on_t = 1;
    }
    if (on_t) /* (their release keeps them, as after a knob turn; else stock deletes them) */
        U8(PTR(ctrl_of(app), CTRL_MODE), MODE_HELD_EDITED) = 1;
    return on_t;
}

/* the Slicer view's input (pages.c: a Slice track's Start / End page). 1 = taken */
int cfw_slicer_input(void *app, u32 t, u32 kind, u32 id, u32 val)
{
    struct slicer *l = state(1);
    struct cfw_pts *pt = cfw_pts();
    u16 *c = list(app, t);
    u32 shift = cfw_ram.view.shift & 1;
    if (!l || !pt || !c)
        return 0;
    follow(l, pt, t, c);
    struct sample smp;
    s16 sample;
    int have = track_sample(app, t, &smp, &sample);
    s32 d = (s32)val;
    if (kind == IN_PAD) { /* a main pad: a slice (PLACE: none) */
        u32 row = id / LED_COLS, col = id % LED_COLS, k = row * PAD_COLS + col, bit = 1u << (k & 31);
        if (row >= PAD_ROWS || col >= PAD_COLS)
            return 0;
        if (val != IN_PRESS) { /* a release / hold: ours if its press was */
            u32 ours = l->down[k >> 5] & bit;
            if (val == IN_RELEASE)
                l->down[k >> 5] &= ~bit;
            return ours != 0;
        }
        l->down[k >> 5] |= bit;
        if (!l->place && k < c[0]) {
            l->sel = (u8)k;
            give_held(l, app, t, c, (s32)k, 0);
            if (have)
                audition(t, c, k, &smp);
        }
        return 1;
    }
    if (kind == IN_KEY && id == BTN_BACK) { /* PLACE: Back cancels (its hold and release too) */
        if (!l->place && !l->eat)
            return 0;
        l->place = 0;
        l->eat = val != IN_RELEASE;
        return 1;
    }
    int knob = kind == IN_KNOB && id == SE_KNOB;
    s32 step = knob ? (d > 0) - (d < 0) : d; /* (a list, PLACE / SLICES: the knob one entry a click; it sends 1, 8, 27) */
    if (kind == IN_ENC && shift) { /* zoom, around the edited cut */
        pt->cursor = (u16)(c[0] > 1 ? c[edited(l, c)] : 16384);
        cfw_pts_zoom(pt, d);
        return 1;
    }
    if (l->place) { /* the PLACE layer: the way, click writes; the left keys do nothing */
        if (kind == IN_ENC || knob) {
            s32 w = (s32)l->place - 1 + step;
            l->place = (u8)((w < 0 ? 0 : w >= PLACES ? PLACES - 1 : w) + 1);
            return 1;
        }
        if (kind != IN_KEY || (id != BTN_TOP && id != BTN_BOT && id != BTN_CLICK))
            return 0;
        if (id == BTN_CLICK && val == IN_PRESS && have)
            place(l, app, t, c, sample);
        return 1;
    }
    if (kind == IN_ENC || knob) {
        if (give_held(l, app, t, c, -1, d))
            return 1;
        if (!l->cut) {
            count(l, c, step);
        } else if (c[0] > 1) { /* the edited cut, finer the more it is zoomed; snapped */
            u32 j = edited(l, c), o = c[j], a = lo(c, j - 1), b = hi(c, j);
            s32 v = (s32)o + d * (s32)(cfw_pts_span(pt) / 128u + 1u);
            v = v <= (s32)a ? (s32)a + 1 : v >= (s32)b ? (s32)b - 1 : v;
            u32 q = have && v != (s32)o ? snap(&smp, (u32)v, o) : (u32)v; /* (at its edge: no snap, it went back) */
            move_cut(l, app, t, c, j, q > a && q < b ? q : (u32)v);
            pt->cursor = c[j];
            cfw_pts_keep_visible(pt);
        }
        return 1;
    }
    if (kind != IN_KEY || (id != BTN_TOP && id != BTN_BOT && (id != BTN_CLICK || (!l->cut && !shift))))
        return 0; /* (SLICES: the encoder click is stock's Menu) */
    if (val != IN_PRESS)
        return 1;
    if (id == BTN_CLICK) { /* Shift: the default (SLICES 16, CUT: the cut gone); CUT: a split */
        if (!l->cut)
            equal(c, 16), l->sel = l->sel < 16 ? l->sel : 15, cfw_mod_touch();
        else if (shift)
            merge(l, app, t, c);
        else if (have)
            split(l, app, t, c, &smp);
    } else if (!shift) { /* SLICES / CUT */
        l->cut = id == BTN_BOT;
    } else if (id == BTN_BOT && have) { /* PLACE: onto the trigs if there are some, else in time */
        l->eng = 0;
        l->place = (u8)((trigs(app, t, 0) ? PL_TRIGS : PL_TIME) + 1);
    }
    return 1;
}

/* what the view shows: at[s] per step (0 empty, 0xff a trig playing no slice, k + 1 slice k: its trig's, PLACE: the
 * plan's) and the pads (l->lv: the slices, the selected white; PLACE: the plan's steps, the trigs it takes away dim).
 * Returns the slices placed (PLACE: that land) */
static u32 view(struct slicer *l, void *app, u32 t, const u16 *c, u8 *at)
{
    u8 steps[NUM_STEPS];
    u32 len = track_len(app, t), m = l->place ? plan(app, t, c, l->place - 1u, steps) : 0, placed = 0;
    cfw_zero(l->lv, sizeof l->lv);
    cfw_zero(at, NUM_STEPS);
    for (u32 s = 0; s < len; s++) {
        s32 k = slice_of(c, step(app, t, s));
        at[s] = (u8)(k >= 0 && !l->place ? k + 1 : k == -2 ? 0 : 0xff);
        l->lv[s] = l->place && at[s];
        placed += k >= 0;
    }
    for (u32 k = 0; k < m; k++)
        at[steps[k]] = (u8)(k % c[0] + 1), l->lv[steps[k]] = 2;
    for (u32 k = 0; k < c[0] && !l->place; k++)
        l->lv[k] = k == l->sel ? 3 : 2;
    return l->place ? m : placed;
}

/* the slice track t's voice plays (the one its region starts in: by the start, not the position, a voice ending at its
 * slice's end is at the next one's start), held between two trigs while the sequencer runs (hardware 2026-12-14: lit
 * only while a voice sounded, it blinked off every step). l->play = it + 1; -1 none */
static s32 sounding(struct slicer *l, void *app, u32 t, const u16 *c, const struct sample *smp)
{
    u32 from, pos;
    s32 k = (s32)l->play - 1;
    if (cfw_track_voice(t, smp, &from, &pos))
        for (k = 0; k + 1 < (s32)c[0] && c[k + 1] <= from; k++)
            ;
    else if (k >= (s32)c[0] || !cfw_seq_playing(app))
        k = -1;
    l->play = (u8)(k + 1);
    return k;
}

/* every tick while a Slice track's view is up (pages.c): the pads follow it (the slice playing white: the pads'
 * playhead, user 2026-12-14). Returns the picture's key. */
u32 cfw_slicer_key(void *app, u32 t)
{
    struct slicer *l = state(1);
    struct cfw_pts *pt = cfw_pts();
    u16 *c = list(app, t);
    u8 at[NUM_STEPS];
    if (!l || !pt || !c)
        return 0;
    follow(l, pt, t, c);
    struct sample smp;
    s16 sample;
    int have = track_sample(app, t, &smp, &sample);
    u32 m = view(l, app, t, c, at), k = ui_fnv(FNV_BASIS ^ ui_track_pal(t), l->lv, sizeof l->lv), up = l->up;
    l->up = 2;
    if (l->place || !have)
        l->play = 0;
    else
        sounding(l, app, t, c, &smp);
    if (!up || (k ^ l->play) != l->pads_key) { /* (the playing slice: the pads only; the picture's is the layer's) */
        l->pads_key = k ^ l->play;
        cfw_refresh_pads(ctrl_of(app));
    }
    s32 hk = held_slice(app, t, c);
    k = ui_fnv(k ^ (u32)l->cut << 8 ^ (u32)l->place << 12 ^ (u32)cfw_ram.view.shift << 16 ^ (u32)l->eng << 20 ^
                   (u32)(u16)sample << 24 ^ (u32)hk * 0x9e3779b1u ^ m * 0x85ebca77u, at, NUM_STEPS);
    return ui_fnv(k ^ (u32)pt->view0 * 257u ^ (u32)pt->zoom << 22 ^ (u32)have << 31, c, 2u * c[0]);
}

/* every tick (hooks.c): when the view goes the pads go back to stock (and PLACE closes) */
void cfw_slicer_tick(void *app)
{
    struct slicer *l = state(0);
    if (!l || !l->up || --l->up)
        return;
    l->place = l->eat = l->play = 0; /* (ENGINE stays latched across the switch to One Shot: a key, Back or a page change lets go) */
    cfw_zero(l->down, sizeof l->down); /* (a slice pad still down when the view went: no longer ours) */
    cfw_refresh_pads(ctrl_of(app));
}

/* the LED of main pad idx (row * LED_COLS + col) while the view is up, 0 = not ours (hooks.c) */
const u8 *cfw_slicer_rgb(u32 idx)
{
    struct slicer *l = state(0);
    u32 row = idx / LED_COLS, col = idx % LED_COLS, k = row * PAD_COLS + col;
    if (!l || !l->up || row >= PAD_ROWS || col >= PAD_COLS)
        return 0;
    u32 lv = k + 1u == l->play ? 3 : k < NUM_STEPS ? l->lv[k] : 0, rgb = lv == 3 ? 0xffffffu : ui_track_color(l->track & 7);
    for (u32 i = 0; i < 3; i++) {
        u32 v = rgb >> (16 - 8 * i) & 0xff;
        l->rgb[i] = (u8)(lv >= 2 ? v : lv ? v / 8 : 0);
    }
    return l->rgb;
}

/* ---- the picture (pages.c draws it inside the knob page's panel): the track-colour waveform in the black inset with
 * the cuts and their numbers (the selected slice lit, the edited cut amber), the steps as tiles (a trig playing a
 * slice: its number; PLACE: the plan), the boxes SLICES / CUT / ENGINE / PLACE ---- */
#define IX0 (UI_LKEY_W + 4) /* inset (ui.h: the Start / End frame, One Shot's too) */
#define IX1 316
#define IY0 SE_IY0
#define IY1 SE_IY1
#define NWX0 SE_WX0 /* waveform */
#define NWX1 SE_WX1
#define NWY0 SE_WY0
#define NWY1 SE_WY1
#define SY0 SE_SY0 /* the step tiles */
#define SY1 SE_SY1

static int wx(u32 a, u32 v0, u32 sp) { return NWX0 + (int)((a - v0) * (u32)(NWX1 - NWX0) / sp); }
static int tile_x(u32 s, u32 len) { return IX0 + (int)(s * (u32)(IX1 - IX0) / len); } /* step s's tile: its left edge */
_Static_assert((IX1 - IX0) / NUM_STEPS >= 4 && SY1 - SY0 >= 6, "a tile 2 px wide at least: its corner r >= 1");

/* the frame's slice numbers (pages.c's One Shot view too) under the waveform, x[k] < 0 out of view: every st-th, st a
 * power of 2 so ~17 px apart (64: 1 5 9 ...), inside the frame, none covering the one before; slice sel's in acc */
void cfw_se_numbers(const s16 *x, u32 n, u32 sel, u32 acc)
{
    char b[4];
    int st = 1, nv = 0, lastr = -99;
    for (u32 k = 0; k < n; k++)
        nv += x[k] >= 0;
    while (st * (NWX1 - NWX0) < 17 * nv)
        st *= 2;
    for (u32 k = 0; k < n; k += (u32)st)
        if (x[k] >= 0) {
            ui_put_u(b, k + 1);
            int w = ui_text_w(UI_S, b), tx = IX1 - 2 - w; /* (a mark at the right edge: its number inside the frame) */
            if ((tx = x[k] + 2 < tx ? x[k] + 2 : tx) >= lastr + 2)
                ui_text(tx, IY1 - 13, UI_S, k == sel ? acc : UI_SUB, 0, b), lastr = tx + w;
        }
}

/* the frame's steps strip (pages.c's One Shot view too): one primitive, ui_rect's corners (a tile alone takes 6 words:
 * a 64-step track left the boxes past the display-list budget, 2026-12-14); at[s] 0 empty, 0xff a trig playing no
 * slice, else a trig (num: its slice at[s] on it where it fits) */
void cfw_se_steps(const u8 *at, u32 len, u32 acc, int num)
{
    char b[4];
    u32 lw = 0;
    dl(DL_BEGIN(PRIM_RECTS));
    for (u32 s = 0; s < len; s++) {
        int x0 = tile_x(s, len), x1 = tile_x(s + 1, len) - 2, r = x1 - x0 < 6 ? (x1 - x0) / 2 : 3;
        if ((u32)r != lw)
            dl(DL_LINE_WIDTH((u32)r * SUB)), lw = (u32)r;
        dl(DL_COLOR_RGB(at[s] == 0xff ? UI_SUB : at[s] ? acc : s % 4 == 0 ? UI_GRID : UI_CELL));
        dl(DL_VERTEX2F((x0 + r) * SUB, (SY0 + r) * SUB));
        dl(DL_VERTEX2F((x1 - r) * SUB, (SY1 - r) * SUB));
    }
    dl(DL_END);
    for (u32 s = 0; num && s < len; s++) {
        int x0 = tile_x(s, len), x1 = tile_x(s + 1, len) - 2;
        if (at[s] && at[s] != 0xff && x1 - x0 >= 14) {
            ui_put_u(b, at[s]);
            ui_text((x0 + x1) / 2, SY0 + 3, UI_S, UI_BG, OPT_CENTERX, b);
        }
    }
}

void cfw_slicer_draw(void *app, u32 t)
{
    struct slicer *l = state(1);
    struct cfw_pts *pt = cfw_pts();
    u16 *c = list(app, t);
    char b[3][24];
    u32 acc = ui_track_color(t), shift = cfw_ram.view.shift & 1;
    ui_rect(UI_PAGE, 0, UI_TOP_H, 320, UI_KEYS_Y, 0);
    if (!l || !pt || !c)
        return;
    follow(l, pt, t, c);
    struct sample smp;
    s16 sample;
    int have = track_sample(app, t, &smp, &sample);
    if (l->place)
        ui_leftkeys(0, "PLACE", 1, acc);
    else if (shift || l->eng) /* the Shift layer: ENGINE (latched: lit) / PLACE */
        ui_leftkeys("ENGINE", "PLACE", l->eng ? 0u : 2u, acc);
    else
        ui_leftkeys("SLICES", "CUT", l->cut, acc);
    ui_rect(UI_BG, IX0, IY0, IX1, IY1, 6);
    if (!have) {
        ui_text((IX0 + IX1) / 2, 60, UI_M, UI_TEXT, OPT_CENTERX, "No sample on this track");
        ui_text((IX0 + IX1) / 2, 86, UI_S, UI_SUB, OPT_CENTERX, "Place a trig to give it one");
        return;
    }
    u32 n = c[0], v0 = pt->view0, sp = cfw_pts_span(pt), e = edited(l, c);
    { /* the selected slice behind the waveform */
        u32 a = lo(c, l->sel), z = hi(c, l->sel);
        a = a < v0 ? v0 : a;
        z = z > v0 + sp ? v0 + sp : z;
        if (a < z)
            ui_rect(UI_CELL, wx(a, v0, sp), NWY0 - 2, wx(z, v0, sp), NWY1 + 2, 0);
    }
    cfw_home_wave_cols(&smp, v0, sp, NWX0, NWY0, NWX1, NWY1, NWX0, NWX1, acc, acc);
    s16 x[MOD_SLICES]; /* the slices' starts in view (the first is no cut): the cuts, the edited one amber; the numbers */
    for (u32 k = 0; k < n; k++)
        x[k] = (s16)(lo(c, k) >= v0 && lo(c, k) < v0 + sp ? wx(lo(c, k), v0, sp) : -1);
    ui_vlines(x + 1, n - 1, UI_TEXT, 12, NWY0 - 2, NWY1 + 2, l->cut && !l->place ? e - 1u : ~0u, UI_AMBER);
    cfw_se_numbers(x, n, l->sel, acc);
    ui_fit(b[0], sizeof b[0], smp.name, UI_S, 150);
    ui_text(IX0 + 6, IY0 + 1, UI_S, UI_TEXT, 0, b[0]);
    if (pt->zoom) { /* where the view is: a thin bar top right */
        int mx0 = IX1 - 90, mx1 = IX1 - 6, my = IY0 + 7;
        ui_rect(UI_GRID, mx0, my, mx1, my + 3, 1);
        ui_rect(UI_SUB, mx0 + (int)(v0 * (u32)(mx1 - mx0) / 32768u), my,
                mx0 + (int)((v0 + sp) * (u32)(mx1 - mx0) / 32768u) + 1, my + 3, 1);
    }
    /* (the playheads: cfw_slicer_heads, on the playhead layer) the track's steps (view()), the boxes: SLICES (held
     * trigs: TRIG, their slice), CUT (where the edited cut is), ENGINE, PLACE (the slices placed; open: two wide boxes,
     * the way and how many land: user, 2026-12-06) */
    u8 at[NUM_STEPS];
    u32 m = view(l, app, t, c, at);
    cfw_se_steps(at, track_len(app, t), acc, 1);
    s32 hk = held_slice(app, t, c);
    ui_put_u(b[0], hk >= 0 ? (u32)hk + 1u : n);
    const char *cu = cfw_se_dur(b[1], n > 1 ? c[e] : 0, &smp); /* (raw ms: "10000" cut to "100." in the box) */
    ui_put_u(cfw_put_str(cfw_put_uint(b[2], m), l->place ? " of " : "/"), n); /* ("16 / 16": a font size smaller in a quarter box) */
    if (l->place) { /* (four boxes are too narrow for the way's name) */
        const char *pl[2] = {"PLACE", "LANDING"}, *pv[2] = {way_name[l->place - 1u], b[2]};
        cfw_v3_boxes(pl, pv, 0, 0 | V3_EDIT, acc, 2);
        return;
    }
    const char *lab[4] = {hk >= -2 ? "TRIG" : "SLICES", "CUT", "ENGINE", "PLACE"},
               *val[4] = {hk < 0 && hk >= -2 ? "-" : b[0], b[1], "Slice", b[2]};
    const char *unit[4] = {0, cu, 0, 0};
    cfw_v3_boxes(lab, val, unit, shift || l->eng ? (l->eng ? 2 : 0x7f) : (s32)l->cut, acc, 4);
}

/* the playheads, on pages.c's playhead layer (over the kept picture, in step with the display: hardware 2026-12-12,
 * redrawn whole they moved unevenly): for the layer's tick the slice playing + 1 (high half) and the track's sample's
 * first head + 1 (0 = none); draw: that slice lit and the heads */
u32 cfw_slicer_heads(void *app, u32 t, int draw)
{
    struct slicer *l = state(0);
    struct cfw_pts *pt = cfw_pts();
    u16 *c = list(app, t);
    struct sample smp;
    s16 sample;
    u32 pos[1];
    if (!pt || !c || !track_sample(app, t, &smp, &sample))
        return 0;
    u32 p = l && l->play <= c[0] ? l->play : 0; /* (sounding(), the last tick: a track switch can be a tick ahead) */
    if (draw && p) /* the slice playing lit (as the Start / End page's) */
        cfw_draw_lit(lo(c, p - 1), hi(c, p - 1), NWX0, NWX1 - NWX0, NWY0, NWY1, pt->view0, cfw_pts_span(pt));
    if (draw)
        cfw_draw_heads(&smp, NWX0, NWX1 - NWX0, NWY0, NWY1, pt->view0, cfw_pts_span(pt));
    return p << 16 | (cfw_voice_heads(&smp, pos, 1) > 0 ? pos[0] + 1 : 0);
}
