/* The firmware's object layouts that are the same on every board (Play+ 1.3.0, Play 1.6.0 RT and K66): offsets into
 * stock objects, vtable slots, sizes. What differs per board (addresses, shifted offsets, which features are built)
 * is in the board's target.h. Verified in docs/RE_NOTES.md; function names (FUN_6...) are the Play+ image's. */
#ifndef LAYOUT_H
#define LAYOUT_H

/* ---- app object (fw_app_obj) -------------------------------------------------------------------------------- */
#define APP_SEQ_PTR 0x10  /* -> sequencer singleton (FUN_601087d4) */
#define APP_LISTENER 0x1c /* input listener; listener + LISTENER_UI -> UI manager */
#define LISTENER_UI 0x08
#define LISTENER_SHIFT 0x18 /* listener: stock's Shift flag */
#define APP_CTRL 0x38     /* HW controller */
#define APP_ENGINE 0x2540 /* audio engine: the 8 sample instruments at +4, in track order */

/* ---- menu controller: the ctx of every menu builder (app + APP_MENU_CTX, target.h), ctor FUN_600e6824 ---------- */
#define MENU_CTX_UI 0x00   /* UI manager */
#define MENU_CTX_PROJ 0x04 /* project / sample manager */
#define MENU_CTX_FX 0x10   /* effects object: fw_fx_preset / fw_fx_saturation */
#define MENU_CTX_APP 0x18  /* app object */
#define MENU_CTX_CTRL 0x1c /* HW controller */

/* ---- UI manager (its toast and current screen: UI_TOAST / UI_CUR_SCREEN, target.h) -------------------------- */
#define UI_PARAM_SCREEN 0x00   /* the two screens that show knob pages (same class) */
#define UI_PARAM_SCREEN2 0x04
#define UI_BROWSER_SCREEN 0x08 /* file browser screen; View Sample Pool uses it */
#define UI_FILL_SCREEN 0x0c    /* the Fill screen (two rows: Type, its value) */
#define UI_MENU_SCREEN 0x10    /* menu screen (FUN_600e69d0) */
#define UI_PERF_SCREEN 0x28    /* Perform's held-effect screen (name, value, bar) */
#define UI_QUESTION 0x14       /* the question screen: QS_* */
#define SCR_VT_BUTTON 0x24     /* screen vt: button (screen, id, val, shift) -> taken */
/* the question screen: its message widgets' slots (+0x2c / +0x30), how many lines, the lines (char *); as a file list
 * (File > Open Project): cursor, rows, char *[rows], title */
#define QS_MSG_SLOT 0x2c
#define QS_NLINES 0x64
#define QS_LINES 0x80
#define QS_LCUR 0x34
#define QS_LCOUNT 0x38
#define QS_LNAMES 0x58
#define QS_LTITLE 0xba
#define QS_STEP 0x280      /* the step it shows: one of its own sub-screens (FUN_601029bc; the same on all three images) */
#define QS_STEP_LIST 0xe0  /* that step: the file list (+0x218 the question; the list's fields keep the last list's) */

/* ---- HW controller (button handler FUN_600d08c4) ------------------------------------------------------------- */
#define CTRL_UI 0x0c
#define CTRL_CLOCK 0x14         /* MIDI clock object */
#define CTRL_DIRTY_A 0x1c       /* project changed: *(*(ctrl + CTRL_DIRTY_A) + DIRTY_A_OFF) = 1 */
#define DIRTY_A_OFF 0x1c4
#define CTRL_EXT_TEMPO 0xb8     /* u8 at *(ctrl + CTRL_DIRTY_A): external tempo on (FUN_600ce9c4) */
#define CTRL_DIRTY_B 0x24       /* and *(*(ctrl + CTRL_DIRTY_B) + DIRTY_B_OFF) = 1 */
#define DIRTY_B_OFF 0x24
#define CTRL_SEL 0x2c           /* selection object (embedded) */
#define CTRL_UNDO 0x23a8        /* undo ring (embedded) for fw_undo_push */
#define CTRL_KNOB 0x240c        /* knob whose page is shown (touch / turn sets it) */
#define CTRL_TRACK_PAGE 0x2410  /* u32[16]: each track's step page shown on the grid (pad refresh) */
#define CTRL_MODE 0x24b4        /* current pad mode object */
#define CTRL_STEP_MODE (CTRL_MODE + 0x18) /* the step grid's mode object: +0x14 its keyboard, +0x18 shown */
#define SM_VIEW_SKIP 0xb8 /* u8 there: a View hold was used, its release skipped; stock never sets it up (all boards) */
#define CTRL_PAT_MODE (CTRL_MODE + 0x20)  /* the pattern mode's object (key 2) */
#define CTRL_PARAM_TABLE 0x24b8 /* the parameter table: a PTAB_ROW-byte row per step parameter (SP_*) */
#define PTAB_ROW 0x20
#define PTAB_STEP 0x04          /* row: the step per encoder / knob click */
#define CLOCK_VT_TEMPO 0x84     /* MIDI clock vt: -> float, the tempo arriving (0 = none) */
#define SE_KNOB 7               /* CTRL_KNOB of the Sample Start / Sample End page */
#define SAMPLE_KNOB 2           /* CTRL_KNOB of the Sample / Folder page */
#define NUM_KNOBS 15            /* knob ids 0..14 */
#define KNOB_COLS 5             /* they sit in 3 rows of 5 (ids row by row) */

