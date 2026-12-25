/* FreePlay's resident layer: where stock code enters FreePlay. It is resident on every board (the image, or the freed
 * flash on the Play+), so it runs even when the appended block (the ext region) is missing or
 * damaged: each entry calls code there only once the block is checked (cfw_ext_ok(); cfw_live() in the audio
 * interrupt) and otherwise does just what stock does.
 *   - this boot's FreePlay state: cfw_ram_check, cfw_state_new
 *   - the audio interrupt: the voice layer (mod.c), MIDI FX (midifx.c), USB Audio (usbaudio.c, usbdev.c, usbk66.c)
 *   - the sequencer: a playing trig's Note (scale.c), Chance (chance.c) and Patch (patchsw.c); Fill (fill.c)
 *   - the main loop (app vtable slot 1): the panels' upkeep, the backlight
 *   - input: the listener's vtable wrapped, each event offered to FreePlay's screens before stock
 *   - the pads' LEDs: folder, track and LFO colours; each frame sent once
 *   - Save Project's folder (a new project's: always under /Projects) */
#include "slice.h"
#include "ui.h"

extern void fw_app_update(void *app);
extern void fw_in_pad(void *l, u32 a, u32 b, u32 c);
extern void fw_in_button(void *l, u32 a, u32 b, u32 c);
extern void fw_in_knob(void *l, u32 a, u32 b, u32 c);
extern void fw_in_track(void *l, u32 a, u32 b, u32 c);
extern void fw_in_encoder(void *l, u32 a, u32 b, u32 c);

/* Before any CFW state is used in this boot: zero cfw_ram if it is from another boot or another
 * CFW build (see slice.h). Called at power-on (sliceview.c cfw_boot_display: always zeroed then), from the main-loop
 * hook and every input hook: all CFW code (menus, editors, playback) runs after one of them. */
void cfw_ram_check(void)
{
    u32 now = fw_millis;
    if (cfw_ram.layout != CFW_RAM_LAYOUT || (s32)(now - cfw_ram.alive_ms) < 0) { /* (signed: the ms counter's wrap after
                                                                              * 49.7 days is not a reboot) */
        cfw_zero(&cfw_ram, sizeof cfw_ram);
        cfw_ram.layout = CFW_RAM_LAYOUT;
        cfw_view_state(); /* the view set up at once (no slot yet) */
    }
    cfw_ram.alive_ms = now;
}

void *cfw_state_make(void *slot, u32 size, u32 magic)
{
    u32 *p = cfw_state_new(size);
    if (p) {
        cfw_zero(p, size);
        *p = magic;
        *(void **)slot = p;
    }
    return p;
}

void *cfw_state_get(void *slot, u32 size, u32 magic, int alloc)
{
    u32 *p = slot ? *(u32 **)slot : 0;
    if (p && *p == magic)
        return p;
    return alloc && slot ? cfw_state_make(slot, size, magic) : 0;
}

#ifdef CFW_POOL_ARENA
/* The states FreePlay keeps for a boot (pages, home, chrome, LFOs, MIDI FX, USB Audio ...): the top CFW_POOL_ARENA
 * bytes of the sample pool in SDRAM, taken once a boot by lowering the pool's capacity (stock reads it there; a project
 * load only resets the used end). Not stock's DTCM heap (a few KB left) and not OCRAM2 (no data there: the user's Play+
 * 2026-11-29, Play 2026-12-13). Its header at the pool's lowered end: {used, magic, the pool's data start, streaming's
 * bytes above the arena} (the Play+: patchsw.c's patch heap may sit between the end
 * and the arena, its header at the end linking up). A pool already fuller than that: stock's heap stands in.
 * Bump allocation, 8-byte aligned. */
extern char fw_app_obj[];
static u32 *arena(void) /* its header, the arena taken now if not yet this boot (0: no pool, or no room) */
{
    void *pool = cfw_app_pool(fw_app_obj);
    if (!pool)
        return 0;
    u32 st = U32(pool, POOL_DATA), end = st + U32(pool, POOL_CAP) * 2, *a = (u32 *)end;
    if (end & 7 || end - 0x80000000u > 0x10000000u)
        return 0;
#ifdef PATCH_STEP
    if (a[1] == PH_MAGIC && a[2] == st) /* the patch heap's header: the arena above it, never taken again */
        return !(a[0] & 7) && a[0] < 0x01000000u && (a = (u32 *)(end + a[0]))[1] == ARENA_MAGIC && a[2] == st ? a : 0;
#endif
    if (end - 0x80000000u <= 0x10000000u - CFW_POOL_ARENA && a[1] == ARENA_MAGIC && a[2] == st)
        return a;
    u32 top = end;
    u32 base = (top - CFW_POOL_ARENA - CFW_STREAM_RESERVE) & ~31u; /* (a fresh pool has its full capacity); streaming's
                                                                     * block above it */
    if (base <= st || base < U32(pool, POOL_USED) || (base - st) & 1)
        return 0;
    U32(pool, POOL_CAP) = (base - st) / 2;
    a = (u32 *)base;
    a[0] = 16, a[2] = st, a[3] = top - base - CFW_POOL_ARENA;
    __asm__ volatile("dmb" ::: "memory");
    a[1] = ARENA_MAGIC;
    return a;
}

void *cfw_state_new(u32 size)
{
    u32 n = (size + 7) & ~7u, *a = arena();
    if (!size)
        return a && a[3] >= CFW_STREAM_RESERVE ? (char *)a + CFW_POOL_ARENA : 0; /* (0: streaming's block, stream.c) */
    if (!a || a[0] + n > CFW_POOL_ARENA)
        return fw_operator_new(size);
    void *p = (char *)a + a[0];
    a[0] += n;
    return p;
}
#endif

