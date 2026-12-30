/* The screensaver's three styles (user, 2026-12-05; the approved look and motion: design/screensaver/preview.html).
 *
 * Settings > Screensaver picks Off / Life / Cascade / Pipes and Screensaver After the wait (settings.c). It comes up
 * only while the Play is stopped and nothing (key, knob, encoder, pad) was touched for the wait: hooks.c holds the
 * idle clock while a pattern plays, so neither the saver nor Screen Dim ever starts then. chrome.c puts it up as one
 * full-screen widget with every other widget silent, steps it once per display frame (EVE REG_FRAMES, ~60 Hz) and takes
 * it down on any input (every input only wakes it, a pad up to its release: hooks.c activity). This file is the styles:
 *
 *   Life     Conway's rules on 32 x 24 squares, sown from the pattern's trigs (tracks 1-8). No frame flips: a soft wave
 *            front of a new irregular shape each generation (from a point or a side, its edge warped) sweeps the screen
 *            in 3.2 s, and a square takes its new state as the front passes, easing there over 1.4 s (a newborn one
 *            starts lighter). Colour: eight wandering colour clouds trading the track colours every ~20 s; a shimmer
 *            travels over it. A grid that dies, repeats or runs 120 generations gets a track's trigs sown again.
 *   Cascade  the pattern replayed silently at a third of the project tempo on the same squares: each trig (60 %) drops
 *            a square in its track's colour, its column by its note among the track's four, moved to the lowest within
 *            four; it falls straight, easing in and onto the stack. A full row swells, melts away, the rest settles.
 *   Pipes    after the old Windows 3D pipes: shaded pipes with ball joints growing in an isometric grid (pipes.c).
 * An empty pattern stands in the preview's demo pattern, so the screen is never black.
 *
 * Every frame is drawn anew inside the panel's display-list budget (DL_BUDGET words: under the chip's 8 KB): squares
 * are one RECTS batch, three words each (pipes.c: line strips and points, its layers fitted to the budget). */
#include "saver.h"

u32 cfw_saver_size(void) { return sizeof(struct saver); }

/* ---- shared ----------------------------------------------------------------------------------------------------- */
float sv_rnd(struct saver *s)
{
    s->seed = s->seed * 1664525u + 1013904223u;
    return (float)(s->seed >> 8) * (1.f / 16777216.f);
}
float sv_ss(float u) { return u <= 0.f ? 0.f : u >= 1.f ? 1.f : u * u * (3.f - 2.f * u); }
static float sv_clamp(float u) { return u < 0.f ? 0.f : u > 1.f ? 1.f : u; }
u32 sv_lift(u32 c, u32 t) { return ui_mix(c, 0xffffff, t); }
/* sin x to ~0.1 % (a parabola, refined): the shimmers, the wave fronts, the clouds (fw_sinf costs far more a call) */
static float sinf_(float x)
{
    x *= 0.15915494f; /* turns, then -0.5..0.5 */
    x -= (float)(s32)(x < 0.f ? x - 0.5f : x + 0.5f);
    float y = 8.f * x - 16.f * x * (x < 0.f ? -x : x);
    return y + 0.225f * (y * (y < 0.f ? -y : y) - y);
}
#define cosf_(x) sinf_((x) + 1.5707964f)

/* the preview's demo pattern (an empty pattern's stand-in): steps per track, and each trig's note & 3 */
static const u16 demo_on[TRACKS] = {0x5111, 0x1010, 0x5555, 0x2449, 0x0484, 0x0711, 0x8808, 0x0101};
static const u32 demo_n4[TRACKS] = {0, 0x02000200, 0x22222222, 0x0c103000, 0x0030c000, 0x00370300, 0x00800080, 0x00030000};

