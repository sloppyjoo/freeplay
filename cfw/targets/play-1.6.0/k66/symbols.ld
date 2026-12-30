/* Play 1.6.0, Kinetis K66 image (0x00000000..0x000B069C): firmware symbols used by FreePlay.
 * Found from the RT image's symbols by cfw/tools/k66map.py (same sources: strings, call order, vtable slots,
 * literal pools), the rest by instruction-shape matching, each checked in a disassembly and on the virtual K66
 * (docs/RE_NOTES.md "K66 port"). Functions carry the Thumb bit. */

fw_operator_new          = 0x000030c1; /* = RT 0x60021df5 */
fw_menu_submenu_init     = 0x0003350d; /* = RT 0x600591b1 */
fw_menu_action_init      = 0x00033a05; /* = RT 0x600596b1 */
fw_menu_option_init      = 0x00034f31; /* = RT 0x6005abe5 */
fw_menu_build_root       = 0x000335ed; /* = RT 0x60059295 */
fw_menu_build_samples    = 0x00033c3d; /* = RT 0x600598e9 */
fw_menu_close            = 0x00032dbd; /* = RT 0x60058a75 */
fw_fn_manager_word       = 0x00031675; /* = RT 0x6005723d */
fw_undo_push             = 0x00037865; /* = RT 0x6005d4f9 */
fw_toast_show            = 0x0002a395; /* = RT 0x6004ffe9 */
fw_audio_irq_off         = 0x0000859d; /* = RT 0x60028209 */
fw_audio_irq_on          = 0x00008599; /* = RT 0x600281fd */
fw_edit_lock_depth       = 0x20001db4; /* edit lock nesting counter (the K66 lock is cpsid i / cpsie i) */
cfw_ram                  = 0x1fff9000; /* 256 B in the unreferenced SRAM_L tail 0x1FFF869C..0x1FFFFFFF */
cfw_ui_ram               = 0x1fff9100; /* 1 KB of the same tail: UI kit state (ui.h) */
cfw_mfx_state            = 0x1fff8e00; /* MFX_STATE (target.h): midifx.c's state */
fw_audio_enter           = 0x00004945; /* = RT 0x600233cd: the render callback's first call (profiler start, bl at 0xba20) */
fw_midi_jack             = 0x000042e1; /* = RT 0x6002290d: MIDI out, Jack (vt word 0x9aa8c): (out, {type, ch @4, note @6, vel @7}) */
fw_midi_usb              = 0x00005d35; /* = RT 0x60024b21: MIDI out, USB (vt word 0x9ad40) */
fw_eve_rd32              = 0x00001051; /* = RT 0x60020ef5 (k66map: callee of 0x60028710; CS low 0x748, address 0xec0, read 0xf6c, CS high 0x770) */
fw_menu_screen_update    = 0x00044639; /* = RT 0x6006a2cd */
fw_menu_screen_hide      = 0x00043d89; /* = RT 0x60069a49 */
fw_browser_update      = 0x00042999; /* browser screen vtable 0xa9798 (= RT 0x600cee84) +0x0c update(scr) */
fw_browser_hide        = 0x00042199; /* browser screen vtable 0xa9798 (= RT 0x600cee84) +0x08 hide(scr) */
fw_browser_mem         = 0x000422ad; /* browser: its memory bar + label shown (Play+ FUN_6010331c) */
fw_kb_update           = 0x0002f899; /* keyboard screen vtable 0xa0840 (= RT 0x600c5f2c) +0x0c update(scr) */
fw_kb_hide             = 0x0002f715; /* keyboard screen vtable 0xa0840 (= RT 0x600c5f2c) +0x08 hide(scr) */
fw_eve_begin             = 0x00000809; /* = RT 0x60020751 */
fw_eve_end               = 0x00000829; /* = RT 0x60020771 */
fw_eve_word              = 0x00000efd; /* = RT 0x60020de9 */
fw_eve_idle              = 0x00000849; /* = RT 0x60020791 */
fw_eve_text              = 0x00000c2d; /* = RT 0x60020b75 */
fw_eve_dlstart           = 0x00000dd5; /* = RT 0x60020d1d */
fw_w9_append             = 0x0000877d; /* = RT 0x6002873d */
fw_w9_cache              = 0x00008751; /* = RT 0x60028711 */
fw_w9_nop                = 0x000086fd; /* = RT 0x600286bd */
fw_w9_set_colors         = 0x00008705; /* = RT 0x600286c5 */
fw_w9_delete             = 0x00008709; /* = RT 0x600286c9 */
fw_eve_wp                = 0x2000002a; /* u16 RAM_CMD write offset (fw_eve_begin 0x808 loads it) */
fw_audio_out             = 0x1fff0200; /* I2S0 TX DMA source (TCD1 SADDR, 0x400 bytes = 2 x 128 stereo frames), IRQ 1 handler 0x232C */
fw_app_update            = 0x00019f11; /* = RT 0x6003fb45 */
fw_menu_build_settings   = 0x00036141; /* = RT 0x6005bdfd */
fw_menu_back             = 0x00043f61; /* = RT 0x60069c1d */
fw_file_open             = 0x00002e2d; /* = RT 0x60021b61 */
fw_file_read             = 0x00002e7d; /* = RT 0x60021bb1 */
fw_file_write            = 0x00002eb9; /* = RT 0x60021bed (k66map first gave 0x2ec1, inside it) */
fw_file_close            = 0x00002df1; /* = RT 0x60021b25 */
fw_file_copy             = 0x00007bf5; /* = RT 0x600279bd: the file system's vt+0x2c (fs, src, dst, progress std::function *) */
fw_in_pad                = 0x0002a6b1; /* = RT 0x600502fd */
fw_in_button             = 0x0002a775; /* = RT 0x600503bd */
fw_in_knob               = 0x0002a71d; /* = RT 0x60050365 */
fw_in_track              = 0x0002a74d; /* = RT 0x60050395 */
fw_in_encoder            = 0x0002a849; /* = RT 0x60050491 */
fw_millis                = 0x20000d7c; /* Teensy systick_millis_count (also used by play-envyu) */
fw_engine_stop_voices    = 0x0003742d; /* = RT 0x6005d0bd */
fw_engine_enable         = 0x00037425; /* = RT 0x6005d0b5 */
fw_song_stop             = 0x000239a5; /* = RT 0x60049689 */
fw_pattern_switch        = 0x0002bbb1; /* = RT 0x60051781 */
fw_menu_build_file       = 0x00033b39; /* = RT 0x600597e5 */
fw_f_opendir             = 0x000107dd; /* = RT 0x600367ed */
fw_f_readdir             = 0x000108fd; /* = RT 0x6003690d */
fw_f_closedir            = 0x00010891; /* = RT 0x600368a1 */
fw_rmtree                = 0x00002ad9; /* = RT 0x6002195d */
fw_f_unlink              = 0x0001099d; /* = RT 0x600369ad */
fw_f_mkdir               = 0x00010a79; /* = RT 0x60036a85 */
fw_pool_add_folder       = 0x0001b151; /* = RT 0x60040dcd */
fw_pool_find_folder      = 0x0001b2c9; /* = RT 0x60040f29 */
fw_import_files          = 0x0001dcf5; /* = RT 0x60043a0d */
fw_led_set               = 0x00004dc5; /* = RT 0x60023811 */
fw_led_trig_color        = 0x0009dca4; /* = RT 0x600c3394 */
fw_led_sel_trig        = 0x9dcaa; /* u8[3] a trig on the selected track's row (00 4b ff) */
fw_led_sel_empty       = 0x9dcb0; /* u8[3] an empty step on the selected track's row (00 04 0f) */
fw_led_side_dim        = 0x9dd27; /* u8[3] a side pad, idle (0a 19 09) */
fw_led_side_sel        = 0x9dd1b; /* u8[3] the selected track's select pad (6a ff 5d) */
fw_step_mode_vt          = 0x000a5a54; /* = RT 0x600cb140 */
fw_fx_preset             = 0x0003723d; /* = RT 0x6005cecd */
fw_fx_saturation         = 0x00037341; /* = RT 0x6005cfd1 (0x37338 is the getter before it) */
fw_delay_presets         = 0x0009d588; /* = RT 0x600c2c78 */
fw_reverb_presets        = 0x0009d628; /* = RT 0x600c2d18 */
fw_limiter_presets       = 0x0009d680; /* = RT 0x600c2d70 */
fw_sat_names             = 0x0009fb4c; /* = RT 0x600c5238 */
fw_scale_names           = 0x0009f704; /* = RT 0x600c4df0 */
fw_reader_gain           = 0x00019029; /* = RT 0x6007612d */
fw_tgt_get               = 0x00014659; /* = RT 0x6007143d */
fw_tgt_set               = 0x00014601; /* = RT 0x600713e5 */
fw_inst_vt_sample        = 0x0009c59c; /* = RT 0x600d28fc */
fw_menu_build_cc         = 0x00033e05; /* = RT 0x60059ab1 */
fw_step_toggle           = 0x0002c4a1; /* = RT 0x60052051 */
fw_eve_spi               = 0x20000024; /* the display's SPI object pointer (= RT 0x20001804's role; obj: vtbl, DSPI2 base) */
fw_k66_spi_xfer          = 0x000072d9; /* SPI object vtbl[3]: one byte through DSPI_MasterTransferBlocking 0xC868 */
fw_reader_render       = 0x00019bc9; /* (reader) -> audio block: the voice's render, forward / reverse (one call site) */
fw_audio_release       = 0x00017245; /* (block): Teensy AudioStream::release */
/* sample-track filter (svf.c; RE_NOTES "Audio engines") */
fw_audio_receive       = 0x000172dd; /* = RT 0x600743e1 */
fw_audio_alloc         = 0x00017195; /* = RT 0x60074299 */
fw_audio_transmit      = 0x00017295; /* = RT 0x60074399 */
fw_filter_drive        = 0x0001746d; /* = RT 0x60074575 */
fw_keys_update         = 0x00029d7d; /* = RT 0x6004f9d5 */
fw_led_send            = 0x00007079; /* = RT 0x60026ebd */
fw_key_fill            = 0x00029c59; /* = RT 0x6004f8b5 */
fw_audio_zero          = 0x20001b18; /* = RT 0x2002782c */
fw_sinf                = 0x00053311; /* = RT 0x6007b20d */
fw_app_obj             = 0x1fff44a8; /* getter 0x19dfc (target.h MENU_CTX_APP comment says 0x2000aa68: that is RT) */
fw_tempo               = 0x1f70d; /* (ctrl) -> float BPM: the external clock's (Clock In, 0 = none arriving) or the project's */