/* The voice layer's hooks (mod.c, past the image end). They run in the audio interrupt, also while the
 * firmware boots, before the main loop has checked cfw_ram: only a checked block of this boot counts. */
extern void fw_reader_gain(void *reader);
extern s32 fw_tgt_get(void *target);
void cfw_reader_gain(void *reader)
{
    fw_reader_gain(reader);
    if (cfw_live()) {
        cfw_mod_block(reader);
        if (reader == cfw_ram.st_mute) /* a streamed block with no frames to play (stream.c): it fades to silence */
            U32(reader, RD_GAIN) = 0;
    }
}

/* SD streaming's hooks (stream.c, past the image end: ext_st_*): with the block missing, the stock callee each replaced */
extern int fw_pool_insert(void *pool, u32 slot, const char *path, u32 a4, void *progress);
extern void fw_pool_delete(void *pool, u32 slot);
extern int fw_wav_hdr(void *fsc, const char *path, u32 *frames, u32 *chans);
extern int fw_wav_load(void *fsc, const char *path, s16 *dest, u32 cap, u32 *rate, u32 *frames, u32 *chans, void *prog);
extern int fw_wav_write(void *fsc, const char *path, void *vec, u32 rate, u32 frames, void *prog);
extern void fw_preview_pool(void *eng, u32 slot);
extern void fw_reader_update(void *rd);
extern int ext_st_insert(void *pool, u32 slot, const char *path, u32 a4, void *progress);
extern void ext_st_delete(void *pool, u32 slot);
extern int ext_st_hdr(void *fsc, const char *path, u32 *frames, u32 *chans);
extern int ext_st_load(void *fsc, const char *path, s16 *dest, u32 cap, u32 *rate, u32 *frames, u32 *chans, void *prog);
extern int ext_st_wswrite(void *fsc, const char *path, void *vec, u32 rate, u32 frames, void *prog);
extern void ext_st_preview(void *eng, u32 slot);
extern void ext_st_update(void *rd);
int cfw_st_insert(void *pool, u32 slot, const char *path, u32 a4, void *progress)
{
    int ext = cfw_ext_ok();
#ifdef PATCH_STEP
    if (ext)
        cfw_psw_room(); /* (samples first: the patches nothing uses give their room back) */
#endif
    return (ext ? ext_st_insert : fw_pool_insert)(pool, slot, path, a4, progress);
}
void cfw_st_delete(void *pool, u32 slot) { (cfw_ext_ok() ? ext_st_delete : fw_pool_delete)(pool, slot); }
int cfw_st_hdr(void *fsc, const char *path, u32 *frames, u32 *chans)
{
    return (cfw_ext_ok() ? ext_st_hdr : fw_wav_hdr)(fsc, path, frames, chans);
}
int cfw_st_load(void *fsc, const char *path, s16 *dest, u32 cap, u32 *rate, u32 *frames, u32 *chans, void *prog)
{
    return (cfw_ext_ok() ? ext_st_load : fw_wav_load)(fsc, path, dest, cap, rate, frames, chans, prog);
}
int cfw_st_wswrite(void *fsc, const char *path, void *vec, u32 rate, u32 frames, void *prog)
{
    return (cfw_ext_ok() ? ext_st_wswrite : fw_wav_write)(fsc, path, vec, rate, frames, prog);
}
void cfw_st_preview(void *eng, u32 slot) { (cfw_ext_ok() ? ext_st_preview : fw_preview_pool)(eng, slot); }
void cfw_st_update(void *rd) { (cfw_live() ? ext_st_update : fw_reader_update)(rd); } /* (the audio interrupt) */

/* MIDI FX (midifx.c): a note on a channel with an effect goes to the effect, everything else to stock. Each MIDI output's
 * message handler (Jack, USB: flash vtables, slot 0; the message {type 4 on / 5 off, ch @4, note @6, vel @7}). (Not the
 * Play+'s "MIDI device": that is its synths' input, which MIDI tracks' trigs never pass.) */
extern u32 fw_midi_jack(void *out, const u32 *msg);
extern u32 fw_midi_usb(void *out, const u32 *msg);
u32 cfw_midi_jack(void *out, const u32 *msg) { return cfw_live() && cfw_mfx_msg(out, msg, fw_midi_jack, 0) ? 0 : fw_midi_jack(out, msg); }
u32 cfw_midi_usb(void *out, const u32 *msg) { return cfw_live() && cfw_mfx_msg(out, msg, fw_midi_usb, 0) ? 0 : fw_midi_usb(out, msg); }
#ifdef SYNTH_MFX
/* the Play+'s synths' input (object 0x20042390, `.data` vtable 0x200022c4 slot 3: live notes; the secondary's slot 0 via
 * this - 8: the sequencer's synth-track notes; hardware 2026-12-04: MIDI FX on synth tracks too) */
extern u32 fw_synth_in(void *dev, const u32 *msg);
u32 cfw_synth_in(void *dev, const u32 *msg) { return cfw_live() && cfw_mfx_msg(dev, msg, fw_synth_in, 1) ? 0 : fw_synth_in(dev, msg); }
u32 cfw_synth_in8(void *dev8, const u32 *msg) { return cfw_synth_in((char *)dev8 - 8, msg); }
#endif

/* Scale per track (scale.c): stock's scale helpers called with the current track's scale, the sequencer's Note reads
 * forced into the playing track's (with Scale Filter on); resident stubs, scale.c only once the ext block is there */
