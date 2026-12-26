/* Play 1.6.0, RT1062 image: what FreePlay needs that is particular to this board: the features built here and where
 * their state lives. The firmware's layouts: ../play160.h (both Play images), src/layout.h (every board). Verified in
 * docs/RE_NOTES.md ("Play 1.6.0 port"); change addresses only together with symbols.ld. */
#ifndef TARGET_H
#define TARGET_H
#include "../play160.h"

#define CFW_VERSION_STRING "1.6.0-FreePlay1.0.4"

/* (ITCM 0x3000..0x8000 held the SD module rt.mod until RC10; nothing of FreePlay's runs there now) */
#define CFW_IS_CODE(a) (((a) >= 0x60000000u && (a) < 0x61000000u) || ((a) >= 0x3000u && (a) < 0x8000u))

/* ---- features built on this board (everything else is built on every board) ---------------------------------- */
#define CFW_FAST_EVE 1   /* the display bus without the NXP driver per byte (perf.c) */
#define LED_DIRTY 8      /* pad-LED state machine: its "changed" flag (hooks.c cfw_led_send) */
#define CFW_PERF 1       /* main-loop speed-ups for stock idle checks (perf.c) */
#define CFW_DEBUG_DUMP 1 /* Shift + Back held 3 s: /FreePlay/debug.txt */
/* the timing measurement build (measure.c): the board, and the clock / FlexRAM / flash controller registers it records
 * (PLL_ARM, PLL_SYS, PFD_528, CACRR, CBCDR, CBCMR, CSCMR1, CSCDR1, GPR14 / 16 / 17, FlexSPI MCR0, SEMC MCR /
 * SDRAMCR0..3: the sample pool is in SDRAM here too) */
#define MEAS_BOARD "play-1.6.0-rt"
#define MEAS_OCRAM_SIZE 0x8000 /* stock's one FlexRAM OCRAM bank (GPR17 below); nothing behind it */
#define MEAS_CLOCK_REGS 0x400D8000u, 0x400D8030u, 0x400D8100u, 0x400FC010u, 0x400FC014u, 0x400FC018u, 0x400FC01Cu, 0x400FC024u, 0x400AC038u, 0x400AC040u, 0x400AC044u, 0x402A8000u, 0x402F0000u, 0x402F0040u, \
    0x402F0044u, 0x402F0048u, 0x402F004Cu
#define USB_AUDIO_DEV    /* Settings > USB Audio: stock's half device completed (usbdev.c; registered at start-up, off by
                          * default); Menu > USB Audio (usbaudio.c) runs over it */
#define BOOT_COMPACT     /* the FreePlay animation's compact form (bootanim.h) */

/* ---- memory -------------------------------------------------------------------------------------------------- */
/* ext region: code past the image end (new HEX records, target.json "ext"); used only when intact */
#define CFW_EXT_BASE 0x600D9100u
#define CFW_EXT_MAGIC 0x58574643u /* "CFWX" */
#define CFW_EXT_MAX 0x10000u
#define CFW_UI_RAM_SIZE 0x280u /* cfw_ui_ram 0x20001480..0x20001700 (the DTCM gap below cfw_ram) */
#define CFW_STREAM_RESERVE 0xC4000u /* stream.c's state at the top of the sample pool (784 KB: rings 256 KB, trig starts
                                     * 192 KB, table 239 KB) */
#define CFW_RAMG_ZERO {0x4ada8u, 42800u} /* display RAM of the Play+ synth logos stock no longer loads (freed): zeroed at boot */
/* FlexRAM (stock's start-up code sets GPR17 0xaaaaaab9): ITCM 32 KB (rt.mod), OCRAM 32 KB at 0x20200000 (stock's),
 * DTCM 448 KB. Nothing behind 0x20208000: what FreePlay kept there read back 0 on the user's Play (2026-12-13: USB
 * Audio stayed off, no self test, its states fell into stock's heap). */
#define CFW_POOL_ARENA 0x10000u /* FreePlay's states (hooks.c cfw_state_new): the top of the sample pool, as on the Play+ */
/* there from start-up (USB Audio registers at ~40 ms, the pool comes at ~1.8 s): the About picture at the top of the
 * DTCM stock's heap may grow into (target.json: its end 0x2004e600); USB Audio's device side in the 64 KB of DTCM above
 * stock's stack (from 0x20060000 down; GPR14 0x00aa0000 / GPR17 0xaaaaaab9 on the device: DTCM ends at 0x20070000) */
#define BOOT_BUF 0x2004e600u   /* the About animation's 2-bit picture (bootanim.c, 6608 B), below the stack's 64 KB */
#define USBD_STEMS 0x20060000u /* usbdev.c: the stems, s16 [128][22] (the Play+'s render buffer's layout less its synths) */
#define USBD_LPTR 0x20061600   /* the codec's L for this block (the profiler start's r4; hooks.c), no suffix: also asm */
#define USBD_STATE 0x20061610u /* usbdev.c's state and rings (53356 B), up to the end of DTCM */

/* stock has no USB audio input on the Play: usbdev.c's */
#define fw_usb_in_mix cfw_usbd_in_mix
#define fw_usb_stems ((const s16 *)USBD_STEMS)

#endif
