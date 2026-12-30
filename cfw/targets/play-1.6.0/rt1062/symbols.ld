/* Play 1.6.0, RT1062 image (0x60020000..0x600D9064): firmware symbols used by CFW patches.
 * Found by matching the Play+ 1.3.0 code (identical instruction shapes); evidence in
 * docs/RE_NOTES.md "Play 1.6.0 port". Functions carry the Thumb bit. */

/* functions */
fw_operator_new        = 0x60021df5; /* thunk -> malloc 0x60024894 */
fw_alloc_failed        = 0x600248a6; /* stock's malloc wrapper 0x60024894: the allocation came back empty; with the flag set it lights all 160 pads red and stops (b . at 0x600248d0); tests only */
fw_alloc_raw           = 0x60077a91; /* the allocator the malloc wrapper calls (0, size) -> block or 0, no red pads; tests only */
fw_menu_submenu_init   = 0x600591b1; /* (item, parent, label, builder_ptr, builder_adj) */
fw_menu_action_init    = 0x600596b1; /* (item, menu, label, std::function*, flag) */
fw_menu_option_init    = 0x6005abe5; /* 0x6005abe4(item 0x60, menu, label, u32 *val, max index, labels[], std::function *on_change): stock option row ("Grid Brightness  High") */
fw_menu_build_root     = 0x60059295; /* stock root "Menu" builder */
fw_menu_build_samples  = 0x600598e9; /* stock "Samples" builder */
fw_menu_close          = 0x60058a75; /* (ctx) */
fw_fn_manager_word     = 0x6005723d; /* std::function manager, 1-word capture */
fw_undo_push           = 0x6005d4f9; /* (ctrl+0x23a8, label) */
fw_toast_show          = 0x6004ffe9; /* (ui+0x144, msg) */
fw_audio_irq_off       = 0x60028209; /* NVIC ICER0 = 1 */
fw_audio_irq_on        = 0x600281fd; /* NVIC ISER0 = 1 */

/* data */
fw_edit_lock_depth     = 0x2000e320; /* audio-IRQ edit lock nesting counter */
cfw_ram                = 0x20001700; /* 256 B scratch in the unused DTCM gap 0x20001478..0x200017FF */
cfw_ui_ram             = 0x20001480; /* 0x280 B of the same gap: UI kit state (ui.h) */
/* FreePlay's fixed RAM (target.h, 2026-12-13: none in OCRAM past stock's 32 KB, GPR17) */
cfw_ocram              = 0x20200000; /* stock's OCRAM, its 32 KB (GPR17; measure.c reads it) */
cfw_ocram_end          = 0x20208000; /* its end (CFW_IS_RAM's bound, cfw.h) */
cfw_boot_buf           = 0x2004e600; /* BOOT_BUF: the About picture (bootanim.c, 6604 B) */
cfw_boot_done          = 0x2004ffcc; /* BOOT_BUF + 6604: its frame count */
cfw_usbd_stems         = 0x20060000; /* USBD_STEMS: usbdev.c's stems, above stock's stack */
cfw_usbd_lptr          = 0x20061600; /* USBD_LPTR: the codec's L for this block (hooks.c) */
cfw_usbd_state         = 0x20061610; /* USBD_STATE: usbdev.c's state and rings, up to DTCM's end 0x20070000 */
cfw_usbd_menu_val      = 0x20061618; /* USBD_STATE + 8: its Settings row value (cfw_usbd_menu) */
fw_eve_rd32            = 0x60020ef5; /* Play+ FUN_600a9d9c(addr) -> u32: one EVE read in its own transfer (same code) */

