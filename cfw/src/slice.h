/* FreePlay's shared header: the stock layouts (layout.h), FreePlay's RAM state (cfw_ram), the saved settings and
 * every file's shared helpers. */
#ifndef SLICE_H
#define SLICE_H

#include "target.h" /* first: it may set the board's memory ranges (CFW_IS_RAM / CFW_IS_CODE in cfw.h) */
#include "layout.h"
#include "cfw.h"

/* ---- CFW state in scratch RAM (cfw_ram, see symbols.ld) ---------------------------------
 * The scratch RAM is not initialised at boot, so every part carries a magic word. */
#define VIEW_MAGIC 0x56494557u /* "VIEW": the slice-preview fields below are valid */

struct cfw_view {
    u32 magic;
    s32 slot;     /* display slot of the preview widget, -1 = none */
    void *widget; /* the widget object in that slot (ownership check before any use) */
    void *disp;   /* display manager it lives in */
    void *ctx;    /* menu controller (selection, sample pool) */
    u32 cursor;   /* the panel's redraw key (the dialog's file list: cursor, count and the names near it, menu.c) */
    void *pts;    /* struct cfw_pts (sliceview.c), heap, allocated once; 0 = none yet */
    void *cx_st;  /* the chance pairs' decision for this trig (chance.c, the audio interrupt): the step it is for, */
    u8 cx_pass;   /* the pairs that passed (bit k: pair k + 1), */
    u8 cx_a[2];   /* actions 2 / 3 as stock values (0 none) */
    u8 pe_back;   /* Edit patch: Shift + Back's press was ours, so its hold and release are too (patchedit.c) */
    u8 booted;    /* this boot's first main-loop pass done (hooks.c cfw_app_update) */
    u8 spare[3];  /* (free) */
    u8 mode;      /* the dialog card (WMODE_DIALOG): 1 = stock's question screen shows a file list (menu.c) */
    u8 wmode;     /* what the widget was created for: 0 none, WMODE_* below */
    u8 shift;     /* bit 0: Shift (button 10) held; bit 1: a FreePlay Shift combo was used in this hold (hooks.c) */
    u8 ext;       /* cfw_ext_ok() cache: 0 not checked, 1 ok, 2 missing, 3 missing and said (hooks.c) */
};
/* (1, 2: free; the Slice panel and the Start / End panel were) */
#define WMODE_PAGE 3 /* knob-page visuals (pages.c) */
#define WMODE_POOL 4 /* folder colours in the sample pool view (colors.c) */
#define WMODE_LFO 5  /* Menu > LFO (lfoui.c) */
/* (6: free) */
#define WMODE_MENU 8   /* the Menu's lists, two columns (menu.c); ctx = the menu screen */
#define WMODE_DIALOG 9 /* a stock question (Yes / No on the left keys) as a card (menu.c); ctx = its screen */
#define WMODE_TCOL 10  /* Settings > Track Colors, the colour picker (tcol.c) */
#define WMODE_BROWSER 11 /* the file browser's list (browser.c); ctx = the browser screen */
#define WMODE_KB 12      /* the name keyboard (browser.c); ctx = the keyboard screen */
#define WMODE_SYS 13     /* a quiet full-screen system screen (USB storage; sliceview.c); ctx = its screen */
#define WMODE_USB 14     /* Menu > USB Audio's pages (usbaudio.c) */
/* (15: free) */
#define WMODE_PATCH 16   /* Edit patch (patchedit.c); ctx = stock's patch editor screen */
#define WMODE_ABOUT 17   /* Settings > Firmware > Version: FreePlay's page (firmware.c, bootanim.c); cursor = its start */
#define ABOUT_ANIM_MS 1600 /* the page asks for frames this long (bootanim.c: up to its whole logo at 12 a second) */
void cfw_menu_build_root(void *ctx, void *menu); /* slice.c: the Menu's root (menu.c: its categories) */
void cfw_menu_build_tcol(void *ctx, void *menu); /* tcol.c */
void cfw_tcol_enter(void);
int cfw_tcol_input(u32 kind, u32 id, u32 val);
int cfw_tcol_render(void *w);
void cfw_menu_build_about(void *ctx, void *menu); /* firmware.c */
int cfw_about_input(u32 kind, u32 id, u32 val);
void cfw_about_tick(void);
int cfw_about_render(void *w); /* bootanim.c */
void cfw_menu_build_usb(void *ctx, void *menu); /* usbaudio.c */
int cfw_usb_page_of(void *builder);
void cfw_usb_enter(void *scr, int page);
int cfw_usb_input(u32 kind, u32 id, u32 val);
int cfw_usb_render(void *w);
void cfw_usb_tick(void);
void cfw_usb_fetch(void);
int cfw_usb_mix(s16 *l, s16 *r, u32 n);
const s16 *cfw_usb_fx_in(void *node, const s16 *in);
void cfw_usb_post(s16 *l, s16 *r, u32 n);   /* hooks.c: the computer's block mixed in after the render */
int cfw_usbd_on(void);                     /* usbdev.c (USB_AUDIO_DEV): the Play's USB audio device is up */
u32 *cfw_usbd_menu(void);                  /* its Menu > USB Audio row value */
u32 cfw_usbd_cb(void *h, u32 ev, void *p); /* the audio classes' callback */
void cfw_usbd_track(u32 in, const void *blk); /* a mixer input's block (tracks 0..7) -> its stem */
void cfw_usbd_fx(const s16 *l, const s16 *r);  /* an FX node's output -> the next FX stem */
#define USB_SYNTHS (EXPORT_STEMS - 10) /* the synths' pairs: 3 on the Play+, none on the Play (hardware 2026-12-04) */
#define USB_CH (2 * (11 + USB_SYNTHS))   /* the channels sent the computer: Play+ 28 (its render's buffer), Play 22 */
/* those stereo pairs: master, tracks 1-8, synths 1-3 (Play+), the two FX nodes' outputs (in the mixer's order) */
enum { USB_MASTER, USB_TRACK1, USB_SYNTH1 = USB_TRACK1 + 8, USB_FX1 = USB_SYNTH1 + USB_SYNTHS, USB_PAIRS = USB_FX1 + 2 };
int cfw_usbdev_wanted(void);               /* settings.c: Menu > USB Audio > USB Audio is on (usb_set[US_OPT] bit 2) */
void cfw_usbk_tick(void);                  /* usbk66.c (USB_AUDIO_K66): main loop */
void cfw_menu_usb_switch(void *ctx, void *menu); /* settings.c (the Play): Menu > USB Audio's Off / On row */
/* midifx.c: the Shift layer of a MIDI track's Repeat page (pages.c), ch = the track's channel */
int cfw_mfx_open(void); /* the editor up: 1 ARP, 2 ECHO; 0 none */
void cfw_mfx_close(void);
int cfw_mfx_input(u32 ch, u32 kind, u32 id, u32 val);
u32 cfw_mfx_key(u32 ch);
int cfw_mfx_draw(u32 ch); /* 1 drawn */
int cfw_patch_render(void *w); /* patchedit.c */
int cfw_patch_input(u32 kind, u32 id, u32 val);
void cfw_patch_screen_update(void *scr); /* sliceview.c */
void cfw_patch_screen_hide(void *scr);
void cfw_rand_do(void *ctx); /* synthrand.c, for Edit patch */
void cfw_st_tick(void); /* stream.c: main loop */
#define RES_MAGIC 0x53524553u /* streaming's reservation at the pool's top: its header word (streamk.c) */
int cfw_st_minmax(const s16 *x, u32 a, u32 b, s8 *o); /* stream.c: waveform column of a streamed sample, 0 = pool */
u32 cfw_st_gen(void);                                 /* stream.c: bumped when a streamed waveform is complete */
u32 cfw_st_in_ram(const s16 *x, u32 frames);          /* stream.c: a sample's frames in the pool */
#define ST_GEN() cfw_st_gen()
#define ST_IN_RAM(x, n) cfw_st_in_ram((x), (n))
#ifdef SYNTH_ED /* synthed.c: the patch editor on the 15 knobs */
u32 cfw_patch_get(void *patch, u32 id, u32 vt); /* synthrand.c: a patch parameter (vt PATCH_VT_GET_VALUE / _MAPPED) */
void cfw_patch_set(void *patch, u32 id, u32 vt, u32 bits); /* ... set (PATCH_VT_SET_VALUE / _MAPPED) as a stock knob */
u32 cfw_sed_pages(void *app, u32 slot);
u32 cfw_sed_key(void *app, u32 slot, u32 page, u32 lit);
void cfw_sed_knob(void *app, u32 slot, u32 page, u32 k, s32 d, int fine);
void cfw_sed_draw(void *app, u32 slot, u32 page, u32 lit, int shown, int shift);
int cfw_sed_has_mx(void *app, u32 slot);  /* VAP, WTFM: the mod matrix (the MATRIX key) */
u32 cfw_sed_mx_key(void *app, u32 slot, u32 src, u32 lit);
int cfw_sed_mx_knob(void *app, u32 slot, u32 src, u32 k, s32 d, int fine); /* 1: every slot taken */
void cfw_sed_mx_clear(void *app, u32 slot, u32 src, u32 k);
void cfw_sed_mx_draw(void *app, u32 slot, u32 src, u32 lit, int shown);
#endif
void cfw_rand_undo(void *ctx);
void cfw_rand_init(void *ctx);
void cfw_mfx_main(void *app);
void cfw_mfx_tick(void);
int cfw_mfx_msg(void *dev, const u32 *m, u32 (*send)(void *, const u32 *), int synth); /* send: that output's stock handler; synth: the Play+'s synths' input */
u32 *cfw_pages_tc(void);                          /* pages.c: the picker's state (track, colours on entry) */
void cfw_dialog_tick(void *ui);
int cfw_dialog_render(void *w);
int cfw_menu_ours(void *scr);
int cfw_menu_render(void *w);
int cfw_browser_ours(void *scr);   /* browser.c: a list we draw (file lists) */
int cfw_browser_render(void *w);
u32 cfw_first_row(u32 n, u32 cur, u32 rows); /* browser.c: a list's first row shown (menu.c and pool.c's lists too) */
int cfw_kb_render(void *w);
void cfw_lkeys_refresh(void *disp); /* chrome.c: stock's left-key tiles drawn again */        /* browser.c: the name keyboard */
int cfw_browser_input(void *l, u32 id, u32 val); /* sliceview.c: Back / bottom key = up a folder */
void ui_anim(void *disp, u32 slot); /* chrome.c: redraw this slot in step with stock's frames (animations) */
void ui_anim_now(void *disp, u32 slot); /* chrome.c: a frame of our own at once, counted as ours (ui_anim_ms) */
u32 ui_anim_ms(void);                   /* chrome.c: fw_millis of the last frame FreePlay made or rode on */