extern u32 fw_param_get(void *step, u32 i, void *trk, void *data);
extern int fw_sc_in(const u32 *sc, u32 note);
extern int fw_sc_top(const u32 *sc);
extern int fw_sc_chk(const u32 *sc, u32 a, u32 b);
/* the sequencer's reads of a playing trig's Note (forced into its track's scale) and Chance (an Always trig with
 * conditions 2 / 3, lock-only or not, read as CX_MARK so it is decided, chance.c) */
u32 cfw_seq_param(void *step, u32 i, void *trk, void *data)
{
    u32 v = fw_param_get(step, i, trk, data);
    if (!cfw_live()) /* (the audio interrupt) */
        return v;
    if (i == SP_CHANCE)
        return !(v & 0xff) && cfw_chance_tl(step) ? CX_MARK : v;
    if (i == SP_ACTION) /* (read after the decision: pair 1's action only when pair 1 passed; chance.c) */
        return cfw_chance_act(step, v);
#ifdef PATCH_STEP
    if (i == SP_NOTE) /* a synth trig: its patch before its note (patchsw.c) */
        cfw_psw_note(step);
#endif
    return i == SP_NOTE ? cfw_scale_play(trk, v) : v;
}
/* stock's Chance decision for a playing trig (pair 1; CX_MARK: Always), then its pairs 2 and 3, each on its own
 * (chance.c) */
extern u32 fw_chance(void *st, u32 c, void *data);
u32 cfw_chance_dec(void *st, u32 c, void *data)
{
    u32 r = c == CX_MARK ? 1 : fw_chance(st, c, data) & 0xff;
    return cfw_live() ? cfw_chance_more(st, data, r) : r;
}
/* the randomizer modulator's two slots (stock's Rnd actions: a playing trig's parameters as read): each passing pair's
 * action (chance.c), stock's alone without the appended block (the audio interrupt: cfw_live) */
/* Randomize's live amount with a FreePlay type (rnd.c): its values here, stock's preview (by its own type) off; an action
 * it would set is the step's for the call. val: slot 0, else slot 1 (the preview touches parameter idx) */
static s32 rnd_own(void *mod, void *st, u32 idx, s32 v, u32 passed, int val)
{
    u8 *b = st, ka = b[STEP_ACT], km = b[STEP_MASK + 2];
    u32 amt = U32(mod, RND_AMOUNT);
    s32 on = cfw_rnd_live(mod, st, idx, val ? &v : 0), act = cfw_rnd_act(mod, st);
    if (act >= 0)
        b[STEP_ACT] = (u8)act, b[STEP_MASK + 2] = km | 8;
    U32(mod, RND_AMOUNT) = 0;
    v = val ? cfw_chance_rmod(mod, st, idx, v, passed) : (s32)cfw_chance_raff(mod, st, idx) | on;
    U32(mod, RND_AMOUNT) = amt;
    b[STEP_ACT] = ka, b[STEP_MASK + 2] = km;
    return v;
}
s32 cfw_rnd_mod(void *mod, void *st, u32 idx, s32 v, u32 passed)
{
    return !cfw_live() ? fw_rnd_mod(mod, st, idx, v, passed) : cfw_rnd_own(mod) ? rnd_own(mod, st, idx, v, passed, 1)
           : cfw_chance_rmod(mod, st, idx, v, passed);
}
u32 cfw_rnd_aff(void *mod, void *st, u32 idx)
{
    return !cfw_live() ? fw_rnd_aff(mod, st, idx) : cfw_rnd_own(mod) ? (u32)rnd_own(mod, st, idx, 0, 0, 0)
           : cfw_chance_raff(mod, st, idx);
}
/* the step mode's parameter edit (knobs, the encoder: stock's handler 0x600ce308 -> mode vt+0x1c): after stock wrote
 * the new value, the sounding voices take it (mod.c; user, 2026-12-02: live performance parameters) */
extern u32 fw_mode_param(void *mode, s32 p, s32 d);
extern char fw_app_obj[];
u32 cfw_mode_param(void *mode, s32 p, s32 d)
{
    u32 r = fw_mode_param(mode, p, d);
    if (cfw_ext_ok() && p >= 0)
        cfw_mod_knob(fw_app_obj, (u32)p);
    return r;
}

/* stock's step clipboard (copy, cut, paste, move, shift) keeps params 0..20 only: a trig's chance pairs 2 / 3 and
 * lock-only (inside the step: layout.h STEP_CX2, mask bits 21..30) ride along in the entry's spare bits, its mask bits
 * 21..31 and its on byte's bits 1..7; stock reads mask bits 0..20 and the on byte's bit 0 only
 * (RE 2026-12-02: Play+ FUN_600dfca0 / FUN_600dfd58, the same on the RT and K66). A pasted empty step: none */