/* ---- input: the listener's calls (kind, id, value), FreePlay's handlers get the same three ----------------------- */
#define IN_PAD 0     /* id: the pad */
#define IN_KEY 1     /* id: BTN_*; value IN_PRESS / IN_RELEASE / IN_HOLD */
#define IN_KNOB 2    /* a knob turned: id the knob, value the step */
#define IN_TOUCH 3   /* a knob touched: id the knob; value IN_PRESS touched / IN_RELEASE released / IN_HOLD held */
#define IN_ENC 4     /* the encoder turned: value the step */
#define IN_PRESS 0
#define IN_RELEASE 1
#define IN_HOLD 2

/* ---- buttons: the listener's button ids ------------------------------------------------------------------- */
#define BTN_TOP 0     /* the two keys left of the screen: top, bottom */
#define BTN_BOT 3
#define BTN_CLICK 6   /* encoder click (Menu) */
#define BTN_BACK 7    /* left soft key */
#define BTN_PLAY 8
#define BTN_PERFORM 9 /* right soft key */
#define BTN_SHIFT 10
#define BTN_VIEW 11

/* ---- pad grid and its mode object ----------------------------------------------------------------------------- */
#define MODE_VT_PAD_REFRESH 0x2c  /* (mode, row, col) */
#define MODE_VT_SIDE_REFRESH 0x30 /* (mode, row, col, 0) */
#define MODE_HELD_EDITED 0x111    /* step mode: u8, a held trig was edited (its release doesn't delete it) */
#define MODE_PRESSED 0x88         /* step mode: u32[4], the pads held right now (bit = col + row * 16; FUN_600eed34 sets it on
                                   * press, clears it on release; the selection list stays filled after release) */
#define MODE_BANK 0x112           /* step mode: u8, tracks 9..16 on the grid */
#define MODE_LIVE_REC 0x113       /* step mode: u8, Live Rec on */
#define MODE_MUTE 0x11c           /* step mode: the mute mask, bit = track (side column 16) */
#define PAD_ROWS 8
#define PAD_COLS 16
#define SIDE_COLS 4
#define LED_COLS 20 /* LED index = row * 20 + column (16 steps + 4 side pads) */
#define SELECT_COL 19 /* the rightmost side pad of a row: track select */

/* ---- selection object (CTRL_SEL) ----------------------------------------------------------------------------- */
#define SEL_PAIRS 0x04 /* -> {s8 track, s8 step}[PAIRS_MAX], u32 count at PAIRS_COUNT */
#define SEL_PVIEW 0x5c /* the pattern view: PV_VT_TRACK, then the track's TRACK_VT_STEP */
#define SEL_SYNTH_BANK 0x84 /* u8: the selection is on the synth / MIDI tracks */
#define SEL_TRACKS 0x0c /* u32: bit t = track t selected (low 16 bits) */
#define PAIRS_COUNT 0x800
#define PAIRS_MAX 1024