/* batch 44 port (the RT functions' K66 twins: k66map + call order, checked by disassembly) */
fw_rnd_step              = 0x0003893d; /* = RT 0x6005e5c1 (called at 0x1f248, reroll + 0xa8 as on RT) */
fw_rnd_text              = 0x00038d75; /* = RT 0x6005e9f5 */
fw_rnd_apply             = 0x00038b01; /* = RT 0x6005e77d */
fw_rnd_reroll            = 0x00038895; /* = RT 0x6005e519 */
fw_rnd_samples           = 0x1fff28fc; /* = RT 0x20000e48 (literal in fw_rnd_text) */
fw_rnd_synths            = 0x1fff2190; /* = RT 0x200006dc */
fw_menu_change           = 0x0004441d; /* = RT 0x6006a0c1 (the menu encoder 0x4454c calls it) */
fw_list_dir              = 0x00045639; /* = RT 0x6006b2c9 (Play+ 0x60107d61): a file list's folder (list + 0x20); Open Project's getter 0x44dcc tail-calls it (hooks.c cfw_proj_dir) */
fw_scale_masks           = 0x000ac838; /* = RT 0x600d1f24, same values */
fw_bmp_upload            = 0x00000869; /* = RT 0x600207b1: (src, len, RAM_G address) bytes into display RAM */
fw_menu_build_fw         = 0x000347c9; /* = RT 0x6005a471: stock Settings > Firmware builder (Settings builder literal 0x3671c) */
fw_logo_bmp              = 0x00061294; /* stock boot logo, 100 x 100 L8 (target.json logo.at): its flash holds FreePlay code */
fw_display_start         = 0x00003ff9; /* = RT 0x600227a1 (same entry: mode to +0x34, > 1 returns; logo 0x61294; called at 0x855c) */
fw_disp_step           = 0x00003e79; /* = RT 0x60022625 (same code; called at 0x372a) */
fw_in_scan             = 0x00006705; /* = RT 0x600263c1 (same code; called at 0x51b6, scanner = disp - 0xb84) */