extern void fw_clip_store(void *a, void *step, u8 *entry, void *d);
extern void fw_clip_load(void *sel, u8 *entry, void *step);
#define CLIP_ON 0x2a
#define CLIP_MASK 0x2c
void cfw_clip_store(void *a, void *step, u8 *entry, void *d)
{
    fw_clip_store(a, step, entry, d);
    if (cfw_ext_ok() && cfw_step_ok(step)) { /* the raw bits (2026-12-05): mask 21..30 as they are, the byte's bit 7 at 31,
                                              * its bits 0..6 over the on byte's bits 1..7 */
        const u8 *b = step;
        u32 m = (u32)b[STEP_MASK + 2] << 16 | (u32)b[STEP_MASK + 3] << 24;
        U32(entry, CLIP_MASK) |= (m & MASK_CXALL) | (u32)(b[STEP_CX2] >> 7) << 31;
        entry[CLIP_ON] |= (u8)(b[STEP_CX2] << 1);
    }
}
void cfw_clip_load(void *sel, u8 *entry, void *step)
{
    fw_clip_load(sel, entry, step);
    if (cfw_ext_ok() && cfw_step_ok(step)) {
        u8 *b = step;
        u32 e = U32(entry, CLIP_MASK);
        cfw_edit_lock();
        b[STEP_CX2] = (u8)(entry[CLIP_ON] >> 1 | (e >> 31) << 7);
        b[STEP_MASK + 2] = (u8)((b[STEP_MASK + 2] & 0x1f) | (e >> 16 & 0xe0));
        b[STEP_MASK + 3] = (u8)((b[STEP_MASK + 3] & 0x80) | (e >> 24 & 0x7f));
        cfw_edit_unlock();
    }
}

/* the second Fill press: a scale fill (fill.c) in place of stock's generator; its undo / dirty / pads are stock's */
extern void fw_fill_apply(void *fill, void *pv);
void cfw_fill_apply(void *fill, void *pv)
{
    u32 v, e = cfw_ext_ok() ? cfw_pages_fillx(&v) : 0;
    int r = e ? cfw_fillx_run(fill, e, v) : 0;
    if (!r)
        fw_fill_apply(fill, pv);
    else if (r == 2)
        cfw_toast("Harmonize: synth / MIDI tracks");
}
extern u32 fw_note_filter(void *a, void *step, u32 i, u32 v);
u32 cfw_note_filter(void *a, void *step, u32 i, u32 v) { return cfw_live() ? cfw_scale_filter(step, i, v) : fw_note_filter(a, step, i, v); }
int cfw_sc_in_e(u32 *sc, u32 n) { if (cfw_ext_ok()) cfw_scale_cur(sc); return fw_sc_in(sc, n); }
int cfw_sc_top_e(u32 *sc) { if (cfw_ext_ok()) cfw_scale_cur(sc); return fw_sc_top(sc); }
int cfw_sc_chk_e(u32 *sc, u32 a, u32 b) { if (cfw_ext_ok()) cfw_scale_cur(sc); return fw_sc_chk(sc, a, b); }

/* the audio callback's first call (the profiler's start; Play+ FUN_600ad378, RT 0x60024600) -> then, once a block:
 * the computer's block for USB Audio (fetched before the render so the reverb / delay sends have it) and MIDI FX's
 * clock (its notes, from the same interrupt the sequencer plays from) */
extern void fw_audio_enter(void *o);
#ifdef USB_IN_REBASE
extern void fw_usb_push(const s16 *stems, u32 n, u32 ch);
extern const s16 fw_usb_stems[];
extern void *volatile fw_audio_obj;
extern volatile u8 fw_usb_in_on, fw_usb_in_sync;
extern volatile s32 fw_usb_in_balance;
#endif
void cfw_audio_pre(void *o)
{
    fw_audio_enter(o);
#ifdef USB_IN_REBASE
    /* The Play+'s stream to the computer: stock queues each block right after its render, and its IN side sends 6 frames
     * a microframe from that moment until it has sent everything queued, then 5 (5.51 is the rate). A render that runs
     * long (busy patterns, note starts) queued late and the computer's input fell up to 50 frames behind for a moment;
     * the computer then played a few frames of a quarter second before (hardware, 2026-12-19). Queued here instead, at
     * the block's start (the interrupt's own timing, +-20 us), with the last render's stems: one block later, never late.
     * Stock's call after the render is gone (target.json). While the stream syncs, its balance (sent - queued) is
     * zeroed after the queueing: every stream settles where stock's measured one did (264 frames after it). */
    if (fw_audio_obj) {
        fw_usb_push(fw_usb_stems, AUDIO_BLOCK, USB_CH);
        if (fw_usb_in_on && !fw_usb_in_sync)
            fw_usb_in_balance = 0;
    }
#endif
    MEAS(cfw_meas_audio(0));
    if (cfw_live()) {
        cfw_usb_fetch();
        cfw_mfx_tick();
#ifdef CFW_SELFTEST
        cfw_stest_audio(); /* the self test's hang check (the Play+: in the appended block) */
#endif
    }
}

/* USB Audio (usbaudio.c): stock's copy of the computer's block over the Play's sound after the render -> mixed at
 * THROUGH instead (stock's replace while the ext block isn't there); the mixer's FX node call (0x6010f7b4,
 * `str r3, [sp]` dropped: n is always 128) -> its send block with the computer's share */
extern void fw_usb_in_mix(s16 *l, s16 *r, u32 n);
void cfw_usb_post(s16 *l, s16 *r, u32 n)
{
    MEAS(cfw_meas_audio(1)); /* (the Play+: right after the render) */
    if (!cfw_live() || !cfw_usb_mix(l, r, n))
        fw_usb_in_mix(l, r, n);
}
u32 cfw_fx_send(void *node, const s16 *in, s16 *ol, s16 *or_)
{
    int live = cfw_live();
    if (live)
        in = cfw_usb_fx_in(node, in);
    u32 r = VFN(node, 0, u32, const s16 *, s16 *, s16 *, u32)(node, in, ol, or_, 128);
#ifdef USB_AUDIO_DEV
    if (live)
        cfw_usbd_fx(ol, or_); /* its output: an FX stem */
#endif
    return r;
}
#ifdef USB_AUDIO_DEV
/* The Play's USB audio device (usbdev.c, past the image end): reached only through a checked block.
 * The USB stack's class init (`bl` at 0x6003d912): the two audio classes registered first when it is switched on */