/* ---- step object (the engine's 42-byte step) ----------------------------------------------------------------- */
#define NUM_TRACKS 16
#define NUM_STEPS 64
#define STEP_VT_SET_ON 0x08     /* (step, on) */
#define STEP_VT_IS_ON 0x0c
#define STEP_VT_SET_PARAM 0x10  /* (step, idx, value) */
#define STEP_VT_GET_PARAM 0x18  /* (step, idx, s16 *out) -> bool (false if not locked) */
#define STEP_VT_RANGE 0x1c      /* (step, idx, s16 *lo, s16 *hi) */
#define STEP_VT_SNAPS 0x28      /* its Note follows Scale Filter (stock's Note filter asks it first) */
#define STEP_VT_DEFAULTS 0x38   /* (step, defaults): a new trig's values (fill.c) */
#define STEP_VT_TRACK_TYPE 0x40 /* 0 = sample track */
#define STEP_VT_APPLY 0x50      /* (step, idx, track ctx, play data): the sequencer sends a parameter (bank 2: CC / macro) */
#define PV_VT_TRACK 0x00        /* pattern view vt: (pv, t) -> track t */
#define TRACK_VT_STEP 0x00      /* track vt: (track, k) -> step k */
#define TRACK_VT_LEN 0x04       /* track vt: (track) -> its length in steps */
#define TRACK_VT_SPEED_NUM 0x18 /* track vt: (track) -> its speed ratio's numerator: a step lasts num / den 16ths */
#define TRACK_VT_SPEED_DEN 0x1c /* (stock's export length: Play+ FUN_600cef34, RT 0x600459b0) */

/* step parameters: the idx of STEP_VT_GET_PARAM / SET_PARAM (RE_NOTES "Step parameter indices", measured on a sample
 * track; a synth / MIDI trig uses 9, 10 and 15 for its own) */
#define SP_VOLUME 0 /* 7600 = 0 dB, 200 a dB */
#define SP_PAN 1
#define SP_FILTER 2 /* signed: LP < 0 < HP */
#define SP_RESO 3
#define SP_BITS 4   /* Bit Depth, 16 = off */
#define SP_DRIVE 5
#define SP_NOTE 6   /* 60 = C4 (stock's Note page shows it 12 lower: 48 = C4 there) */
#define SP_DELAY 7  /* send */
#define SP_REVERB 8 /* send */
#define SP_SAMPLE 9 /* pool index (every trig locks it) */
#define SP_START 10 /* Sample Start / End: 0 .. SP_POS_MAX */
#define SP_END 11
#define SP_MICROTUNE 12
#define SP_ATTACK 13
#define SP_DECAY 14
#define SP_REPEAT_TYPE 16
#define SP_CHANCE 18 /* stock's condition (chance.c adds two more) */
#define SP_ACTION 19
#define SP_MICROMOVE 20 /* +-11 */
#define SP_DEVICE 9  /* synth / MIDI trig: its device (synth engine, Jack / USB channel) */
#define SP_CHORD 10  /* synth / MIDI trig */
#define SP_PATCH 15  /* synth trig: its patch (stock keeps it but never plays it: patchsw.c) */
#define SP_POS_MAX 32767
#define DEV_USB0 16   /* SP_DEVICE values: 0..15 MIDI Jack channels, 16..31 USB channels, then the synths (Play+) */
#define DEV_SYNTH0 32
#define DEV_SYNTH_N 3

/* ---- menu items, submenus, the menu screen (vtable 0x600860d4: +0x08 hide FUN_60104e30, +0x0c update FUN_601057c0) */
#define SUBMENU_SIZE 0x5c    /* item sizes (operator new) */
#define ACTION_SIZE 0x38
#define OPTION_SIZE 0x60     /* option row (Settings > Grid Brightness style) */
#define IT_PARENT 0x04       /* item: its submenu */
#define IT_TYPE 0x08         /* item: u8, IT_* below */
#define IT_VT_DELETE 0x04    /* item vtable: the deleting destructor (a text row's) */
#define IT_SUBMENU 0         /* item types */
#define IT_TEXT 1
#define IT_ACTION 2
#define IT_OPTION 3
#define IT_MODEL 5
#define IT_VT_VALUE 0x0c     /* item vt: its value text */
#define SUB_N 0x0c           /* submenu: its row count */
#define SUB_ROWS 0x28        /* submenu: std::vector<item *> (begin, end, capacity end) */
#define SUB_LABELS 0x34      /* submenu: std::vector<const char *>, the rows' labels */
#define SCR_ROOT 0x30        /* menu screen: the root item (its rows are the categories) */
#define SCR_VT_UPDATE 0x0c   /* menu screen vt: (scr) update (FUN_601057c0) */
#define SCR_DISP 0x04        /* display manager */
#define SCR_VISIBLE 0x28     /* u8, 1 while shown */
#define SCR_SUBMENU 0x2c     /* submenu item being shown */
#define SCR_CTX 0x34         /* menu controller */
#define SCR_LIST_SLOT 0x3c   /* display slot of the item list widget */
#define SUBMENU_BUILDER 0x44 /* pointer-to-member {ptr, adj} */
#define IT_VT_INDEX 0x10     /* option item vt: (item) -> the chosen index (low byte) */
#define SUB_CURSOR 0x54      /* highlighted row */

