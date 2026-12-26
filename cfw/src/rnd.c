/* Randomize: FreePlay's own types after stock's (batch 38; RE_NOTES "Randomize engine"). The stock type table can't
 * grow, so the type index runs on past stock's last (9 sample / 3 synth): there stock's own index stays at its last
 * and cfw_ram.rnd_x says which of ours. Stock's type step, value text and apply are reached by BL hooks; the stock
 * call site keeps doing the undo ("Randomize") and the pad refresh around apply. Each type sets the selected trigs by the
 * amount (0..1, reset to 0 after, like stock). While the amount is up stock plays the result before it is applied, by its
 * own type index: ours showed as its last type there (Duke Nuke / Velocity; GitHub issue 2). cfw_rnd_val gives a trig's
 * new value for both, from stock's seed (new with each type step, apply and reset): Apply sets what was heard. */
#include "slice.h"

extern void fw_rnd_step(void *rnd, int d);
extern void fw_rnd_text(void *rnd, void *w);
extern void fw_rnd_apply(void *rnd, void *pattern);
extern void fw_rnd_reroll(void *rnd);
extern u32 fw_rnd_samples[], fw_rnd_synths[]; /* stock type records: 0x64 B, +0 name */

#define RND_SEL 0x04    /* the selection (layout.h SEL_*) */
#define RND_TYPE 0x0c
#define RND_SEED 0x10   /* u32: its first entry's */
enum { T_WALK, T_OCT, T_MIRROR, T_HUMAN, T_ACCENT, T_RATCHET, T_CHANCE, T_ACTION, T_START, T_N };
static const char names[] = "Melodic Walk\0Octave Jump\0Mirror\0Humanize\0Accent\0Ratchet\0Chance Dice\0Action Dice\0"
                            "Start Scatter";

static int bank(void *rnd) { return U8(PTR(rnd, RND_SEL), SEL_SYNTH_BANK) != 0; }
static int smax(void *rnd) { return bank(rnd) ? 3 : 9; }
static int count(void *rnd) { return bank(rnd) ? T_START : T_N; } /* Start Scatter: sample tracks only */
/* ours, 1-based; 0 = a stock type */
static int ours(void *rnd)
{
    struct cfw_state *r = &cfw_ram;
    return r->rnd_x && r->rnd_bank == bank(rnd) + 1 && (int)U32(rnd, RND_TYPE) == smax(rnd) && r->rnd_x <= count(rnd)
               ? r->rnd_x : 0;
}

void cfw_rnd_step(void *rnd, int d)
{
    int m = smax(rnd), x = ours(rnd), cur = x ? m + x : (int)U32(rnd, RND_TYPE), nw = cur + d;
    nw = nw < 0 ? 0 : nw > m + count(rnd) ? m + count(rnd) : nw;
    cfw_ram.rnd_x = (u8)(nw > m ? nw - m : 0);
    cfw_ram.rnd_bank = (u8)(bank(rnd) + 1);
    nw = nw > m ? m : nw;
    if (nw != (int)U32(rnd, RND_TYPE))
        fw_rnd_step(rnd, nw - (int)U32(rnd, RND_TYPE));
    else if (d)
        fw_rnd_reroll(rnd);
}

/* stock's text with our name in its record for the call (stock copies the name out) */
void cfw_rnd_text(void *rnd, void *w)
{
    int x = ours(rnd);
    u32 *rec = (bank(rnd) ? fw_rnd_synths : fw_rnd_samples) + smax(rnd) * 25, keep = rec[0];
    if (x)
        rec[0] = (u32)cfw_nth(names, (u32)x - 1);
    fw_rnd_text(rnd, w);
    rec[0] = keep;
}

/* the parameters each type sets */
static const u8 ids[T_N][2] = {{SP_NOTE, SP_NOTE},     {SP_NOTE, SP_NOTE},     {SP_NOTE, SP_NOTE},
                               {SP_MICROMOVE, SP_VOLUME}, {SP_VOLUME, SP_VOLUME}, {SP_REPEAT_TYPE, SP_REPEAT_TYPE},
                               {SP_CHANCE, SP_CHANCE}, {SP_ACTION, SP_ACTION}, {SP_START, SP_END}};

