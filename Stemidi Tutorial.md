# Stemidi Tutorial

Stemidi 1.3 for Cubase 14 (Mac and Windows)

This guide walks you through everything Stemidi can do, one step at a time. You don't need any experience with MIDI conversion or stem separation. Each section starts with what you'll get, then shows you how to get it.

---

## 1. What Stemidi does

Stemidi is a plugin that sits on a track in Cubase. It does three main jobs:

1. **Splits a finished song into separate parts ("stems").** You get vocals, drums, bass and "other" (everything else). With the 6-stem model you also get guitar and piano. Drums can be split again into kick, snare, toms and cymbals, and vocals into **lead vocals, harmonies and ad-libs**.
2. **Turns audio into MIDI.** Every stem, or any audio track, becomes MIDI notes you can edit, quantize, or play with a different instrument.
3. **Replaces the sound with a real instrument.** It plays the notes through any VST instrument, such as Groove Agent SE for drums or HALion Sonic for bass and keys, or through its own **Sampler** built from any sound you drop in. You can preview the result inside Stemidi, then render a brand-new, spill-free audio file of that part.
4. **Puts the results straight into your project.** Double-click a stem, or press **Drop all audio into project** / **Drop all MIDI into project**, and everything lands at the right position. Chords played by the instruments can go onto Cubase's chord track.

Typical uses:

- Remake a drum part with your own kit
- Pull a bass line out of a song and get its MIDI
- Remove bleed from a live recording
- Build a backing track
- Learn a song note by note

---

## 2. Before you start

### Installation

