/* MIDI FX (canvas 51; since 2026-12-01 the Shift layer of a MIDI track's Repeat page, pages.c): an arpeggiator and an echo on MIDI notes, per MIDI channel (ideas from play-envyu by
 * envyuu, MIT, used with the author's permission; FreePlay's own code).
 *
 *   ARP   plays the held notes (pads, or the trigs while they last) one by one: Mode Up / Down / Up-Down / Random,
 *         Rate 1/32 .. 1/4, Octaves 1..4, Gate 10..100 %
 *   ECHO  repeats each note: Repeats 1..8, Time 1/16 .. 16/16, Fade 0..90 % softer each time, Pitch -12..+12 per repeat
 *   (both on: the arp's notes are echoed)
 *
 *   Shift held: both, in a line each.  Shift + top / bottom key: the ARP / ECHO editor (rows ON + four settings: the
 *   encoder moves, a click edits, turning sets; Back stops, then closes). The settings are the track's MIDI channel's.
 *
 * Every note of a MIDI track goes to one of two MIDI outputs, Jack or USB (each an object whose flash vtable's slot 0
 * is its message handler; messages {u32 type: 4 on / 5 off, u8 channel @4, note @6, velocity @7}). hooks.c points both
 * handlers here on every board; notes on a channel with an effect stay here, and each arp and queued note goes out
 * through the output its note came to (its channel byte: channel | output << 4). The timing runs in the audio callback
 * (cfw_mfx_tick, every 128 frames: 2.9 ms), the same interrupt the sequencer plays notes from. Settings: one u32 per
 * channel in the project's FreePlay file (mod_save.mfx; bit 31 clear = the defaults). */
#include "slice.h"
#include "dlw.h"
#include "ui.h"

#define MFX_CORE 1
#define MFX_DRAW 1

#define MFX_MAGIC 0x4d465831u /* "MFX1" */
#define SLOTS 4               /* channels arpeggiating at once */
#define HELD 8
#define EVENTS 32
#define F_ARP 1u
#define F_ECHO 2u
#define ACC 0x9dc0ff /* MIDI FX's colour */
#define RX0 (UI_LKEY_W + 6)
#define RX1 312
#define RY0 50
#define RY1 142
/* the eight settings: bit position, count; arp's four, then echo's */
enum { ARP_MODE, ARP_RATE, ARP_OCT, ARP_GATE, ECHO_COUNT, ECHO_TIME, ECHO_FADE, ECHO_PITCH };
enum { ARPM_UP, ARPM_DOWN, ARPM_UPDOWN, ARPM_RANDOM }; /* ARP_MODE's values */
#define ED_ARP 1  /* the editor up: x->ed */
#define ED_ECHO 2
#define MSG_ON 4  /* stock's MIDI message types */
#define MSG_OFF 5
#define MSG_CC 6  /* its number where the note is */
static const u8 f_sh[8] = {2, 4, 7, 9, 13, 16, 20, 24}, f_n[8] = {4, 6, 4, 10, 8, 16, 10, 25};
#define MFX_DEF (1u << 31 | 2u << 4 | 5u << 9 | 3u << 13 | 2u << 16 | 3u << 20 | 12u << 24) /* 1/16, 60 %, 4 x 3/16, 30 % */
struct arp {
    u8 ch, n, pad[2];     /* ch: its channel | output << 4 */
    s16 sound;            /* the note playing, -1 none */
    u8 note[HELD], v[HELD];
    u32 pos, phase, off_at;
};
struct mfx {
    u32 magic, now, beat; /* samples: the clock, one beat at the tempo (main loop) */
    void *dev[3];         /* the MIDI outputs, in the order their first notes came; [2] the Play+'s synths' input */
    u8 ed, sel, edit;     /* the Repeat page's editor: 0 / 1 ARP / 2 ECHO, its row (0 ON, 1..4 the settings), editing */
    struct arp a[SLOTS];
    struct { u32 due; u8 ch, note, vel, on; } ev[EVENTS]; /* on: 1 + its off's place; 0 an off */
    u32 (*send[3])(void *, const u32 *); /* each output's stock handler */
    u32 rnd;
};

/* its fixed spot's room (target.h; the Play+: the state arena): the RT's up to usbdev.c's stems, the K66's up to cfw_ram
 * (256 B, its guard cookie the last word) */
#if defined MFX_STATE && defined CFW_GUARD_COOKIE
_Static_assert(sizeof(struct mfx) <= CFW_GUARD_COOKIE + 4 - 256 - MFX_STATE, "midifx.c's state runs into cfw_ram");
#elif defined MFX_STATE
#error "midifx.c: MFX_STATE's room unknown"
#endif