struct sel1 { /* a track of the selection */
    u8 *st0;  /* its step 0 */
    u32 t, m[2]; /* its selected steps */
};
/* the selected steps of track t (only: up to that step, enough for a type that looks at no other trig) */
static int pick(void *rnd, u8 *pv, u32 t, u32 only, struct sel1 *q)
{
    const s8 *pr = PTR(PTR(rnd, RND_SEL), SEL_PAIRS);
    u32 n = cfw_ptr_ok(pr) ? U32(pr, PAIRS_COUNT) : 0;
    q->t = t, q->st0 = pv + BUF_STEP0 + t * BUF_TRACK_STRIDE, q->m[0] = q->m[1] = 0;
    for (u32 i = 0; i < n && i < PAIRS_MAX; i++)
        if ((u32)pr[2 * i] == t && (u32)pr[2 * i + 1] < NUM_STEPS) {
            q->m[(u32)pr[2 * i + 1] >> 5] |= 1u << (pr[2 * i + 1] & 31);
            if ((u32)pr[2 * i + 1] == only)
                break;
        }
    return (q->m[0] | q->m[1]) != 0;
}
static void *trig(const struct sel1 *q, u32 s) /* step s, 0 if it is no selected trig */
{
    void *p = q->st0 + s * BUF_STEP_SIZE;
    return (q->m[s >> 5] >> (s & 31) & 1) && cfw_step_on(p) ? p : 0;
}
/* ... with a value of parameter id (*v), a Note one that sounds: no lock-only trig, no bank-2 "no note" (0) */
static void *src(const struct sel1 *q, u32 s, u32 id, s16 *v)
{
    void *p = trig(q, s);
    return p && cfw_param(p, id, v) && (id != SP_NOTE || (!(((const u8 *)p)[STEP_MASK + 3] & MASK_CXTL >> 24) && (*v || q->t < MOD_TRACKS))) ? p : 0;
}
static void draws(void *rnd, u32 t, u32 s, u32 *d)
{
    u32 x = U32(rnd, RND_SEED) ^ (t * NUM_STEPS + s + 1) * 2654435761u;
    for (u32 i = 0; i < 3; i++)
        d[i] = x = x * 1664525u + 1013904223u;
}
static u32 below(u32 r, u32 n) { return (u32)(((u64)(r >> 8) * n) >> 24); } /* a draw -> 0..n-1 */

/* trig s's new value of parameter id (v: now) at a %: its own three draws, so the others don't move it */
static s32 val(void *rnd, const struct sel1 *q, u32 x, u32 a, u32 s, u32 id, s32 v)
{
    s16 lo = 0, hi = 0, w;
    void *st = id == SP_NOTE ? src(q, s, id, &w) : trig(q, s);
    s32 n = -1, r = 1 + (s32)a / 25;
    u32 d[3], k = 0, i = 0, j;
    if (!st)
        return v;
    VFN(st, STEP_VT_RANGE, void, int, s16 *, s16 *)(st, (int)id, &lo, &hi);
    if (id == SP_NOTE && q->t >= MOD_TRACKS)
        lo = 12; /* (stock's lowest there; 0 = no note) */
    if (x == T_WALK) { /* each note a small step from the last (up to 1 + amount / 25 semitones) */
        for (j = 0; j <= s; j++)
            if (src(q, j, id, &w)) {
                draws(rnd, q->t, j, d);
                if (n < 0) {
                    n = w;
                    continue;
                }
                n += (s32)below(d[1], (u32)(2 * r + 1)) - r;
                n = n < lo ? lo : n > hi ? hi : n;
            }
        return n < 0 ? v : n;
    }
    if (x == T_MIRROR) { /* the notes backwards, as far in as the amount says */
        for (j = 0; j < NUM_STEPS; j++)
            if (src(q, j, id, &w))
                i += j < s, k++;
        j = k - 1 - i; /* (the partner) */
        if ((i < j ? i : j) >= (k / 2 * a + 99) / 100)
            return v;
        for (k = 0; !src(q, k, id, &w) || j--; k++)
            ;
        return w;
    }
    draws(rnd, q->t, s, d);
    int hit = below(d[0], 100) < a;
    if (x == T_OCT) { /* an octave up or down (the other way when there is no room) */
        n = below(d[1], 2) ? 12 : -12;
        n = v + n < lo || v + n > hi ? v - n : v + n;
        return hit && n >= lo && n <= hi ? n : v;
    }
    if (x == T_HUMAN) /* a little late, a little softer */
        v = id == SP_MICROMOVE ? (s32)below(d[1], (u32)(hi * (s32)a / 200 + 1)) : v - (s32)below(d[2], (u32)(v * (s32)a / 400 + 1));
    else if (x == T_ACCENT) /* about one in three loud, the rest down by up to 60 % */
        v = below(d[1], 3) ? v - v * (s32)a * 6 / 1000 : hi;
    else if (x == T_START) { /* each trig plays one of 8 / 16 slices */
        u32 sl = a > 50 ? 16 : 8;
        v = hit ? (s32)((below(d[1], sl) + (id == SP_END)) * SP_POS_MAX / sl) : v;
    } else /* some trigs repeat / get a chance (percent or play / skip) / get an action */
        v = hit ? 1 + (s32)below(d[1], (u32)hi) : 0;
    return v < lo ? lo : v > hi ? hi : v;
}
static u32 percent(void *rnd)
{
    float af = AT(rnd, RND_AMOUNT, float);
    return af <= 0 ? 0 : af >= 1 ? 100 : (u32)(af * 100 + 0.5f);
}