/* slice preview (sliceview.c), found with cfw/tools/sigmatch.py against Play+ 1.3.0 */
fw_menu_screen_update  = 0x6006a2cd; /* menu screen vtable 0x600ceecc +0x0c (Play+ FUN_601057c0) */
fw_menu_screen_hide    = 0x60069a49; /* vtable +0x08 (Play+ FUN_60104e30) */
fw_browser_update      = 0x6006864d; /* browser screen vtable 0x600cee84 (Play+ 0x6008608c) +0x0c update(scr) */
fw_browser_hide        = 0x60067e19; /* browser screen vtable 0x600cee84 (Play+ 0x6008608c) +0x08 hide(scr) */
fw_browser_mem         = 0x60067f35; /* browser: its memory bar + label shown (Play+ FUN_6010331c) */
fw_kb_update           = 0x6005542d; /* keyboard screen vtable 0x600c5f2c (Play+ 0x6007baac) +0x0c update(scr) */
fw_kb_hide             = 0x600552a9; /* keyboard screen vtable 0x600c5f2c (Play+ 0x6007baac) +0x08 hide(scr) */
fw_eve_begin           = 0x60020751; /* Play+ FUN_600a95f8 */
fw_eve_end             = 0x60020771; /* FUN_600a9618 */
fw_eve_word            = 0x60020de9; /* FUN_600a9c90 */
fw_eve_idle            = 0x60020791; /* FUN_600a9638 */
fw_eve_text            = 0x60020b75; /* FUN_600a9a1c */
fw_eve_dlstart         = 0x60020d1d; /* FUN_600a9bc4 */
fw_w9_append           = 0x6002873d; /* rect widget vtable 0x600c1718 [1] */
fw_w9_cache            = 0x60028711; /* [2] */
fw_w9_nop              = 0x600286bd; /* [3]: bx lr */
fw_w9_set_colors       = 0x600286c5; /* [6]: str r1, [r0, #0x30] */
fw_w9_delete           = 0x600286c9; /* [9]: operator delete(this, 0x38) */
fw_eve_wp              = 0x20001816; /* u16 RAM_CMD write offset (Play+ 0x20002816) */
fw_audio_out           = 0x2000181c; /* s16[2][128][2] audio DMA buffer (IRQ 0x60021240; Play+ 0x2000281c) */

/* screen brightness / dim (settings.c), sigmatch / string anchors against Play+ 1.3.0 */
fw_app_update          = 0x6003fb45; /* app vtable 0x600c2810 slot 1 */
fw_menu_build_settings = 0x6005bdfd; /* root builder literal 0x60059370 */
fw_menu_back           = 0x60069c1d; /* Play+ FUN_60105084 */
fw_file_open           = 0x60021b61; /* Play+ FUN_600aa8d0 */
fw_file_read           = 0x60021bb1; /* 'read error: %s' */
fw_file_write          = 0x60021bed; /* 'write error: %s' */
fw_file_copy           = 0x600279bd; /* the file system's vt+0x2c (fs, src, dst, progress std::function *) -> ok */
fw_file_close          = 0x60021b25;
fw_in_pad              = 0x600502fd; /* input listener vtable 0x600c5844 [0..4] */
fw_in_button           = 0x600503bd;
fw_in_knob             = 0x60050365;
fw_in_track            = 0x60050395;
fw_in_encoder          = 0x60050491;
fw_millis              = 0x200038c8;

/* USB storage mode (usbdisk.c): the Play+ 1.3.0 feature's stock pieces, present in this build too
 * (docs/RE_NOTES.md "USB storage mode on the Play") */
