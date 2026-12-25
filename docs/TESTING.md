# Testing checklist

If you've installed FreePlay, try these and [tell me what happened](../../../issues/new/choose). You don't need to do all of them. If you have an original Play, especially a K66 one, even "it booted and the menu looks right" is really useful.

Start with a project you don't mind losing, and load a loop or break into it.

## Basics

- [ ] It updates, restarts and works as normal.
- [ ] *Settings → Firmware* shows `1.3.0-FreePlay1.0.3` (Play+) or `1.6.0-FreePlay1.0.3` (original Play).
- [ ] Your existing projects load and sound the same.
- [ ] The Menu has LFO and Matrix rows.

## Slicer

- [ ] Put a break on a track. On its Start / End page, hold Shift, press the top key and turn the encoder to Slice.
- [ ] SLICES: turn the encoder. Does the waveform show the cuts?
- [ ] Press Play once, then tap the pads: each plays its slice.
- [ ] CUT: move a cut with the encoder. Click to split a slice, Shift + click to remove a cut. Any clicks in the sound?
- [ ] PLACE (Shift + bottom key): try On my trigs, Like the sample and One per step. Click to write, press Play. Does it sound like your loop?
- [ ] Hold a trig and turn the encoder, then tap a slice's pad. Does the trig play that slice?
- [ ] Undo brings your old trigs back.
- [ ] Switch back to One Shot: the trigs play the whole sample. Switch to Slice again: are your cuts still there?
- [ ] Save, then reload the project. Are your cuts still there?

## LFOs and Matrix

- [ ] Pick track 1, hold Map and touch the Filter knob. Press Play: does the filter move?
- [ ] Pick another track and map something else to the same LFO. Each should move only on its own track.
- [ ] Try all four LFOs with the top key.
- [ ] Open the Matrix. Does each knob change the square in the same position? On the pads, hold an LFO's block, press a destination, then set the amount on the grid's last column.
- [ ] Open the Filter knob page while it's playing. Does the curve move?
- [ ] **Try fast rates and Volume. Do you hear stepping or zipper noise?**
- [ ] **Map lots of things across all tracks. Do you hear dropouts?**
- [ ] Save, then reload the project. Are your LFOs still there?

## Sequencing

- [ ] Hold a trig and turn Volume: only that step changes.
- [ ] Hold a step and click the encoder: a lock trig. Put one in the middle of a long sample with a different Filter value. Does the sound change without a new note?
- [ ] On the Chance page, set up a second pair with Shift + PAIR. Does the trig play as you'd expect?
- [ ] Try a melodic Fill type (past Random+) and a new Randomize type.
- [ ] Give one track its own scale on the Note page (Shift + SCALE).
- [ ] Short-press View until the isometric keyboard comes up, and play it.

## Sound

- [ ] Filter page: Shift + TYPE through low-pass, high-pass, band-pass and bipolar, Shift + SLOPE for 24 dB. Sweep the cutoff while it plays: smooth, no clicks?
- [ ] Overdrive page: Shift + TYPE. Do the types sound different?
- [ ] Reverb / Delay page: open the editors with Shift + top key and Shift + bottom key, and change a few rows.
- [ ] Turn a knob while a long note plays: do you hear the change straight away?
- [ ] On Attack / Decay, does the amber line move through the envelope? Hold Shift there and set Sustain and Release. Do they sound right?

## Samples, MIDI and USB

- [ ] Load a long sample (a few MB). Does it play to the end without gaps?
- [ ] In Load Files, add a favourite (Shift + top key) and find it again at the top.
- [ ] On a MIDI track's Repeat page, try the Arp and the Echo (Shift + top key, Shift + bottom key).
- [ ] In *MIDI → CC Mapping → (channel) → Load Preset*, pick your synth. Do the CC knobs control what `cfw/presets/cc_presets.csv` says?
- [ ] Connect USB: does *Menu → USB Audio* show the meters? (On the original Play, set *Menu → USB Audio → USB Audio* to On and restart it first.)

## Everything else

- [ ] Colour a track in *Settings → Track Colours*, and a folder in *View Sample Pool*.
- [ ] Wait with nothing playing: does the screensaver come up, and does any key wake it?
- [ ] Tap tempo on the Tempo page with Shift + top key.
- [ ] Screen Brightness, Screen Dim and Knob Touch in Settings.
- [ ] Delete a project you don't need from *File → Delete Project*.

## Going back

- [ ] Flash the official firmware. Does it all work as before?