/* ---- the file browser screen (Play+ vtable 0x6008608c; also the pool view, View Sample Pool) ------------------- */
#define BR_MODE 0x50       /* 2 / 3 = a file list */
#define BR_LIST_CUR 0x54   /* the pool view's cursor (and Load Wav's folder picker's) */
#define BR_LIST_N 0x58     /* the pool view's rows */
#define BR_CURSOR 0x5c     /* the file list's cursor */
#define BR_ROWS 0x60       /* the file list's rows */
#define BR_NAMES 0x68      /* char *[BR_ROWS]: a folder starts with '/', "/.." = up */
#define BR_PATH 0x6c       /* the folder shown */
#define BR_MARKS 0x270     /* u8 per row: picked for loading */
#define BR_NMARKS 0x274
#define BR_POOL_SLOTS 0x28c /* the pool view: the shown rows' pool slots (inside a folder) */
#define BR_FOLDERS 0x294   /* u8: a folder list is up (the pool view's top level; Load Wav's folder picker) */
#define BR_TITLE 0x295     /* its title ("SD/Samples") */
#define BR_SLOTS 0x2e8     /* display slots of its list and two labels (u32 x 3) */

/* ---- the name keyboard screen (Play+ vtable 0x6007baac) ----------------------------------------------------- */
#define KB_SLOTS 0x40   /* display slots of its text field and key grid (u32 x 2) */
#define KB_NEXTCAP 0x4a /* the next letter is a capital */
#define KB_NAME 0x50    /* the name (+0x58 its room) */
#define KB_KEY 0x60     /* the key under the cursor */
#define KB_CAPS 0x64    /* Caps Lock */
#define KB_TCUR 0x6c    /* the text cursor */

/* ---- parameter screen (knob pages) and Perform's screen ------------------------------------------------------ */
#define PSCR_ACTIVE 0xc8 /* which of the page's two parameters is active (0 top, 1 bottom) */
#define PSCR_SLOTS 0xdc  /* its 6 widget slots: name 1/2, value 1/2, bar 1/2 (u32 each) */
#define PERF_SLOTS 0x2c  /* Perform's 3 widget slots: name, value, bar (u32 each) */

/* ---- display manager (vtable 0x60076b88; FUN_600ab198 composes frames from DISP_SLOTS cached widgets) -------- */
#define DISP_CREATE 0x00   /* (disp, type, u32 desc[9]) -> slot */
#define DISP_DESTROY 0x04  /* (disp, slot) */
#define DISP_REFRESH 0x08  /* (disp, slot): queue a re-render */
#define DISP_COMMIT 0x0c   /* (disp): no frame until what is queued now is drawn (hold, mark) */
#define DISP_FLUSH 0x14    /* (disp): run until the queue and the coprocessor are idle */
#define DISP_SHOW 0x24     /* (disp, slot) */
#define DISP_HIDE 0x28     /* (disp, slot) */
#define DISP_TABLE 0x08    /* widget *[DISP_SLOTS] */
#define DISP_SLOTS 50
#define DISP_STATE 0x14     /* u8: 0 idle, 1 a widget being cached, 2 a frame to compose */
#define DISP_HOLD 0x15      /* u8: the frame waits for the queue to reach DISP_MARK */
#define DISP_MARK 0x18
#define DISP_QHEAD 0x20     /* its render queue: head, tail */
#define DISP_QTAIL 0x24
#define DISP_PWM_DIRTY 0x38 /* apply the wanted backlight duty on the next pass */
#define DISP_PWM_WANT 0x3c  /* wanted REG_PWM_DUTY 0..128 (+0x40 = current) */