fw_usb_flags           = 0x200005d4; /* u8[6] (.data): [3] storage, [5] reconnect request; USB object vt 0x6007cc18 */
fw_usb_composite       = 0x200080a4; /* NXP composite device: +0x141 attach, +0x45 ejected (callback 0x6003d414) */
fw_usb_cdc             = 0x20009400; /* CDC ACM state: +0x10 line state (USB task 0x6003dc60 waits for DTR = 0) */
fw_sd_card             = 0x20003c60; /* NXP sd_card_t g_sd (MSC glue 0x6003d638 / 0x6003d664) */
fw_ff_vols             = 0x20004188; /* FatFs FATFS *FatFs[3] (f_mount 0x60035ae0), drive 2 = SD */
fw_ff_files            = 0x2000419c; /* FatFs Files[16] (FF_FS_LOCK), +0 = FATFS * of an open object */
fw_ff_sync_window      = 0x60033571; /* FatFs sync_window body (its callers test wflag first) */
fw_ff_sync_fs          = 0x60033621; /* FatFs sync_fs: window, FSINFO, disk_ioctl(CTRL_SYNC) */
fw_disk_read           = 0x600332c5; /* FatFs diskio disk_read(pdrv, buf, sector, count) */
fw_engine_stop_voices  = 0x6005d0bd; /* Play+ FUN_600ecb98 */
fw_engine_enable       = 0x6005d0b5; /* Play+ FUN_600ecb90: engine+0x1b8 = on (note triggering) */
fw_song_stop           = 0x60049689; /* Play+ FUN_600d2a74 (song, active, 0) */
fw_pattern_switch      = 0x60051781; /* = Play+ FUN_600db228 (sigmatch, 0x98 bytes) */
fw_menu_build_file     = 0x600597e5; /* stock "File" builder (root builder literal 0x60059350) */
fw_f_opendir           = 0x600367ed; /* = Play+ 0x600bf1f8 (sigmatch) */
fw_f_readdir           = 0x6003690d; /* = Play+ 0x600bf318 */
fw_f_closedir          = 0x600368a1; /* = Play+ 0x600bf2ac */
fw_rmtree              = 0x6002195d; /* = Play+ 0x600aa6cc */
fw_f_unlink            = 0x600369ad; /* = Play+ 0x600bf3b8 (same code; the call fw_rmtree ends with) */
fw_f_mkdir             = 0x60036a85; /* FatFs f_mkdir(path) -> FRESULT (0 ok, 8 exists) */
fw_pool_add_folder     = 0x60040dcd; /* (pool, name) -> 0 added, 2 exists, 3 full: pool folder (meta = *(pool+8)) */
fw_pool_find_folder    = 0x60040f29; /* (pool, name) -> folder index or -1 */
fw_import_files        = 0x60043a0d; /* (project, dir, char *names[], count, folder) -> 0 ok, 1 no memory, 2 255 samples */
fw_led_set             = 0x60023811; /* LED object vt+4: (leds, led, rgb *, rgb2 *, mode) */
fw_led_trig_color      = 0x600c3394; /* u8[3] the stock colour of a plain trig pad (55 77 55) */
fw_led_sel_trig        = 0x600c339a; /* u8[3] a trig on the selected track's row (00 4b ff) */
fw_led_sel_empty       = 0x600c33a0; /* u8[3] an empty step on the selected track's row (00 04 0f) */
fw_led_side_dim        = 0x600c3417; /* u8[3] a side pad, idle (0a 19 09) */
fw_led_side_sel        = 0x600c340b; /* u8[3] the selected track's select pad (6a ff 5d) */
fw_step_mode_vt        = 0x600cb140; /* vtable of the step-grid pad mode */
fw_fx_preset           = 0x6005cecd; /* (fx, type 0 reverb / 1 delay / 2 limiter, index): the stock preset rows' apply */
fw_fx_saturation       = 0x6005cfd1; /* (fx, type): the stock Saturation row's apply */
fw_delay_presets       = 0x600c2c78; /* {params *, name *}[20] */
fw_reverb_presets      = 0x600c2d18; /* [11] */
fw_limiter_presets     = 0x600c2d70; /* [18] */
fw_sat_names           = 0x600c5238; /* const char *[5] */
fw_scale_names         = 0x600c4df0; /* const char *[39] */
fw_reader_gain         = 0x6007612d; /* (reader): sets this block's gain from the fade in / out */
fw_tgt_get             = 0x6007143d; /* (target) -> current value */
fw_tgt_set             = 0x600713e5; /* (target, mask, value) */
fw_inst_vt_sample      = 0x600d28fc; /* sample instrument vtable */
fw_menu_build_cc       = 0x60059ab1; /* (ctx, menu, channel): a channel's 8 CC rows (MIDI > CC Mapping) */
fw_step_toggle         = 0x60052051; /* (selection, track, step): as a step pad: default step + on, or off */

/* display bus (perf.c cfw_eve_byte) */
fw_spi_xfer            = 0x6002708d; /* blocking one-byte LPSPI exchange (handle, byte, pcs, continuous) */
fw_eve_spi             = 0x20001804; /* the display's LPSPI handle (*handle = LPSPI3 base 0x4039C000) */
fw_scan_resume           = 0x60023c0b; /* = Play+ 0x600ac97b: end of the first-non-zero-byte loop (perf.c) */
fw_reader_render       = 0x600768a9; /* (reader) -> audio block: the voice's render, forward / reverse (one call site) */
fw_audio_release       = 0x60074349; /* (block): Teensy AudioStream::release */
/* sample-track filter (svf.c; RE_NOTES "Audio engines") */
fw_audio_receive       = 0x600743e1; /* = Play+ 0x60110dc9 */
fw_audio_alloc         = 0x60074299; /* = Play+ 0x60110c81 */
fw_audio_transmit      = 0x60074399; /* = Play+ 0x60110d81 */
fw_filter_drive        = 0x60074575; /* = Play+ 0x60110f5d */
fw_keys_update         = 0x6004f9d5; /* = Play+ 0x600d93ad */
fw_led_send            = 0x60026ebd; /* = Play+ 0x600afc8d */
fw_key_fill            = 0x6004f8b5; /* = Play+ 0x600d928d */
fw_audio_zero          = 0x2002782c; /* = Play+ 0x20037d9c */
fw_sinf                = 0x6007b20d; /* = Play+ 0x6016e165 */
fw_app_obj             = 0x2000aa68; /* getter 0x6003fa30 */
fw_tempo               = 0x600453f9; /* (ctrl) -> float BPM: the external clock's (Clock In, 0 = none arriving) or the project's */

