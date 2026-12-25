/* FreePlay UI kit: the redesign's drawing pieces on the EVE display list (port step 1, PORT_PLAN.md).
 *
 * Every new screen is drawn from these: palette B (screen + pad LEDs), Inter fonts loaded from the SD card, and a few
 * shapes (tile, chip, bar, curve, waveform, top bar, soft keys, left-key tiles, toast, dialog). Geometry follows the
 * approved mockups (design/canvas, 320 x 240). Coordinates are whole pixels unless a name ends in 16 (1/16 px).
 *
 * Fonts: Inter (cfw/fonts/fonts.bin from cfw/tools/mkfont.py, compressed in the image: inter.c) is copied into the
 * display chip's RAM_G (0xE0000..) the first time a kit screen is drawn after the chip was reset, then registered on
 * bitmap handles 2..5. Should its data be bad the kit falls back to the stock fonts (8 regular, 12 bold). */
#ifndef UI_H
#define UI_H

#include "slice.h"
#include "dlw.h"

/* ---- palette B (PORT_PLAN design rules) ------------------------------------------------------------------- */
#define UI_BG 0x000000
#define UI_PAGE 0x0b0b0d    /* page background behind cards */
#define UI_CARD 0x141418
#define UI_CELL 0x1e1e22
#define UI_GRID 0x2a2a30
#define UI_DIM 0x5a5a64
#define UI_SUB 0x9a9aa2     /* secondary text */
#define UI_TEXT 0xf2f2f2
#define UI_RED 0xff5a4e     /* reserved: stop, errors */
#define UI_AMBER 0xffb02e   /* reserved: playhead, LFO, cursor */
#define UI_PLAYHEAD 0xffb020 /* the voices' playheads (cfw_draw_heads, the Start / End and Attack / Decay views) */
#define UI_GREEN 0x5fd38d   /* reserved: done */
#define UI_BLUE 0x4c8dff    /* the Menu's highlight: selected (as the pads) */
#define UI_LIGHT 0xe8e8ee   /* light chips and highlighted rows (dark text on them) */
#define UI_POPUP 0x16161b   /* a pop-up card's fill (toast, menu card, pool pop-up) */
#define UI_SYNTH 0xd65cff   /* the synth editors' accent */
#define UI_MTR_OK 0x3fcf6e  /* level meters, low to high: green, yellow, orange (then UI_RED) */
#define UI_MTR_HOT 0xf2d43a
#define UI_MTR_LOUD 0xff8a1f
#define TRACK_PAL 12                /* the track colour palette (canvas step 47): none near the reserved red / amber / green */
#define TCOL_DEFAULT 0x76543210u   /* track t: palette colour t */
extern const u32 ui_pal_rgb[TRACK_PAL];
extern const char *const ui_pal_name[TRACK_PAL];
u32 ui_track_pal(u32 t);           /* track t's palette index (Settings > Track Colors) */
u32 ui_track_color(u32 t);    /* t = 0..15 */
#define FNV_BASIS 2166136261u /* FNV-1a: the start value */
#define FNV_PRIME 16777619u
u32 ui_fnv(u32 h, const void *p, u32 n);   /* FNV-1a over n bytes, continuing h (FNV_BASIS to start) */
char *ui_put_u(char *p, u32 v);             /* decimal, NUL-terminated, returns the end */
char *ui_put_s(char *p, const char *s);     /* copy, NUL-terminated, returns the end */
char *ui_put_track(char *p, u32 t);         /* "Track N" / "MIDI N" (second bank) */
u32 ui_mix(u32 a, u32 b, u32 t256);   /* a -> b, t256 = 0..256 */
u32 ui_tint(u32 c);                   /* 45 % colour + 55 % white (tracks 9..16, light accents) */
u32 ui_shade(u32 c, u32 t256);        /* towards black */