static struct mfx *mx(void)
{
    struct mfx *x = cfw_ram.mfx;
    return x && x->magic == MFX_MAGIC ? x : 0;
}

/* the channel's settings word in the project's file (ch 0x20 | n: synth n); 0 none */
static u32 *slot_of(u32 ch)
{
    struct mod_save *s = cfw_mod_save_data();
    return s ? ch & 0x20 ? &s->smfx[ch & 3] : &s->mfx[ch & 15] : 0;
}
static u32 cfg(u32 ch)
{
    u32 *p = slot_of(ch), c = p ? *p : 0;
    return c >> 31 ? c : MFX_DEF;
}
static u32 fmask(u32 i) { return (2u << (31 - __builtin_clz(f_n[i] - 1u))) - 1; } /* field i's bits (f_n[i] values) */
static u32 fld(u32 c, u32 i) /* field i's value (one from the file past the field's count: its last) */
{
    u32 v = c >> f_sh[i] & fmask(i);
    return v < f_n[i] ? v : f_n[i] - 1u;
}

/* which of the arp's tot notes (held notes x octaves) its k-th step plays: Up / Down / Up-Down by k, Random r % tot */
static u32 arp_at(u32 mode, u32 k, u32 tot, u32 r)
{
    __builtin_assume(tot > 0); /* (an arp with notes, or the roll's three demo notes: tot >= 1) */
    u32 len = tot > 1 ? 2 * tot - 2 : 1, i = k % len;
    return mode == ARPM_RANDOM ? r % tot : mode == ARPM_UPDOWN ? (i < tot ? i : len - i) : mode ? tot - 1 - k % tot : k % tot;
}

/* the channel's arp (its held notes), 0 none */
static const struct arp *arp_of(const struct mfx *x, u32 ch)
{
    const struct arp *a = 0;
    for (u32 s = 0; s < SLOTS; s++)
        if (x->a[s].n && (ch & 0x20 ? x->a[s].ch == ch : !(x->a[s].ch & 0x20) && (x->a[s].ch & 15) == ch))
            a = &x->a[s];
    return a;
}

#if MFX_CORE
static const u8 rate_t[6] = {3, 4, 6, 8, 12, 24}; /* in 24ths of a beat */

/* ---- the audio interrupt (and stock's MIDI calls, made with interrupts off) ----------------------------------- */

/* ch: the channel | output << 4 */
static void out(struct mfx *x, u32 ch, u32 note, u32 vel, int on)
{
    u32 m[2] = {on ? MSG_ON : MSG_OFF, (ch & 15) | note << 16 | vel << 24}, p = ch >> 4;
    x->send[p](x->dev[p], m);
}

/* a repeat: its note on at due, its off len later; both queued or neither (full: that repeat is dropped) */
static void later(struct mfx *x, u32 due, u32 len, u32 ch, u32 note, u32 vel)
{
    u32 f[2], n = 0;
    for (u32 i = 0; i < EVENTS && n < 2; i++)
        if (!x->ev[i].ch)
            f[n++] = i;
    for (u32 k = 0; n == 2 && k < 2; k++)
        x->ev[f[k]].due = due + k * len, x->ev[f[k]].ch = (u8)(ch + 1), x->ev[f[k]].note = (u8)note,
        x->ev[f[k]].vel = (u8)(k ? 0 : vel), x->ev[f[k]].on = (u8)(k ? 0 : f[1] + 1);
}

/* a note on: played, and its repeats queued when the channel echoes */
static void play(struct mfx *x, u32 ch, u32 note, u32 vel, u32 c)
{
    out(x, ch, note, vel, 1);
    if (!(c & F_ECHO))
        return;
    u32 t = (fld(c, ECHO_TIME) + 1) * x->beat / 4, v = vel;
    s32 n = (s32)note;
    for (u32 k = 1; k <= fld(c, ECHO_COUNT) + 1; k++) {
        v = v * (10 - fld(c, ECHO_FADE)) / 10;
        n += (s32)fld(c, ECHO_PITCH) - 12;
        if (!v || n < 0 || n > 127)
            break;
        later(x, x->now + k * t, t / 2, ch, (u32)n, v);
    }
}

static void stop_note(struct mfx *x, struct arp *a)
{
    if (a->sound >= 0)
        out(x, a->ch, (u32)a->sound, 0, 0);
    a->sound = -1;
}