/* USB Audio (usbaudio.c over usbk66.c; RE_NOTES "K66 USB audio"): Teensyduino's usb_isr 0x12b9c (vector 0x114) */
fw_xram                  = 0x1fff4354; /* the external RAM's bump allocator {vt 0x9aa7c, ptr, left} (ptr 0x71ffee80, 0x1180 B left
                                          after start-up: the pool took 0x1b25e74 at 0x1ade8) */
fw_xram_alloc            = 0x00004169; /* its vt[0](a, bytes): 0 if fewer left, else ptr (bytes rounded to 4) */
cfw_usb_state            = 0x1fff8780; /* USB_STATE (target.h): usbaudio.c's state */
cfw_usbk_cfg             = 0x1ffffa00; /* USBK_CFG (target.h): usbk66.c's config descriptor, built at start-up */
cfw_usbk_state           = 0x1ffffc00; /* USBK_STATE (target.h): usbk66.c's state (free SRAM_L) */
cfw_boot_buf             = 0x1fff9500; /* BOOT_BUF (target.h): bootanim.c's 2-bit picture (6608 B) */
cfw_boot_done            = 0x1fffaecc; /* BOOT_BUF + the picture: bootanim.c's count of frames set into it */
fw_audio_l               = 0x20000134; /* the render callback's L / R blocks (s16 x 128; I2S IRQ 0x232c passes these) */
fw_audio_r               = 0x20000334;
cfw_usb_bd8              = 0x1fff0100; /* the BDs of EP 8..15: the half of stock's BDT 0x1fff0000 it doesn't use */
fw_usb_cfg               = 0x1fff1dd8; /* stock's config descriptor (.data, LMA 0xaed68, 0xb5 B; list 0x9bac0) */
fw_usb_isr_ep            = 0x00012bb1; /* token path (endpoint != 0) after `ldr r5, =BDT; lsrs r6, r3, #2` (0x12bac) */
fw_usb_isr_next          = 0x00012c25; /* ISTAT = TOKDNE, then the next interrupt cause */
fw_usb_setup_hi          = 0x00012d3b; /* setup dispatch: requests > 0x681 */
fw_usb_setup_lo          = 0x00012d03; /* `bhs.w` after `cmp.w r3, #0x680` */
fw_usb_setup_stall       = 0x00012ded; /* ENDPT0 = 0x0f (stall) */
fw_usb_setup_send        = 0x00012d6d; /* send r3 (data), r2 (length), clamped to wLength */
fw_audio_obj             = 0x1fff373c; /* the render object (render callback 0xba24 literal), 0 until the engine runs */
fw_audio_leave           = 0x00004951; /* the render callback's tail call, the profiler end (`b.w` at 0xba3c) */
fw_fx_reverb_entry       = 0x000184b5; /* the reverb node's FX entry (vtable 0x9ce34 [0]; delay 0x17b11, vtable 0x9cdfc) */
cfw_guard_block          = 0x000b0700; /* guard.c: the appended block (target.json append.at), header first */
cfw_guard_limit          = 0x000c2000; /* ... its limit (append.limit) */
fw_sel_count_body        = 0x0002ce2b; /* selected-step count 0x2ce24 after its first two instructions (guard stub) */
fw_fault_handler         = 0x000120b1; /* stock HardFault / MemManage / BusFault / UsageFault handler (vectors 0xc..0x18) */