#define RAND_MAGIC 0x524e4431u /* "RND1": the randomizer fields below are valid */
struct cfw_rand {
    u32 magic;
    u32 seed;   /* xorshift32 state */
    void *undo; /* heap record of the values before the last randomize (allocated once) */
};

struct cfw_tap {
    u32 last; /* fw_millis of the last tap */
    u32 ema;  /* smoothed tap interval, ms */
    u32 taps; /* 0 = no series, 1 = one tap, >= 2 = interval known (taps so far) */
};


#define SAVER_ON 0x80000000u /* cfw_screen.kt_dropped: the screensaver is up (chrome.c); the waking input is eaten */
#define WAKE_PAD 0x00ff0000u /* cfw_screen.kt_dropped: the pad that woke the screensaver, id + 1: eaten up to its release (hooks.c) */
#define WAKE_IN 0x3f000000u  /* cfw_screen.kt_dropped: the key (id + 1) or knob (id + 1, bit 29) that woke it: its hold, release, turns eaten up to the release (hooks.c) */
#define SCREEN_MAGIC 0x53435233u /* "SCR3": cfw_screen valid (the settings file read; brightness 0..9 = 10 .. 100 %) */
struct cfw_screen {
    u32 magic;      /* SCREEN_MAGIC once the settings file was read */
    u32 bri, dim;   /* brightness (0..9 = 10 .. 100 %) / dim-timeout choice (0..3); u32: stock option rows bind an int */
    u32 ktouch;     /* Knob Touch: 0 Normal, 1 Turn Only (touch events dropped) */
    u32 last_input; /* fw_millis of the last pad/button/knob/encoder event */
    u32 last_step;  /* fw_millis of the last fade step */
    u8 dimmed;      /* the backlight is down (Screen Dim) */
    u8 controls;    /* Settings > Controls: 0 FreePlay, 1 Stock */
    u8 eve_off;     /* the fast display path gave up this boot (perf.c) */
    u8 tcol_stock;  /* Settings > Track Colors = Stock Polyend */
    u32 kt_dropped; /* knob ids whose touch press was dropped (their release is dropped too); bits 16-23: WAKE_PAD, 24-29: WAKE_IN, bit 31: SAVER_ON, bit 30: CFG_UNREAD (settings.c) */
    u32 tcol;       /* Settings > Track Colors: track t's palette colour in bits 4t..4t+3 (ui.c TRACK_PAL) */
    u32 saver, saver_wait; /* Settings > Screensaver: 0 Off, 1 Life, 2 Cascade, 3 Pipes; Screensaver After 0..4 (chrome.c) */
};