/* ---- display widgets ----------------------------------------------------------------------------------------- */
#define WIDGET_TYPE_RECT 9 /* 0x38-byte gradient rect, all setters no-ops */
#define WG_FLAGS 0x0c      /* WG_VISIBLE */
#define WG_VISIBLE 1
#define WG_COLORS 0x30     /* colour set: {text, fill, ...} */
/* the toast object (UI manager + UI_TOAST): +0x00 disp, the display slots of its box, text and progress bar (type 6),
 * +0x19 the message (FUN_600d99c0 copies it there; not for a progress: read the text widget) */
#define TOAST_BOX 0x0c
#define TOAST_TEXT 0x10
#define TOAST_BAR 0x14
#define WG_FILL 0x01000000 /* text class: a fill W_FILL_W px wide from the left, colour set [3] (stock's progress) */
#define W_TEXT 0x10        /* text pointer (desc[0]) */
#define W_BAR_VALUE 0x18   /* bar widget: the raw parameter value it shows */
#define W_FILL_W 0x18      /* text class: WG_FILL's width (Play+ FUN_600d928c: the middle soft key, the playhead x 104) */
#define W_X 0x1c
#define W_Y 0x20
#define W_W 0x24
#define W_H 0x28

/* ---- sample pool (project + PROJ_POOL) and its entries ------------------------------------------------------- */
#define PROJ_POOL 0x418
#define POOL_ENTRIES 0x04 /* -> entry[POOL_SLOTS], POOL_ENTRY_SIZE bytes each */
#define POOL_META 0x08    /* -> folder index per pool slot, u32[256] (folder count +0x400) */
#define POOL_DATA 0x0c    /* its data (16-bit samples) start here */
#define POOL_CAP 0x10     /* capacity in 16-bit samples (FUN_600ca0c0) */
#define POOL_USED 0x14    /* the next free byte */
#define POOL_FOLDERS 0x400 /* pool meta: folder count, the names char[POOL_FOLDER_MAX][POOL_NAME_LEN] at POOL_NAMES */
#define POOL_FOLDER_MAX 20
#define POOL_NAMES 0x404
#define POOL_NAME_LEN 17
#define POOL_ENTRY_SIZE 0x38
#define POOL_SLOTS 255
#define ENT_CH_BEGIN 0x00 /* std::vector<s16*>: one planar int16 buffer per channel */
#define ENT_CH_END 0x04
#define ENT_FRAMES 0x0c   /* length in frames */
#define ENT_RATE 0x10     /* float, Hz */
#define ENT_NAME 0x14     /* NUL-terminated */

/* ---- pattern manager (app + APP_PATMGR, target.h), sequencer, the playing buffer, the project ---------------- */
#define PM_PROJECT 0x00 /* pm[0]: project */
#define PM_PLAYING 0x1c /* pm[7]: pattern playing now (0-based) */
#define PM_QUEUED 0x28  /* pm[10]: queued switch, -1 = none */
#define SEQ_VT_PLAY_BUF 0x08  /* (seq) -> pattern buffer being played */
#define SEQ_VT_PLAYING 0x28   /* (seq) -> bool */
#define BUF_VT_SET_TEMPO 0x08 /* (buf, float bpm): the playing tempo (FUN_600db228) */
#define BUF_PLAYHEAD 0x24     /* u32: track 1's current step in that buffer */
#define RND_AMOUNT 0x30       /* the randomizer: its live amount, float 0..1 */
#define BUF_STEP_SIZE 0x2a    /* a step in the buffer (BUF_STEP0, BUF_TRACK_STRIDE: target.h) */
/* FreePlay's chance conditions 2 / 3 and lock-only live inside the step, so stock copies, saves, undoes and switches
 * variations with it (chance.c; its step clipboard keeps only params 0..20: hooks.c). Param 21's byte has no stock user
 * but isn't clean: stock leaves it as it found it (Polyend's projects and trigs made on the hardware hold junk there,
 * 2026-12-13); stock's own locks use mask bits 0..20 and never set 21..30 (Play+ RE 2026-12-02, docs/RE_NOTES.md) */
#define STEP_ACT 0x23         /* u8: param 19, the action (its lock: mask bit 19) */
#define STEP_CX2 0x25         /* u8: the pairs' number, bits 0..7 (chance.c cfw_cx_get; param 21's byte, its row's lo -128
                               * so stock's pattern load keeps bit 7: target.json) */