/* SD streaming (stream.c in the module, streamk.c resident), by k66map from the RT and call order / disassembly */
fw_pool_insert           = 0x0001b445; /* = RT 0x60041171 */
fw_pool_delete           = 0x0001ae71; /* = RT 0x60040ac5 (its first load is before the push) */
fw_wav_hdr               = 0x0001c3d9; /* = RT 0x600420e5 (first bl of the insert) */
fw_wav_load              = 0x0001c469; /* = RT 0x60042161 (second bl of the insert) */
fw_wav_info              = 0x0001c325; /* = RT 0x60042031 */
fw_wav_ok                = 0x0001c075; /* = RT 0x60041d91 */
fw_wav_convert           = 0x0001bc19; /* = RT 0x60041935 (the load's sixth bl, as on the RT) */
fw_wav_write             = 0x0001c0f1; /* = RT 0x60041df1 */
fw_f_lseek               = 0x00010571; /* = RT 0x60036579 */
fw_disk_read             = 0x0000d2b1; /* FatFs disk_read (drive 2) */
fw_reader_update         = 0x00018dd1; /* sample reader vt[0] (vtable word 0x9ced0) */
fw_fatfs                 = 0x1fff7bdc; /* FatFs FATFS (f_mount at 0x2a46) */
fw_preview_pool          = 0x0003740d; /* = RT 0x6005d09d */
fw_preview_file          = 0x00037415; /* = RT 0x6005d0a5 */
/* scale per track (scale.c, 2026-12-01): the sequencer's play-time step parameter getter, stock's scale helpers on {type, root} */
fw_param_get           = 0x00048811; /* (step, idx, track ctx, data) -> value, modulation applied */
fw_sc_in               = 0x0004aa8d; /* (sc *, note) -> in the scale */
fw_sc_top              = 0x0004abc5; /* (sc *) -> the top note */
fw_sc_chk              = 0x0004aae9; /* (sc *, note, chord): 1 = the chord's notes all in the scale (the Chord display) */
fw_note_filter         = 0x0003bccd; /* a step's vtable slot: (a, step, idx, value) -> value snapped (Scale Filter) */
fw_fill_apply          = 0x0003f17d; /* stock fill generator (fill obj ctrl+0x2320, pattern view): the second Fill press */
fw_fill_default        = 0x0002c645; /* (sel) -> what a new trig gets (stock Random fill: step vt+0x38) */
fw_chance              = 0x00048c69; /* (step, chance option, play data) -> the trig plays (FUN_6010b22c on the Play+) */
fw_rnd_mod             = 0x00038c11; /* the randomizer modulator vt[0]: (mod, step, idx, value, u8 passed) -> value (Rnd actions from the step's param 19; the live amount at mod + 0x30) */
fw_rnd_aff             = 0x00038699; /* its vt[4]: (mod, step, idx) -> the step's action touches idx (bank 2) */
fw_action_names        = 0x0009f7a0; /* const char *[10]: Play Step .. Humanize (sample tracks' Action) */
fw_action_names2       = 0x0009f9b4; /* const char *[7]: bank 2's */
fw_chance_names        = 0x0009f900; /* const char *[43]: "Always" .. "Skip 4 | Play 4" */
fw_kb_note             = 0x00023335; /* Notes mode keyboard (nm + 0x14): (kb, note, vel, on); off: (kb, note, 0, 0) (iso.c) */
fw_clip_store          = 0x0002da09; /* = RT 0x600535b8(?, step, entry, ?): a step into a clipboard entry (params 0..20) */
fw_clip_load           = 0x0002dac1; /* = RT 0x60053670(sel, entry, step): a clipboard entry into a step */
fw_mode_param          = 0x0003b089; /* = RT 0x60060cc4(mode, param, delta): the step mode's parameter edit (fw_step_mode_vt +0x1c) */