| Computer | Where the plugin goes |
|---|---|
| Mac | `~/Library/Audio/Plug-Ins/VST3/Stemidi.vst3`. This is already installed on your MacBook Pro. |
| Windows | Download `Stemidi_Windows_VST3.zip` from the [Stemidi 1.2.0 release](https://github.com/joallulu-sketch/Stemidi/releases/tag/v1.2.0). Unzip it and copy the `Stemidi.vst3` folder into `C:\Program Files\Common Files\VST3\`. |

### Make Cubase find it

1. Start Cubase.
2. If Stemidi doesn't show up in the plugin list, open **Studio > VST Plug-in Manager** and click **Rescan**.
3. If it's listed as blocked, select it and click **Reactivate**.

### The one-time downloads

The first time you split a song, Stemidi downloads its separation models. After that it works offline.

| Model | Size | When |
|---|---|---|
| 4-stem model | 84 MB | First time you separate a song |
| 6-stem model | 55 MB | Only if you pick the 6-stem option |
| Drum-split model | 167 MB | First time you separate with **Split drums** on |
| Model runtime (ONNX Runtime by Microsoft) | 39 MB (Mac) / 97 MB (Windows) | First time you use **Split vocals** or **Chord model** |
| Vocal model (UVR Karaoke 2) | 53 MB | First time you separate with **Split vocals** on |

The chord model (Spotify's Basic Pitch) is built into the plugin, so it needs no download of its own.

> **Mac note:** lead/harmony/ad-lib vocals and the chord model need an Apple silicon Mac (your M1 is fine). If Cubase is set to "Open using Rosetta", turn that off in Finder (right-click Cubase > Get Info).

They are saved in these folders:

- Mac: `~/Library/Application Support/Stemidi/Models`
- Windows: `%APPDATA%\Stemidi\Models`

---

## 3. A quick tour of the window

![Stemidi boombox](https://raw.githubusercontent.com/joallulu-sketch/Stemidi/main/docs/screenshot-boombox.png)

Stemidi looks like a black-and-gold 80s boombox, and every knob, key and switch on it works. You can make the window bigger or smaller by dragging its bottom-right corner; everything scales together.

### The keys on top

| Key | What it does |
|---|---|
| **REC** | Capture: records the detected notes while Cubase plays (the red light shows it's on). |
| **PLAY** | Plays the captured notes (or a short demo) through the current instrument, right inside Stemidi. |
| **STOP** | Stops the preview. |
| **EJECT** | Clears the captured notes. |
| **CAPTURE / STEMS / SAMPLER** | Switch what the cassette window shows. |

### The speakers, meters and dial

The speaker cones move with Stemidi's output, the two VU meters show the input and output level, and the tuning dial shows the tempo, the note being detected or played, and which instrument is playing.

### Panel 1: Detect Notes (the gold knobs)

This panel controls how audio becomes notes. Turn a knob by dragging up or down.

| Control | In plain words |
|---|---|
| Mode menu | **Mono** = one note at a time (bass, vocals, lead). **Poly** = chords (piano, guitar). **Drums** = drum hits. |
| Threshold | How loud a sound must be before it counts. Raise it if background noise creates notes. |
| Sensitivity | How eager it is to find notes. Higher catches soft notes; lower removes extra notes. |
| Min Length | Ignores notes shorter than this (removes tiny glitches). |
| Dynamics | 0 = every note equally loud. Higher = notes follow how hard they were played. |
| Lowest / Highest | The pitch range to look in. Narrow it to the instrument (for example E0 to G3 for bass). |
| Max Voices | Poly mode only: the most notes in one chord. |
| Transpose | Moves all notes up or down in semitones (12 = one octave). |

### Panel 2: Instrument (the strip below)

- **Source menu**: **VST3 instrument** (HALion Sonic, Groove Agent SE, any VST3) or **Stemidi Sampler** (see Tutorial J).
- **Choose Instrument**: loads any VST instrument inside Stemidi. The first time, choose **Scan for plug-ins...** and let it finish.
- **Open Editor**: opens the instrument's own window, where you pick a kit or preset.
- **Preview**: plays a short chord-and-melody phrase so you can hear the instrument before you use it.
- **Play instrument**: lets the detected notes play the instrument.
- **Send MIDI out**: also sends the notes out of the plugin.
- **Mix**: 0 = only the original audio, 100 = only the instrument.
- **MIDI Ch**: the MIDI channel used.
- **The keyboard** at the bottom is playable: click the keys to try the instrument or sampler.

### The cassette window

- **CAPTURE** records notes while Cubase plays and lets you drag them, or double-click to put them into the project. See Tutorial F.
- **STEMS** splits songs into stems, cleans them, detects tempo and puts audio and MIDI into your project. Most of this guide is about this tab.
- **SAMPLER** turns any sound you drop in into a playable instrument. See Tutorial J.

---

## 4. Tutorial A: Split a song into stems and MIDI

This is the main feature. Plan about 1 to 3 times the song's length for the first run. Re-processing the same song later takes seconds.

### Step 1: Put Stemidi on a track

1. In Cubase, create an empty **Audio** track: **Project > Add Track > Audio**.
2. In the track's **Inserts**, click an empty slot and choose **Stemidi**.
3. Stemidi's window opens. Press the **STEMS** key on top.

You don't need audio on this track. It just holds the plugin.

### Step 2: Choose your options

Set the options on the second row:

| Option | Recommended | What it does |
|---|---|---|
| Model menu | **4 stems** for best quality | Pick **6 stems** if you need guitar and piano separately. |
| CPU menu | **Balanced** | **Light** keeps Cubase fully responsive. **Fastest** finishes sooner. |
| Split vocals (lead / harmonies / ad-libs) | On | Splits the vocals into Lead vocals, Harmonies and Ad-libs (see Tutorial H). |
| Chord model | On | Uses Spotify's Basic Pitch for piano, guitar, other and harmonies: much more accurate chords (see Tutorial I). |
| Split drums | On | Also makes Kick, Snare, Toms and Cymbals stems. |
| Rebuild drums from their own hits | On | Makes spill-free drum stems (see Tutorial C). |
| Clean up spill | 60% | Removes bleed from other instruments. See the guide below. |
| Use song tempo | On | Detects the song's own tempo. |
| Line up bars with Cubase | On | Makes the song's first beat land exactly on a bar line. |

### Step 3: Load the song

You can do either of these:

- Click **Separate Audio File...** and pick the song (WAV, AIFF, FLAC, MP3, OGG or M4A).
- Drag the song file from Finder or Explorer straight onto the Stemidi window.

A progress bar shows each stage:

1. Downloading models (first time only)
2. Detecting tempo
3. Separating stems
4. Removing spill
5. Separating the lead vocal from the backing vocals
6. Splitting the drums
7. Converting to MIDI and cleaning each instrument around its own notes

You can keep working in Cubase while it runs. **Cancel** stops it.

### Step 4: Look at the results

When it finishes, each stem gets its own row. Each row shows:

- **Name**, for example "Drums: Kick", "Lead vocals" or "Bass"
- **How many notes or hits** it found, and the detection mode used ("Chords" means the chord model was used)
- **MIDI chip**: drag the MIDI, or **double-click** it to put it into the project
- **Audio chip**: drag the stem audio, or **double-click** it to put it into the project
- **Rebuilt chip**: the rebuilt, spill-free audio, when there is one (drag or double-click)
- **Play**: hear the part played by the current instrument or sampler, inside Stemidi
- **View**: shows the notes in the Capture tab
- **Rebuild...**: re-records the part through an instrument or the Sampler

A row marked "silent - no MIDI" means that instrument isn't in the song.

The files are also saved on disk, in a folder next to your song called `<song name> - stems`:

- `Vocals.wav`, `Drums.wav`, `Bass.wav`, `Other.wav` with matching `.mid` files
- `Vocals - Lead vocals.wav`, `Vocals - Harmonies.wav`, `Vocals - Ad-libs.wav` with matching `.mid` files
- `Drums - Kick.wav`, `Drums - Snare.wav`, `Drums - Toms.wav`, `Drums - Cymbals.wav` with matching `.mid` files
- `Rebuilt Kick.wav`, `Rebuilt Snare.wav`, ... `Rebuilt Drums.wav`
- `All stems.mid`, with every part on its own track

Click **Show Folder** to open it.

---

## 5. Tutorial B: Get the stems into Cubase, in time

### Step 1: Match the tempo

Look at the tempo line, for example "Tempo 120.0 BPM, 4/4 (song)".

1. In Cubase, set the project tempo to that number. Click the tempo value in the Transport bar and type it in.
2. If the tempo line says the song tempo doesn't match, fix it first with the tempo buttons (Tutorial D).

### The fastest way: double-click or "Drop all"

| You want | Do this |
|---|---|
| Every stem's audio in the project | Click **Drop all audio into project**, then click an empty spot in Cubase's Project window and press **Cmd+V** (Mac) or **Ctrl+V** (Windows). Each stem lands on its own new track at the right bar. |
| One stem's audio | **Double-click** its **Audio** (or **Rebuilt**) chip, then press **Cmd+V / Ctrl+V** in the Project window. |
| Every stem's MIDI | Click **Drop all MIDI into project**. Stemidi writes one MIDI file with a track per stem, at the right positions, and copies its location. In Cubase choose **File > Import > MIDI File...**, paste the location (Mac: **Cmd+Shift+G**, then **Cmd+V**), and answer **No** when Cubase asks about a new project. |
| One stem's MIDI | **Double-click** its **MIDI** chip, then import it the same way. |
| The song's chords on Cubase's chord track | Click **Chords to chord track**, add a **Chord Track** in Cubase (**Project > Add Track > Chord**), click the Project window and press **Cmd+V / Ctrl+V**. |

Why the MIDI goes through a file: Cubase lets plug-ins hand it audio and chords through the clipboard, but not MIDI parts. The import keeps every note at its exact bar.

Dragging still works exactly as before, if you prefer it:

### Step 2: Drag in the audio

1. Set the Cubase cursor to **bar 1**.
2. Drag the **Drag all audio** chip into the empty area below your tracks, at bar 1. Cubase creates one audio track per stem.
3. Or drag a single stem's **Audio** chip onto one track.

### Step 3: Drag in the MIDI

1. Create an **Instrument** track. **Project > Add Track > Instrument** and pick, for example, Groove Agent SE.
2. Drag the stem's **MIDI** chip onto that track at **bar 1**.
3. Or drag **Drag all MIDI** to get one MIDI track per stem.
4. If Cubase asks whether to import the tempo from the MIDI file, choose **Yes**.

Always drop everything at **bar 1**. All files share the same starting point, so they stay in sync with each other and with the original song.

> **Why is there silence at the start?** With **Line up bars with Cubase** on, Stemidi adds a short lead-in so the song's first downbeat lands exactly on **bar 2**. Cubase's grid, click and quantize then match the music. The tempo line shows the lead-in length.

### Drum MIDI notes

Drum MIDI uses the standard General MIDI drum map, so Groove Agent and most drum instruments play the right sounds automatically.

| Drum | MIDI note |
|---|---|
| Kick | 36 (C1) |
| Snare | 38 (D1) |
| High / mid / floor tom | 50 / 47 / 43 |
| Closed / open hi-hat | 42 / 46 |
| Crash / ride | 49 / 51 |

---

## 6. Tutorial C: Clean drum stems and remove spill

### What spill is

When instruments are separated, a little of one often leaks into another. The snare stem might carry some hi-hat, or the bass stem a little kick drum. Stemidi has two tools for this.

### Tool 1: Clean up spill (slider)

This turns down sounds in a stem that clearly belong to another instrument. Sounds that two instruments genuinely share are left alone.

| Setting | Use it for |
|---|---|
| 0% | Off. Raw separation. |
| 30-50% | Gentle. Best for vocals and acoustic songs. |
| **60% (default)** | Good balance for most songs. |
| 80-100% | Strongest. For very busy mixes. Listen for thin or "watery" sound. |

You can change the slider after a separation and click **Re-process**. It reuses the saved separation, so it takes seconds.

### Tool 2: Rebuild drums from their own hits

Stemidi finds every kick, snare and tom hit, then picks the cleanest, fullest real hit of each drum. It re-triggers that hit at every position, with the original timing and loudness. The result sounds like the original kit but has no spill at all.

- Drag the **Rebuilt** chip on each drum row, or use `Rebuilt Drums.wav`.
- Compare it with the normal **Audio** chip and keep whichever sounds better in your mix.

**Tip:** for the most natural "live" sound, layer both. Put the rebuilt kick and snare under the original drum stem, and turn the original down a little.

---

## 7. Tutorial D: Fix the tempo if it's off

Tempo detection is right for most songs. When it isn't, the error is usually one of two kinds, and both can be fixed in a second:

| What you see or hear | Button to press |
|---|---|
| The tempo is double what you feel (140 instead of 70) | **/2** |
| The tempo is half what you feel (60 instead of 120) | **x2** |
| Bar 1 starts one beat too late | **< Beat** |
| Bar 1 starts one beat too early | **Beat >** |

Each button re-processes using the saved stems, so the MIDI and audio update in seconds. After fixing, set the Cubase project tempo to the new number, delete the old parts, and drag the new ones in again at bar 1.

If you'd rather keep your Cubase project tempo, turn **Use song tempo** off and click **Re-process**.

---

## 8. Tutorial E: Replace a part with a real instrument

This makes a new audio file of any stem played by a real VST instrument. It's the best way to get a part that sounds natural and live but has zero spill.

### Example: re-record the kick and snare with Groove Agent SE

1. In **panel 2**, click **Choose Instrument** and pick **Groove Agent SE**.
2. Click **Open Editor** and load a kit you like. Close the editor.
3. In the **STEMS** tab, on the **Drums: Kick** row, press **Play** to hear it with that kit, then click **Rebuild...**.
4. Choose **Play it through Groove Agent SE (panel 2, current preset)**.
5. Wait for the status line to say it's done.
6. The row's **Rebuilt** chip now gives you `Rebuilt Kick (Groove Agent SE).wav`.
7. Repeat for Snare, Toms, Cymbals, or the whole **Drums** row.

### Example: re-record the bass with HALion Sonic

1. Load **HALion Sonic** in panel 2.
2. Pick a bass preset in its editor.
3. On the **Bass** row, click **Rebuild...** and choose **Play it through HALion Sonic**.

The rebuilt file keeps the original timing and dynamics. It lines up with all other stems when dropped at bar 1.

If the result is silent, check two things:

- The instrument has a kit or preset loaded.
- It listens on the MIDI channel shown on the row: 10 for drums, 1 for the rest.

---

## 9. Tutorial F: Convert one track to MIDI while Cubase plays

Use this for a single recorded instrument, for example a bass DI track or a vocal.

1. Put **Stemidi** on the audio track's **Inserts**.
2. In **panel 1**, pick the mode:
   - **Mono** for bass or vocals
   - **Poly** for keys or guitar chords
   - **Drums** for a drum track
3. Optional: load an instrument in **panel 2** and set **Instrument Mix** to 100 to hear it replace the track live.
4. Press the **CAPTURE** key, then press **REC** so its light is on.
5. Play the section in Cubase. Notes appear in the piano roll.
6. Optional: pick a **Quantize** value. Leave **Keep project position** on.
7. Drag the gold **DRAG MIDI** button onto an instrument track at **bar 1**, double-click it (or click **Drop into project**) to import it at its position, or click **Export .mid**.

**EJECT** wipes the captured notes so you can try again with different settings. **PLAY** plays them through the current instrument.

**Analyse Audio File** converts a whole audio file at once, without playing it.

---

## 10. Tutorial G: Separate a track that's already in your project

You don't have to find the original song file. Stemidi can record what Cubase plays.

1. Put **Stemidi** on the audio track that holds the song.
2. In the **STEMS** tab, turn on **Record track audio during Capture**.
3. Press **REC** on top.
4. Play the song in Cubase from start to end without stopping or jumping. The "Recorded" timer counts up.
5. Back in **STEMS**, click **Separate Recorded Audio**.

The stems and MIDI keep the exact project position where you started playing, so they line up with that track automatically. Results are saved in `Documents/Stemidi Stems/`. One take can be up to 10 minutes.

---

## 11. Tutorial H: Lead vocals, harmonies and ad-libs

With **Split vocals** on, the Vocals stem is split again:

| Stem | What's in it |
|---|---|
| **Lead vocals** | The main singer. Mono MIDI of the melody. |
| **Harmonies** | Backing voices that sing together with the lead. Chord MIDI, so stacked harmonies come out as chords. |
| **Ad-libs** | Backing phrases that happen between or around the lead lines (shouts, echoes, call-and-response). |

How it works: a karaoke model (UVR Karaoke 2) separates the lead voice from the backing voices. Stemidi then checks, phrase by phrase, whether a backing phrase is sung together with the lead (harmony) or on its own (ad-lib). In our test song the lead came out with very little backing left in it, and the backing vocals came out about 15 dB cleaner than in the plain Vocals stem.

Tips:

- If a song has no ad-libs, that row is marked "silent". That's expected.
- Vocals are kept natural: Stemidi doesn't "rebuild" voices, because that would remove breaths and consonants.
- Turn **Split vocals** off to save time if you only need one vocal stem.

---

## 12. Tutorial I: Chords, cleaner instruments and rebuilding them

### Chords that sound right

With **Chord model** on, piano, guitar, "other" (synths, brass, strings, organ) and harmonies are transcribed with Spotify's Basic Pitch model. In our tests it found piano notes about 50% more accurately than the live detector (score 0.79 vs 0.52), guitar 0.63 vs 0.42 and brass 0.42 vs 0.22. Bass and lead lines still use Stemidi's own detector, which is better for single-note lines.

Slow, soft-starting sounds (sustained strings and pads) are the hardest for any transcriber. If a pad's MIDI looks thin, turn **Chord model** off and click **Re-process** to compare.

### Bleed removal for bass, piano, guitar, synths and brass

After transcription, every instrument stem is cleaned around its own notes. Stemidi keeps the harmonics of the notes the instrument actually plays and turns down everything else in that stem (kick thumps in the bass, hi-hat in the piano, and so on). The pick, hammer and breath attack of each note is left alone so it still sounds played. The **Clean up spill** slider sets how strong this is.

Honest expectations: this removes the obvious bleed, but a separated stem can never be perfectly clean, because some sounds overlap in the original mix. When you need a part that is completely on its own, rebuild it:

### Rebuild a part with a similar sound

1. Pick the sound: in panel 2 load **HALion Sonic** (it has natural pianos, basses, brass, synths and guitars) and choose a preset, or switch the source to **Stemidi Sampler** and drop in a sample of the instrument (Tutorial J).
2. Press **Play** on the stem's row to hear it played by that sound.
3. Happy? Click **Rebuild...** and choose **Play it through ...**. Stemidi renders `Rebuilt <Stem> (<Instrument>).wav` with the original timing, dynamics and chords.
4. Double-click the **Rebuilt** chip and paste it into the project.

Because the rebuilt part is played from the MIDI, every chord the instrument played is replayed note for note, and there is no bleed at all.

---

## 13. Tutorial J: The Sampler and previewing instruments

### Make an instrument from any sound

1. Press **SAMPLER** on top.
2. Drop an audio file onto the big window (one note of a piano, a bass pluck, a horn stab, a vocal "ooh", a drum hit...). You can also drag a stem's **Audio** chip in.
3. Stemidi finds the note it was recorded at (the **Root note**) and spreads it across the keyboard. Correct the Root note knob if needed.
4. Click the keyboard at the bottom to play it.

To make it more realistic, drop several notes at once (for example C2, C3 and C4 of a piano). Each key then uses the nearest recorded note. Hold **Shift** while dropping, or use **Add sample...**, to add more notes later.

| Knob / switch | What it does |
|---|---|
| Root note | The pitch the sample was recorded at (single samples). |
| Attack | Fades each note in (0 = instant). |
| Release | How long a note rings after you let go. |
| Level | Volume of the sampler. |
| Fine tune | Small pitch correction in cents. |
| One-shot (drums) | Plays the whole sample on every note, however short the note is. |

### Use it as the instrument

Click **Use the Sampler as the instrument** (or pick **Stemidi Sampler** in panel 2's Source menu). Detected notes, the keyboard, **Play** buttons, **PLAY** on top and **Rebuild...** then all use the sampler.

### Preview replacement instruments

You can hear any replacement before committing to it:

- **Preview** in panel 2 plays a chord-and-melody phrase.
- **Play** on any stem row plays that stem's MIDI (the first minute). Press it again to stop.
- **PLAY** on top plays the captured notes.
- The keyboard plays whatever is loaded.

Try different HALion Sonic presets or samples and press **Play** again each time. Nothing is written until you choose **Rebuild...**.

---

## 14. Keeping your computer fast

Stemidi is built to use as little processing power as possible, and you can help it further:

- **Live detection skips silence** and uses about 60% less CPU than before in Mono and Drums modes, and about 40% less in Poly.
- **CPU menu (STEMS tab):**
  - **Light** uses 2 cores, so Cubase stays smooth while you work.
  - **Balanced** uses half your cores.
  - **Fastest** finishes soonest.
  - Separation always runs at low priority. On your M1 it prefers the efficiency cores.
- **Re-process instead of re-separating.** Changing cleanup, tempo or drum options reuses the saved separation and takes seconds.
- **Bypass Stemidi** (the power button on the insert) on tracks where you aren't detecting notes.
- **Close the Stemidi window** when you don't need it. A closed or idle window costs almost nothing.
- The instrument in panel 2 only runs while **Play instrument** is on, or for a few seconds after you preview or play the keyboard.
- **Split vocals** and **Chord model** add some time to a separation (about a minute or two for a 4-minute song on an M1). Turn them off when you don't need them.
- If Cubase's performance meter spikes during live playback, raise the audio buffer size: **Studio > Studio Setup > your audio device > Control Panel**.

---

## 15. Troubleshooting

| Problem | Fix |
|---|---|
| Stemidi isn't in the plugin list | **Studio > VST Plug-in Manager > Rescan**. Check that it isn't in the blocked list. |
| Mac says the plugin is damaged or from an unidentified developer | In Terminal run `xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Stemidi.vst3`, then restart Cubase. |
| Separation stops at "Downloading" | Check your internet connection. Or download the model file from the README links and drop it onto the Stemidi window. |
| Stems are out of time with the song | Drop everything at **bar 1** and set the project tempo to the number on the tempo line. |
| Tempo is half or double | Press **/2** or **x2** (Tutorial D). |
| Too many extra notes | Lower **Sensitivity**, raise **Threshold** or **Min Length**, or narrow **Lowest/Highest**. |
| Notes missing | Raise **Sensitivity** or lower **Threshold**. |
| A stem sounds thin or watery | Lower **Clean up spill** to 30-40% and click **Re-process**. |
| Still hear other instruments in a drum stem | Raise **Clean up spill**, or use the **Rebuilt** chip instead of **Audio**. |
| Rebuilt with an instrument is silent | Load a kit or preset in the instrument and check the MIDI channel (10 for drums). |
| Cubase stutters while separating | Set the CPU menu to **Light**. |
| Chords in "Other" are inaccurate | Keep **Chord model** on. Try the 6-stem model so piano and guitar get their own stems. For slow pads and strings, compare with **Chord model** off. |
| "Lead / harmony / ad-lib vocals ... need an Apple silicon Mac" | On a Mac, make sure Cubase isn't running under Rosetta. Intel Macs can't use this feature; everything else works. |
| Pasting into Cubase does nothing | Click an empty spot in the Project window first (not the MixConsole), then press Cmd+V / Ctrl+V. If your Cubase version doesn't accept it, drag the chips instead. |
| The Sampler plays the wrong pitch | Set the **Root note** knob to the note the sample was recorded at. |
| No sound from Preview / Play | Load an instrument or a sample first, and make sure the track's monitoring is on so you hear Stemidi's output. |

---

## 16. Quick reference: the 60-second version

1. Add **Stemidi** to an empty audio track.
2. Press **STEMS** and drop a song on the window.
3. Wait for the stems.
4. Set the Cubase tempo to the number shown.
5. Click **Drop all audio into project** and press Cmd+V / Ctrl+V in Cubase. Click **Drop all MIDI into project** and import the file it made.
6. Press **Play** on a stem to hear it with a new sound. Use **Rebuild...** to re-record any part with Groove Agent SE, HALion Sonic or the Sampler.
7. If the tempo feels wrong, press **/2**, **x2**, **< Beat** or **Beat >**.

---

More details and source code: [Stemidi on GitHub](https://github.com/joallulu-sketch/Stemidi)