/* cfw_ram is outside every RAM range the firmware initialises: it survives warm resets and
 * firmware updates (and holds noise after power-up). The header below lets cfw_ram_check()
 * (hooks.c) zero the whole block before first use after any reboot, and after a CFW update that
 * changed the layout. Bump CFW_RAM_VERSION whenever fields move. Heap pointers kept here (delproj,
 * randomize undo, slice points) are only valid within one boot. */
#define CFW_RAM_VERSION 17u
#define CFW_RAM_LAYOUT (0xCF000000u | (CFW_RAM_VERSION << 16) | (u32)sizeof(struct cfw_state))
struct cfw_state {
    u32 layout;              /* CFW_RAM_LAYOUT once checked in this boot */
    u32 alive_ms;            /* fw_millis at the last check: time going backwards = a reboot */
    struct cfw_view view;
    struct cfw_rand rand;    /* Play+ synth randomizer (synthrand.c) */
    struct cfw_screen screen; /* the settings and the backlight (settings.c), input activity (hooks.c) */
    struct cfw_tap tap;       /* Tap Tempo (tap.c) */
    u32 spare;                /* (free: keeps the offsets below) */
    void *delproj;            /* File > Delete Project's state (delproj.c), heap, allocated once per boot */
    void *pages;              /* knob-page visuals' state (pages.c), heap, allocated once per boot */
    u32 rnd_act;              /* Randomize: the preview's action of the trig being read (rnd.c cfw_rnd_act) */
    u8 rnd_x, rnd_bank;       /* Randomize: FreePlay type 1.. (0 = stock's), bank + 1 it was picked in (rnd.c) */
    u8 du_go, du_n;           /* Delete Unused Samples: confirmed, the pool's samples before (menu.c / hooks.c) */
    u32 du_ms, du_bytes;      /* the first press (asks again within 3 s); the pool's bytes before */
    u8 usb_set[4];            /* USB Audio (usbaudio.c, saved): US_* below */
    void *usb;                /* USB Audio's state (usbaudio.c: the pool arena; the K66: USB_STATE) */
    void *mfx;                /* MIDI FX's state (midifx.c), set up once per boot */
    void *stream;             /* SD streaming's state (stream.c), set up once per boot */
    void *st_mute;            /* the sample reader whose block plays silent: stream.c around stock's update, hooks.c's
                               * block gain (the audio interrupt) */
};
enum { US_THRU, US_REVERB, US_DELAY, US_OPT }; /* cfw_state.usb_set: THROUGH, the sends (0..100 %), options (bits) */
void cfw_ram_check(void);
extern struct cfw_state cfw_ram;
_Static_assert(sizeof(struct cfw_state) <= 256, "cfw_state must fit the 256-byte scratch RAM window");
/* offsets the vdev tests read (cfw/tests): a field that moves fails the build here instead of a test going wrong */
_Static_assert(__builtin_offsetof(struct cfw_state, view) == 0x08 && __builtin_offsetof(struct cfw_state, view.ctx) == 0x18 &&
                   __builtin_offsetof(struct cfw_state, view.pts) == 0x20 && __builtin_offsetof(struct cfw_state, view.wmode) == 0x31 &&
                   __builtin_offsetof(struct cfw_state, screen.last_input) == 0x50 &&
                   __builtin_offsetof(struct cfw_state, screen.kt_dropped) == 0x5c && __builtin_offsetof(struct cfw_state, pages) == 0x80,
               "tests: VIEW 0x08 (+0x10 ctx, +0x18 pts, +0x29 wmode), screen 0x50 / 0x5c (vdev_chrome), PAGES_PTR 0x80");

void cfw_edit_begin(void *ctrl, const char *label); /* slice.c: stock's undo step, then both flags below */
/* stock's two "project changed" flags behind the controller: a stock edit sets both (FUN_600d08c4); FreePlay's
 * settings writes (tempo, FX, scale, chance) set A */
#define CFW_DIRTY(ctrl, f) (U8(PTR((ctrl), CTRL_DIRTY_##f), DIRTY_##f##_OFF) = 1)
void cfw_refresh_pads(void *ctrl);
void cfw_refresh_side(void *mode); /* the side pads (4 columns) drawn again */

char *cfw_put_str(char *p, const char *s);
char *cfw_put_strn(char *d, const char *s, u32 n); /* s into d[n], cut to fit and ended: the end */
const char *cfw_nth(const char *s, u32 i); /* the i-th of NUL-separated strings */
int cfw_fopen(void *f, const char *path, u32 mode); /* slice.c: f (FILE_OBJ_SIZE bytes, 4-aligned) zeroed, then opened
                                                   * (a new file in /FreePlay: the folder made if missing) */