/* all notes off on ch (stock's Stop: CC 123): the repeats still to come go, what sounds is let go, the arp's notes too
 * (Stop comes from the main loop: the tick kept out) */
static void hush(struct mfx *x, u32 ch)
{
    cfw_edit_lock();
    for (u32 i = 0; i < EVENTS; i++)
        if (x->ev[i].ch == ch + 1 && x->ev[i].on)
            x->ev[x->ev[i].on - 1].ch = 0, x->ev[i].ch = 0;
    for (u32 i = 0; i < EVENTS; i++)
        if (x->ev[i].ch == ch + 1)
            out(x, ch, x->ev[i].note, 0, 0), x->ev[i].ch = 0;
    for (u32 s = 0; s < SLOTS; s++)
        if (x->a[s].n && x->a[s].ch == ch)
            stop_note(x, &x->a[s]), x->a[s].n = 0;
    cfw_edit_unlock();
}

static void step(struct mfx *x, struct arp *a)
{
    u32 c = cfg(a->ch), tot = a->n * (fld(c, ARP_OCT) + 1), k = a->pos++, i;
    u32 mode = fld(c, ARP_MODE);
    stop_note(x, a);
    if (mode == ARPM_RANDOM)
        x->rnd = x->rnd * 1664525u + 1013904223u;
    i = arp_at(mode, k, tot, x->rnd >> 16);
    u32 note = a->note[i % a->n] + 12 * (i / a->n);
    if (note > 127)
        note = 127;
    a->sound = (s16)note;
    play(x, a->ch, note, a->v[i % a->n], c);
    a->off_at = x->now + (fld(c, ARP_GATE) + 1) * (x->beat * rate_t[fld(c, ARP_RATE)] / 24) / 10;
}

/* a MIDI output (dev, its stock handler send) got a message: 1 = taken (the effect plays it) */
int cfw_mfx_msg(void *dev, const u32 *m, u32 (*send)(void *, const u32 *), int synth)
{
    struct mfx *x = mx();
    u32 type = m[0];
    if (!x || (type != MSG_ON && type != MSG_OFF && (type != MSG_CC || (m[1] >> 16 & 0x7f) != 123)))
        return 0;
    u32 p = synth ? 2u : x->dev[0] && x->dev[0] != dev, ch = (m[1] & 15) | p << 4, note = m[1] >> 16 & 0x7f,
        vel = m[1] >> 24 & 0x7f, c = cfg(ch); /* (ch: the channel | its output << 4; the synths: 0x20 | synth) */
    x->dev[p] = dev, x->send[p] = send;
    if (type == MSG_CC) {
        hush(x, ch);
        return 0;
    }
    if (type == MSG_ON && !vel)
        type = MSG_OFF;
    struct arp *a = 0, *f = 0;
    for (u32 s = 0; s < SLOTS; s++) {
        if (x->a[s].n && x->a[s].ch == ch)
            a = &x->a[s];
        if (!x->a[s].n && !f)
            f = &x->a[s];
    }
    if (type == MSG_OFF) { /* let go: out of the arp's held notes, once (two of a pitch: two offs; the last one stops it); a note the arp never took (held
                      * before it was on, or no slot was free) is stock's to end */
        u32 j = 0, n = a ? a->n : 0;
        for (u32 i = 0; i < n; i++)
            if (i != j || a->note[i] != note)
                a->note[j] = a->note[i], a->v[j] = a->v[i], j++;
        if (j == n) { /* (an arp's or a repeat's note sounds at that pitch: a trig's off from before Stop, not theirs) */
            if (!(c & F_ARP))
                return 0;
            if (a && a->sound == (s16)note)
                return 1;
            for (u32 i = 0; i < EVENTS; i++)
                if (x->ev[i].ch == ch + 1 && !x->ev[i].on && x->ev[i].note == note) {
                    u32 k = 0;
                    while (k < EVENTS && !(x->ev[k].ch && x->ev[k].on == i + 1))
                        k++;
                    if (k == EVENTS)
                        return 1;
                }
            return 0;
        }
        if (!(a->n = (u8)j))
            stop_note(x, a);
        return 1;
    }
    if (!(c & (F_ARP | F_ECHO)))
        return 0;
    if (!(c & F_ARP)) { /* echo only (its note off: stock's, the repeats end themselves) */
        play(x, ch, note, vel, c);
        return 1;
    }
    if (!a) { /* a new arp: its first note on the next tick (a chord's notes all arrive in the same block) */
        if (!(a = f))
            return 0; /* every slot busy: the note as it is */
        a->ch = (u8)ch, a->n = 0, a->pos = 0, a->phase = 0, a->sound = -1;
    }
    u32 i = a->n;
    if (i == HELD)
        return 1;
    while (i && a->note[i - 1] > note) /* sorted, low to high */
        a->note[i] = a->note[i - 1], a->v[i] = a->v[i - 1], i--;
    a->note[i] = (u8)note, a->v[i] = (u8)vel;
    a->n++;
    return 1;
}