extern u32 fw_usbd_class_init(u32 ctrl, void *list, u8 *comp);
u32 cfw_usbd_class_init(u32 ctrl, void *list, u8 *comp);
u32 cfw_usb_class_init(u32 ctrl, void *list, u8 *comp)
{
    return cfw_ext_ok() ? cfw_usbd_class_init(ctrl, list, comp) : fw_usbd_class_init(ctrl, list, comp);
}
/* the audio callback (0x600245f8) keeps L / R in r4 / r5, then reuses r4 for the render's call: the profiler start
 * (`bl` at 0x60024600) notes L, the profiler end (`bl` at 0x60024618, after the render) has R in r5 still ->
 * the device's stems and the computer's block, then the profiler */
#define ASM_STR(x) #x
#define ASM_X(x) ASM_STR(x)
__attribute__((naked)) void cfw_audio_pre_rt(void *o)
{
    __asm__ volatile("movw r1, #:lower16:" ASM_X(USBD_LPTR) "\n movt r1, #:upper16:" ASM_X(USBD_LPTR) "\n"
                     " str r4, [r1]\n b cfw_audio_pre");
}
extern void fw_audio_leave(void *o);
void cfw_usbd_post(s16 *l, s16 *r);
void cfw_usb_after(s16 *r)
{
    MEAS(cfw_meas_audio(1)); /* (the Play RT: right after the render) */
    s16 *l = *(s16 *volatile *)USBD_LPTR;
    if (cfw_live() && l)
        cfw_usbd_post(l, r);
}
/* the mixer's per-input receive (`bl` at 0x60072ae2; inputs 0..7 the tracks): the block also to the track's stem */
extern void *fw_mix_recv(void *mixer, u32 in);
void *cfw_mix_recv(void *mixer, u32 in)
{
    void *b = fw_mix_recv(mixer, in);
    if (b && cfw_live())
        cfw_usbd_track(in, b);
    return b;
}
__attribute__((naked)) void cfw_audio_post(void *o)
{
    __asm__ volatile("push {r0, lr}\n mov r0, r5\n bl cfw_usb_after\n pop {r0, lr}\n b fw_audio_leave");
}
#endif
#ifdef USB_AUDIO_K66
/* the K66's render callback (0xba18) ends in a tail call of the profiler end (`b.w` at 0xba3c) -> first the Play's
 * output to the computer and the computer's block (usbk66.c); L / R are stock's fixed blocks (I2S IRQ 0x232c) */
extern void fw_audio_leave(void *o);
extern s16 fw_audio_l[], fw_audio_r[];
void cfw_usbk_post(s16 *l, s16 *r);
void cfw_audio_post_k66(void *o)
{
    if (cfw_live())
        cfw_usbk_post((s16 *)USBK_L, (s16 *)USBK_R);
    fw_audio_leave(o);
}
#endif

s32 cfw_tgt_note(void *target)
{
    s32 v = fw_tgt_get(target);
    return cfw_live() ? cfw_mod_note(target, v) : v;
}

/* Save Project of a new project (its name, the overwrite question, the save) takes its folder from the Open Project
 * list (getter Play+ 0x60105f5c, RT 0x6006aa68, K66 0x44dcc: list + 0x20, the folder shown; + 0x1c its top,
 * "/Projects"). The list's "/.." row leaves /Projects and stock then saved the project at the card's root (D-R1):
 * the getter's tail call comes here, the folder shown while it is /Projects or inside it, otherwise /Projects. */
const char *cfw_proj_dir(const char *list)
{
    const char *top = *(const char *const *)(list + 0x1c), *cur = list + 0x20;
    u32 i = 0;
    while (top[i] && top[i] == cur[i])
        i++;
    return !top[i] && (!cur[i] || cur[i] == '/') ? cur : top;
}

/* ---- backlight (its settings: settings.c) ------------------------------------------------------------------------------ */
#define DUTY_FULL 128
#define DUTY_DIM 6        /* a glow: still readable up close */
#define FADE_UP_MS 150    /* full range */
#define FADE_DOWN_MS 1200
static const u32 dim_ms[4] = {0, 30000, 120000, 600000}; /* Screen Dim's choices (settings.c) */
static void *disp_of(void *app)
{
    void *ui = PTR((char *)app + APP_LISTENER, LISTENER_UI);
    void *scr = ui ? PTR(ui, UI_MENU_SCREEN) : 0;
    return scr ? PTR(scr, SCR_DISP) : 0;
}

/* the sequencer is running (stock's play state) */
int cfw_seq_playing(void *app)
{
    void *seq = PTR(app, APP_SEQ_PTR);
    return cfw_ptr_ok(seq) && cfw_ptr_ok(*(void **)seq) && (VFN(seq, SEQ_VT_PLAYING, u8)(seq) & 1);
}

/* The backlight is the EVE's PWM (REG_PWM_DUTY 0..128). The firmware's display manager applies a wanted duty
 * (DISP_PWM_WANT, with the flag DISP_PWM_DIRTY) on its next pass, and nothing else in the stock firmware changes it after
 * boot, so FreePlay only moves that wanted value: towards the brightness, down to a glow when no pad, button, knob or
 * encoder was touched for the Screen Dim time (activity() below notes the input), back up on any input.
 * The idle clock does not run while a pattern plays (looked at once a second): no dimming then, no screensaver
 * (chrome.c reads the same clock).
 * Called on every main-loop pass: keep that pass lean (more there made the Play RT's USB stream from the computer drop a
 * packet, vdev_usbhw 2026-12-02). */