/* ---- fonts -------------------------------------------------------------------------------------------------- */
enum { UI_S, UI_M, UI_L, UI_XL, UI_FONTS }; /* 12, 16, 20, 26 px Inter; 12 px is the smallest readable on the device */
u32 ui_font(u32 f);                     /* bitmap handle to draw with (stock fallback when Inter is missing) */
u32 ui_font_h(u32 f);                   /* cell height */
int ui_text_w(u32 f, const char *s);    /* advance width in px */
u32 ui_fit(char *b, u32 n, const char *s, u32 f, int room); /* s copied into b[n], shortened with a dot to fit room */
int ui_has(const char *s, const char *k); /* k occurs in s */
int ui_has_any(const char *s, const char *k); /* any of the keys k ("a\0b\0") occurs in s */
/* pages.c: the full views' value boxes along the bottom (label, big value, unit; the active one in acc) */
#define V3_EDIT 0x100  /* cfw_v3_boxes active | V3_EDIT: that box framed (being edited) */
#define V3_SMALL 0x200 /* ... | V3_SMALL: the values at most 20 px (an LFO badge under a label, pages.c) */
void cfw_v3_boxes(const char *const *lab, const char *const *val, const char *const *unit, s32 active, u32 acc, int n);

/* ---- a kit screen: the panel widget's render() --------------------------------------------------------------- */
#define UI_NO_BG 0xff000000u            /* ui_begin without clearing: a widget that draws only its own part */
#define UI_PANEL 0x01000000u            /* ui_begin(UI_PANEL | c): only the panel's band (UI_TOP_H..UI_KEYS_Y) cleared to c */
void ui_begin(u32 bg);   /* loads fonts if needed, opens the burst, clears the screen to bg */
struct cfw_ui *ui_state(void);          /* the kit state, initialised on first use after a boot */
int ui_chip_ok(void);                   /* fonts loaded and still on the display chip (one EVE read) */
void cfw_chrome_tick(void *app);        /* chrome.c: main loop */
void cfw_catch_up(void);                /* chrome.c: the end of a slow pass, more steps of the screen and the inputs */
u32 cfw_saver_size(void);                                    /* saver.c: the screensaver's styles (chrome.c puts it up) */
void cfw_saver_start(void *st, void *app, u32 style, u32 now); /* style 1 Life, 2 Cascade, 3 Pipes */
void cfw_saver_frame(void *st, u32 now);                      /* a display frame's step (main loop) */
void cfw_saver_draw(void *st);                                /* its picture (the widget's render) */
u32 cfw_home_update(void *app, void **slot);           /* home.c: knob page v4's view; its hash (0 = none) */
void cfw_pages_knob_touch(void);                        /* pages.c: a knob touch opens its view */
void *cfw_pages_home_state(void);                        /* pages.c: home.c's state (its track), 0 = none yet */
void *cfw_app_step(void *app, int track, int step); /* home.c: a step object of the pattern on screen, 0 if none */
void *cfw_app_track(void *app, int t, u32 *len);    /* home.c: its track t, 0 if none; *len (if asked) its steps */
void *cfw_app_pool(void *app);                      /* home.c: the project's sample pool, 0 without a project */
s32 cfw_pool_folder(void *pool, s32 si);            /* home.c: pool slot si's folder, -1 none */
void *cfw_pad_step(void *app, u32 pad);             /* home.c: the step a step pad (row * LED_COLS + column) shows */
u32 cfw_home_track(const void *home_state);   /* home.c: the track the home shows */
u32 cfw_home_track_now(void *home_state);     /* home.c: the knob pages' track now (held trigs' at once) */
s32 cfw_home_synth(const void *home_state); /* its synth 0..2 (Device Synth n), -1 none */
s32 cfw_home_midi(const void *home_state);  /* its MIDI channel 0..15 (Device Jack / USB Channel n, all the same), -1 none */
void cfw_home_sample_view(void *app);  /* home.c: SAMPLE clicked: the sample view */
#define SV_X0 20  /* its waveform box (the playhead layer draws over it) */
#define SV_X1 300
#define SV_Y0 46
#define SV_Y1 140
int cfw_home_cur_sample(void *app, struct sample *sm);
int cfw_track_playing_note(void *app, u32 t, s32 *note); /* home.c: the note track t plays now */
void *cfw_track_playing_step(void *app, u32 t);          /* home.c: the trig track t's sounding voice started from */
int cfw_step_plays(void *st);                            /* home.c: a trig that starts a note (on, not lock-only) */
void cfw_home_wave(const struct sample *sm, int x0, int y0, int x1, int y1, u32 acc);
void cfw_home_wave_heads(const struct sample *sm, int x0, int y0, int x1, int y1);
s32 cfw_home_sample_now(void *app);                  /* the home track's sample (its first trig's), -1 none */
extern const char *const cfw_note_names[12];         /* home.c: C .. B */
void cfw_len_text(char *b, s32 v);                   /* "1.00" steps: a bank-2 trig's Note Length (240 a step) */
void cfw_note_name(char *b, s32 n, int trig);        /* "C4": stock's Note page value (48 = C4), trig: a trig's (60) */
void cfw_home_sample_step(void *app, s32 d);         /* the next / previous sample of its folder on its trigs */
void cfw_home_heads(void *home_state);  /* home.c: the playhead layer (every frame) */
u32 cfw_home_view(void *home_state);      /* home.c: before each frame: the waveform follows the playing part */
u32 cfw_home_head_key(void *home_state);  /* the playing part and position, 0 = nothing playing */
#define SE_SLICES 64
struct se_state {             /* the Start / End view (startend.c), kept in pages.c's block */
    void *obj;
    struct sample smp;
    s16 si, a, b;             /* the edited part's Start / End (the held trig's, the track's, the chosen slice's) */
    u8 have, held, track;
    u8 why;                   /* nothing to show: 1 no trigs on the track, 2 the trig's sample isn't loaded */
    u8 nsl;                   /* the track's slices of this sample (no trig held): 2.. = sliced, else 0 */
    u8 which;                 /* the point knob 7 moves: 0 Start, 1 End (the left key last pressed) */
    u8 slice;                 /* sliced: the slice being edited */
    u8 set;                   /* a left key pressed, not applied yet: 1 Start = cursor, 2 End = cursor */
    s16 pend;                 /* knob / encoder moves not applied yet, in position units */
    u32 edit_ms;              /* the last edit (one undo entry per gesture) */
    u16 sl_at[SE_SLICES], sl_end[SE_SLICES]; /* the slices: Start, End, by Start */
};
struct se_state *cfw_pages_se(void);
/* the Start / End frame, both engines (user, 2026-12-07: one frame, a switch changes only the slices): One Shot pages.c
 * se_v3 (its playheads: startend.c cfw_se_heads), Slice slicer.c cfw_slicer_draw. The inset, the waveform in it, the
 * steps strip under it */
