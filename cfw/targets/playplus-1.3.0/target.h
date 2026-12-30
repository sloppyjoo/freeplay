/* Play+ 1.3.0: what FreePlay needs that is particular to this board: the features built here, where their state
 * lives, and the firmware layouts that differ from the Play's. The layouts every board shares: src/layout.h.
 * Verified in docs/RE_NOTES.md; change addresses only together with symbols.ld. */
#ifndef TARGET_H
#define TARGET_H

#define CFW_VERSION_STRING "1.3.0-FreePlay1.0.7"

/* ---- features built on this board (everything else is built on every board) ---------------------------------- */
#define CFW_FAST_EVE 1   /* the display bus without the NXP driver per byte (perf.c) */
#define CFW_PERF 1       /* main-loop speed-ups for stock idle checks (perf.c) */
#define CFW_DEBUG_DUMP 1 /* Shift + Back held 3 s: /FreePlay/debug.txt */
/* (Settings > Self Test: test images only, CFW_TEST=1 cfw/tools/build.py sets CFW_SELFTEST: selftest.c) */
#define PATCH_EDIT       /* Edit patch in the new look (patchedit.c) */
#define SYNTH_ED         /* the patch editor on the 15 knobs (synthed.c; SAMPLE on a synth track's home) */
#define PATCH_STEP       /* synth presets per step (patchsw.c) */
#define SYNTH_MFX        /* MIDI FX on synth tracks: the synths' input hooked (hooks.c cfw_synth_in, midifx.c) */
/* the timing measurement build (measure.c): the board, and the clock / FlexRAM / memory controller registers it records
 * (PLL_ARM, PLL_SYS, PFD_528, CACRR, CBCDR, CBCMR, CSCMR1, CSCDR1, GPR14 / 16 / 17, FlexSPI MCR0, SEMC MCR / SDRAMCR0..3) */
#define MEAS_BOARD "playplus-1.3.0"
#define MEAS_OCRAM_SIZE 0x8000 /* stock's one FlexRAM OCRAM bank; nothing answers behind it (hardware, 2026-11-29) */
#define MEAS_CLOCK_REGS 0x400D8000u, 0x400D8030u, 0x400D8100u, 0x400FC010u, 0x400FC014u, 0x400FC018u, 0x400FC01Cu, 0x400FC024u, 0x400AC038u, 0x400AC040u, 0x400AC044u, 0x402A8000u, 0x402F0000u, 0x402F0040u, 0x402F0044u, 0x402F0048u, 0x402F004Cu
#define USB_IN_REBASE    /* USB Audio: stock's IN side, its block queued at the callback's start, its balance zeroed while
                          * its stream syncs (hooks.c cfw_audio_pre) */

/* ---- memory -------------------------------------------------------------------------------------------------- */
/* ext region: code past the image end (new HEX records, target.json "ext"); used only when intact */
#define CFW_EXT_BASE 0x60190B00u
#define CFW_EXT_MAGIC 0x58574643u /* "CFWX" */
#define CFW_EXT_MAX 0x40000u      /* 256 KB; the space test fills the block to 140 KB */
#define CFW_UI_RAM_SIZE 0x400u    /* cfw_ui_ram 0x20002300..0x20002700 */
#define CFW_POOL_ARENA 0x10000u /* FreePlay's states (cfw_state_new: pages, MIDI FX, USB Audio ...): the top 64 KB of the sample
                                 * pool (hooks.c). Not stock's DTCM heap: a few KB left there, which stock's file opens need
                                 * (its operator new hangs when it runs out); not OCRAM2: no data there on the Play+ */
#define CFW_STREAM_RESERVE 0x134000u /* stream.c's state above the arena (1.19 MB of the pool: rings 512 KB, trig starts
                                      * 384 KB, table 239 KB) */

/* ---- layouts particular to this firmware --------------------------------------------------------------------- */
#define APP_MENU_CTX 0x4460 /* the menu controller (layout.h MENU_CTX_*) inside the app */
#define APP_PATMGR 0x4430   /* pattern manager inside the app (ctor FUN_600db0d4) */
#define UI_TOAST 0x148      /* UI manager: toast widget for fw_toast_show */
#define UI_CUR_SCREEN 0x300 /* UI manager: currently shown screen */
#define LED_DIRTY 8         /* pad-LED state machine: its "changed" flag (hooks.c cfw_led_send) */
#define UIM_CHROME_SHIFT 0  /* UI manager: chrome slot fields as found here (chrome.c) */
#define USB_SLOTS 0x2c      /* USB storage screen (vtable 0x6007b850): display slots of its two texts (u32 x 2) */
#define EXPORT_STEMS 13     /* File > Export stems: TRACK1..8, SYNTH1..3, DELAY, REVERB */
#define ST_MAXCH 2          /* channels a pool sample keeps (stream.c) */

/* the playing buffer and the sample reader (mod.c): track t's step k at BUF_STEP0 + t x BUF_TRACK_STRIDE + k x
 * BUF_STEP_SIZE */
#define BUF_STEP0 0x144
#define BUF_TRACK_STRIDE 0xbb4
#define INST_PITCH 0x1b0    /* the sample instrument's pitch: s32 base in cents (note x 100 - 6000, set at note on, 0x60112ca0);
                             * the Note target (5) adds to it */
#define BUF_TRACK0 0x10     /* track t's object at BUF_TRACK0 + t x BUF_TRACK_STRIDE (its steps follow) */
#define SEQ_BUF0 0x0c       /* the sequencer's two pattern buffers: SEQ_BUF0 and + SEQ_BUF_STRIDE; the shown one is the
                             * selection's pattern view, the other holds a queued pattern (RE_NOTES "Sequencer") */