/* track t's trig on step k (k < its length): 1, its note & 3 in *n */
int sv_trig(struct saver *s, u32 t, u32 k, u32 *n)
{
    if (s->demo) {
        *n = demo_n4[t] >> 2 * k & 3;
        return demo_on[t] >> k & 1;
    }
    void *trk = cfw_app_track(s->app, (int)t, 0), *st = trk ? VFN(trk, TRACK_VT_STEP, void *, int)(trk, (int)k) : 0;
    s16 v = 48;
    if (!cfw_step_plays(st))
        return 0;
    cfw_param(st, SP_NOTE, &v);
    *n = (u32)v & 3;
    return 1;
}

/* one rounded square (radius 2, a dot when smaller): a colour and two vertices in the RECTS batch */
static void sq(struct saver *s, float cx, float cy, float h, u32 c)
{
    if (DLW.tot + 4 > DL_BUDGET)
        return;
    float r = h < 2.f ? h : 2.f, a = h - r;
    u32 w = (u32)(r * 16.f);
    if (w != s->lw)
        dl(DL_LINE_WIDTH(w)), s->lw = w;
    dl(DL_COLOR_RGB(c));
    dl(DL_VERTEX2F((s32)((cx - a) * 16.f), (s32)((cy - a) * 16.f)));
    dl(DL_VERTEX2F((s32)((cx + a) * 16.f), (s32)((cy + a) * 16.f)));
}
static void sq_begin(struct saver *s)
{
    dl(DL_BEGIN(PRIM_RECTS));
    s->lw = ~0u;
}

/* ---- Life ------------------------------------------------------------------------------------------------------- */
#define SWEEP_MS 3200u
#define FADE_MS 1400.f
#define GLOW_MS 1600u
static const u8 shape_at[5] = {0, 3, 7, 12, 16};
static const u8 shape[16] = {0, 1, 2, 0, 1, 4, 5, 1, 6, 8, 9, 10, 4, 1, 5, 6}; /* dx | dy << 2 */

static void sow(struct life *L, u32 t, u32 k)
{
    u32 cx = (k * 2 + (t & 1)) % LC, cy = 1 + t * 3, sh = (k + t) & 3;
    for (u32 j = shape_at[sh]; j < shape_at[sh + 1]; j++) {
        u32 i = (cy + (shape[j] >> 2)) % LR * LC + (cx + (shape[j] & 3)) % LC;
        L->st[i] = (u8)((L->st[i] & ~3u) | (t ? 2 : 1));
    }
}
static void sow_track(struct saver *s, u32 t, u32 shift)
{
    u32 n;
    for (u32 k = 0; k < s->len[t]; k++)
        if (sv_trig(s, t, k, &n))
            sow(&s->u.l, t, (k + shift) % 16);
}

static void new_front(struct saver *s)
{
    struct life *L = &s->u.l;
    L->radial = sv_rnd(s) < 0.6f;
    L->ox = sv_rnd(s), L->oy = sv_rnd(s);
    float a = sv_rnd(s) * 6.28f;
    L->ca = cosf_(a), L->sa = sinf_(a);
    L->f1 = 2.f + sv_rnd(s) * 5.f, L->f2 = 2.f + sv_rnd(s) * 5.f;
    L->p1 = sv_rnd(s) * 6.28f, L->p2 = sv_rnd(s) * 6.28f;
    L->amp = 0.12f + sv_rnd(s) * 0.16f;
}

static float sqrt_(float x)
{
    __asm__("vsqrt.f32 %0, %1" : "=t"(x) : "t"(x));
    return x;
}

/* where this generation's change reaches square i, 0..1 of the sweep, plus a fixed tiny lag per square */
static float front(const struct saver *s, u32 i)
{
    const struct life *L = &s->u.l;
    float x = (float)(i % LC) * (1.f / (LC - 1)), y = (float)(i / LC) * (1.f / (LR - 1)), dx = x - L->ox, dy = (y - L->oy) * 0.75f;
    float base = L->radial ? sqrt_(dx * dx + dy * dy) * (1.f / 1.1f) : 0.5f + ((x - 0.5f) * L->ca + (y - 0.5f) * L->sa) * 0.8f;
    float warp = L->amp * (sinf_(x * L->f1 + L->p1) * cosf_(y * L->f2 + L->p2) + 0.5f * sinf_((x + y) * L->f2 * 1.7f + L->p2));
    return 0.05f + 0.8f * sv_clamp(base + warp) + (float)((i * 2654435761u ^ s->t0) >> 24) * (0.08f / 256.f);
}