/* the live preview (the audio interrupt, hooks.c): one of our types with its amount up */
int cfw_rnd_own(void *rnd) { return U32(rnd, RND_AMOUNT) && ours(rnd); }
/* ... it sets parameter id of this playing step: 1, *v the new value (v 0: only asked) */
int cfw_rnd_live(void *rnd, void *st, u32 id, s32 *v)
{
    u32 x = (u32)ours(rnd) - 1, off, t;
    u8 *pv = PTR(PTR(rnd, RND_SEL), SEL_PVIEW);
    struct sel1 q;
    if (x >= T_N || (ids[x][0] != id && ids[x][1] != id) || !cfw_ptr_ok(pv))
        return 0;
    off = (u32)((u8 *)st - pv - BUF_STEP0), t = off / BUF_TRACK_STRIDE, off = off % BUF_TRACK_STRIDE / BUF_STEP_SIZE;
    if (t >= NUM_TRACKS || off >= NUM_STEPS ||
        !pick(rnd, pv, t, x == T_WALK || x == T_MIRROR ? NUM_STEPS : off, &q) || trig(&q, off) != st)
        return 0; /* (another pattern's, or not selected) */
    if (v)
        *v = val(rnd, &q, x, percent(rnd), off, id, *v);
    return 1;
}
/* ... the action it gives this step, -1 none. Every parameter read of a trig asks (the action's changes are in them), all
 * in one go: worked out once a millisecond (the whole selection searched each time cost 4 x stock's preview) */
int cfw_rnd_act(void *rnd, void *st)
{
    if (ours(rnd) != T_ACTION + 1)
        return -1;
    u32 k = ((u32)st * 2654435761u ^ U32(rnd, RND_SEED) ^ fw_millis * 40503u) << 4, c = cfw_ram.rnd_act;
    s32 a = 0;
    if ((c ^ k) >> 4)
        cfw_ram.rnd_act = c = k | (cfw_rnd_live(rnd, st, SP_ACTION, &a) ? (u32)a : 15);
    return (c & 15) == 15 ? -1 : (int)(c & 15);
}

void cfw_rnd_apply(void *rnd, void *pattern)
{
    u32 x = (u32)ours(rnd) - 1, a = percent(rnd);
    if (x >= T_N) {
        fw_rnd_apply(rnd, pattern);
        return;
    }
    cfw_edit_lock();
    for (u32 t = 0; a && t < NUM_TRACKS; t++) {
        struct sel1 q;
        s16 nv[NUM_STEPS][2], v;
        u32 set[2][2] = {{0, 0}, {0, 0}};
        if (!pick(rnd, pattern, t, NUM_STEPS, &q))
            continue;
        for (u32 i = 0; i < 2 * NUM_STEPS; i++) { /* all worked out before any is set: Walk and Mirror read the others */
            u32 s = i / 2, id = ids[x][i & 1];
            void *p = trig(&q, s);
            v = 0;
            if (!p || (!cfw_param(p, id, &v) && (id == SP_NOTE || id == SP_VOLUME)))
                continue;
            nv[s][i & 1] = (s16)val(rnd, &q, x, a, s, id, v);
            if (nv[s][i & 1] != v)
                set[i & 1][s >> 5] |= 1u << (s & 31);
        }
        for (u32 i = 0; i < 2 * NUM_STEPS; i++)
            if (set[i & 1][i / 2 >> 5] >> (i / 2 & 31) & 1) {
                void *p = trig(&q, i / 2);
                VFN(p, STEP_VT_SET_PARAM, void, int, int)(p, ids[x][i & 1], nv[i / 2][i & 1]);
            }
    }
    cfw_edit_unlock();
    AT(rnd, RND_AMOUNT, float) = 0;
    fw_rnd_reroll(rnd);
}