#define STEP_MASK 0x26        /* u32, unaligned: lock bits 0..30, the trig bit 31 */
#define MASK_CXALL 0x7fe00000u /* every bit of them and lock-only (mask bits 21..30) */
#define MASK_CXTL (1u << 28)  /* lock only */
#define BUF_CTX 0x98          /* per track {instrument, mixer, slot} */
#define PROJ_NAME 0x2c          /* char[PROJ_NAME_LEN]: open project name (FUN_600cd1d4) */
#define PROJ_NAME_LEN 0x20
#define PROJ_DELAY_PRESET 0x4c  /* u32 */
#define PROJ_REVERB_PRESET 0x50 /* u32 */
#define PROJ_LIMITER_PRESET 0xd8 /* u32 */
#define PROJ_DIR 0xe4           /* char[0x100]: its folder, "/" if never saved */
#define PROJ_SCALE 0x1e4        /* u32: Menu > Scales type */
#define PROJ_ROOT 0x1e8         /* u32: its root note (0 = C) */
#define PROJ_TEMPO 0x1f0        /* float BPM (SetParameter "tempo" writes it, 0x600d4bd4); the settings block New Project
                                 * clears runs from here to PROJ_POOL */
#define PROJ_SCALE_FILTER 0x1f8 /* u8: Scale Filter on */
#define PROJ_SATURATION 0x1fc   /* u8 */
#define PROJ_CC 0x201           /* MIDI > CC Mapping: 8 bytes a channel (FUN_600e7cf8) */
#define PROJ_FX_CUSTOM_SET 0x301 /* u8: the custom values below are set (stock fills them from the presets otherwise) */
#define PROJ_FX_CUSTOM 0x304    /* s32[4] reverb + s32[5] delay custom preset values, saved with the project */
#define SCALES 39               /* stock's scale types (fw_scale_masks) */

/* ---- sample instrument and its reader (the rest of the reader: RD_*, target.h) ------------------------------- */
#define INST_READER 0xd8
/* its filter node (at SVF_IN_INST; the per-board fields SVF_*: target.h) */
#define NODE_G 0x18      /* float g (cfw_svf_freq) */
#define NODE_DAMP 0x1c   /* int damping, 2^30 / Q (stock's param apply: Q 0.7 .. 5) */
#define NODE_G_LAST 0x20 /* g / r of the last block */
#define NODE_R_LAST 0x24
#define NODE_CH 0x28     /* the channel states, 16 bytes each (SVF_CHANS) */
#define RD_ACTIVE 0x18 /* u8 sounding */
#define RD_DATA 0x1c   /* s16 * left channel */

#define AUDIO_BLOCK 128      /* frames the audio callback renders at a time */
#define AUDIO_OUT_FRAMES 256 /* fw_audio_out (symbols.ld): 2 x AUDIO_BLOCK interleaved int16 stereo frames */

/* ---- FatFs (the firmware's R0.14, LFN): open modes, attributes, the FILINFO the directory reads fill ----------- */
#define FA_READ 0x01
#define FA_WRITE 0x02     /* an existing file, no truncation */
#define FA_WRITE_NEW 0x0a /* FA_WRITE | FA_CREATE_ALWAYS, as the firmware's writers use */
#define AM_HID 0x02
#define AM_DIR 0x10
#define DIR_SIZE 0x60     /* a DIR (the firmware allocates 0x50) */
#define FNO_SIZE 0x120    /* FILINFO: fsize (u64) +0, fdate, ftime, fattrib +0xc, altname, fname +0x1a */
#define FNO_ATTR 0x0c
#define FNO_NAME 0x1a
#define SD_DRIVE 2         /* FatFs volume "2:", the SD card (its disk_read drive) */
#define FILE_OBJ_SIZE 0x70 /* the firmware's File wrapper around a FIL */
#define FILE_FIL 0x68      /* its FatFs FIL *, 0 = closed */
#define FIL_FS 0x00        /* FatFs FIL: FATFS *, the file's size (low word) +0x10, fptr (u64) +0x38, clust +0x40 */
#define FIL_SIZE 0x10
#define FIL_FPTR 0x38
#define FIL_CLUST 0x40
#ifndef FSYS_BUF
#define FSYS_BUF 0x10      /* the firmware's file system object (stream.c FS_*): its 10 KB copy buffer (K66 +0x20) */
#endif

#endif