#define SE_IY0 27
#define SE_IY1 120
#define SE_WX0 (UI_LKEY_W + 10)
#define SE_WX1 310
#define SE_WY0 (SE_IY0 + 16)
#define SE_WY1 (SE_IY1 - 12)
#define SE_SY0 124
#define SE_SY1 144
void cfw_home_wave_cols(const struct sample *sm, u32 v0, u32 sp, int x0, int y0, int x1, int y1, int xa, int xb,
                        u32 out, u32 in);
void cfw_se_numbers(const s16 *x, u32 n, u32 sel, u32 acc); /* slicer.c: the slice numbers under the waveform */
void cfw_se_steps(const u8 *at, u32 len, u32 acc, int num);  /* slicer.c: the steps strip */
#define REG_FRAMES 0x302004u /* EVE: display frames shown so far (the playheads / the screensaver keep step with it) */
struct ui_layer { void *w; u32 key, n, w0, slot; }; /* a panel's still picture, kept in its slot's cache (ui.c) */
int ui_layer_reuse(struct ui_layer *L, void *w, u32 slot, u32 key); /* 1 = picture appended: draw the heads */
void ui_layer_mark(struct ui_layer *L, void *w, u32 slot, u32 key);  /* after drawing the picture */
void ui_clip(int x0, int y0, int x1, int y1);
void ui_unclip(void);
int cfw_held_steps(void *app, void **out, u8 *tt, int max); /* chrome.c: the trigs held on the pads (their tracks in tt,
                                                             * may be 0) */
void *cfw_slot_w(void *disp, u32 slot);               /* chrome.c: the display's widget in slot, 0 none */
const char *cfw_wtext(void *w);                       /* chrome.c: a text widget's text, "" none */
u32 cfw_se_update(void *app, int entered);            /* startend.c: the Start / End page (pages.c PG_SE) */
void cfw_se_heads(void);
const struct sample *cfw_se_sample(void);
void cfw_home_draw(void *st);
void ui_end(void);