static void backlight_tick(void *app)
{
    void *disp = disp_of(app);
    if (!disp)
        return;
    struct cfw_screen *sc = cfw_settings();
    u32 now = fw_millis, dt = now - sc->last_step, sec = (now ^ sc->last_step) >> 10; /* (a new second: ~1024 ms) */
    sc->last_step = now;
    if (sec && cfw_seq_playing(app))
        sc->last_input = now;
    u32 target = (sc->bri < BRI_STEPS ? sc->bri + 1 : BRI_STEPS) * DUTY_FULL / BRI_STEPS;
    sc->dimmed = sc->dim && now - sc->last_input >= dim_ms[sc->dim & 3];
    if (sc->dimmed && target > DUTY_DIM)
        target = DUTY_DIM;
    u32 cur = U32(disp, DISP_PWM_WANT);
    if (cur > DUTY_FULL)
        cur = DUTY_FULL;
    if (cur == target)
        return;
    u32 step = (dt * DUTY_FULL) / (target > cur ? FADE_UP_MS : FADE_DOWN_MS);
    if (step < 1)
        step = 1;
    if (target > cur)
        cur = target - cur > step ? cur + step : target;
    else
        cur = cur - target > step ? cur - step : target;
    U32(disp, DISP_PWM_WANT) = cur;
    U32(disp, DISP_PWM_DIRTY) = 1;
}

/* ---- the main loop ------------------------------------------------------------------------- */
/* Delete Unused Samples done (menu.c asked first): what went, as a toast */
static void del_report(void *app)
{
    struct cfw_state *r = &cfw_ram;
    u32 b = 0, n = cfw_pool_stats(cfw_app_pool(app), &b), d = r->du_n > n ? r->du_n - n : 0;
    char m[48], *p = m;
    r->du_go = 0;
    if (!d) {
        p = cfw_put_str(p, "No unused samples");
    } else {
        p = cfw_put_mb(cfw_put_str(p, "Freed "), (r->du_bytes > b ? r->du_bytes - b : 0) >> 10);
        p = cfw_put_str(cfw_put_uint(cfw_put_str(p, " MB ("), d), d == 1 ? " sample)" : " samples)");
    }
    *p = 0;
    cfw_toast(m);
}

/* app vtable slot 1: called once per main-loop pass */
void cfw_app_update(void *app)
{
    cfw_ram_check();
    if (!cfw_ram.view.booted) { /* this boot's first pass: stock leaves SM_VIEW_SKIP as RAM held it, and junk there ate
                                 * the first View press after power-on (stock too; hardware self test 2026-12-13) */
        void *sm = PTR((char *)app + APP_CTRL, CTRL_STEP_MODE);
        if (cfw_ptr_ok(sm))
            U8(sm, SM_VIEW_SKIP) = 0, cfw_ram.view.booted = 1;
    }
#ifdef CFW_MEASURE
    u32 t0 = MEAS_CYC();
    fw_app_update(app);
    MEAS(cfw_meas_pass(app, t0, MEAS_CYC()));
#else
    fw_app_update(app);
#endif
    int ok = cfw_ext_ok();
    if (ok) {
        if (cfw_ram.du_go) /* (menu.c / home.c are in the appended block) */
            del_report(app);
        cfw_chrome_tick(app); /* chrome.c: top bar + soft keys */
    }
    backlight_tick(app);
    /* The panels' upkeep at most every few ms: the main loop runs several thousand times a second, and doing it
     * on every pass halved the passes while a knob turned during playback (0.1 testers: "laggy"). Only keeping
     * the stock page's widgets hidden under a panel runs on every pass (no flash of them between). */
    if (!ok) { /* safe start (canvas 50): the extras are missing or damaged, the Play runs as stock and says
                          * so once (ext 3 = said) */
        struct cfw_view *v = cfw_view_state();
        if (v->ext == 2 && fw_millis > 4000 && cfw_toast("FreePlay extras off: reinstall"))
            v->ext = 3;
        return;
    }
    cfw_pages_keep_hidden(app);
    cfw_catch_up();
    cfw_st_tick(); /* every pass: the streaming voices' card reads */
    if (!cfw_tick_due())
        return;
    cfw_mod_tick(app); /* (none of these turns the extras off) */
#ifdef USB_AUDIO_K66
    cfw_usbk_tick(); /* (first: it tells this boot's first pass by usbaudio.c's state not set yet) */
#endif
    cfw_usb_tick();
    cfw_mfx_main(app);
#ifdef PATCH_STEP
    cfw_psw_tick(app);
#endif
    cfw_pages_tick(app);
    cfw_slicer_tick(app); /* (after the pages: the Slicer's pads go back to stock once its view is gone) */
    cfw_about_tick(); /* Settings > Firmware > Version: the animation's frames (firmware.c) */
    cfw_colors_tick(app);
    cfw_browser_tick(app); /* Load Files reopens in the folder of the last Load Wav */
    cfw_debug_tick(app);
}