/* square i's level now, 0..1 (eased in and out from where its last change found it) */
static float level(const struct life *L, u32 i, u32 now)
{
    float to = L->st[i] & 12 ? 1.f : 0.f;
    if (!L->ts[i])
        return to;
    float f = (float)L->from[i] * (1.f / 255.f);
    return f + (to - f) * sv_ss((float)(u16)(now - L->ts[i]) * (1.f / FADE_MS));
}

static void flip(struct life *L, u32 i, u32 now)
{
    L->from[i] = (u8)(level(L, i, now) * 255.f + 0.5f);
    L->st[i] = (u8)((L->st[i] & 3) * 5);
    L->ts[i] = (u16)((now - 1u) | 1u);
}

static void life_step(struct saver *s)
{
    struct life *L = &s->u.l;
    u32 alive = 0, sig = 0;
    for (u32 i = 0; i < LN; i++) { /* Conway's rules on a torus: bit 4 the next state */
        u32 n = 0, x = i % LC, y = i / LC;
        for (u32 dy = LR - 1; dy <= LR + 1; dy++)
            for (u32 dx = LC - 1; dx <= LC + 1; dx++)
                n += (L->st[(y + dy) % LR * LC + (x + dx) % LC] & 3) != 0;
        n -= (L->st[i] & 3) != 0;
        if (n == 3 || (n == 2 && L->st[i] & 3))
            L->st[i] |= 16;
    }
    for (u32 i = 0; i < LN; i++) {
        u32 on = L->st[i] >> 4;
        L->st[i] = (u8)((L->st[i] & 12) | on);
        if (on)
            alive++, sig = sig * 31 + i;
    }
    L->gen++;
    u32 same = 0;
    if (L->nh == 12)
        for (u32 k = 0; k < 11; k++)
            L->hist[k] = L->hist[k + 1];
    else
        L->nh++;
    L->hist[L->nh - 1] = sig;
    for (u32 k = 0; k < L->nh; k++)
        same += L->hist[k] == sig;
    if ((alive < 20 || same > 2 || (u16)(L->gen - L->last_gen) > 120) && s->trk) { /* sow a track's trigs again */
        u32 t = (u32)(sv_rnd(s) * 8.f);
        while (!(s->trk >> t & 1))
            t = (t + 1) & 7;
        sow_track(s, t, L->gen);
        L->last_gen = L->gen;
        L->nh = 0;
    }
}

static void life_init(struct saver *s)
{
    struct life *L = &s->u.l;
    new_front(s);
    for (u32 t = 0; t < TRACKS; t++)
        for (u32 k = 0; k < 4; k++)
            L->blob[t][k] = k < 2 ? (k ? 0.01f : 0.012f) + sv_rnd(s) * 0.014f : sv_rnd(s) * 6.28f;
    for (u32 t = 0; t < TRACKS; t++)
        sow_track(s, t, 0);
    for (u32 i = 0; i < LN; i++)
        L->st[i] = (u8)((L->st[i] & 3) * 5);
}

static void life_tick(struct saver *s, u32 dt)
{
    struct life *L = &s->u.l;
    u32 now = s->now, end = (L->acc += dt) >= SWEEP_MS;
    float f = (float)L->acc * (1.f / SWEEP_MS);
    for (u32 i = 0; i < LN; i++) {
        if ((L->st[i] >> 2) != (L->st[i] & 3) && (end || front(s, i) <= f))
            flip(L, i, now);
        if (L->ts[i] && (u16)(now - L->ts[i]) >= GLOW_MS)
            L->ts[i] = 0;
    }
    if (end) {
        L->acc = 0;
        life_step(s);
        new_front(s);
    }
}

