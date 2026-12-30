/* Play+ 1.3.0 firmware symbols used by CFW patches (our names). Functions carry the Thumb bit.
 * Evidence for each entry: docs/RE_NOTES.md, "Slice-feature RE, verified". */

/* functions */
fw_operator_new        = 0x600aab65; /* thunk_FUN_600ad664(size) -> void* */
fw_alloc_failed        = 0x600ad676; /* stock's operator new (FUN_600ad664): the allocation came back empty; with the flag set it lights all 160 pads red and stops (b .); tests only */
fw_alloc_raw           = 0x60150bf5; /* the allocator operator new calls (0, size) -> block or 0, no red pads; tests only */
fw_menu_submenu_init   = 0x600e9d75; /* FUN_600e9d74(item, parent, label, builder_ptr, builder_adj) */
fw_menu_action_init    = 0x600e7861; /* FUN_600e7860(item, menu, label, std::function*, flag) */
fw_menu_build_root     = 0x600e9e59; /* stock root "Menu" builder (ctx, menu) */
fw_menu_option_init    = 0x600e84a1; /* FUN_600e84a0(item 0x60, menu, label, u32 *val, max index, labels[], std::function *on_change): stock option row ("Grid Brightness  High") */
fw_menu_build_samples  = 0x600e7995; /* stock "Samples" builder FUN_600e7994(ctx, menu) */
fw_menu_close          = 0x600e6a1d; /* FUN_600e6a1c(ctx): close menu, back to previous screen */
fw_fn_manager_word     = 0x600e44cd; /* std::function manager for a 1-word capture */
fw_undo_push           = 0x600ecfb9; /* FUN_600ecfb8(ctrl+0x23a8, label) */
fw_toast_show          = 0x600d99c1; /* FUN_600d99c0(ui+0x148, msg) */
fw_audio_irq_off       = 0x600b1121; /* FUN_600b1120: NVIC ICER0 = 1 */
fw_audio_irq_on        = 0x600b1115; /* FUN_600b1114: NVIC ISER0 = 1 */

fw_menu_screen_update  = 0x601057c1; /* menu screen vt+0x0c FUN_601057c0(scr) */
fw_menu_screen_hide    = 0x60104e31; /* menu screen vt+0x08 FUN_60104e30(scr): destroys its widgets */
fw_browser_update      = 0x60103a35; /* browser screen vtable 0x6008608c +0x0c update(scr) */
fw_browser_hide        = 0x60103201; /* browser screen vtable 0x6008608c +0x08 hide(scr) */
fw_browser_mem         = 0x6010331d; /* browser: its memory bar + label shown (Play+ FUN_6010331c) */
fw_kb_update           = 0x600e21cd; /* keyboard screen vtable 0x6007baac +0x0c update(scr) */
fw_kb_hide             = 0x600e2049; /* keyboard screen vtable 0x6007baac +0x08 hide(scr) */
fw_eve_begin           = 0x600a95f9; /* FUN_600a95f8: CS low, write address RAM_CMD + wp */
fw_eve_end             = 0x600a9619; /* FUN_600a9618: CS high, REG_CMD_WRITE = wp */
fw_eve_word            = 0x600a9c91; /* FUN_600a9c90(word): 4 bytes into the open burst */
fw_eve_idle            = 0x600a9639; /* FUN_600a9638: !=0 when CMD_READ == CMD_WRITE (resyncs wp) */
fw_eve_text            = 0x600a9a1d; /* FUN_600a9a1c(x, y, font, opts, str, maxlen): CMD_TEXT */
fw_eve_dlstart         = 0x600a9bc5; /* FUN_600a9bc4: CMD_DLSTART */
fw_w9_append           = 0x600b1655; /* rect widget (type 9) vtable 0x600770fc: [1] append */
fw_w9_cache            = 0x600b1629; /* [2] cache: MEMCPY RAM_DL -> RAM_G slot, size = REG_CMD_DL */
fw_w9_nop              = 0x600b15d5; /* [3],[4],[5],[7],[8]: bx lr */
fw_w9_set_colors       = 0x600b15dd; /* [6]: str r1, [r0, #0x30] */
fw_w9_delete           = 0x600b15e1; /* [9]: operator delete(this, 0x38) */