#define SEQ_BUF_STRIDE 0xbb50
#define RD_START 0x2c      /* frames, low .. high (swapped for reverse) */
#define RD_END 0x30
#define RD_BLOCK0 0x34     /* the same / 128 */
#define RD_BLOCK1 0x38
#define RD_REVERSE 0x3d    /* u8 */
#define RD_STEP 0x40       /* pitch step (float, frames a frame) */
#define RD_POS 0x48        /* frame now */
#define RD_ATTACK_END 0x60 /* block the fade in ends */
#define RD_DECAY_START 0x64
#define RD_GAIN 0x68       /* 16.16, this block */
#define RD_LEVEL 0x56      /* s16: the output level the block ramps from (to RD_GAIN x the volume), stored back */

/* sample-track filter node (svf.c, RE_NOTES "Audio engines"): in the sample instrument at SVF_IN_INST */
#define SVF_IN_INST 0x148
#define SVF_MODE 0x4c    /* u8 stock mode (0 off, 1 LP, 2 HP); +1 last rendered (svf.c), +3 active */
#define SVF_DRIVE 0x50   /* overdrive amount (int, != 0 = on) */
#define SVF_CHANS 2      /* channel states at +0x28, 16 bytes each */
#define READER_BITS 0x6e /* u8, the sample reader's padding before the filter node: the Bit Depth value (svf.c cfw_crush_bits) */

/* ---- synths (this board only): manager, patches, the stock patch editor; RE_NOTES "Synth patch RE" ------------ */
#define MENU_CTX_SYNTH_SLOT 0x40 /* synth slot of the open synth submenu (set by its builder) */
#define APP_SYNTHMGR 0x270c      /* synth manager inside the app */
#define APP_PATCH_NAMES 0x4358   /* the project's patch name per synth slot (project app + 0x3ff0, + 0x368): char[0x20], every 0x30 */
#define SYNTHMGR_STORE 0xcb4     /* its patch store */
#define INST_PATCH 0x5a4         /* a synth instrument's patch (setPatch writes it) */
#define SYNTH_SLOTS 3
#define SYNTH_SLOT_SIZE 0x438
#define SLOT_INST 0x04           /* the synth's instrument (+0: its model) */
#define SLOT_PATCH 0x0c          /* shared_ptr<PolySynth::Patch>: the raw pointer, the control block at SLOT_PATCH_CB */
#define SLOT_PATCH_CB 0x10
#define SLOT_PATCH_NAME 0x14     /* std::string: the patch's name (+0 data, +4 length) */
#define SLOT_MODIFIED 0x435      /* u8: patch changed, saved by FUN_600dba20 */
#define PATCH_VT_GET_VALUE 0x00  /* (out*, this, id): raw value, tiny_optional<float> */
#define PATCH_VT_GET_MAPPED 0x04 /* (out*, this, id): edit-mapped value 0..1, tiny_optional */
#define PATCH_VT_SET_MAPPED 0x08 /* (this, id, const float *v, source) */
#define PATCH_VT_SET_VALUE 0x10  /* (this, id, const float *v, source) */
#define PATCH_VT_BATCH_BEGIN 0x1c
#define PATCH_VT_BATCH_END 0x20
#define PATCH_VT_METADATA 0x50   /* -> Metadata, +0 std::vector<Param> */
#define PATCH_SRC_KNOB 0
#define META_SECTIONS 0x50       /* Metadata: std::vector<Section> (the editor's sections) */
#define PARAM_SIZE 0x38          /* a patch parameter's metadata (Param) */
#define PARAM_NAME 0x00          /* std::string: +0 data, +4 length */
#define PARAM_MIN 0x1c           /* __fp16 */
#define PARAM_MAX 0x1e           /* __fp16 */
#define PARAM_IS_ENUM 0x22
#define PARAM_FORMAT 0x28        /* std_function (cfw.h): the value text (out std::string, its storage, patch, float *) */
#define PARAM_INVALIDATES 0x24   /* bool: changing it rewrites other params' metadata (LFO Sync) */
#define SEC_SIZE 0x48            /* Section: +0 name (std::string), +0x3c std::vector<{u32 kind, u32 id}> items */
#define SEC_NAME 0x00            /* std::string */
#define SEC_ITEMS 0x3c
#define SEC_ITEM_SIZE 8          /* an item: {u32 kind, u32 id} */
#define SEC_ITEM_ID 4
#define ITEM_PARAM 1             /* item kind: a parameter */
#define META_PARAMS 0x00         /* Metadata: std::vector<Param> */
#define PARAM_DEFAULT 0x18       /* float */
#define PE_SEC 0x2c              /* patch editor screen (vtable 0x6008624c): section, page in it (9 params a page) */
#define PE_SUB 0x30
#define PE_CELL0 0x34            /* 3 x 3 cells, PE_ROW / PE_CELLSZ apart: +0/4/8 display slots (label, value, bar) */
#define PE_ROW 0xf0
#define PE_CELLSZ 0x50
#define C_LABEL 0x0c             /* cell: label (char *), value text (char *), bar value (float) of C_RANGE (u32) */
#define C_VALUE 0x24
#define C_POS 0x3c
#define C_RANGE 0x40
#define C_ID 0x48                /* parameter id */
#define C_USED 0x4d              /* u8: the cell has a parameter */
#define C_TURN 0x4e              /* u8: being turned (stock shows the value) */
#define PE_TITLE 0x304           /* the title's display slot */
#define PE_MGR 0x320             /* synth manager, slot */
#define PE_SLOT 0x324
#define PE_CTX 0x328             /* the menu ctx its Back captured */

#endif