/* e^-x for x >= 0 (the clouds' weights) */
static float ex(float x)
{
    float y = x * 1.442695f;
    if (y > 125.f)
        return 0.f;
    s32 i = (s32)y;
    float t = (y - (float)i) * 0.6931472f;
    union { float f; u32 u; } b;
    b.u = (u32)(127 - i) << 23;
    return b.f * (1.f + t * (-1.f + t * (0.5f + t * (-0.1666667f + t * 0.0416667f))));
}

static void life_draw(struct saver *s)
{
    struct life *L = &s->u.l;
    u32 now = s->now;
    float T = (float)(now - s->t0) * 0.001f, bl[TRACKS][5], gx[TRACKS][LC], gy[TRACKS][LR];
    for (u32 t = 0; t < TRACKS; t++) { /* the clouds now: where, and the colour each is passing through */
        float *b = bl[t], *o = L->blob[t], ph = T * 0.05f + (float)t;
        u32 k0 = (u32)ph, c0 = ui_track_color(k0 & 7), c1 = ui_track_color((k0 + 1) & 7);
        float m = sv_ss(ph - (float)k0);
        b[0] = 160.f + 150.f * sinf_(T * o[0] * 6.28f + o[2]);
        b[1] = 120.f + 110.f * sinf_(T * o[1] * 6.28f + o[3]);
        for (u32 j = 0; j < 3; j++) {
            float a = (float)(c0 >> (16 - 8 * j) & 255);
            b[2 + j] = a + ((float)(c1 >> (16 - 8 * j) & 255) - a) * m;
        }
        /* its weight at a square, e^-(dx^2 + dy^2) / 900, is a column's factor times a row's */
        for (u32 k = 0; k < LC; k++) {
            float d = (float)k * 10.f + 5.f - b[0];
            gx[t][k] = ex(d * d * (1.f / 900.f));
            if (k < LR)
                d = (float)k * 10.f + 5.f - b[1], gy[t][k] = ex(d * d * (1.f / 900.f));
        }
    }
    sq_begin(s);
    for (u32 i = 0; i < LN; i++) {
        float l = level(L, i, now);
        if (l < 0.02f)
            continue;
        float cx = (float)(i % LC) * 10.f + 5.f, cy = (float)(i / LC) * 10.f + 5.f, rgb[3] = {0, 0, 0}, ws = 0;
        for (u32 t = 0; t < TRACKS; t++) {
            float w = gx[t][i % LC] * gy[t][i / LC] + 1e-9f;
            ws += w;
            for (u32 j = 0; j < 3; j++)
                rgb[j] += w * bl[t][2 + j];
        }
        float sh = sinf_(cx * 0.05f - cy * 0.03f - T * 1.1f) * 0.5f + 0.5f, e = sv_ss(l), k = e * (0.82f + 0.18f * sh),
              mean = (rgb[0] + rgb[1] + rgb[2]) * (1.f / 3.f);
        u32 c = 0;
        for (u32 j = 0; j < 3; j++) { /* a touch more saturated: blends don't go muddy */
            float v = (mean + (rgb[j] - mean) * 1.25f) / ws;
            c = c << 8 | (u32)((v < 0.f ? 0.f : v > 255.f ? 255.f : v) * k + 0.5f);
        }
        if (L->ts[i] && L->st[i] & 12) { /* a newborn square starts a little lighter */
            float g = 1.f - sv_ss((float)(u16)(now - L->ts[i]) * (1.f / GLOW_MS));
            c = sv_lift(c, (u32)(g * g * 110.f));
        }
        sq(s, cx, cy, 4.f * (0.45f + 0.55f * e) * (0.93f + 0.07f * sh), c);
    }
}

/* ---- Cascade ---------------------------------------------------------------------------------------------------- */
#define LAND_MS 1200u
#define CLEAR_MS 1800u
#define STACK_MAX ((DL_BUDGET - DL_HEAD - 3 * NFALL) / 3) /* squares on the stacks (3 words each) */
static u32 glow(u32 col) { return sv_lift(ui_shade(col, 25), 40); } /* a falling square's colour */