/* ---- input activity: listener vtable wrappers (arguments pass through untouched) ----------- */
static int activity(u32 kind, u32 a, u32 b)
{
    cfw_ram_check();
    cfw_ram.screen.last_input = fw_millis;
    u32 *kd = &cfw_ram.screen.kt_dropped;
    if (kind == IN_PAD && a < 255 && (*kd & WAKE_PAD) == (a + 1) << 16) { /* the pad that woke the screensaver: eaten up to
                                                                             * its release (stock never saw its press) */
        if (b == IN_RELEASE)
            *kd &= ~WAKE_PAD;
        return 1;
    }
    u32 wk = *kd >> 24 & 63; /* the key or knob that woke it: eaten up to its release (stock never saw its press) */
    if (wk && (kind == IN_KEY || kind == IN_KNOB || kind == IN_TOUCH) && a + 1 == (wk & 31) &&
        (kind == IN_KEY) == !(wk & 32)) {
        if (kind != IN_KNOB && b == IN_RELEASE)
            *kd &= ~WAKE_IN;
        return 1;
    }
    if (*kd & SAVER_ON) { /* the screensaver: this input wakes it (chrome.c) and does nothing else */
        *kd &= ~(SAVER_ON | WAKE_PAD | WAKE_IN);
        if (b == IN_RELEASE && kind != IN_KNOB && kind != IN_ENC)
            return 0; /* but a release goes on: its press (from before the screensaver) was stock's, nothing stuck */
        if (kind == IN_PAD && b == IN_PRESS && a < 255)
            *kd |= (a + 1) << 16;
        else if ((kind == IN_KEY || kind == IN_TOUCH) && b == IN_PRESS && a < 31) /* (a knob: grabbed, its turns too) */
            *kd |= (a + 1 | (kind == IN_TOUCH) << 5) << 24;
        return 1;
    }
    /* the action trail (crash reports): presses, touches, turns */
    static const u8 tr_of[5] = {TR_PAD, TR_KEY, TR_KNOB, TR_TOUCH, TR_ENC}; /* by IN_* */
    if (b == IN_PRESS || kind == IN_KNOB || kind == IN_ENC)
        TRAIL(tr_of[kind], a);
#if defined CFW_DEBUG_DUMP || defined CFW_SELFTEST
    if (cfw_ext_ok() && cfw_debug_input(kind, a, b)) /* Shift + Back held: the dump; a real key while the self-test
                                                      * runs: it stops */
        return 1;
#endif
    return 0;
}

#ifdef PATCH_EDIT
#define PATCH_INPUT(slot, a, b) cfw_patch_input(slot, a, b)
#else
#define PATCH_INPUT(slot, a, b) 0
#endif
/* FreePlay's screens take the input first (ok: cfw_ext_ok()). 1 = taken */
__attribute__((noinline)) static int taken(int ok, u32 slot, u32 a, u32 b)
{
    if (!ok || !(cfw_lfo_input(slot, a, b) || cfw_tcol_input(slot, a, b) || cfw_about_input(slot, a, b) ||
                 cfw_colors_input(slot, a, b) || cfw_usb_input(slot, a, b) || PATCH_INPUT(slot, a, b) ||
                 cfw_pages_input(slot, a, b)))
        return 0;
    /* a step pad held while FreePlay took a knob / the encoder / a key press: the hold was used, its trig stays (stock
     * deletes a held trig on its release unless it was edited) */
    void *mode = PTR(fw_app_obj + APP_CTRL, CTRL_MODE);
    const u32 *pr = (const u32 *)((char *)mode + MODE_PRESSED);
    if ((slot == IN_KNOB || slot == IN_ENC || (slot == IN_KEY && b == IN_PRESS)) && cfw_is_step_grid(mode) && (pr[0] | pr[1] | pr[2] | pr[3]))
        U8(mode, MODE_HELD_EDITED) = 1;
    /* Shift held through a knob / encoder / key FreePlay took: a Shift combo, so Shift's release is no lone tap (to the pad
     * controller that clears the selected tracks; hardware 2026-11-24: Filter TYPE lost the track) */
    struct cfw_view *v = &cfw_ram.view;
    if ((v->shift & 1) && slot != IN_TOUCH && !(slot == IN_KEY && a == BTN_SHIFT))
        v->shift |= 2;
    return 1;
}

