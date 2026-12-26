# FreePlay

Custom firmware for the Polyend Play and the Play+.\
A proper slicer, four fully assignable LFOs and a mod matrix, an arp for MIDI tracks, and sample streaming from the SD card, just to name a few!\
FreePlay only adds to the stock Polyend experience: everything you’re familiar with still works as you’d expect.

![Redrawn Home Screen, track 1 selected, track 1 contains a sliced drum break. sequence playing at 120 bpm](screens/home.png)

## Read this first

**This is not made or supported by Polyend.** Please don't take FreePlay problems to Polyend support. Report them [here](../../issues) instead.

**It covers every original Play.** Polyend built the original Play with two different processors, called RT and K66. Like the official firmware, the FreePlay file for the original Play holds a version for each, and your Play installs the one it needs.

| Your device | Firmware it needs | Does FreePlay work? |
|---|---|---|
| **Play+** | 1.3.0 | Yes. I use it on my own Play+. |
| **Original Play, RT processor** | 1.6.0 | Yes. Tested on my own RT Play. |
| **Original Play, K66 processor** | 1.6.0 | Yes, with the same features as the RT Play. Tested on a real K66 by a tester. |

**Not sure which Play you have?** You don't need to know: the same file works on both. If you report a problem, though, it helps to say which one you have, if you know.