extern int fw_f_mkdir(const char *path);           /* symbols.ld: FatFs f_mkdir -> FRESULT (0 ok, 8 exists) */
void cfw_progress(void *prog, float f); /* slice.c: stock's progress callback (a std::function), if set: the part done */
int cfw_file_copy(void *fs, const char *src, const char *dst, void *prog); /* slice.c: stock's file copy, clusters first */
extern int fw_f_lseek(void *fil, u64 ofs); /* FatFs f_lseek (FSIZE_t: the offset in r2:r3); 0 = done */
void cfw_zero(void *p, u32 n);                /* slice.c: n bytes zeroed (no memset in a CFW; one copy for every file) */
void cfw_copy(void *d, const void *s, u32 n); /* slice.c: n bytes copied (no memcpy) */
char *cfw_put_uint(char *p, u32 v);
char *cfw_put_hex(char *p, u32 v); /* debug.c: 8 hex digits, ended */
int cfw_res_take(void);            /* streamk.c (the K66): streaming's room at the sample pool's top, taken if not yet */
char *cfw_res_put(char *p);        /* streamk.c (the K66): the pool's numbers, that room not taken (start-up check) */
char *cfw_put_mb(char *p, u32 kb); /* slice.c: "14.6" (MB, tenths rounded), not terminated */
const u8 *cfw_pat_used(void); /* colors.c: pattern mode's patterns with content (bit per pattern), or 0 */
const u8 *cfw_iso_rgb(u32 idx); /* iso.c: a main pad's isometric keyboard colour, 0 not ours */
int cfw_iso_input(u32 kind, u32 id, u32 val);
void cfw_psw_tick(void *app); /* patchsw.c: synth presets per step (Play+) */
void cfw_psw_note(void *step);
void cfw_psw_room(void); /* the pool wants room: the patches nothing uses out, the patch heap's free bottom back */
int cfw_usb_take(void);  /* usbaudio.c: a USB take is on its way (its ring under the pool's end) */
const char *cfw_psw_name(u32 slot, u32 idx); /* a held trig's PATCH box: the name of its Patch lock; 0 none */

/* Audio-IRQ edit lock, nested like the stock code's (counter fw_edit_lock_depth). */
void cfw_edit_lock(void);
void cfw_edit_unlock(void);

/* Append an action item whose std::function captures ctx and calls inv(&capture). */
void cfw_add_action(void *ctx, void *menu, const char *label, void (*inv)(void *const *));
void cfw_add_submenu(void *menu, const char *label, void *build); /* build(ctx, menu): its rows, as it opens */

/* a pool sample (sliceview.c): planar int16 channels */
struct sample {
    const s16 *ch[2];
    u32 channels, frames;
    float rate;
    const char *name;
};
int cfw_pool_sample(void *pool, u32 idx, struct sample *out);
u32 cfw_pool_stats(void *pool, u32 *bytes); /* sliceview.c: the samples in the pool and their bytes */
u32 cfw_sample_bytes(const struct sample *sm); /* sliceview.c: a sample's bytes in the pool (a streamed one's start) */

/* a waveform view's window (sliceview.c; the Start / End page, the Slicer), heap, allocated once */
struct cfw_pts {
    u32 magic;
    u16 cursor, view0;
    u8 zoom, pad[3];             /* the window: 32768 >> zoom positions from view0 */
};
_Static_assert(__builtin_offsetof(struct cfw_pts, cursor) == 4 && __builtin_offsetof(struct cfw_pts, zoom) == 8,
               "tests (vdev_slicer, vdev_startend): cursor +4, zoom +8");
struct cfw_pts *cfw_pts(void);
u32 cfw_pts_span(const struct cfw_pts *t);
void cfw_pts_keep_visible(struct cfw_pts *t);
void cfw_pts_move(struct cfw_pts *t, s32 d, u32 unit);
void cfw_pts_zoom(struct cfw_pts *t, s32 d);
#ifdef CFW_POOL_ARENA /* this boot's FreePlay states out of the stock heap (hooks.c) */
#define ARENA_MAGIC 0x41524e41u /* the arena's header (hooks.c) */
#define PH_MAGIC 0x50484541u    /* patchsw.c's patch heap's header at the pool's end, under the arena (the Play+) */
void *cfw_state_new(u32 size);
#else
#define cfw_state_new fw_operator_new
#endif
/* a feature's state (its first word its magic) at *slot: _get returns it if it is there, else (alloc) a new one;
 * _make a new zeroed one with the magic, stored at *slot (hooks.c; 0 if the heap is full) */
void *cfw_state_get(void *slot, u32 size, u32 magic, int alloc);
void *cfw_state_make(void *slot, u32 size, u32 magic);
#ifdef CFW_EXT_BASE
int cfw_ext_ok(void); /* the ext region (code past the image end) is there and intact */
#define CFW_EXT_CHECKED (cfw_ram.view.ext == 1) /* the audio interrupt's view of it (cached, this boot) */
#else
#define cfw_ext_ok() 1 /* everything in one block (the K66): always there */
#define CFW_EXT_CHECKED 1
#endif
extern volatile u32 fw_millis;
/* FreePlay code may run in the audio interrupt: the ext region checked and cfw_ram this boot's (hooks.c, svf.c) */
static inline int cfw_live(void)
{
    return cfw_ram.layout == CFW_RAM_LAYOUT && CFW_EXT_CHECKED && (s32)(fw_millis - cfw_ram.alive_ms) >= 0;
}
#define MEAS_CYC() (*(volatile u32 *)0xE0001004) /* DWT_CYCCNT: stock turns it on at boot */
#ifdef CFW_MEASURE /* the timing measurement build (measure.c; never a release) */
void cfw_meas_audio(int end);              /* the audio callback: 0 at its start, 1 after the render */
void cfw_meas_pass(void *app, u32 t0, u32 t1); /* a main-loop pass from t0, stock's update t0 .. t1 */
void cfw_meas_show(u32 cycles);            /* a widget refresh to the screen chip */
#define MEAS(x) do { if (CFW_EXT_CHECKED) x; } while (0) /* (the cached answer: also called in the audio interrupt) */
#else
#define MEAS(x) do { } while (0)
#endif
#ifdef CFW_GUARD /* guard.c (K66): the appended block's header, checked once per boot (cookie in RAM) */
int cfw_guard_ok(void);
void cfw_guard_update(void *app);
#endif