fw_menu_build_synth    = 0x600ea4c9; /* FUN_600ea4c8(ctx, menu, slot): per-synth submenu builder */

/* data */
fw_topt_none           = 0x60078204; /* const u32 0x7fedcba9: tiny_optional<float> without value */
fw_eve_wp              = 0x20002816; /* u16 RAM_CMD write offset (DAT_20002816) */
fw_audio_out           = 0x2000281c; /* s16[2][128][2] audio DMA buffer, final output (audio IRQ 0x13a18) */
fw_edit_lock_depth     = 0x2001daf4; /* nesting counter for the audio-IRQ edit lock */
cfw_ram                = 0x20002700; /* 256 B scratch in the unused DTCM gap 0x200022E8..0x200027FF */
cfw_ocram              = 0x20200000; /* stock's OCRAM, its 32 KB (GPR17; measure.c reads it) */
cfw_ocram_end          = 0x20208000; /* its end (CFW_IS_RAM's bound, cfw.h) */
cfw_ui_ram             = 0x20002300; /* 1 KB of the same gap: UI kit state (ui.h); stock never writes 0x200022E8..0x200027FF (vdev, 2026-11-19) */
fw_eve_rd32            = 0x600a9d9d; /* FUN_600a9d9c(addr) -> u32: one EVE memory read in its own transfer */