void cfw_in_pad(void *l, u32 a, u32 b, u32 c)
{
    if (activity(IN_PAD, a, b) || taken(cfw_ext_ok(), IN_PAD, a, b))
        return;
    fw_in_pad(l, a, b, c);
}
void cfw_in_button(void *l, u32 a, u32 b, u32 c)
{
    struct cfw_view *v = &cfw_ram.view;
    if (activity(IN_KEY, a, b))
        return;
    int ok = cfw_ext_ok();
    if (a == BTN_SHIFT && b == IN_RELEASE && (v->shift & 2)) { /* a FreePlay Shift combo was used in this hold: the screen sees the
                                               * release, the pad controller doesn't (to it a lone Shift tap clears the
                                               * selected tracks; hardware 2026-11-24: Filter TYPE lost the track) */
        void *ui = PTR(l, LISTENER_UI), *scr = cfw_ptr_ok(ui) ? PTR(ui, UI_CUR_SCREEN) : 0;
        v->shift = 0;
        U8(l, LISTENER_SHIFT) = 0;
        if (cfw_ptr_ok(scr))
            VFN(scr, SCR_VT_BUTTON, u32, u32, u32, u32)(scr, BTN_SHIFT, IN_RELEASE, 0);
        /* the side columns: stock drew its Shift view of them (each track's 16-step pages) on the press and redraws
         * them on the release it doesn't see here; so they stayed green (hardware 2026-11-26): drawn again (Shift is up) */
        void *mode = PTR((char *)l - APP_LISTENER + APP_CTRL, CTRL_MODE);
        if (cfw_is_step_grid(mode))
            cfw_refresh_side(mode);
        return;
    }
    if (a == BTN_SHIFT && b <= IN_RELEASE) /* Shift: tracked always (press / release), passed on */
        v->shift = b == IN_PRESS;
    if (taken(ok, IN_KEY, a, b))
        return;
    if (ok && cfw_menu_input(IN_KEY, a, b)) /* Scales: ROOT / FILTER (menu.c) */
        return;
    if (cfw_browser_input(l, a, b)) /* the browser: Back / bottom key = up a folder (sliceview.c) */
        return;
    if (cfw_tap_key((char *)l - APP_LISTENER, a, b)) {
        v->shift |= v->shift & 1 ? 2 : 0; /* (a FreePlay Shift combo: Shift's release no lone tap, the tracks kept) */
        return;
    }
    fw_in_button(l, a, b, c);
}
void cfw_in_knob(void *l, u32 a, u32 b, u32 c)
{
    if (activity(IN_KNOB, a, b))
        return;
    int ok = cfw_ext_ok();
    if (taken(ok, IN_KNOB, a, b))
        return;
    if (ok) /* Filter TYPE LP / HP / Off: the cutoff stays on its side; Bit Depth turned round (pages.c) */
        b = (u32)cfw_pages_filter_clamp((s32)b, a);
    fw_in_knob(l, a, b, c);
}
/* knob touch (a = knob id, b = IN_PRESS touched / IN_RELEASE released / IN_HOLD held) */
void cfw_in_track(void *l, u32 a, u32 b, u32 c)
{
    if (activity(IN_TOUCH, a, b))
        return;
    int ok = cfw_ext_ok();
    if (ok && (cfw_lfo_input(IN_TOUCH, a, b) || cfw_pages_input(IN_TOUCH, a, b))) /* Map held + touch a knob; the synth editor */
        return;
    struct cfw_screen *sc = cfw_settings();
    u32 m = a < NUM_KNOBS ? 1u << a : 0; /* (knob bits only: WAKE_PAD etc. above) */
    if (b == IN_PRESS && !sc->ktouch && ok) /* a touch opens that knob's view (Turn Only: turning does) */
        cfw_pages_knob_touch();
    if (b == IN_PRESS && sc->ktouch && m) {
        sc->kt_dropped |= m;
        return;
    }
    if (m && (sc->kt_dropped & m)) {
        if (b == IN_RELEASE)
            sc->kt_dropped &= ~m;
        return; /* hold / release of a dropped touch */
    }
    fw_in_track(l, a, b, c);
}
void cfw_in_encoder(void *l, u32 a, u32 b, u32 c)
{
    if (activity(IN_ENC, a, b))
        return;
    int ok = cfw_ext_ok();
    if (taken(ok, IN_ENC, a, b) || cfw_browser_enc(l, b)) /* (the browser's Favourites row / list) */
        return;
    if (ok && cfw_menu_input(IN_ENC, a, b)) /* Scales: the encoder turns the scale type (menu.c) */
        return;
    if (cfw_ram.view.shift && ok) { /* Shift + encoder moves further (pages.c) */
        cfw_encoder_shift(l, a, b, c);
        return;
    }
    if (ok)
        b = (u32)cfw_pages_filter_clamp((s32)b, KNOB_ENC);
    fw_in_encoder(l, a, b, c);
}

/* LED object vtable +4: set one pad's colour. A plain trig (the stock trig colour) of a sample in a
 * coloured pool folder gets the folder's colour (colors.c); everything else passes untouched. */
extern void fw_led_set(void *leds, u32 led, const u8 *rgb, const u8 *rgb2, int mode);
extern const u8 fw_led_trig_color[];
void cfw_led_set(void *leds, u32 led, const u8 *rgb, const u8 *rgb2, int mode)
{
    if (cfw_ext_ok()) { /* (colors.c, lfoui.c, debug.c are in the appended block: without it the boot jumped into erased
                         * flash) */
#ifdef CFW_SELFTEST
        const u8 *in = rgb;
#endif
        const u8 *k = rgb == fw_led_trig_color ? cfw_colors_pad(led) : 0;
        if (k)
            rgb = k;
        if ((k = cfw_track_pad(led, rgb))) /* track colours (a folder colour above stays: rgb is no stock constant then) */
            rgb = k;
        if ((k = cfw_slicer_rgb(led)) || (k = cfw_lfo_led(led))) { /* the Slicer's slices (slicer.c); the track being
                                                                     * edited blinks on its select pad */
            rgb = k;
            rgb2 = 0;
            mode = 0;
        }
#ifdef CFW_SELFTEST
        cfw_dbg_led(led, in, rgb);
#endif
    }
    fw_led_set(leds, led, rgb, rgb2, mode);
}

/* Stock's pad-LED state machine (Play+ FUN_600afd74) cleared its "changed" flag, waited 400 us, then sent the frame
 * (~32 ms on the wire): a pad written in the wait went out in that frame and set the flag again, so the same frame was
 * sent twice and the next change waited behind it (vdev 2026-12-13: stock's pad update wrote into the wait 34 times in
 * 3 s, one step in eight). The flag cleared as the frame starts instead: each change is sent once. */
extern void fw_led_send(void *st);
void cfw_led_send(void *st)
{
    ((u8 *)st)[LED_DIRTY] = 0;
    fw_led_send(st);
}

/* the soft keys: their update in step with the display, the fills to the 1/16 px (chrome.c); stock's without the block */
extern void fw_keys_update(void *keys);
extern void fw_key_fill(float p, void *keys, u32 colors, u32 k);
extern int ext_keys_due(void *keys);
extern void ext_key_fill(float p, u32 k);
void cfw_keys_update(void *keys)
{
    if (!cfw_ext_ok() || ext_keys_due(keys))
        fw_keys_update(keys);
}

void cfw_key_fill(float p, void *keys, u32 colors, u32 k)
{
    if (cfw_ext_ok())
        ext_key_fill(p, k);
    fw_key_fill(p, keys, colors, k);
}