void cfw_mfx_tick(void)
{
    struct mfx *x = mx();
    if (!x || !(x->dev[0] || x->dev[2]))
        return;
    u32 now = x->now += AUDIO_BLOCK;
    for (u32 i = 0; i < EVENTS; i++)
        if (x->ev[i].ch && (s32)(now - x->ev[i].due) >= 0) {
            out(x, x->ev[i].ch - 1u, x->ev[i].note, x->ev[i].vel, x->ev[i].on);
            x->ev[i].ch = 0;
        }
    for (u32 s = 0; s < SLOTS; s++) {
        struct arp *a = &x->a[s];
        if (!a->n)
            continue;
        u32 c = cfg(a->ch);
        if (!(c & F_ARP)) { /* switched off while held: it stops (the notes' offs go on to stock) */
            stop_note(x, a);
            a->n = 0;
            continue;
        }
        if (a->sound >= 0 && (s32)(now - a->off_at) >= 0)
            stop_note(x, a);
        u32 len = x->beat * rate_t[fld(c, ARP_RATE)] / 24;
        if (!a->pos) /* just started (cfw_mfx_msg: phase 0) */
            step(x, a);
        else if ((a->phase += AUDIO_BLOCK) >= len) /* (a step shortened by the rate or tempo: one step, not a burst) */
            a->phase = a->phase - len < len ? a->phase - len : 0, step(x, a);
    }
}

/* ---- the Shift layer of a MIDI track's Repeat page (pages.c; user, 2026-12-01) ------------------------------------
 * Shift held: ARP and ECHO, each a card with its settings in a line (or Off) and a small picture. Shift + top / bottom
 * key: that effect's editor (the picture, the ON chip, four boxes), like the FX page's Reverb / Delay editors: the
 * encoder moves along the rows (ON first), a click edits the row (on ON: flips it), turning changes it; a click or Back
 * stops editing, Back again or the same key = the page. The track's channel (its trigs' Device) picks the settings. */

int cfw_mfx_open(void)
{
    struct mfx *x = mx();
    return x ? x->ed : 0;
}

void cfw_mfx_close(void)
{
    struct mfx *x = mx();
    if (x)
        x->ed = 0, x->edit = 0;
}

static void set(u32 ch, u32 c)
{
    u32 *p = slot_of(ch);
    if (p)
        *p = c, cfw_mod_touch();
}

int cfw_mfx_input(u32 ch, u32 kind, u32 id, u32 val)
{
    struct mfx *x = mx();
    if (!x)
        return 0;
    u32 c = cfg(ch);
    if (kind == IN_ENC || (kind == IN_KNOB && id == 13 && x->ed && x->sel)) { /* knob 13 (the page's): the highlighted
                                                                              * row's value (the control rules) */
        s32 d = (s32)val, r = (s32)x->sel + d;
        if (kind == IN_ENC && !x->edit) {
            x->sel = (u8)(r < 0 ? 0 : r > 4 ? 4 : r);
        } else { /* the value, clamped */
            u32 b = (x->ed - 1u) * 4u + x->sel - 1u;
            s32 n = (s32)f_n[b], v = (s32)fld(c, b) + d;
            v = v < 0 ? 0 : v >= n ? n - 1 : v;
            u32 m = fmask(b) << f_sh[b];
            set(ch, (c & ~m) | (u32)v << f_sh[b]);
        }
        return 1;
    }
    if (kind != IN_KEY)
        return kind == IN_KNOB; /* knobs: nothing while the editor is up; pads: stock's (a held pad is what the arp plays) */
    if (id != BTN_TOP && id != BTN_BOT && id != BTN_CLICK && id != BTN_BACK)
        return 0; /* a key whose press is stock's: its release and hold too (Shift's above all) */
    if (val != IN_PRESS)
        return 1;
    if (id == BTN_TOP || id == BTN_BOT) {
        u8 e = id == BTN_BOT ? 2 : 1;
        x->ed = x->ed == e ? 0 : e, x->sel = 0, x->edit = 0;
    } else if (id == BTN_CLICK && !x->sel) {
        set(ch, c ^ (x->ed == ED_ECHO ? F_ECHO : F_ARP));
    } else if (id == BTN_CLICK) {
        x->edit = !x->edit;
    } else if (x->edit) { /* Back: done editing, then the editor */
        x->edit = 0;
    } else {
        x->ed = 0;
    }
    return 1;
}