/* screen brightness / dim (settings.c) */
fw_app_update          = 0x600c84f5; /* app vtable 0x60078224 slot 1: called once per main-loop pass */
fw_menu_build_settings = 0x600eac41; /* FUN_600eac40(ctx, menu): stock Settings builder */
fw_menu_back           = 0x60105085; /* FUN_60105084(menu screen): one menu level back */
fw_file_open           = 0x600aa8d1; /* FUN_600aa8d0(file, path, mode) -> 1 ok (File wrapper, 0x70 B) */
fw_file_read           = 0x600aa921; /* FUN_600aa920(file, buf, n) -> bytes or -1 */
fw_file_write          = 0x600aa95d; /* FUN_600aa95c(file, buf, n) -> bytes or -1 */
fw_file_copy           = 0x600b08bd; /* the file system's vt+0x2c (fs, src, dst, progress std::function *) -> ok */
fw_file_close          = 0x600aa895; /* FUN_600aa894(file) */
fw_in_pad              = 0x600d9cd5; /* input listener vtable 0x6007b27c [0..4] */
fw_in_button           = 0x600d9d95;
fw_in_knob             = 0x600d9d3d;
fw_in_track            = 0x600d9d6d;
fw_in_encoder          = 0x600d9e5d;
fw_millis              = 0x200064c8; /* u32 ms counter (FUN_600b1394) */
fw_pattern_switch      = 0x600db229; /* FUN_600db228(pm, pattern, mode 1 nextstep / 2 trackend, 0) */
fw_menu_build_file     = 0x600e9fd9; /* stock "File" builder FUN_600e9fd8(ctx, menu) */
fw_f_opendir           = 0x600bf1f9; /* FatFs f_opendir(DIR*, path) (wrapper FUN_600aa804) */
fw_f_readdir           = 0x600bf319; /* FatFs f_readdir(DIR*, FILINFO*): fattrib +0xc, fname +0x1a */
fw_f_closedir          = 0x600bf2ad; /* FatFs f_closedir(DIR*) */
fw_rmtree              = 0x600aa6cd; /* FUN_600aa6cc(_, char *path, UINT path buffer size, FILINFO*): recursive delete (FatFs delete_node) */
fw_f_unlink            = 0x600bf3b9; /* FatFs f_unlink(path) -> FRESULT; FUN_600bf3b8, the call fw_rmtree ends with */
fw_f_mkdir             = 0x600bf491; /* FatFs f_mkdir(path) -> FRESULT (0 ok, 8 exists) */
fw_pool_add_folder     = 0x600ca259; /* (pool, name) -> 0 added, 2 exists, 3 full: pool folder (meta = *(pool+8)) */
fw_pool_find_folder    = 0x600ca3b5; /* (pool, name) -> folder index or -1 */
fw_import_files        = 0x600ccea1; /* (project, dir, char *names[], count, folder) -> 0 ok, 1 no memory, 2 255 samples */
fw_led_set             = 0x600ac581; /* LED object vt+4: (leds, led, rgb *, rgb2 *, mode) */
fw_led_trig_color      = 0x60078dac; /* u8[3] the stock colour of a plain trig pad (55 77 55) */
fw_led_sel_trig        = 0x60078db2; /* u8[3] a trig on the selected track's row (00 4b ff) */
fw_led_sel_empty       = 0x60078db8; /* u8[3] an empty step on the selected track's row (00 04 0f) */
fw_led_side_dim        = 0x60078e4f; /* u8[3] a side pad, idle (0a 19 09) */
fw_led_side_sel        = 0x60078e43; /* u8[3] the selected track's select pad (6a ff 5d) */
fw_step_mode_vt        = 0x60080eb8; /* vtable of the step-grid pad mode */
fw_fx_preset           = 0x600ec9a9; /* (fx, type 0 reverb / 1 delay / 2 limiter, index): the stock preset rows' apply */
fw_fx_saturation       = 0x600ecaad; /* (fx, type): the stock Saturation row's apply */
fw_delay_presets       = 0x6007868c; /* {params *, name *}[20] */
fw_reverb_presets      = 0x6007872c; /* [11] */
fw_limiter_presets     = 0x60078784; /* [18] */
fw_sat_names           = 0x6007ac70; /* const char *[5] */
fw_scale_names         = 0x6007a828; /* const char *[39] */
fw_reader_gain         = 0x60112b75; /* (reader): sets this block's gain from the fade in / out */
fw_tgt_get             = 0x6010ddd9; /* (target) -> current value */
fw_tgt_set             = 0x6010dd81; /* (target, mask, value) */
fw_inst_vt_sample      = 0x600892e4; /* sample instrument vtable */
fw_menu_build_cc       = 0x600e7cf9; /* (ctx, menu, channel): a channel's 8 CC rows (MIDI > CC Mapping) */
fw_step_toggle         = 0x600de6f1; /* (selection, track, step): as a step pad: default step + on, or off */