static u32 height(const struct cascade *C, u32 col)
{
    u32 h = 0;
    while (h < LR && C->g[h][col])
        h++;
    return h;
}
static u32 stack(const struct cascade *C, s32 col) /* its height and the squares falling into it */
{
    u32 n = height(C, (u32)col);
    for (u32 j = 0; j < C->nf; j++)
        n += C->f[j].col == (u32)col;
    return n;
}

static void cascade_tick(struct saver *s, u32 dt)
{
    struct cascade *C = &s->u.c;
    u32 now = s->now;
    s32 k = (s32)((float)(now - s->t0) * s->bpm * (1.f / 45000.f)); /* a step: 45 s / BPM (a 16th at a third of the tempo) */
    if (k != C->last) {
        C->last = k;
        for (u32 t = 0, n; t < TRACKS; t++) {
            if (!s->len[t] || !sv_trig(s, t, (u32)k % s->len[t], &n) || sv_rnd(s) < 0.4f || C->nf == NFALL)
                continue;
            s32 want = (s32)(t * 4 + ((n + (sv_rnd(s) < 0.5f ? 0 : 1)) & 3)), col = want; /* its column by its note */
            for (s32 d = 1; d <= 4; d++) /* the lowest within four, chosen now: it falls straight */
                for (s32 c = want - d; c <= want + d; c += 2 * d)
                    if (c >= 0 && c < LC && stack(C, c) < stack(C, col))
                        col = c;
            C->f[C->nf++] = (struct fall){(u8)t, (u8)col, -1.f, 0.f};
        }
    }
    for (u32 j = 0; j < C->nf;) {
        struct fall *f = &C->f[j];
        float top = (float)(LR - 1 - (s32)height(C, f->col)), left = top - f->y, v = f->v + (float)dt * (1.f / 700.f);
        f->v = v = v > 1.f ? 1.f : v; /* eases in to ~3 rows a second, slows onto the stack over its last row and a half */
        f->y += v * (left < 1.5f ? (left > 0.18f ? left * (1.f / 1.5f) : 0.12f) : 1.f) * (float)dt * 0.0032f;
        if (left < 0.02f || f->y >= top)
            f->y = top;
        if (C->clr < 0 && f->y >= top) { /* landed (held above a clearing row) */
            u32 h = height(C, f->col);
            if (h < LR - 2)
                C->g[h][f->col] = (u8)(f->t + 1), C->at[h][f->col] = (u16)((now - 1u) | 1u);
            *f = C->f[--C->nf];
            continue;
        }
        j++;
    }
    if (C->clr < 0) { /* a full row goes; none, and the wall too high for the budget or a stack at its top (a column
                       * no track reaches never fills: it froze): the bottom row goes */
        u32 n = 0, top = 0;
        for (u32 r = 0; r < LR && C->clr < 0; r++) {
            u32 m = 0;
            for (u32 x = 0; x < LC; x++)
                m += C->g[r][x] != 0;
            if (m == LC)
                C->clr = (s8)r, C->clr_at = now;
            n += m, top |= r == LR - 3 && m;
        }
        if (C->clr < 0 && (n > STACK_MAX || top))
            C->clr = 0, C->clr_at = now;
    } else if (now - C->clr_at > CLEAR_MS) { /* the full row gone, the rest down a row */
        for (u32 r = (u32)C->clr; r < LR - 1; r++)
            for (u32 x = 0; x < LC; x++)
                C->g[r][x] = C->g[r + 1][x], C->at[r][x] = C->at[r + 1][x];
        for (u32 x = 0; x < LC; x++)
            C->g[LR - 1][x] = 0;
        C->clr = -1;
    }
}