/* what the page shows changed: the settings, the editor's rows, the held notes */
u32 cfw_mfx_key(u32 ch)
{
    struct mfx *x = mx();
    if (!x)
        return 0;
    const struct arp *a = arp_of(x, ch);
    u32 h = cfg(ch) ^ (u32)x->ed << 1 ^ (u32)x->sel << 3 ^ (u32)x->edit << 6 ^ ch << 7;
    return a ? ui_fnv(h ^ a->n, a->note, a->n) : h;
}

/* main loop: the clock's beat from the tempo */
void cfw_mfx_main(void *app)
{
    struct mfx *x = cfw_ram.mfx;
    if (!x) {
#ifdef MFX_STATE
        x = (struct mfx *)MFX_STATE;
#else
        x = cfw_state_new(sizeof *x); /* (the Play+: the pool arena, hooks.c) */
        if (!x)
            return;
#endif
        cfw_zero(x, sizeof *x);
        x->beat = 22050; /* 120 BPM */
        cfw_ram.mfx = x;
        __asm__ volatile("dmb" ::: "memory");
        x->magic = MFX_MAGIC;
    }
    if (x->magic != MFX_MAGIC)
        return;
    float bpm = fw_tempo((char *)app + APP_CTRL);
    if (bpm >= 10.0f) /* (0: no external clock arriving; the last tempo, as stock's sequencer) */
        x->beat = (u32)(2646000.0f / bpm); /* 44100 x 60 / bpm */
}

#endif /* MFX_CORE */

#if MFX_DRAW
/* the piano roll in x0..x1, y0..y1: what is held (the arp's notes, else C E G), faint; on top what the effect makes of
 * it, 16 steps */
static void roll(const struct mfx *x, u32 ch, u32 c, u32 fx, int x0, int y0, int x1, int y1)
{
    static const u8 demo[3] = {0, 4, 7};
    const struct arp *a = arp_of(x, ch);
    u32 n = a ? *(const volatile u8 *)&a->n : 0; /* (once: the interrupt can let the last note go meanwhile) */
    if (!n)
        a = 0, n = 3;
    u32 on = c >> fx & 1, lo = a && !fx ? a->note[0] : 60, cw = (u32)(x1 - x0 - 4) / 16;
    int sc = fx ? 1 : (int)fld(c, ARP_OCT) + 1; /* (the held notes on the steps' scale, both kept in the box) */
#define ROLL_Y(nt) ({ int y_ = y1 - 8 - (int)((nt) - lo) * 3 / sc; y_ < y0 + 4 ? y0 + 4 : y_ > y1 - 4 ? y1 - 4 : y_; })
    for (u32 i = 0; i < n && !fx; i++) {
        int y = ROLL_Y(a ? a->note[i] : 60 + demo[i]);
        ui_rect(UI_GRID, x0 + 2, y, x1 - 2, y + 2, 1);
    }
    for (u32 k = 0; k < 16; k++) {
        u32 note, ht = 4;
        if (fx) { /* one note and its repeats, each softer */
            u32 t = fld(c, ECHO_TIME) + 1, r = k / t;
            if (k % t || r > fld(c, ECHO_COUNT) + 1)
                continue;
            note = (u32)(60 + (s32)r * ((s32)fld(c, ECHO_PITCH) - 12));
            ht = r ? 3 + 7 * (10 - fld(c, ECHO_FADE)) / 10 : 10;
        } else {
            u32 tot = n * (fld(c, ARP_OCT) + 1), i = arp_at(fld(c, ARP_MODE), k, tot, k * 7 + 3);
            note = (a ? a->note[i % n] : 60 + demo[i % n]) + 12 * (i / n);
        }
        int y = ROLL_Y(note);
        ui_rect(on ? ACC : UI_DIM, x0 + 2 + (int)(k * cw), y - (int)ht / 2, x0 + (int)((k + 1) * cw) - 1, y + 2, 1);
    }
#undef ROLL_Y
}

static const char *const lab[8] = {"MODE", "RATE", "OCT", "GATE", "COUNT", "TIME", "FADE", "PITCH"};
static const char *const mode[4] = {"Up", "Down", "Up/Dn", "Rnd"};
static const char *const rate[6] = {"1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4"};