/* display bus (perf.c cfw_eve_byte) */
fw_spi_xfer            = 0x600afe5d; /* blocking one-byte LPSPI exchange (handle, byte, pcs, continuous) */
fw_eve_spi             = 0x20002804; /* the display's LPSPI handle (*handle = LPSPI3 base 0x4039C000) */
fw_scan_resume           = 0x600ac97b; /* FUN_600ac90c: where the stock first-non-zero-byte loop ends (perf.c) */
fw_menu_root           = 0x2001dc04; /* the root menu item (its children: the menu tree, debug.c self-test) */
fw_reader_render       = 0x601133a5; /* (reader) -> audio block: the voice's render, forward / reverse (one call site) */
fw_audio_release       = 0x60110d31; /* (block): Teensy AudioStream::release */
/* sample-track filter (svf.c; RE_NOTES "Audio engines") */
fw_audio_receive       = 0x60110dc9; /* (node, index): AudioStream::receiveReadOnly */
fw_audio_alloc         = 0x60110c81; /* (channels): audio block, +4 = channels (0 = silent), data +8, ch 1 +0x108 */
fw_audio_transmit      = 0x60110d81; /* (node, block, index) */
fw_filter_drive        = 0x60110f5d; /* (node, in, out): the filter node's overdrive (kept) */
fw_keys_update         = 0x600d93ad; /* (keys): the soft keys' colours and fills, every 34 ms on its own clock (chrome.c) */
fw_led_send            = 0x600afc8d; /* (st): the pad-LED frame's transfer started (hooks.c) */
fw_key_fill            = 0x600d928d; /* (p, keys, colours, k): soft key k's colours, shown, refreshed, fill p x 104 px (chrome.c) */
fw_audio_zero          = 0x20037d9c; /* s16[128] of zeros (a silent input) */
fw_sinf                = 0x6016e165; /* float sinf(float), hard-float */
fw_app_obj             = 0x20018c18; /* the app object (getter returns it) */
fw_tempo               = 0x600ce985; /* (ctrl) -> float BPM: the external clock's (Clock In, 0 = none arriving) or the project's */
fw_rnd_step            = 0x600edf51; /* FUN_600edf50(rnd, d): Randomize type +d, clamped 0..9 / 0..3, reroll */
fw_rnd_text            = 0x600ee385; /* FUN_600ee384(rnd, widget): amount + type name into the knob page */
fw_rnd_apply           = 0x600ee10d; /* FUN_600ee10c(rnd, pattern): stock types over the selection */
fw_rnd_reroll          = 0x600edea9; /* FUN_600edea8(rnd): new per-entry seeds */
fw_rnd_samples         = 0x20000e90; /* sample type records (10 x 0x64 B, +0 name) */
fw_rnd_synths          = 0x20000724; /* synth / MIDI type records (4 x 0x64 B) */
fw_menu_change         = 0x60105529; /* FUN_60105528(menu screen, option item, delta, accel): stock's option step + change callback */
fw_scale_masks         = 0x6008890c; /* u16[39]: bit i = i semitones above the root (FUN_6010d020) */
fw_usb_update          = 0x600e11f1; /* USB storage screen vtable 0x6007b850 +0x0c update(scr) */
fw_usb_hide            = 0x600e126d; /* USB storage screen vtable 0x6007b850 +0x08 hide(scr) */
fw_display_start       = 0x600ab511; /* FUN_600ab510(disp, mode, cfg, ?, version text): display start-up, mode 1 = power-on: fonts + logo into RAM_G, the first frame */
fw_disp_step           = 0x600ab395; /* FUN_600ab394(disp): the main loop's display step (a widget drawn / cached, or a frame composed) */
fw_in_scan             = 0x600af191; /* FUN_600af190(scanner = disp + 0x3b4): one knob or key read, 1 ms or more after its last */
/* USB Audio (usbaudio.c, hooks.c): stock's USB Audio 2.0 device (RE_NOTES "USB audio") */
fw_audio_enter         = 0x600ac13d; /* FUN_600ac13c(obj): the audio callback's first call (profiler start) */
fw_usb_in_mix          = 0x600ad401; /* veneer -> ITCM 0x1338c (l, r, n): the computer's block over l / r while it streams */
fw_usb_push            = 0x600ad409; /* veneer -> ITCM 0x132dc (stems, n, ch): queues a block of the 28 channels for the computer */
fw_audio_obj           = 0x20005a18; /* void *: the render object (app 0x20018c18), 0 until the engine runs */
fw_usb_in_on           = 0x20016248; /* u8: the computer takes the stems (ITCM 0x132dc pushes a block per callback while set) */
fw_usb_in_sync         = 0x2000b47d; /* u8: set by the push once the level passed 128 frames, cleared by its overflow reset */
fw_usb_in_balance      = 0x200160b0; /* s32: frames sent - frames pushed since fw_usb_in_sync (ITCM 0x1342c sends 4 / 5 / 6 by it) */
fw_usb_stems           = 0x20003064; /* s16 [128][28]: the render's output, master + 13 stereo stems (USB channels 1..28) */
fw_fx_reverb_entry     = 0x6011200d; /* the reverb node's FX entry as the mixer calls it (vt 0x60089b7c: this - 0x18 -> 0x60111f64); delay's 0x6011165d */
fw_bmp_upload          = 0x600a9659; /* FUN_600a9658(src, len, RAM_G address): bytes into display RAM (display start-up) */
fw_menu_build_fw       = 0x600e7a79; /* FUN_600e7a78(ctx, menu): stock Settings > Firmware builder (Update Firmware, Version, Build, Run Hardware Test) */
fw_logo_bmp            = 0x6003b218; /* stock boot logo, 100 x 100 L8 (target.json logo.at): its flash holds FreePlay code */
fw_patch_update        = 0x60106089; /* patch editor screen vtable 0x6008624c +0x0c update */
fw_patch_hide          = 0x601060f1; /* +0x08 hide */
fw_patch_page          = 0x601073d9; /* (scr, dsection, dpage): page change, (0, 0) = the cells read again */
fw_synth_title         = 0x600dc7a9; /* (std::string *out, synth manager, slot): "Synth {} ({})", stock's Device text */
fw_sized_delete        = 0x601509ed; /* operator delete(p, size) */
fw_synth_init          = 0x600dbe05; /* FUN_600dbe04(synth manager, slot): the slot's engine gets its init patch, "Init" (Menu > Synths > Synth n > Init patch, 0x600e5c20) */
fw_menu_refresh        = 0x60104f81; /* FUN_60104f80(menu screen): the open page drawn again; crashes with no menu open (page +0x2c = 0) */
fw_midi_jack           = 0x600ab67d; /* MIDI out, Jack (vt 0x60076bf8 slot 0): (out, {type 4 on / 5 off, ch @4, note @6, vel @7}) */
fw_midi_usb            = 0x600ad8f1; /* MIDI out, USB (vt 0x60076f18 slot 0): the same */