/* panel helpers shared with startend.c (sliceview.c) */
struct dlw;
extern const void *const cfw_wave_vt[10];
struct cfw_view *cfw_view_state(void);
void cfw_view_close(void *scr, struct cfw_view *v); /* the panel widget gone (sliceview.c) */
void cfw_slots_show(void *scr, void *disp, u32 off, u32 n, int show); /* n slots (from scr + off) shown / hidden */
/* a FreePlay panel: a stock rect widget in that box with cfw_wave_vt, noted in v (slot, widget, disp, wmode); 0 = none free */
int cfw_view_open(void *disp, struct cfw_view *v, u32 want, int x, int y, int w, int h);
int cfw_view_alive(struct cfw_view *v); /* v is set up (VIEW_MAGIC) and its widget is still in its slot */
void cfw_pages_tick(void *app);     /* pages.c (CFW_PAGES) */
int cfw_pages_render(void *w);
void **cfw_pages_slot(u32 k, int alloc); /* pages.c: where feature k's heap state pointer lives (alloc: made if missing) */
enum { PS_COLORS, PS_MOD, PS_CC, PS_SLICER, PS_FAV, PS_ISO, PS_PSW,
#ifdef CFW_MEASURE
       PS_MEAS, /* measure.c */
#endif
       PS_N };
#define cfw_pages_colors(alloc) cfw_pages_slot(PS_COLORS, alloc) /* colors.c */
#define cfw_pages_mod(alloc) cfw_pages_slot(PS_MOD, alloc)       /* mod.c */
#define cfw_pages_cc(alloc) cfw_pages_slot(PS_CC, alloc)         /* ccpreset.c */
#define cfw_pages_slicer(alloc) cfw_pages_slot(PS_SLICER, alloc) /* slicer.c */
#define cfw_pages_fav(alloc) cfw_pages_slot(PS_FAV, alloc)       /* browser.c (the favourites) */
void cfw_pages_keep_hidden(void *app); /* pages.c: every pass, the stock widgets stay hidden under a page panel */
int cfw_tick_due(void);               /* pages.c: time for the panels' upkeep (at most every TICK_MS) */
u32 *cfw_pages_controls(void);      /* pages.c: the Controls row's value (an option row binds a u32; screen.controls is a u8) */
int cfw_pages_input(u32 kind, u32 id, u32 val);
void cfw_encoder_shift(void *l, u32 a, u32 b, u32 c); /* pages.c: Shift pickers */
void cfw_colors_tick(void *app);    /* colors.c (CFW_COLORS) */
int cfw_colors_input(u32 kind, u32 id, u32 val);
int cfw_colors_render(void *w);
const u8 *cfw_colors_pad(u32 led);
int cfw_startend_input(u32 kind, u32 id, u32 val); /* listener slot, a, b: 1 = swallowed */
int cfw_tap_key(void *app, u32 id, u32 val);
/* the knob page the parameter screen shows: its top title ("Tempo", "Sample Start", ...), or 0
 * when another screen or a menu is up (sliceview.c); pointers checked */
/* the voice layer (mod.c) and the LFO panel (lfoui.c) */
#define MOD_TRACKS 8   /* the sample tracks */
/* the first track in mask (bit = track; the LFO screens' focus), the last one if none */
static inline u32 cfw_first_track(u32 mask)
{
    mask &= (1u << MOD_TRACKS) - 1;
    return mask ? (u32)__builtin_ctz(mask) : MOD_TRACKS - 1;
}
#define MOD_TARGETS 14
#define MOD_SLICES 64  /* the Slicer's slices per track, at most */
/* the parameters an LFO moves (mod.c's target table, in this order) */
enum { MT_VOLUME, MT_PAN, MT_NOTE, MT_MICROTUNE, MT_FILTER, MT_RESO, MT_DRIVE, MT_BITS, MT_DELAY, MT_REVERB, MT_START, MT_END,
       MT_ATTACK, MT_DECAY };