/* setting f's value text (its unit apart) */
static const char *val_of(u32 c, u32 f, char *q)
{
    u32 v = fld(c, f);
    if (f == 0)
        return mode[v];
    if (f == 1)
        return rate[v];
    char *p = q;
    if (f == 7)
        *p++ = v < 12 ? '-' : '+', v = v < 12 ? 12 - v : v - 12;
    p = cfw_put_uint(p, f == 3 ? (v + 1) * 10 : f == 6 ? v * 10 : f == 7 ? v : v + 1);
    *(f == ECHO_TIME ? cfw_put_str(p, "/16") : p) = 0;
    return q;
}

int cfw_mfx_draw(u32 ch)
{
    struct mfx *x = mx();
    if (!x)
        return 0;
    u32 c = cfg(ch);
    char b[4][17]; /* (the longest: the ARP card's "Up-Down 1/16T x4") */
    if (!x->ed) { /* the Shift layer: a card per effect */
        for (u32 k = 0; k < 2; k++) {
            const int x0 = UI_LKEY_W + 3, x1 = 316, y = k ? 122 : 28, h = 90;
            u32 on = c >> k & 1;
            char *p = b[0];
            ui_rect(UI_CARD, x0, y, x1, y + h, 4);
            ui_text(x0 + 8, y + 6, UI_S, UI_SUB, 0, k ? "ECHO" : "ARP");
            if (!on)
                p = cfw_put_str(p, "Off");
            else if (!k) /* Up 1/16 x2 */
                p = cfw_put_str(cfw_put_str(cfw_put_str(cfw_put_str(p, mode[fld(c, ARP_MODE)]), " "), rate[fld(c, ARP_RATE)]), " x"),
                p = cfw_put_uint(p, fld(c, ARP_OCT) + 1);
            else /* 4 x 3/16 */
                p = cfw_put_str(cfw_put_uint(p, fld(c, ECHO_COUNT) + 1), " x "), p = cfw_put_uint(p, fld(c, ECHO_TIME) + 1),
                p = cfw_put_str(p, "/16");
            *p = 0;
            int rx = x1 - 14 - ui_text_w(UI_L, b[0]); /* the roll ends before the summary ("Up/Dn 1/16T x4": 150 px) */
            roll(x, ch, c, k, x0 + 4, y + 22, rx < x0 + 180 ? rx : x0 + 180, y + h - 2);
            ui_text(x1 - 8, y + h - (int)ui_font_h(UI_L) - 6, UI_L, on ? UI_TEXT : UI_DIM, OPT_RIGHTX, b[0]);
        }
        ui_leftkeys("ARP", "ECHO", 2, ACC);
        return 1;
    }
    u32 fx = x->ed - 1u, on = c >> fx & 1;
    const char *nm = fx ? "ECHO" : "ARP", *val[4], *unit[4];
    *cfw_put_uint(cfw_put_str(b[0], ch & 0x20 ? "Synth " : "Channel "), (ch & 15) + 1u) = 0;
    ui_text(RX0, 26, UI_M, UI_TEXT, 0, nm);
    ui_text(RX0 + ui_text_w(UI_M, nm) + 8, 29, UI_S, UI_SUB, 0, b[0]);
    if (!x->sel) /* the ON row */
        ui_rect(ui_shade(ACC, 200), RX1 - 40, 24, RX1 + 2, 45, 4);
    const char *os = on ? "ON" : "OFF"; /* centred in the row's frame (ui_chip: the text + 12) */
    ui_chip(RX1 - 19 - (ui_text_w(UI_S, os) + 12) / 2, 27, UI_S, on ? 0 : UI_SUB, on ? ACC : UI_CELL, os);
    ui_rect(UI_CARD, RX0, RY0, RX1, RY1, 4);
    roll(x, ch, c, fx, RX0, RY0, RX1, RY1);
    for (u32 i = 0; i < 4; i++) {
        u32 f = fx * 4 + i;
        val[i] = val_of(c, f, b[i]);
        unit[i] = f == 3 || f == 6 ? "%" : "";
    }
    cfw_v3_boxes(lab + fx * 4, val, unit, x->sel ? (s32)(x->sel - 1u) | (x->edit ? V3_EDIT : 0) : -1, ACC, 4);
    ui_leftkeys("ARP", "ECHO", fx, ACC);
    return 1;
}
#endif /* MFX_DRAW */
