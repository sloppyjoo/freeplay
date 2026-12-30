# Changelog

## FreePlay 1.0.7

**Fixed**

- With an external MIDI clock, the tempo at the top of the screen shows the clock's tempo, and Arp, Echo and synced LFOs run at it. Before, they kept the project's own tempo.

Settings → Firmware shows `1.3.0-FreePlay1.0.7` on the Play+ and `1.6.0-FreePlay1.0.7` on the original Play.

## FreePlay 1.0.6

**Fixed**

- Play+: Shift + INIT on the synth patch screen loads the init patch. Before, it restarted your Play+.

Settings → Firmware shows `1.3.0-FreePlay1.0.6` on the Play+ and `1.6.0-FreePlay1.0.6` on the original Play.

## FreePlay 1.0.5

**Fixed**

- Copying a pattern works again: in pattern mode, hold a pattern's pad and tap another. Hold + encoder still sets its colour.

**Changed**

- Slicer: PLACE starts on One per step when your track has fewer trigs than slices, so every slice lands. Turn the encoder left for On my trigs.

Settings → Firmware shows `1.3.0-FreePlay1.0.5` on the Play+ and `1.6.0-FreePlay1.0.5` on the original Play.

## FreePlay 1.0.4

**Fixed**

- Arp and Echo: Stop now ends them right away. Before, echoes and held arps played on.
- Arp: with two notes of the same pitch held, letting go of one keeps the other playing.
- Arp: letting go of the last note while its page is open can no longer crash your Play.
- Randomize: Octave Jump always moves by a full octave. Melodic Walk, Octave Jump and Mirror leave lock trigs and trigs without a note alone.
- Play+: waveforms and the mixer's meter show both sides of a stereo sample. Before, a sound only on the right was missing.
- MIDI tracks: the home screen shows the right Note Length. It showed a quarter of it.
- Load Sample Pack: the preview counts only the samples that will load.

Settings → Firmware shows `1.3.0-FreePlay1.0.4` on the Play+ and `1.6.0-FreePlay1.0.4` on the original Play.

## FreePlay 1.0.3

**Fixed**

- The screen no longer freezes while a heavy project plays. It could stand still until you pressed Stop. Now it keeps drawing, just slower when your Play is very busy.
- Long samples with long file or folder names stream from the SD card like the others. Before, they were loaded whole, and you could run into "Not enough sample memory".

**New**

- Slicer: put your slices in any order. On the Start / End page, hold a trig, then turn the encoder or tap a slice's pad to choose what it plays.

Settings → Firmware shows `1.3.0-FreePlay1.0.3` on the Play+ and `1.6.0-FreePlay1.0.3` on the original Play.

## FreePlay 1.0.2

**Fixed**

- Randomize: turning the amount now plays the type on the screen, and applying it keeps exactly what you heard. Before, all nine FreePlay types sounded like Duke Nuke until you applied them.
- Isometric keyboard: with a knob's page open, the encoder changes that page again, so you can switch synth patches while you play. Press Back to shift the keyboard with it.

Settings → Firmware shows `1.3.0-FreePlay1.0.2` on the Play+ and `1.6.0-FreePlay1.0.2` on the original Play.

## FreePlay 1.0.1

**Fixed**

- The Master FX menu (Shift + View) shows each effect with its preset again, and a click lets you change it right in the list. In 1.0 the screen only said "Click to open".

Settings → Firmware shows `1.3.0-FreePlay1.0.1` on the Play+ and `1.6.0-FreePlay1.0.1` on the original Play.

## FreePlay 1.0

Every page redrawn, a new Slicer, four LFOs, and a lot more. Runs on the Play+ 1.3.0 and on both kinds of original Play (1.6.0, RT and K66), all three tested on hardware. Settings → Firmware shows `1.3.0-FreePlay1.0` or `1.6.0-FreePlay1.0`.

**New**