static void cascade_draw(struct saver *s)
{
    struct cascade *C = &s->u.c;
    u32 now = s->now;
    float T = (float)(now - s->t0) * 0.001f, k = C->clr < 0 ? 0.f : sv_clamp((float)(now - C->clr_at) * (1.f / CLEAR_MS)),
          melt = sv_clamp((k - 0.35f) * (1.f / 0.65f)), up = sv_ss(k * (1.f / 0.35f)), out = sv_ss(melt);
    sq_begin(s);
    for (u32 r = 0; r < LR; r++)
        for (u32 x = 0; x < LC; x++) {
            if (!C->g[r][x])
                continue;
            u32 col = ui_track_color(C->g[r][x] - 1u);
            float sh = 0.88f + 0.12f * (sinf_((float)x * 0.5f - (float)r * 0.3f - T * 1.1f) * 0.5f + 0.5f), z = 1.f,
                  y = (float)(LR - 1 - r);
            u32 c = ui_mix(ui_shade(col, 50u + (r * 5 < 70 ? r * 5 : 70)), 0, (u32)(256.f * (1.f - sh)));
            if (C->at[r][x]) { /* the landing: its falling glow eases into the stack's colour */
                u32 age = (u16)(now - C->at[r][x]);
                if (age >= LAND_MS)
                    C->at[r][x] = 0;
                c = ui_mix(c, glow(col), (u32)(256.f * (1.f - sv_ss((float)age * (1.f / LAND_MS)))));
            }
            if ((s32)r == C->clr) { /* the full row: swells and lightens softly, then shrinks and fades away */
                c = ui_shade(sv_lift(c, (u32)(90.f * up * (1.f - out))), (u32)(256.f * out));
                z = 1.f + 0.12f * up * (1.f - out) - 0.6f * out;
            } else if (C->clr >= 0 && (s32)r > C->clr) {
                y += out;
            }
            sq(s, (float)x * 10.f + 5.f, y * 10.f + 5.f, 4.f * z, c);
        }
    for (u32 j = 0; j < C->nf; j++)
        sq(s, (float)C->f[j].col * 10.f + 5.f, C->f[j].y * 10.f + 5.f, 4.f,
           glow(ui_track_color(C->f[j].t)));
}

/* ---- the saver ------------------------------------------------------------------------------------------------------ */
void cfw_saver_start(void *st, void *app, u32 style, u32 now)
{
    struct saver *s = st;
    u32 seed = s->seed;
    cfw_zero(s, sizeof *s);
    s->seed = seed * 1664525u + 1013904223u + now;
    s->t0 = s->now = now;
    s->app = app;
    s->style = (u8)style;
    float bpm = fw_tempo((char *)app + APP_CTRL);
    s->bpm = bpm >= 20.f && bpm <= 400.f ? bpm : 120.f;
    for (u32 demo = 0; demo < 2 && !s->trk; demo++) { /* the pattern's tracks 1-8; an empty one: the demo's */
        s->demo = (u8)demo;
        for (u32 t = 0, n; t < TRACKS; t++) {
            u32 len = 16;
            if (!demo && !cfw_app_track(app, (int)t, &len))
                len = 0;
            s->len[t] = (u8)(len > NUM_STEPS ? NUM_STEPS : len);
            for (u32 k = 0; k < s->len[t] && !(s->trk >> t & 1); k++)
                s->trk = (u8)(s->trk | sv_trig(s, t, k, &n) << t);
        }
    }
    if (style == 1)
        life_init(s);
    else if (style == 3)
        pipes_init(s);
    else
        s->u.c.last = -1, s->u.c.clr = -1;
}

void cfw_saver_frame(void *st, u32 now)
{
    struct saver *s = st;
    u32 dt = now - s->now;
    s->now = now;
    dt = dt > 100 ? 100 : dt;
    if (s->style == 1)
        life_tick(s, dt);
    else if (s->style == 3)
        pipes_tick(s, dt);
    else if (s->style == 2)
        cascade_tick(s, dt); /* (0: never started, the K66's module loaded after the saver came up) */
}

void cfw_saver_draw(void *st)
{
    struct saver *s = st;
    if (s->style == 1)
        life_draw(s);
    else if (s->style == 3)
        pipes_draw(s);
    else if (s->style == 2)
        cascade_draw(s);
}