/* batch 44 port (sigmatch from the Play+ 1.3.0 functions, call sites by BL scan) */
fw_rnd_step            = 0x6005e5c1; /* = Play+ 0x600edf51: Randomize type +d, clamped, reroll */
fw_rnd_text            = 0x6005e9f5; /* = Play+ 0x600ee385: amount + type name into the knob page */
fw_rnd_apply           = 0x6005e77d; /* = Play+ 0x600ee10d: stock types over the selection */
fw_rnd_reroll          = 0x6005e519; /* = Play+ 0x600edea9: new per-entry seeds */
fw_rnd_samples         = 0x20000e48; /* sample type records (0x64 B, +0 name; literal in fw_rnd_text) */
fw_rnd_synths          = 0x200006dc; /* MIDI-bank type records */
fw_menu_change         = 0x6006a0c1; /* = Play+ 0x60105529: option step + change callback */
fw_scale_masks         = 0x600d1f24; /* u16[39], the same table as the Play+ */
fw_audio_enter         = 0x600233cd; /* = Play+ 0x600ac13d (sigmatch): the audio callback's first call (profiler start, bl at 0x60024600) */
fw_midi_jack           = 0x6002290d; /* MIDI out, Jack (vt 0x600c1214 slot 0): (out, {type 4 on / 5 off, ch @4, note @6, vel @7}) */
fw_midi_usb            = 0x60024b21; /* MIDI out, USB (vt 0x600c1534 slot 0): the same */
fw_bmp_upload          = 0x600207b1; /* = Play+ 0x600a9659: (src, len, RAM_G address) bytes into display RAM */
fw_menu_build_fw       = 0x6005a471; /* = Play+ 0x600e7a79: stock Settings > Firmware builder (Settings builder literal 0x6005c3f4) */
fw_logo_bmp            = 0x60085848; /* stock boot logo, 100 x 100 L8 (target.json logo.at (between the Play+ synth logos)): its flash holds FreePlay code */
fw_display_start       = 0x600227a1; /* = Play+ 0x600ab511 (sigmatch): display start-up, mode 1 = power-on (called at 0x600281ba) */
fw_disp_step           = 0x60022625; /* = Play+ 0x600ab395 (sigmatch): the main loop's display step */
fw_in_scan             = 0x600263c1; /* = Play+ 0x600af191 (sigmatch): one knob or key read */

/* USB audio (usbdev.c, Settings > USB Audio; RE_NOTES "USB audio", last bullet) */
fw_usbd_class_init     = 0x6003d2d5; /* NXP USB_DeviceClassInit(ctrl, config list 0x200005c8, &handle): `bl` at 0x6003d912 */
fw_usbd_send           = 0x6003cca9; /* audio class send(handle, ep, buf, len) (Play+ 0x600c56b4) */
fw_usbd_recv           = 0x6003cccd; /* audio class recv(handle, ep, buf, len) */
fw_usb_classes         = 0x2000058c; /* class config list {callback, handle, info}[5]: MIDI, MSC, CDC, two empty */
fw_usb_if_to           = 0x2000035c; /* interfaces AC 1 + AS 2 (to the computer; Play+ 0x2000037c) */
fw_usb_if_from         = 0x2000031c; /* interfaces AC 1 + AS 3 (from it; Play+ 0x2000033c) */
fw_usb_ep_in           = 0x20007c80; /* endpoint 2's buffer (0x400; primed by SET_INTERFACE 0x6003d540) */
fw_usb_ep_out          = 0x20007b78; /* endpoint 3's buffer (0x100; primed by 0x6003d5d0) */
fw_usb_fb              = 0x20008098; /* the feedback endpoint's 4 bytes */
fw_usb_comp_ptr        = 0x20008088; /* the composite device pointer the SET_INTERFACE handlers read (nothing sets it) */
fw_usbd_ch0            = 0x20000122; /* to-computer channel counts (0 in stock): IT, AS general (to-computer block) */
fw_usbd_ch1            = 0x20000153;
fw_usbd_ch2            = 0x2000019a; /* the same in the two-way block */
fw_usbd_ch3            = 0x200001e8;
fw_audio_leave         = 0x600233e1; /* the audio callback's profiler end (`bl` at 0x60024618, after the render) */
fw_audio_obj           = 0x20002e18; /* void *: the render object, 0 until the engine runs */
fw_fx_reverb_entry     = 0x600755c5; /* the reverb node's FX entry as the mixer calls it (mixer output 9; delay 0x60074c15 = 8) */
fw_mix_recv            = 0x600743e1; /* Teensy-style receiveReadOnly(node, input): the mixer's per-input block (`bl` at 0x60072ae2) */