/* SD streaming (stream.c; docs/STREAM_PLAN.md) */
fw_pool_insert         = 0x600ca5fd; /* FUN_600ca5fc(pool, slot, path, ?, progress std::function *) -> 0 ok, 1 no room, 4 error */
fw_pool_delete         = 0x600c9f51; /* FUN_600c9f50(pool, slot): data out, the later entries packed down */
fw_wav_hdr             = 0x600cb571; /* FUN_600cb570(fsc = pool + 0x24, path, &frames, &channels (max 2)) -> ok */
fw_wav_load            = 0x600cb5ed; /* FUN_600cb5ec(fsc, path, dest, cap s16s, &rate, &frames, &chans, progress) -> 0 / 1 / 2 */
fw_wav_info            = 0x600cb4bd; /* FUN_600cb4bc(info 0x2c, fs, h): RIFF, fmt (+0x14 format, +0x16 ch, +0x18 rate, +0x22 bits), +0x28 data bytes */
fw_wav_ok              = 0x600cb21d; /* FUN_600cb21c(info): PCM 8/16/24/32 or float 32, 1-2 channels */
fw_wav_convert         = 0x600cadc1; /* FUN_600cadc0(vector<s16 *> *, raw, frames, info): to planar s16, advances the pointers */
fw_wav_write           = 0x600cb27d; /* FUN_600cb27c(fsc, path, vector<s16 *> *, rate, frames, progress): 16-bit WAV from the pool */
fw_f_lseek             = 0x600bef85; /* FatFs f_lseek(FIL *, u64 ofs in r2:r3) (no fast seek in this build) */
fw_disk_read           = 0x600bbcd1; /* FatFs disk_read(pdrv 2, buf, sector, count) -> 0 ok */
fw_reader_update       = 0x60112925; /* sample reader vt[0] update (audio graph): render fwd 0x60112da8 / rev 0x60113078 */
fw_fatfs               = 0x20006274; /* FatFs FATFS of the card (drive 2): +0 fs_type (0 = unmounted), +6 mount id, +0xa csize, +0x40 database */
fw_preview_pool        = 0x600ecb79; /* FUN_600ecb78(engine, slot): audition a pool sample (plays it from the pool) */
fw_preview_file        = 0x600ecb81; /* FUN_600ecb80(engine, path): audition a WAV file (reads it as it plays) */
/* scale per track (scale.c, 2026-12-01): the sequencer's play-time step parameter getter, stock's scale helpers on {type, root} */
fw_param_get           = 0x6010ae11; /* (step, idx, track ctx, data) -> value, modulation applied */
fw_sc_in               = 0x6010d021; /* (sc *, note) -> in the scale */
fw_sc_top              = 0x6010d15d; /* (sc *) -> the top note */
fw_sc_chk              = 0x6010d07d; /* (sc *, note, chord): 1 = the chord's notes all in the scale (the Chord display) */
fw_note_filter         = 0x600f0de9; /* a step's vtable slot: (a, step, idx, value) -> value snapped (Scale Filter) */
fw_fill_apply          = 0x600f4281; /* stock fill generator (fill obj ctrl+0x2320, pattern view): the second Fill press */
fw_fill_default        = 0x600de895; /* (sel) -> what a new trig gets (stock Random fill: step vt+0x38) */
fw_chance              = 0x6010b22d; /* (step, chance option, play data) -> the trig plays (FUN_6010b22c on the Play+) */
fw_rnd_mod             = 0x600ee21d; /* the randomizer modulator vt[0]: (mod, step, idx, value, u8 passed) -> value (Rnd actions from the step's param 19; the live amount at mod + 0x30) */
fw_rnd_aff             = 0x600eddcd; /* its vt[4]: (mod, step, idx) -> the step's action touches idx (bank 2) */
fw_action_names        = 0x6007a8c4; /* const char *[10]: Play Step .. Humanize (sample tracks' Action) */
fw_action_names2       = 0x6007aad8; /* const char *[7]: bank 2's */
fw_chance_names        = 0x6007aa24; /* const char *[43]: "Always" .. "Skip 4 | Play 4" */
fw_kb_note             = 0x600d2395; /* Notes mode keyboard (nm + 0x14): (kb, note, vel, on); off: (kb, note, 0, 0) (iso.c) */
fw_patch_list          = 0x600db8e5; /* (vector out, synth manager, slot): the Patch list {u32 length, const char *name} (FUN_600e19e0) */
fw_patch_key           = 0x600c8929; /* (app, synth slot, std::function *): key 3 on a synth trig's PATCH row opens the patch picker (FUN_600e1a8c); its only caller the bl at 0x600e0bd0 */
fw_synth_in            = 0x600ddf45; /* the synths' input (object 0x20042390): its message handler, {type 4 on / 5 off, ch @4, note @6, vel @7} -> each synth's listener */
fw_patch_cb_vt         = 0x6007b63c; /* shared_ptr<Patch> control block vtable (FUN_600dbe04) */
fw_heap_brk            = 0x2003b198; /* char *: newlib _sbrk's break (FUN_601713e0), the heap's top so far */
fw_heap_free           = 0x20039b54; /* u32 *: newlib-nano malloc's free list (FUN_60150bf4), chunks {u32 size, next} */
fw_heap_limit          = 0x2005ca64; /* the heap's end (_sbrk's limit, FUN_60171490) */
fw_free_r              = 0x60150ab5; /* newlib-nano _free_r(reent, p): p's chunk into fw_heap_free's list (address order, merged) */
fw_impure              = 0x200015e8; /* void *: newlib's _impure_ptr (operator delete 0x601509ec passes it to _free_r) */
fw_clip_store          = 0x600dfca1; /* FUN_600dfca0(?, step, entry, ?): a step into a clipboard entry (params 0..20) */
fw_clip_load           = 0x600dfd59; /* FUN_600dfd58(sel, entry, step): a clipboard entry into a step */
fw_mode_param          = 0x600f0199; /* FUN_600f0198(mode, param, delta): the step mode's parameter edit (fw_step_mode_vt +0x1c) */
