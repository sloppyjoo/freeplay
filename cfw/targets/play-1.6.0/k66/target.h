/* Play 1.6.0, Kinetis K66 image: what FreePlay needs that is particular to this board: the features built here, what
 * runs from the SD module, and where their state lives. The firmware's layouts: ../play160.h (both Play images),
 * src/layout.h (every board). Verified in docs/RE_NOTES.md ("Play 1.6.0 port"); change addresses only together with
 * symbols.ld. */
#ifndef TARGET_H
#define TARGET_H
#include "../play160.h"

#define CFW_VERSION_STRING "1.6.0-FreePlay1.0.4"

/* K66 memory (see src/cfw.h): SRAM_L + SRAM_U 0x1FFF0000..0x2002FFFF, FlexBus RAM 0x70000000 (32 MB); program flash
 * 0x00000000..0x000FFFFF (0 itself is never a valid pointer) */
#define CFW_IS_RAM(a) (((a) >= 0x1FFF0000u && (a) < 0x20030000u) || ((a) >= 0x70000000u && (a) < 0x72000000u))
#define CFW_IS_CODE(a) ((a) >= 0x00000400u && (a) < 0x00100000u)

/* ---- features built on this board (everything else is built on every board) ---------------------------------- */
#define CFW_FAST_EVE_K66 1 /* the display bus without the generic DSPI driver per byte (perf.c) */
#define CFW_PERF_COUNT 1   /* the selected-step count without empty words (perf.c) */
#define USB_AUDIO_K66      /* Settings > USB Audio: a USB Audio 1.0 function added to Teensyduino's stack (usbk66.c);
                            * Menu > USB Audio (usbaudio.c) runs over it; RE_NOTES "K66 USB audio" */
#define BOOT_COMPACT       /* the FreePlay animation's compact form (bootanim.h) */
#define CFW_NO_DCACHE      /* the Cortex-M4: no data cache to clean before the card's DMA (usbaudio.c) */
/* No ext region: cfw_ext_ok() is always true. The appended records (target.json append) start with a header
 * {magic, length, sum of the words after}; the hooks in stock flash reach FreePlay's code only through stubs in the
 * Auto Name room that check it first (guard.c, build.py "guard"): without the records the Play runs as stock.
 * (The block's address and limit: symbols.ld cfw_guard_block / cfw_guard_limit = target.json append.at / .limit.) */
#define CFW_GUARD 1
#define LED_DIRTY 0xc /* pad-LED state machine: its "changed" flag (hooks.c cfw_led_send; RT: 8) */
#define FSYS_BUF 0x20 /* the file system object's 10 KB copy buffer (stock's copy 0x7bf4; RT / Play+: 0x10) */
#define CFW_GUARD_MAGIC 0x47465043u  /* append.magic ("CPFG") */
#define CFW_GUARD_COOKIE 0x1fff90fcu /* the last word of cfw_ram's 256 B window, past struct cfw_state */

/* ---- memory -------------------------------------------------------------------------------------------------- */
#define CFW_UI_RAM_SIZE 0x400u /* cfw_ui_ram 0x1FFF9100..0x1FFF9500 (SRAM_L tail, after cfw_ram) */
#define CFW_STREAM_RESERVE 0xC4000u /* streaming's state (784 KB) */
/* The top of the sample pool (stock: data 0x704D900C, 14233402 samples, end 0x71FFEE80, virtual K66 2026-12-01): a
 * 32-byte header, then streaming's state (stream.c); streamk.c cfw_res_take */
#define ST_POOL_END 0x71ffee80u
#define ST_STATE_AT 0x71f3ae80u /* ST_POOL_END - CFW_STREAM_RESERVE (streamk.c asserts it) */
#define ST_RES_BASE 0x71f3ae60u
/* the SRAM_L tail stock never writes: */
#define USB_STATE 0x1fff8780u /* usbaudio.c's state (1636 B) */
#define MFX_STATE 0x1fff8e00u /* midifx.c's state (444 B of 512; cfw_mfx_state, symbols.ld) */
#define BOOT_BUF 0x1fff9500   /* the FreePlay animation's 2-bit picture (bootanim.c, 6.6 KB) */
#define USBK_CFG 0x1ffffa00u   /* usbk66.c's config descriptor, built at start-up (363 B) */
#define USBK_STATE 0x1ffffc00u /* usbk66.c's state and USB buffers (~0.8 KB), up to the end of SRAM_L */

/* ---- USB Audio, stereo (usbaudio.c's pages over usbk66.c) ---------------------------------------------------- */
#define USB_OUT_CH 2  /* the computer gets the Play's output only (full speed) */
#define USBK_L fw_audio_l /* the render callback's L / R blocks (symbols.ld) */
#define USBK_R fw_audio_r
#define fw_usb_in_mix cfw_usbd_in_mix
#define USB_STEM(i, c) ((c) ? r : l)[i] /* the Outputs meters: the output itself (usbaudio.c cfw_usb_mix) */

#endif