- The original Play with a K66 processor gets FreePlay too, with everything the RT Play has. One file, `PolyendPlay_FreePlay.ppf`, carries both versions, like the official firmware, and each Play installs its own.
- Every page redrawn: a home screen with the track's filter, envelope, waveform and effects at a glance, and a picture on every knob page.
- A new Slicer: 2 to 64 slices, every cut placeable by hand and snapped to a quiet point, the pads play the slices, and nothing touches the pattern until PLACE (On my trigs, Like the sample or One per step). Two engines per track: One Shot and Slice.
- Four LFOs (0.1 had two), and the Matrix on the pads: hold an LFO, press a destination. An LFO can move another LFO's rate.
- Parameter locks on every page, and lock trigs: a step that changes the sound without a new note.
- Three chance / action pairs per trig.
- Fill types: Scale Run, Harmonize, Bassline, Melodic Walk. Randomize types: Melodic Walk, Octave Jump, Mirror, Humanize, Accent, Ratchet, Chance Dice, Action Dice, Start Scatter.
- Scale and root per track.
- Isometric keyboard across the whole grid, a short press of View away.
- A new filter engine: low-pass, high-pass, band-pass and bipolar, 12 or 24 dB, per track, without clicks.
- Overdrive types per track (Drive+, Drive, Sat, Soft, Hard), and Bit Depth as a sample-rate reducer with its own bit crush.
- Reverb and Delay editors, with your own presets.
- Turn a knob while a sample plays and you hear it at once, not just on the next trig.
- Long samples stream from the SD card instead of filling the sample pool (experimental).
- File browser: favourites, a play key for files, Load Files opens where you were. The Sample Pool on one screen with waveforms. Sample packs show whether they fit before you load them.
- Arp and Echo for MIDI tracks, and synth tracks on the Play+.
- USB audio: a meter per output, your computer's audio mixed in with its own effect sends, and recording from USB straight to a sample. On the original Play, turn it on in Menu → USB Audio → USB Audio (from the next start-up).
- MIDI knob pages, with the CC knobs named by their mapping.
- Play+ synths: a patch editor on the knobs, a patch per trig, randomize.
- Track colours and pattern colours, next to the folder colours.
- Screensavers: Life, Cascade and Pipes, only while nothing plays.
- A mixer when several tracks are selected, a pattern overview, Perform cards, and what an export will write before it does.
- A crash report on the card (`FreePlay/crash.txt`) if the device ever restarts by itself.
- Faster screen: screen updates take about half the work, with exactly the same picture (Play+, RT and K66 Plays).
- Pads light up sooner: the firmware looks for changed pad lights every 2 ms instead of every 20 ms.
- A faster main loop: two checks the official firmware repeats thousands of times a second now skip empty data, so the device reads its knobs and pads about 20 % more often than 0.1 did, and about 70 % more often than the official firmware (Play+ and RT Play; partly on the K66).
- Settings → Controls: Stock puts back the official way of doing whatever FreePlay reworks.
- The installer takes Polyend's zip as downloaded, and in Chrome or Edge it can write the files to the card for you.

**Changed**

- Shift works the same way on every page: Shift + one of the two keys left of the screen picks an extra value, and it stays picked when you let go of Shift. Turn to change it. A tap of the key again, or Back, returns to the main values.
- The reverb no longer clicks when it's fed something loud (the official one does).
- LFO amounts go twice as far: at 100 % an LFO swings the whole range each way.
- Your LFO settings now go along with Save Project As.
- Delete Unused Samples asks before it deletes.
- FreePlay needs no files of its own on the card any more (0.1 had a FreePlay folder).

**Removed**

- The 0.1 Slice menu, Points and To Folder (saving slices as their own samples): the new Slicer replaces them.
- Menu → Tap Tempo: it's on the Tempo page (Shift + top key).

**Fixed**

- Recording the Play+ over USB no longer clicks. When a pattern got busy, the audio reached the computer a moment late, and the computer filled the gap with a few samples of older audio.
- Knob pages no longer slow the device down while it plays. Parameter changes during playback felt laggy in 0.1.
- Pad lights stay as the official firmware sets them while the grid shows tracks 9 to 16.
- Long sample names no longer run into other text.
- Delete Project also removes the project's LFO, Sustain and Release settings, so a new project with the same name starts clean.
- Folder colours: a folder set back to White no longer takes up one of the 96 places.
- New projects are always saved in the Projects folder (the official firmware could put one in the card's root).

**Known limits**

- LFOs, Sustain and Release work on sample tracks only.
- Slicer: a slice's pad only plays once the track has played; undo doesn't bring back a moved cut.
- Long samples: on the Play+, a long stereo sample pitched up a lot can have short gaps.

## FreePlay 0.1 beta

The first public release, for the Play+ 1.3.0 and the original Play 1.6.0 with an RT processor. Runs on my own Play+. The original Play build has only run on a virtual device.

**New**

- Slicer: pick a track with its select pad, set the slices, choose In time, Every step or My trigs, and apply. Trigs are made for you. Place cuts by hand with Points, or save each slice as its own sample.
- Two LFOs with seven shapes, tempo sync and restart on Play. Each LFO has its own amount for every track and parameter.
- Matrix: one knob per parameter, in a grid laid out like the knobs. The encoder works too.
- Hold Map and touch or turn a knob to map it.
- Knob pages show a parameter moving when an LFO is on it.
- Moving playhead in the waveform and envelope views.
- Sustain and Release on the Shift layer of the Attack / Decay knob.
- Sample Start / End editor with a waveform and zoom.
- MIDI CC presets: 8 slots of your own, and 43 synths.
- Knob-page visuals: Master VU meter and limiter history, Note keyboard, Volume and Pan meters, Filter curve, Attack / Decay envelope.
- Preset lists on Shift: reverb, delay, limiter, saturation, scale and root note.
- Folder colours in the sample pool and on the step pads.
- Tap tempo, Shift + encoder for bigger moves, Screen Brightness, Screen Dim, Knob Touch, File → Delete Project.
- Synth randomizer on the Play+.
- An installer that runs in your browser.

**Known limits**

- K66 Plays aren't supported yet.
- LFOs, Sustain and Release work on sample tracks only.
- Nothing has been tested on a real original Play.