/* A kit screen that draws its own top bar and soft keys: hide the stock widgets in those bands (show = 0, own =
 * the panel's slot), and show exactly those again (show = 1) before the panel goes. Main loop only, never in render. */
void ui_furniture(void *disp, s32 own, int show);

/* ---- shapes ------------------------------------------------------------------------------------------------- */
void ui_rect(u32 c, int x0, int y0, int x1, int y1, int r);   /* filled, corner radius r */
void ui_popup(int x0, int y0, int x1, int y1, int r); /* a popup card: UI_POPUP in a 1 px UI_GRID edge */
void ui_line(u32 c, int x0, int y0, int x1, int y1, int w16); /* w16: width in 1/16 px */
void ui_dot(u32 c, int x16, int y16, u32 size16);              /* a round dot: centre and diameter in 1/16 px */
void ui_text(int x, int y, u32 f, u32 c, u32 opts, const char *s);
void ui_vtext(int cx, int y0, int y1, u32 f, u32 c, const char *s); /* turned 90 degrees, centred */
int ui_chip(int x, int y, u32 f, u32 fg, u32 bg, const char *s); /* pill; returns its width */
void ui_bar(int x, int y, int w, int h, s32 v, s32 max, u32 fg, u32 bg);
void ui_bipolar(int x, int y, int w, int h, s32 v, s32 range, u32 fg, u32 bg);
void ui_curve(const s16 *xy16, u32 n, u32 c, int w16);          /* points in 1/16 px */
void ui_fill_below(const s16 *xy16, u32 n, int x0, int y0, int x1, int y1, u32 c, u32 alpha); /* clipped to the box */
void ui_wave(int x, int cy, int hh, const s8 *mm, u32 cols, u32 c); /* mm: min, max per column (-127..127) */
void cfw_fcurve(s32 c, s32 res, u32 fv, int x0, int y0, int w, int y1, u32 acc, u32 line); /* pages.c: a filter's response */
void ui_grid_v(int x, int y0, int y1, int w, u32 n, u32 c);      /* n - 1 vertical lines over w */
/* vertical lines at x[k] px (< 0: none), line hl in hc: one primitive, 2 words a line (a line alone takes 6: the
 * Slicer's 64 cuts left its boxes past the display-list budget, 2026-12-14) */
void ui_vlines(const s16 *x, u32 n, u32 c, u32 w16, int y0, int y1, u32 hl, u32 hc);

/* ---- furniture ------------------------------------------------------------------------------------------- */
#define UI_TOP_H 24
#define UI_KEYS_Y 216
#define UI_LKEY_W 20
#define UI_LIST_Y (UI_TOP_H + 3) /* the Menu's rows: UI_ROWS of UI_ROW_H from here (27 + 8 x 23 = 211, the soft keys at 216) */
#define UI_ROW_H 23
#define UI_ROWS 8
void ui_leftkeys(const char *top, const char *bot, u32 active, u32 accent); /* active: 0 top, 1 bottom */
void ui_dim(u32 alpha);    /* the area between the bars darkened (cards over it) */

/* kit state in a RAM window stock never touches (cfw_ui_ram, CFW_UI_RAM_SIZE bytes; symbols.ld, target.h) */
#define UI_MAGIC 0x55494b37u /* "UIK7"; bump on every change to struct cfw_ui: old bytes are then wiped, not misread */
struct cfw_chrome {           /* chrome.c: the top bar and soft keys */
    void *app, *ui;           /* seen at the last tick (main loop) */
    u32 stock_vt_addr;        /* the chrome widgets' class vtable (text class) */
    struct chrome_heap *h;    /* this boot's heap block: the vtable copies + what each slot drew last (chrome.c) */
    u32 drawn[5];             /* content hash last drawn: bar A, bar B, keys 0..2 (0 = not yet) */
    void *skip;               /* render found nothing changed for this widget: its cache copy is skipped too */
    u32 tick_ms;
    const char *key_label[3]; /* a soft key's label set by FreePlay (pinned view: "Back"), 0 = stock's */
    u32 sum_ms;               /* selected track's samples: when counted, first pool index, count, track + 1 */
    s16 sum_idx;
    u8 sum_n, sum_track;
};
#define UI_MAX_CHARS 96      /* 32..127 */
/* Inter (inter.c, made by build.py from cfw/fonts/fonts.bin): each font's numbers and widths; its RAM_G image, compressed,
 * is copied to the chip by ui_begin */