/* SD streaming (stream.c; docs/STREAM_PLAN.md), by sigmatch from the Play+ (and call order in the matched callers) */
fw_pool_insert         = 0x60041171; /* Play+ FUN_600ca5fc */
fw_pool_delete         = 0x60040ac5; /* Play+ FUN_600c9f50 */
fw_wav_hdr             = 0x600420e5; /* Play+ FUN_600cb570 (first bl of the insert) */
fw_wav_load            = 0x60042161; /* Play+ FUN_600cb5ec (second bl of the insert) */
fw_wav_info            = 0x60042031; /* Play+ FUN_600cb4bc */
fw_wav_ok              = 0x60041d91; /* Play+ FUN_600cb21c */
fw_wav_convert         = 0x60041935; /* Play+ FUN_600cadc0 (the load's convert call) */
fw_wav_write           = 0x60041df1; /* Play+ FUN_600cb27c */
fw_f_lseek             = 0x60036579; /* Play+ f_lseek 0x600bef84 (u64 offset in r2:r3) */
fw_disk_read           = 0x600332c5; /* FatFs disk_read (drive 2) */
fw_reader_update       = 0x60075edd; /* sample reader vt[0] (vtable 0x600d3230) */
fw_fatfs               = 0x20003674; /* FatFs FATFS of the card */
fw_preview_pool        = 0x6005d09d; /* Play+ FUN_600ecb78 (engine, slot) */
fw_preview_file        = 0x6005d0a5; /* Play+ FUN_600ecb80 (engine, path) */
/* scale per track (scale.c, 2026-12-01): the sequencer's play-time step parameter getter, stock's scale helpers on {type, root} */
fw_param_get           = 0x6006e4a5; /* (step, idx, track ctx, data) -> value, modulation applied */
fw_sc_in               = 0x60070699; /* (sc *, note) -> in the scale */
fw_sc_top              = 0x600707d5; /* (sc *) -> the top note */
fw_sc_chk              = 0x600706f5; /* (sc *, note, chord): 1 = the chord's notes all in the scale (the Chord display) */
fw_note_filter         = 0x60061915; /* a step's vtable slot: (a, step, idx, value) -> value snapped (Scale Filter) */
fw_fill_apply          = 0x60064db1; /* stock fill generator (fill obj ctrl+0x2320, pattern view): the second Fill press */
fw_fill_default        = 0x600521f5; /* (sel) -> what a new trig gets (stock Random fill: step vt+0x38) */
fw_chance              = 0x6006e8c1; /* (step, chance option, play data) -> the trig plays (FUN_6010b22c on the Play+) */
fw_rnd_mod             = 0x6005e88d; /* the randomizer modulator vt[0]: (mod, step, idx, value, u8 passed) -> value (Rnd actions from the step's param 19; the live amount at mod + 0x30) */
fw_rnd_aff             = 0x6005e30d; /* its vt[4]: (mod, step, idx) -> the step's action touches idx (bank 2) */
fw_action_names        = 0x600c4e8c; /* const char *[10]: Play Step .. Humanize (sample tracks' Action) */
fw_action_names2       = 0x600c50a0; /* const char *[7]: bank 2's */
fw_chance_names        = 0x600c4fec; /* const char *[43]: "Always" .. "Skip 4 | Play 4" */
fw_kb_note             = 0x60049019; /* Notes mode keyboard (nm + 0x14): (kb, note, vel, on); off: (kb, note, 0, 0) (iso.c) */
fw_clip_store          = 0x600535b9; /* Play+ FUN_600dfca0(?, step, entry, ?): a step into a clipboard entry (params 0..20) */
fw_clip_load           = 0x60053671; /* Play+ FUN_600dfd58(sel, entry, step): a clipboard entry into a step */
fw_mode_param          = 0x60060cc5; /* Play+ FUN_600f0198(mode, param, delta): the step mode's parameter edit (fw_step_mode_vt +0x1c) */