#define MOD_LFOS 4     /* LFO 1 .. 4 (two until 2026-11-20: old files are read and widened) */
enum { LFO_SINE, LFO_TRI, LFO_UP, LFO_DOWN, LFO_SQUARE, LFO_RANDOM, LFO_DRIFT, LFO_SHAPES };
#define LFO_RATES 80
#define LFO_DIVS 12
struct mod_lfo {
    u8 shape, sync, rate, div, depth, retrig, pad[2];
};
enum { FT_BI, FT_LP, FT_HP, FT_OFF, FT_BP, FT_24 = 0x10 }; /* mod_save ftype: Bipolar (stock's), LP, HP, Off, BP; 24 dB */
struct mod_save { /* the file, one per project */
    u32 magic;
    u8 sus[MOD_TRACKS], rel[MOD_TRACKS]; /* Sustain (0 = Off), Release: percent */
    struct mod_lfo l[MOD_LFOS];
    s8 amt[MOD_LFOS][MOD_TRACKS][MOD_TARGETS]; /* LFO, track, parameter: -100 .. 100, 0 = not mapped */
    /* per track: lpon = the sample engine (2 = Slice, else One Shot; 1 in older files: One Shot); until 2026-12-05 lps =
     * the slice count (index + 1) and lpe = the slice layout, read once to take an older file's slices over (slicer.c) */
    u16 lps[MOD_TRACKS], lpe[MOD_TRACKS];
    u8 lpon[MOD_TRACKS];
    s8 rmod[MOD_LFOS][MOD_LFOS]; /* LFO q moves LFO l's rate: [q][l], -100 .. 100 = -2 .. +2 octaves at q's full depth */
    /* Filter TYPE per track (pages.c): FT_* below, the low 3 bits the type, FT_24 the slope (svf.c); famt = the amount
     * (%) kept while Off */
    u8 ftype[MOD_TRACKS], famt[MOD_TRACKS];
    /* the decimator (svf.c, 2026-11-24; the Bit Depth knob sets its rate): per track the bits it crushes (0 none .. 12);
     * spare: was ERODE (dropped 2026-12-05, user), kept so the layout stays */
    u8 crush[MOD_TRACKS], spare_er[MOD_TRACKS];
    u32 mfx[16]; /* MIDI FX per MIDI channel (midifx.c, 2026-11-25): bit-fields; bit 31 clear = the defaults */
    u8 pcol[128]; /* pattern colours (pages.c, 2026-12-01): palette index + 1 (ui.c TRACK_PAL), 0 none */
    u8 tsc[16], trt[16]; /* scale per track (scale.c, 2026-12-01): scale type + 1 / root + 1, 0 = the project's */
    u32 cx[128];   /* (unused since 2026-12-05: a trig's pairs 2 / 3 live in its step, layout.h STEP_CX2; kept for */
    u32 cx_n;      /*  the save layout) */
    u8 kbd, kpad[3]; /* (unused since 2026-12-05: the isometric keyboard is always In Key; kept for the save layout) */
    u32 smfx[DEV_SYNTH_N]; /* MIDI FX per synth (the Play+'s Synth 1..3, midifx.c, 2026-12-05): as mfx[] */
    u16 cut[MOD_TRACKS][MOD_SLICES]; /* the Slicer's cut list per track (slicer.c, 2026-12-05): [0] the slices n (0 = none
                                      * yet), [1 .. n - 1] the cuts, rising (0 .. SP_POS_MAX) */
    u8 sat[MOD_TRACKS]; /* the drive's TYPE per track (svf.c svf_pre, 2026-12-12): 0 the stock drive (Overdrive+), 1..4
                         * stock's Hard Clip, Soft Clip, Saturate, Overdrive */
};
float cfw_sat_y(u32 type, float x); /* svf.c: the drive's curve for a stock saturation type (0..4), x >= 0 */
_Static_assert(__builtin_offsetof(struct mod_save, sus) == 4 && __builtin_offsetof(struct mod_save, rel) == 12 &&
                   __builtin_offsetof(struct mod_save, l) == 20 && __builtin_offsetof(struct mod_save, amt) == 52 &&
                   __builtin_offsetof(struct mod_save, cut) == 1344 && sizeof(struct mod_save) == 2376,
               "tests/vdev_mod.py: O_SUS 4, O_REL 12, O_LFO 20, O_AMT 52, O_CUT 1344, SAVE_SIZE 2376");
#define CHANCES 43 /* stock's Chance options */
/* chance.c */
/* chance.c: a trig's pairs 2 / 3 and lock-only: c[1] / c[2] conditions 2 / 3, c[3] lock-only, c[4] / c[5] actions 2 / 3
 * (indexes; 0 none; pair 1, stock's own, is c[0] / c[6] in cfw_chance_peek's c[8]) */
u32 cfw_cx_get(const void *step, u8 *c);
void cfw_cx_put(void *step, const u8 *c);
u32 cfw_chance_more(void *step, void *data, u32 r);
u32 cfw_chance_tl(void *step);
int cfw_cx_lock_pad(u32 track, u32 col); /* chance.c: that step pad is a lock-only trig */
void cfw_mod_lock(u32 t, void *step, void *data, char *buf); /* mod.c: a lock-only trig's values to track t's sounding
                                                              * voice (buf: the sequencer's play buffer) */
/* a WAV file's canonical 44-byte header: its fourccs, the fields as stock's WAV reader fills its u32 info[11] */
#define WAV_RIFF 0x46464952u /* "RIFF" */
#define WAV_WAVE 0x45564157u /* "WAVE" */
#define WAV_FMT 0x20746d66u  /* "fmt " */
#define WAV_DATA 0x61746164u /* "data" */
#define WAV_FORMAT 0x14      /* u16: 1 PCM */
#define WAV_CHANS 0x16       /* u16 */
#define WAV_RATE 0x18        /* u32 */
#define WAV_BITS 0x22        /* u16 */
#define WAV_DATA_LEN 0x28    /* u32 */
#define GESTURE_MS 1500 /* edits closer than this are one undo step (slicer.c, startend.c, chance.c) */
#define CX_MARK 0x7e /* the Chance an Always trig with conditions 2 / 3 is read as, so it is decided (hooks.c cfw_seq_param) */
int cfw_chance_input(void *app, u8 *ed, u8 *slot, u32 kind, u32 id, u32 val);
u32 cfw_chance_peek(void *app, u8 *c);   /* c[8]: the shown trig's pairs (chance.c get_all) */
void cfw_sel_each(void (*cb)(void *trk, void *st, u32 t, u32 k, void *arg), void *arg); /* chance.c: the steps an edit goes to */
u32 cfw_chance_act(void *step, u32 v);  /* the sequencer's Action read: pair 1's only when it passed */
extern s32 fw_rnd_mod(void *mod, void *st, u32 idx, s32 v, u32 passed); /* stock's randomizer modulator's two slots */
extern u32 fw_rnd_aff(void *mod, void *st, u32 idx);
int cfw_rnd_own(void *rnd);                              /* rnd.c: the live preview of FreePlay's Randomize types */
int cfw_rnd_live(void *rnd, void *st, u32 id, s32 *v);
int cfw_rnd_act(void *rnd, void *st);
s32 cfw_chance_rmod(void *mod, void *step, u32 idx, s32 v, u32 passed); /* the randomizer: each pair's action */
u32 cfw_chance_raff(void *mod, void *step, u32 idx);
const char *cfw_act_name(u32 bank2, u32 i); /* chance.c: a pair's action index as its name */
extern const char *const fw_action_names[], *const fw_action_names2[]; /* stock: sample tracks' 10, bank 2's 7 */
extern const char *const fw_chance_names[]; /* stock: "Always", "90% Chance" ... (43) */
/* scale.c: the scale per track */
void cfw_scale_of(u32 t, u32 *sc); /* {type, root}; t >= NUM_TRACKS: the project's */
void cfw_scale_cur(u32 *sc);       /* the current track's (pages.c cfw_pages_track_now) */
u32 cfw_scale_play(const char *trk, u32 note);
u32 cfw_scale_track(u32 t, u32 note); /* track t's Note as the sequencer plays it (its scale, Scale Filter on) */
u32 cfw_scale_filter(void *step, u32 idx, u32 note);
u32 cfw_pages_track(void);         /* the knob pages' track (the home's), NUM_TRACKS none */
#ifdef CFW_SELFTEST
u32 cfw_pages_open(void); /* pages.c: 1 a view / editor Back closes is open, 2 a latch Back lets go of (selftest.c) */
int cfw_iso_on(void);     /* iso.c: the isometric keyboard is up (selftest.c) */
#endif
u32 cfw_pages_track_now(void);     /* ... now: a held trig's at once (home.c cfw_home_track_now) */
/* fill.c: the scale fills past stock's Random+ */
#define FILLX_N 4 /* the scale fills: 1..FILLX_N (0: a stock fill) */
const char *cfw_fillx_text(u32 e, s32 *v, const char **lab, const char **val, char *b);
int cfw_fillx_run(void *fill, u32 e, u32 v); /* 1 done, 2 Harmonize found no synth / MIDI trig, 0 none (the K66 without
                                             * its module) */