struct cfw_font {
    u32 metric; /* RAM_G address of its metric block */
    u8 handle, height, cell_w;
    u8 width[UI_MAX_CHARS]; /* characters 32..127 */
};
extern const struct cfw_font cfw_inter[UI_FONTS];
extern const u32 cfw_inter_zlen, cfw_inter_size;
extern const u8 cfw_inter_z[];

struct cfw_ui {
    u32 magic;
    u32 hidden[2];            /* stock widgets (display slots 0..49) a full-screen kit panel hid: shown again on close */
    u8 fonts;                 /* Inter on the chip: 0 not yet (or a chip reset since), 1 there, 2 its data is bad */
    u8 favs;                  /* browser.c: its Favourites list is up (chrome.c: the bar's path "SD/Favourites") */
    u8 font_loads;            /* copies this boot (more than 1: the chip lost RAM_G, a reset; debug.c's start-up check) */
    u8 pad;
    struct cfw_chrome chrome;
    struct dlw dlw;           /* the display list being written (dlw.h); last: ui_state()'s init leaves it alone */
};
extern struct cfw_ui cfw_ui_ram;
_Static_assert(sizeof(struct cfw_ui) <= CFW_UI_RAM_SIZE, "cfw_ui must fit its RAM window");

/* ---- crash reports (fault.c, debug.c): a record at the end of the UI RAM window, kept over a reset ---- */
#define DBG_MAGIC 0x44424731u   /* "DBG1" */
#define FAULT_MAGIC 0x464c5431u /* "FLT1": a fault record waits to be written */
#define HANG_MAGIC 0x484e4731u  /* "HNG1": a hang record (selftest.c) waits: hang.txt */
#ifdef CFW_SELFTEST /* (test images: the self test's state pointer below; one trail entry fewer on the small window) */
#define TRAIL_N (CFW_UI_RAM_SIZE >= 0x400 ? 48 : 15)
#else
#define TRAIL_N (CFW_UI_RAM_SIZE >= 0x400 ? 48 : 16)
#endif
struct cfw_dbg {
    u32 magic, fault;
    void *state;                /* debug.c's heap state (this boot's) */
#ifdef CFW_SELFTEST
    void *st;                   /* selftest.c's (this boot's; test images) */
#endif
    u32 r[8];                   /* r0 r1 r2 r3 r12 lr pc xpsr at the fault */
    u32 cfsr, hfsr, mmfar, bfar, ms;
    u32 n;                      /* trail entries so far */
    u32 trail[TRAIL_N];         /* ms (low 16) << 16 | code << 8 | arg */
};
_Static_assert(sizeof(struct cfw_ui) + sizeof(struct cfw_dbg) <= CFW_UI_RAM_SIZE, "the crash record must fit too");
#define CFW_DBG ((struct cfw_dbg *)((char *)&cfw_ui_ram + CFW_UI_RAM_SIZE - sizeof(struct cfw_dbg)))
extern const char cfw_version[];
enum { TR_BOOT = 1, TR_WMODE, TR_SCREEN, TR_KEY, TR_KNOB, TR_TOUCH, TR_PAD, TR_ENC, TR_SELFTEST };
struct cfw_dbg *cfw_dbg(void);
void cfw_trail(u32 code, u32 arg);  /* fault.c: one entry on the action trail */
void cfw_debug_tick(void *app);     /* debug.c: write a waiting crash record; the Shift + Back dump; the self-test */
int cfw_debug_input(u32 kind, u32 id, u32 val); /* a real input: stops the self-test (1 = swallowed) */
/* selftest.c (test images: CFW_SELFTEST) */
void cfw_stest_menu(void *ctx, void *menu);      /* Settings > Self Test */
void cfw_stest_tick(void *app);                  /* main loop */
int cfw_stest_input(u32 kind, u32 id, u32 val);  /* a real input: stops it (1 = swallowed) */
void cfw_stest_audio(void);                      /* audio interrupt: the hang check */
void cfw_stest_boot(void *app);                  /* once after boot: the last run did not finish */
void cfw_stest_alive(void);                      /* a display refresh (chrome.c): alive through stock's long operations */
#define TRAIL(c, a) cfw_trail((c), (u32)(a))

#endif