You can always go back. See [Going back to the official firmware](#going-back-to-the-official-firmware).

## What's in it

**Slicing**
- [Slicer](#slicer): cut a sample into 2 to 64 slices, place every cut by hand, then lay them out on the pattern
- [Sample Start / End editor](#sample-start--end-editor) with a real waveform
- [Moving playhead](#moving-playhead): see where the sample is as it plays

**Modulation**
- [LFOs and Matrix](#lfos-and-matrix): four LFOs, with separate amounts for every track and parameter, and a mod matrix on the pads

**Sequencing**
- [Parameter locks and lock trigs](#parameter-locks-and-lock-trigs): change the sound mid-note without a new trig
- [Three chance pairs per trig](#three-chance-pairs-per-trig)
- [New Fill and Randomize types](#new-fill-and-randomize-types)
- [Scale per track](#scale-per-track)
- [Isometric keyboard](#isometric-keyboard) across the whole grid

**Sound**
- [Better knob pages](#better-knob-pages): VU meter, keyboard, filter curve, envelope, effect pictures
- [A new filter](#a-new-filter): low-pass, high-pass, band-pass and bipolar, 12 or 24 dB
- [Overdrive types and Bit Depth](#overdrive-types-and-bit-depth)
- [Reverb and Delay editors](#reverb-and-delay-editors)
- [Sustain and Release](#sustain-and-release) on samples

**Samples and files**
- [Long samples](#long-samples) stream from the SD card
- [File browser and Sample Pool](#file-browser-and-sample-pool): favourites, waveforms, folder colours

**MIDI, USB and synths**
- [Arp and Echo](#arp-and-echo) for MIDI tracks
- [USB audio](#usb-audio): meters, computer audio in, recording straight to a sample
- [MIDI knob pages and CC presets](#midi-knob-pages-and-cc-presets): save your own, or load one of 43 synths
- [Play+ synths](#play-synths): a nicer patch editor, a patch per trig

**And the rest**
- [Colours](#colours) for tracks, sample folders and patterns
- [Screensavers](#screensavers)
- [Smaller things](#smaller-things): tap tempo, faster encoder, mixer, screen brightness, deleting projects and more
- [Faster screen and pads](#faster-screen-and-pads): screen updates take about half the work, pads light up sooner

## The controls this guide talks about

FreePlay follows the same controls throughout

- **The two keys left of the screen.** The two tiles at the screen’s left edge name what each key does. Hold Shift to see the page’s extra values: Shift + a key picks one, and it stays picked when you let go of Shift. Turn the encoder to change it. A tap of the key again (or Back) returns to the main two.
- **The encoder**, the big knob next to the screen. Shift + encoder zooms the waveform views and moves values in bigger steps everywhere else.
- **The select pads**, the rightmost pad on each row of the grid. On FreePlay's screens, pressing one picks that row's track. The track you've picked blinks blue.
- **Back**, the left soft key under the screen. It always takes you out of where you are.

## How to install

This takes about five minutes. You'll need your Play or Play+, its SD card, and a computer that can read the card. There's nothing to install on your computer.

FreePlay isn't shared as a ready-made firmware file, because that would mean giving out Polyend's firmware along with it. Instead, you download the official firmware yourself, and the installer page adds FreePlay to it.

### Step 1: Back up your SD card

Put the card in your computer and copy everything on it to a folder on your computer. Your projects are in the `Projects` folder. FreePlay isn't meant to touch them, and a backup costs you nothing.

### Step 2: Get the official firmware

Download the official firmware for your device from [polyend.com](https://polyend.com). It has to be exactly this version, and the installer will refuse any other:

- Play+: **1.3.0**, a file called `PlayPlus_v1.3.0.ppf`
- Original Play: **1.6.0**, a file called `PolyendPlay_v1.6.0.ppf`

### Step 3: Open the installer and drop the file on it

**[Open the FreePlay Installer](https://sloppyjoo.github.io/freeplay/install.html)**

Drag your firmware file onto the page, or click to choose it. Polyend's zip works too, just as you downloaded it. The page checks that it's the exact official file, adds FreePlay, then checks the result matches the build I tested, byte for byte. Your file never leaves your computer: all of this happens inside the browser tab.

Don't rename it. The device only lists firmware files whose names it recognises.

If the page says it doesn't know your file, you have a different version or the download was damaged. Download it again.

### Step 4: Copy to the SD card

Copy the files the installer gives you to the SD card, as it shows you. Both go in the card's `Firmware` folder: the FreePlay file, and the official file, which is your way back. Nothing else goes on the card. In Chrome or Edge the page can also write them to the card for you.

Then **eject the card properly** before you pull it out (on a Mac, click the eject symbol in Finder; on Windows, use *Safely Remove Hardware*). Pulling it out without ejecting can leave a damaged file on the card, and damaged firmware is the last thing you want to flash.

### Step 5: Flash it

1. Put the card in your device and turn it on.
2. Go to *Settings → Firmware → Update Firmware*.
3. Pick the FreePlay file and confirm.
4. The screen shows *Updating firmware, please do not power off*. This takes about 45 seconds. **Don't turn the device off or pull the card out while it's up.** When it's finished, the device restarts by itself.

### Step 6: Check it worked

Go to *Settings → Firmware* and look at the version. It should say `1.3.0-FreePlay1.0.4` on the Play+, or `1.6.0-FreePlay1.0.4` on the original Play. Your Menu should now have **LFO** and **Matrix** rows.

### Prefer the command line?

The same patcher is available as a Python script, if you'd rather not use a browser. Download this repository, then run:

```
python3 patcher/freeplay_patch.py PlayPlus_v1.3.0.ppf
```

It takes Polyend's zip too, and writes the FreePlay file next to the one you gave it.

## Going back to the official firmware

Flash the official file the same way you flashed FreePlay: *Settings → Firmware → Update Firmware*, then pick `PlayPlus_v1.3.0.ppf` or `PolyendPlay_v1.6.0.ppf`.

**If the device won't start up properly,** use the reset button. It flashes whatever firmware it finds in the `Firmware` folder, as long as there's only one file:

1. Take the card out and put it in your computer.
2. In the `Firmware` folder, leave only the official firmware file (`PlayPlus_v1.3.0.ppf` or `PolyendPlay_v1.6.0.ppf`). Delete any other firmware files, or move them somewhere else on your computer.
3. Eject the card properly and put it back in the device.
4. Press the small reset button on the back of the device. It installs the official firmware from the card.

FreePlay only changes the main application. It doesn't touch the bootloader, the small program that does this reinstalling, which is why this works.

## Slicer

Every sample track runs one of two engines: One Shot (the stock way) or Slice. On the Start/End page, Shift + top key picks one (more to come). On a Slice track, that page is the Slicer.

![The slicer](screens/slicer_main.png)

- **SLICES** (top key): the encoder sets 2 to 64 even slices.
- **CUT** (bottom key): the encoder moves the selected cut. It snaps to a quiet point, so there's no click. Click splits the slice in two, Shift + click removes the cut.
- The pads are the slices: tap one to hear it and select it.
- Shift + encoder zooms in.

Nothing touches your pattern until **PLACE** (Shift + bottom key). Turn the encoder to choose how the slices land:

| | |
|---|---|
| **On my trigs** | Each of your trigs gets the next slice, in order. |
| **Like the sample** | Each slice lands where it falls in the sample, spread over the track. |
| **One per step** | Slice 1 on step 1, slice 2 on step 2, and so on. |

The numbered squares and the pads show the result first. Click to write it (one undo brings the old trigs back), or Back to leave it.

To choose one trig's slice yourself, hold the trig, then turn the encoder or tap a slice's pad.

After that, moving a cut only changes the trigs that play its slices. Back on One Shot, the trigs play the whole sample, and the cuts wait for you. They're saved with your project.

## Sample Start / End editor

A full waveform view. The encoder moves a cursor, the top key sets the start and the bottom key the end. Shift + encoder zooms in, up to 128 times.

![The Start / End editor](screens/startend.png)

It shows the trigs you're holding, or else the home track. If the end is before the start, the page says REV.

## Moving playhead

An amber line shows where the sample is as it plays, on the home screen, in the Start / End editor and the Slicer. The Attack / Decay page shows it on the envelope too.

![The playhead](screens/playhead.png)

## LFOs and Matrix

Open it from Menu → LFO, or from the LFO key on the home screen.

**Each LFO has its own amount for every parameter on every track.** So LFO 1 can sweep the filter on track 1 and move the pan on track 3 at the same time, and LFO 2 can work on the same filter if you want. If several are on the same thing, they add together.

### Setting up an LFO: Menu → LFO

![The LFO screen](screens/lfo.png)

There are four LFOs. The top key steps through them (Shift + top key goes back), each in its own colour.

Turn the encoder to move between the settings, click to take one, turn to change it, and click again to let go.

| Setting | What it does |
|---|---|
| **Rate** | How fast it moves, from 0.05 to about 47 Hz. With Sync on Tempo, this becomes musical lengths from 8 bars to 1/32. |
| **Shape** | Sine, Triangle, Ramp Up, Ramp Down, Square, Random or Drift (a smoother random). |
| **Depth** | A master amount for this LFO. At 100 %, an amount of 100 swings the whole range each way from the knob's value. Turning it down shrinks everything it's mapped to. |
| **Sync** | Free runs at its own speed. Tempo follows your project. |
| **Retrig** | Off lets it run on. Play restarts it each time you press Play. |

### Mapping it: pick a track, then turn knobs

Hold MAP and touch a knob, then turn it to set the amount. Tap MAP to open the Matrix.

![Mapping the Filter knob](screens/lfo_map.png)

That's it. Press Play and listen. Hold Shift as well to reach the knob's second parameter, like Resonance on the Filter knob. To remove a mapping, hold Map, touch the knob and let go.

### Seeing it all: Menu → Matrix

![The Matrix](screens/matrix.png)

Open it from Menu → Matrix, or from the LFO page. It turns all the pads into a patch bay.

| | | | | |
|---|---|---|---|---|
| Microtune | Note | Sample End | Reverb | Delay |
| Pan | Volume | Sample Start | Overdrive | Bit Depth |
| Resonance | Filter | Attack | Decay | LFO Rate |

On the pads, the four LFOs are the 2 x 2 blocks on the left, and the blocks on the right are the destinations, laid out like the table. Hold an LFO's block and press a destination to patch or unpatch it. Then set the amount with the knobs, or with the grid's last column, next to the select pads: it's a fader for the route you just patched, from +50 at the top to −50 at the bottom. The last block holds the LFOs' rates, one corner each, so one LFO can speed up or slow down another. Tap an LFO's block to see it on the screen.

Prefer the encoder? Turn it to move between squares, click to take one, turn to change it, and click again to confirm. Shift + click clears a square. The top key switches between LFOs, and the select pads switch tracks.

The boxes at the top right show the tracks: a lit box means this LFO is moving that track, and a white frame marks the track you're editing. To edit several tracks at once, hold one select pad and tap the others. Shift + select pad picks all of them.

### Seeing the LFO work

Every page shows its parameters moving in real time. Turning a knob yourself shifts the LFO’s movement with it.

![The filter page following an LFO](screens/lfo_filter.png)

**Good to know:**
- LFOs work on sample tracks only for now.
- Filter, Volume, Pan and the other sound parameters move continuously. Sample Start, Sample End, Attack and Decay change at the start of each note.
- Your LFO settings are saved with your project, and *Save Project As* takes them along to the new copy.

## Parameter locks and lock trigs

Hold a trig and turn a knob: only that step changes, on every page, FreePlay's included. Hold an empty step and turn a knob for a new trig with that value, as on the official firmware.

A **lock trig** changes the sound without a new note. Hold a step and click the encoder: its pad lights dimmer. Click again to make it a normal trig. So a long sample can start on step 1, and a lock trig on step 9 can close the filter halfway through it.

On a MIDI track, a lock trig sends just its locked CCs; on a Play+ synth track, it moves the sounding synth's macros. Lock trigs survive copy and paste, variations, undo and saving.

## Three chance pairs per trig

The official firmware gives each trig one chance and one action. FreePlay gives it three pairs that work on their own, so things can get really wild. A trig only plays when all of its conditions pass.

On the Chance page, hold Shift and press PAIR, then pick pair 1, 2 or 3 (pair 1 is the official one) with the encoder or the Chance knob. They then edit that pair on the trigs you're holding, or else on the whole track. The page's last row, TRIG, switches a trig between Lock and Normal.

## New Fill and Randomize types

**Fill:** turn TYPE past Random+ for four melodic types. Press Fill again to fill the steps you've selected, or every step of the selected tracks.

| Type | What it does |
|---|---|
| **Scale Run** | Up, down or up-and-down the scale |
| **Harmonize** | Triads or sevenths on your notes |
| **Bassline** | One of eight bass patterns |
| **Melodic Walk** | A wandering melody, as busy as you set it |

**Randomize:** turn the Type knob past the official types for nine more: Melodic Walk, Octave Jump, Mirror, Humanize, Accent, Ratchet, Chance Dice, Action Dice and Start Scatter.

Both undo as usual.

## Scale per track

Each track can follow the project's scale or have its own. On the Note page, hold Shift, press ROOT or SCALE and turn the encoder. The first choice, Project, follows the project.

Picking a scale turns on the Scale Filter: notes play in the track's scale, and the Note knob, the Chord page and the keyboards follow it when you enter notes.

## Isometric keyboard

Deluge-style, a short press of View away: View steps through the plain grid, the official small keyboard and the isometric keyboard across the whole grid. A long press still opens the piano roll.

It's always in key: the bottom-left pad is the lowest note, each pad to the right is the next scale note, and each row up is three scale notes higher. The root lights in the track's colour. On the home screen, the encoder shifts it by a scale note, Shift + encoder by an octave. With a knob's page open, the encoder changes that page. The side columns keep their usual jobs.

## Better knob pages

Visual feedback wherever possible: VU meters and limiter, filter curve, ADSR, reverb and delay visualization.

- **Master / Limiter:** a live VU meter, with a history that turns red where the limiter is working
- **Note / Microtune:** a keyboard with your note lit
- **Volume / Pan:** level and pan meters
- **Filter / Resonance:** the filter's response curve
- **Attack / Decay:** the envelope
- **Overdrive / Bit Depth:** each overdrive type’s real curve, and the crushed wave
- **Reverb / Delay:** the tail and the echoes, with the preset's name

Pages without a picture of their own, like Chance, Randomize, Play Mode and Repeat, get one too. When the trigs you're looking at have different values, the page shows the range.

Turn a knob while a sample plays and you hear the change right away, not just on the next trig.

![The Master page](screens/page_master.png)

![The Note page](screens/page_note.png)

![The Volume and Pan page](screens/page_volume.png)

![The filter response curve](screens/page_filter.png)

![The Attack / Decay envelope](screens/page_envelope.png)

## A new filter

The sample filter runs on a new SVF engine: smooth sweeps, no clicks. On the Filter page, Shift + TYPE picks Low-Pass, High-Pass, Band-Pass, Bipolar (the official filter's way: one side low-pass, the other high-pass) or Off. Shift + SLOPE picks 12 or 24 dB. Each track keeps its own.

## Overdrive types and Bit Depth

On the Overdrive / Bit Depth page, Shift + TYPE gives each track its own drive: Drive+ (the official one), Drive, Sat, Soft or Hard. Bit Depth now lowers the sample rate, shown in Hz, and Shift + BITS crushes the bits on top.

## Reverb and Delay editors

On the Reverb / Delay page, Shift + top key opens the reverb editor (preset, size, diffusion, damping, pre-delay) and Shift + bottom key the delay (preset, time, feedback, ping-pong, lo-fi, tone). The encoder picks a row, the knob turns it, and you hear it straight away. Change a preset and it becomes your own, marked User.

The official reverb clicked when it was fed something loud. FreePlay's doesn't.

## Sustain and Release

On the Attack / Decay page, hold Shift and pick SUSTAIN or RELEASE with the left keys.

![Sustain and Release](screens/envelope.png)

- **Sustain** is the level the sound falls to after the Attack, over the time set by Decay. Off, the default, behaves exactly like the official firmware.
- **Release** fades out the last part of the sample.

These are set per track, for the track you touched last. Sample tracks have no "key released" moment, so Release always works from the end of the sample, and not from when a note stops. Sustain levels follow the same curve as the Volume knob, so 30% sounds like the Volume knob at 30%.

## Long samples

They stream straight from the SD card, so they don’t eat into your sample pool. Still experimental.

A sample over about 256 KB keeps only its first part in the pool, and the rest plays from the card. You load and use it like any other sample.

## File browser and Sample Pool

Favourites pinned to the top, and easier digging through subfolders.

In Load Files and the sample pack lists, the top key plays a file (or opens a folder), and the bottom key or Back goes up a folder. Shift + top key adds a file to the Favourites row at the top. Load Files opens where you loaded from last time.

*Samples → View Sample Pool* shows every folder and sample on one screen: waveforms, lengths, which tracks use each sample and how much memory each folder takes. *Load Sample Pack* shows what a pack holds and whether it fits before you load it, and *Delete Unused Samples* asks before it deletes anything.

## Arp and Echo

On a MIDI track's Repeat page (and synth tracks on the Play+), Shift + top key opens the arp and Shift + bottom key the echo. The encoder picks a row, a click changes it.

- **Arp:** plays the notes you hold (on the pads, or from trigs) Up, Down, Up-Down or Random, at 1/32 to 1/4, over 1 to 4 octaves, with its own gate length.
- **Echo:** 1 to 8 repeats, 1/16 to 16/16 apart, each one quieter and, if you like, transposed.

With both on, the arp is echoed. The settings belong to the MIDI channel and are saved with your project.

## USB audio

The original Play gets USB audio: set *Menu → USB Audio → USB Audio* to On, and from the next start-up your computer sees it as an audio interface (every track on its own channels on the RT Play, stereo on the K66 Play). The Play+ has it already.

On both, *Menu → USB Audio* has a meter for everything going in and out, and audio from your computer is mixed in, with its own level and its own reverb and delay send.

You can also record from USB straight to a sample: arm it, wait for a signal if you like, and press Stop. The take is saved in `Samples/USB Takes` and loaded into the pool.

## MIDI knob pages and CC presets

MIDI tracks get knob pages too: velocity, note length, program and chord with a picture each, and pitch bend on the Note knob. The CC knobs are named by what they're mapped to, like "CUTOFF · CC 74".

If you sequence an external synth, you've probably typed the same CC numbers into *MIDI → CC Mapping* more than once. Now you don't have to.

Go to *Menu → MIDI → CC Mapping*, pick a channel, and scroll to the bottom of the list:

- **Load Preset** lists your own presets, then 43 synths. Pick one and the channel's 8 CC numbers are filled in.
- **Save Preset** stores the channel's numbers in one of 8 slots, which every project can use.

![CC presets](screens/cc_presets.png)

Korg, Novation, Arturia, Moog, Sequential, Oberheim, Roland, Behringer, Elektron, Waldorf, ASM, Modal, Dreadbox, Access, UDO and Yamaha are included. The full list, with what every slot does on each synth, is in [`cfw/presets/cc_presets.csv`](cfw/presets/cc_presets.csv).

**Good to know:**
- The Play only has 8 CC slots per channel, so each preset is my pick of the 8 most useful controls, not the synth's whole CC list.
- The slots keep their stock names. On a synth with no reverb, the "Reverb Send" slot might hold LFO rate instead. Check the list above to see what's what.
- Your synth has to be set to receive CCs. It's usually a setting like `MIDI Rx CC` or `Param Rcv`.
- I checked a sample of these against the manufacturers' manuals, but I can't test 43 synths. If one's wrong, please tell me.

## Play+ synths

A nicer patch editor, a patch per trig, and randomizing.

On a synth track's home screen, **PATCH** (the bottom key) puts the patch on the 15 knobs, and the encoder turns the pages. The top key randomizes it, Shift + top key starts it from scratch, and Shift + Back undoes. On the VAP and WTFM engines, the bottom key then opens the synth's own mod matrix.

To give a trig its own patch, hold the trig, press the bottom key and turn the Sample knob: its second row is PATCH. *Synths → (synth) → Randomize* has Subtle, Medium and Wild, with undo.

## Colours

Give every track and sample folder its own colour. Hate colours? No judgement: the pads can look exactly like stock.

- *Settings → Track Colours*: a colour per track, live on the pads. STOCK POLYEND puts the official colours back.
- Folder colours: in *Samples → View Sample Pool*, press COLOR. Trigs light in their sample's folder colour, in every project.
- Pattern colours: hold a pattern pad and turn the encoder.

![Choosing a folder colour](screens/colours.png)

## Screensavers

They only kick in when nothing is playing and nobody is touching anything.

Pick Life, Cascade, Pipes or Off in *Settings → Screensaver*, and how long it waits in *Screensaver After* (1 to 30 minutes). Any key, pad or knob wakes it, and does nothing else.

## Smaller things

- **Tap tempo:** on the Tempo page, hold Shift and tap the top key in time.
- **Faster encoder:** hold Shift while turning. It moves 10 times as far on knob pages, a full octave at a time on Note, and 5 rows at a time in menus.
- **Faster Attack and Decay:** ten times faster per click than the official firmware.
- **Screen Brightness** and **Screen Dim**, in Settings.
- **Knob Touch: Turn Only**, in Settings, so touching a knob doesn't change the page until you turn it.
- **File → Delete Project**, so you don't need a computer to tidy up.
- **Mixer:** select two to eight tracks and open the Volume page. Each track gets a fader and a meter.
- **Pattern overview:** the Pattern key shows every pattern, the one playing and the one queued next.
- **Perform:** the effect you're holding shows its own card.
- **Export:** File → Export tells you how many files you'll get and how big they are.

## Faster screen and pads

- **Screen updates take about half the work.** The official firmware sends every byte to the display through a general-purpose driver. FreePlay sends the same bytes with much less work in between, so the screen keeps up better while you turn knobs during playback, and more of the processor is left for sound. The picture is exactly the same.
- **Knobs and pads are read more often.** Two checks the official firmware repeats thousands of times a second now skip empty data, so the device gets round to your knobs and pads about 70 % more often than the official firmware (Play+ and RT Play; partly on the K66).
- **Pads light up sooner.** The official firmware looks for changed pad lights only every 20 milliseconds. FreePlay looks every 2 milliseconds, so a pad lights about 10 times sooner after you press it.
- **Settings → Controls** is new. Set it to **Stock** and FreePlay goes back to the official firmware's way of doing the things it reworks. Today that's the faster screen, and later versions will put their reworked controls behind the same switch. It's there in case you ever suspect something.

## Known limits

- LFOs, Sustain and Release work on sample tracks only.
- Slicer: a slice's pad only plays once its track has played (press Play once), and undo doesn't bring back a moved cut (the trigs' undo works).
- Long samples are experimental. On the Play+, a long stereo sample pitched up a lot (above about note 105) can have short gaps: the card can't keep up.
- There's no loop point feature yet. I've tried it out and it looks possible, so it's a good candidate for a future version.
- I don't have a load meter yet, so heavy LFO use could cause audio dropouts I haven't found. If you hear any, tell me what was playing.

## Make your own version

FreePlay is open source, and I'd love to see what other people do with it. Fork it, change it, and share your own. [docs/DEVELOPING.md](docs/DEVELOPING.md) explains how to build it and test it on a virtual Play with no hardware needed, and [docs/FIRMWARE_NOTES.md](docs/FIRMWARE_NOTES.md) lists what's known about the official firmware so far. [CONTRIBUTING.md](CONTRIBUTING.md) has what would help most.

## Reporting bugs

Please [open an issue](../../issues) and tell me:

1. Your device: Play+, or original Play
2. What you did, what you expected and what happened instead
3. A photo of the screen, if something looks wrong

If your device froze, tell me what screen it was on and what you pressed last. If it restarted by itself, the card has a crash report in `FreePlay/crash.txt` (`crash.bin` on a K66 Play): please attach it. There's also a [testing checklist](docs/TESTING.md) if you'd like to help test.

## For the curious: how it works

FreePlay is written in C and compiled for the device's processor. The installer adds this code to your copy of the official firmware file, and changes a small number of pointers in the original firmware so it calls the new code. Every line of the official file that FreePlay doesn't need to change stays exactly as it was. The installer page is plain HTML and JavaScript (`install.html`, `patcher/freeplay.js`), so you can read exactly what it does.

## Credits and license

FreePlay was built with a lot of help from AI (Claude, an AI coding tool), and tested on my own Play+ and RT Play. You'll see that in the commit history too.

USB audio, several Randomize types and the arp / echo follow ideas from [play-envyu](https://github.com/envyuu/play-envyu) by envyuu (MIT)

SD streaming uses Tracker CE’s hybrid SD streaming (MIT).

The reverb is Mutable Instruments' Elements reverb by Emilie Gillet (MIT), which the official firmware already uses; FreePlay's version fixes its clicks. The filter follows the SVF in Mutable Instruments' stmlib, by the same author (MIT).

FreePlay's screen fonts: [Inter](https://rsms.me/inter/) by the Inter project authors, SIL open font license 1.1

CC numbers come from [MIDI Guide](https://github.com/pencilresearch/midi) by Pencil Research and its contributors, under [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/). The preset list in `cfw/presets/cc_presets.csv` is shared under the same license.

The full list of third-party parts and their licences is in [NOTICE.md](NOTICE.md). Everything else here is MIT licensed (see `LICENSE`). Polyend, Play and Play+ are trademarks of Polyend. The official firmware belongs to Polyend and isn't included here. FreePlay isn't affiliated with or endorsed by Polyend.

Screenshots come from a virtual device, so colours may look a little different on the real screen.