u32 cfw_pages_fillx(u32 *v);       /* pages.c: the scale fill shown on the Fill screen (1..FILLX_N), 0 a stock one */
struct mod_ui {
    u8 view, lfo, cell, grab;           /* the LFO panel */
    u8 held, used, opened;              /* Map key down; a knob was used meanwhile; panel seen open */
    s8 last;                            /* the parameter the shortcut touched last, -1 none */
    s8 touch_cell;                      /* Matrix: the knob touched last (0 at first) */
    u8 focus, pads;                     /* the tracks being edited; select pads held (bit = track) */
    u8 blink, lit;                      /* select pads: blue now; the tracks that were last drawn */
    u8 bank;                            /* the grid shows tracks 9..16: its select pads are not ours */
    u32 blink_ms;
    u16 seen, pend, touched;            /* during this hold: parameters acted on, to free on release; knobs whose touch is ours */
    void *scr; /* the menu screen showing the panel */
    u32 drawn_hash; /* what the panel last drew (lfoui.c cfw_lfo_due): redraw only when it changes */
    s8 mx_held;     /* pad Matrix: the LFO block held (-1 none) */
    u8 mx_patched;  /* a destination was pressed during that hold (the release doesn't select the LFO then) */
    u8 mx_lit;      /* the pads show the Matrix (to be given back to stock when it goes) */
    u32 mx_key;     /* what the pads show: refreshed when it changes */
    u32 mx_ms;      /* the pulsing corners: last refresh */
    u8 mx_lv[4];    /* each LFO's level last shown */
    u8 rgb[3];      /* a Matrix corner's colour now (lfoui.c mx_lvl) */
    u8 mx_sel, mx_sel_l; /* the route the fader edits: target + 1 (0 none), its LFO */
    u8 mx_from;     /* the Matrix was opened from the LFO view (Back goes back there) */
    u32 cx_ms;      /* the Chance page's last edit (chance.c: one undo step per gesture) */
};
struct mod_save *cfw_mod_save_data(void);
char *cfw_mod_file_path(char *buf, const char *name); /* mod.c: a project's settings file (buf: 49 bytes) */
struct mod_ui *cfw_mod_ui(void);
u32 *cfw_mod_crush_state(u32 t); /* the decimator's per-channel state of track t (svf.c, audio interrupt), 0 = none */
void cfw_mod_touch(void);          /* the settings changed: saved a moment later */
u32 cfw_mod_track(void);           /* the track of the last step pad touched */
void cfw_mod_knob(void *app, u32 param); /* mod.c: a knob changed step parameter param: the sounding voices take it */
#define KNOB_ENC 0xffu
s32 cfw_pages_filter_clamp(s32 d, u32 knob); /* knob id or KNOB_ENC: Filter TYPE side, Bit Depth turned round */
void cfw_mod_tick(void *app);
void cfw_mod_block(void *reader);  /* audio interrupt */
s32 cfw_mod_note(void *target, s32 value); /* audio interrupt */
s32 cfw_lfo_eval(u32 shape, u32 phase, u32 cyc);
s32 cfw_lfo_out(u32 l);
s32 cfw_mod_live(u32 i);           /* the LFOs' offset now, for the knob pages */
s32 cfw_mod_live_t(u32 i, u32 t); /* what the LFOs add to target i of track t now */
int cfw_mod_mapped(u32 i); /* which LFOs move target i on the current track: bit l = LFO l + 1 */
int cfw_track_note(u32 t, s32 *cents); /* track t sounding now, its note target (cents) */
void cfw_lfo_where(u32 l, u32 *phase, u32 *cyc);
float cfw_lfo_hz(u32 rate);
float cfw_env_gain(float t, float a, float d, float s, float r);
int cfw_voice_heads(const struct sample *smp, u32 *pos, int max);
u32 cfw_track_peak(u32 t);       /* mod.c: sample track t's voice peak now (0 .. 32767) */
float cfw_voice_progress(u32 t);
void cfw_draw_heads(const struct sample *smp, int x, int wd, int y0, int y1, u32 v0, u32 sp);
void cfw_draw_lit(u32 a, u32 z, int x, int wd, int y0, int y1, u32 v0, u32 sp); /* mod.c: a playing slice lit */
int cfw_browser_fav(void *l, void *scr, u32 kind, u32 id, u32 val); /* browser.c: favourites (keys, encoder) */
void cfw_browser_tick(void *app); /* sliceview.c: the main loop (FAV_TICK while the browser is up) */
#define FAV_TICK 0xfc   /* cfw_browser_fav's kinds past IN_*: the main loop, the browser up */
#define FAV_LOADED 0xfd /* Load Wav on a file: its folder kept (the browser reopens there) */
#define FAV_CLOSE 0xfe  /* the browser goes */
#define FAV_STAR 0xff   /* Shift + top key: the cursor row in / out of the favourites */
int cfw_browser_enc(void *l, u32 d); /* sliceview.c: the encoder in the browser (favourites) */
int cfw_icon(const char *name, int x, int y, int sc, u32 c); /* icon.c: a 24 x 24 pixel icon by its stock value text, sc px a pixel; 0 = none */
void cfw_dbg_led(u32 led, const u8 *in, const u8 *out); /* debug.c (CFW_SELFTEST): the pad trace */
const char *cfw_se_dur(char *p, u32 pos, const struct sample *smp); /* pages.c: a time to show, ms or s (1 s up): its unit */
int cfw_slicer_on(u32 track);                    /* slicer.c: the track is a Slice track */
int cfw_slicer_engine(void *app, u32 track, u32 kind, u32 id, u32 val); /* Start / End page: Shift + top = ENGINE */
void cfw_slicer_unlatch(void); /* ENGINE let go (a page change) */
u32 cfw_slicer_state(void); /* bit 0: Back is the Slicer's (PLACE); bit 1: ENGINE picked; bit 2: a pad pressed in it */
int cfw_slicer_input(void *app, u32 track, u32 kind, u32 id, u32 val); /* the Slicer view's input; 1 = taken */
u32 cfw_slicer_key(void *app, u32 track);        /* every tick while the view is up: what it shows (the pads follow) */
void cfw_slicer_draw(void *app, u32 track); /* the view, inside the knob page's panel */
u32 cfw_slicer_heads(void *app, u32 track, int draw); /* its playheads (pages.c's layer): the first + 1, 0 none */
void cfw_slicer_tick(void *app);                 /* every tick (hooks.c): the pads back to stock once the view went */
const u8 *cfw_slicer_rgb(u32 led);               /* a main pad's colour while the view is up, 0 not ours (hooks.c) */
void *cfw_mod_reader(u32 t);                     /* mod.c: sample track t's voice (its reader), 0 none */
int cfw_track_voice(u32 t, const struct sample *smp, u32 *from, u32 *pos); /* mod.c: where it started / is */
int cfw_seq_playing(void *app);                  /* hooks.c: the sequencer is running */
extern float fw_tempo(void *ctrl); /* stock: the tempo that plays, 0..999 BPM: Clock In's (0 = none arriving), else the project's */
void cfw_cc_append(void *ctx, void *menu, u32 channel); /* ccpreset.c */
void cfw_menu_build_lfo(void *ctx, void *menu);
void cfw_menu_build_matrix(void *ctx, void *menu);
u32 cfw_colors_sample_rgb(s32 si); /* colors.c: a pool slot's folder colour on screen, 0 = none */
#define CFW_NCOL 10                      /* colors.c, pool.c's picker: the folder colours */
u32 cfw_colors_swatch(u32 k);
const char *cfw_colors_name(u32 k);
u32 cfw_colors_folder_rgb(const char *name);
int cfw_colors_picker(u32 *folder, u32 *sel); /* the picker is open: its folder and colour */
int cfw_colors_refresh_pads(void);        /* colors.c: the step pads drawn again (0 = not the step grid) */
void cfw_settings_save(void);             /* settings.c: the FreePlay settings file written */
#define BRI_STEPS 10 /* Screen Brightness: 10 % .. 100 % (index 9 = 100 %, the default) */
struct cfw_screen *cfw_settings(void);   /* settings.c: the settings (read from the file once a power-up) */
int cfw_pool_render(void *app, void *br); /* pool.c: the Sample Pool screen */
void cfw_lfo_enter(int matrix);    /* which view the panel opens on */
int cfw_lfo_render(void *w);
int cfw_lfo_input(u32 kind, u32 id, u32 val);
const u8 *cfw_lfo_led(u32 led);    /* a select pad's colour while the panel is up, else 0 */
void cfw_lfo_blink(void *ctrl);    /* main loop */
void cfw_lfo_opened(void *ctrl);   /* the panel came up: tracks already selected join the LFO */
int cfw_lfo_due(void);             /* time to redraw the panel */
void cfw_lfo_close_if_left(void *scr); /* sliceview.c */
const char *cfw_page_title(void *app);
void *cfw_param_screen(void *ui); /* the current screen if it shows knob pages (or the Fill screen), else 0 */
void *cfw_fill_screen(void *ui);  /* the current screen if it is the Fill screen, else 0 */
int cfw_menu_input(u32 kind, u32 id, u32 val); /* menu.c: Scales keys / encoder; 1 = taken */
int cfw_str_is(const char *s, const char *prefix); /* s starts with prefix */
int cfw_str_eq(const char *a, const char *b);      /* the same string */
int cfw_ptr_ok(const void *p); /* RAM or flash, 4-byte aligned or not */
#ifdef __clang_analyzer__ /* (the static analyzer cannot see into it: a pass means p is not 0) */
#define cfw_ptr_ok(p) ((p) != 0 && (cfw_ptr_ok)(p))
#endif
int cfw_step_ok(const void *o); /* a step / track object safe to call into */
/* step parameter id (SP_*) of a step or track object that checks out (cfw_step_ok); 1 = set there. A trig without
 * its own value plays its track's: try the trig, then the track. Objects straight from the sequencer or a track's
 * vt[0] are called directly (STEP_VT_GET_PARAM). */
int cfw_param(void *o, u32 id, s16 *v);
int cfw_is_step_grid(const void *mode); /* that pad mode object is the step grid's */
int cfw_step_on(void *st); /* a trig is on that step (a step straight from a track: only the pointer is checked) */
s32 cfw_step_sample(void *st); /* the trig's sample (pool index), -1 for none / not a sample track (chrome.c) */
void cfw_menu_toast(void *ctx, const char *msg); /* a toast, from the ctx every menu builder and action gets */
int cfw_toast(const char *msg);                  /* sliceview.c: a toast from anywhere (the app's UI); 1 = shown */
const u8 *cfw_track_pad(u32 led, const u8 *rgb); /* colors.c: a pad in its track's colour, 0 = stock */
#endif
