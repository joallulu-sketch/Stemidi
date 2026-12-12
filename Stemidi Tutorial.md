# Stemidi Tutorial

Stemidi 1.2 for Cubase 14 (Mac and Windows)

This guide walks you through everything Stemidi can do, one step at a time. You don't need any experience with MIDI conversion or stem separation. Each section starts with what you'll get, then shows you how to get it.

---

## 1. What Stemidi does

Stemidi is a plugin that sits on a track in Cubase. It does three main jobs:

1. **Splits a finished song into separate parts ("stems").** You get vocals, drums, bass and "other" (everything else). With the 6-stem model you also get guitar and piano. Drums can be split again into kick, snare, toms and cymbals.
2. **Turns audio into MIDI.** Every stem, or any audio track, becomes MIDI notes you can edit, quantize, or play with a different instrument.
3. **Replaces the sound with a real instrument.** It plays the notes through any VST instrument, such as Groove Agent SE for drums or HALion Sonic for bass and keys. It can also render a brand-new, spill-free audio file of that part.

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

They are saved in these folders:

- Mac: `~/Library/Application Support/Stemidi/Models`
- Windows: `%APPDATA%\Stemidi\Models`

---

## 3. A quick tour of the window

![Stemidi Stem Separation tab](https://raw.githubusercontent.com/joallulu-sketch/Stemidi/main/docs/screenshot-stems.png)

The window has four areas.

### Panel 1: Detect Notes (top left)

This panel controls how audio becomes notes.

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

### Panel 2: Replace With Instrument (top right)

This panel loads and plays a VST instrument.

- **Choose Instrument**: loads any VST instrument inside Stemidi. The first time, choose **Scan for plug-ins...** and let it finish.
- **Open Editor**: opens the instrument's own window, where you pick a kit or preset.
- **Play instrument**: turns the instrument on or off.
- **Send MIDI out**: also sends the notes out of the plugin.
- **Instrument Mix**: 0 = only the original audio, 100 = only the instrument.
- **MIDI Ch**: the MIDI channel used.

### Tab 3: MIDI Capture

This tab records notes while Cubase plays and lets you drag them onto a track. See Tutorial F.

### Tab 4: Stem Separation

This tab splits songs into stems, cleans them, detects tempo, and gives you drag-and-drop audio and MIDI. Most of this guide is about this tab.

---

## 4. Tutorial A: Split a song into stems and MIDI

This is the main feature. Plan about 1 to 3 times the song's length for the first run. Re-processing the same song later takes seconds.

### Step 1: Put Stemidi on a track

1. In Cubase, create an empty **Audio** track: **Project > Add Track > Audio**.
2. In the track's **Inserts**, click an empty slot and choose **Stemidi**.
3. Stemidi's window opens. Click the **4 STEM SEPARATION** tab.

You don't need audio on this track. It just holds the plugin.

### Step 2: Choose your options

Set the options on the second row:

| Option | Recommended | What it does |
|---|---|---|
| Model menu | **4 stems** for best quality | Pick **6 stems** if you need guitar and piano separately. |
| CPU menu | **Balanced** | **Light** keeps Cubase fully responsive. **Fastest** finishes sooner. |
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
5. Splitting the drums
6. Converting to MIDI

You can keep working in Cubase while it runs. **Cancel** stops it.

### Step 4: Look at the results

When it finishes, each stem gets its own row. Each row shows:

- **Name**, for example "Drums: Kick" or "Bass"
- **How many notes or hits** it found, and the detection mode used
- **MIDI chip** (green): drag the MIDI
- **Audio chip** (orange): drag the stem audio
- **Rebuilt chip** (purple): drag the rebuilt, spill-free audio, when there is one
- **View**: shows the notes in the MIDI Capture tab
- **Rebuild...**: re-records the part through an instrument

A row marked "silent - no MIDI" means that instrument isn't in the song.

The files are also saved on disk, in a folder next to your song called `<song name> - stems`:

- `Vocals.wav`, `Drums.wav`, `Bass.wav`, `Other.wav` with matching `.mid` files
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
3. In the Stem Separation tab, on the **Drums: Kick** row, click **Rebuild...**.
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
4. Open the **3 MIDI CAPTURE** tab and tick **Capture while Cubase plays**.
5. Play the section in Cubase. Notes appear in the piano roll.
6. Optional: pick a **Quantize** value. Leave **Keep project position** on.
7. Drag **Drag MIDI to Cubase** onto an instrument track at **bar 1**, or click **Export .mid**.

**Clear** wipes the captured notes so you can try again with different settings.

**Analyse Audio File** converts a whole audio file at once, without playing it.

---

## 10. Tutorial G: Separate a track that's already in your project

You don't have to find the original song file. Stemidi can record what Cubase plays.

1. Put **Stemidi** on the audio track that holds the song.
2. In the Stem Separation tab, tick **Record track audio while Capture is on**.
3. In the MIDI Capture tab, tick **Capture while Cubase plays**.
4. Play the song in Cubase from start to end without stopping or jumping. The "Recorded" timer counts up.
5. Back in Stem Separation, click **Separate Recorded Audio**.

The stems and MIDI keep the exact project position where you started playing, so they line up with that track automatically. Results are saved in `Documents/Stemidi Stems/`. One take can be up to 10 minutes.

---

## 11. Keeping your computer fast

Stemidi 1.2 is built to use as little processing power as possible, and you can help it further:

- **Live detection skips silence** and uses about 60% less CPU than before in Mono and Drums modes, and about 40% less in Poly.
- **CPU menu (Stem Separation tab):**
  - **Light** uses 2 cores, so Cubase stays smooth while you work.
  - **Balanced** uses half your cores.
  - **Fastest** finishes soonest.
  - Separation always runs at low priority. On your M1 it prefers the efficiency cores.
- **Re-process instead of re-separating.** Changing cleanup, tempo or drum options reuses the saved separation and takes seconds.
- **Bypass Stemidi** (the power button on the insert) on tracks where you aren't detecting notes.
- **Close the Stemidi window** when you don't need it. A closed or idle window costs almost nothing.
- If Cubase's performance meter spikes during live playback, raise the audio buffer size: **Studio > Studio Setup > your audio device > Control Panel**.

---

## 12. Troubleshooting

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
| Chords in "Other" are inaccurate | This is the hardest material. Try the 6-stem model so piano and guitar get their own stems, and use **Poly** with **Max Voices** set to the real chord size. |

---

## 13. Quick reference: the 60-second version

1. Add **Stemidi** to an empty audio track.
2. Open **4 STEM SEPARATION** and drop a song on the window.
3. Wait for the stems.
4. Set the Cubase tempo to the number shown.
5. Drag **Drag all audio** and **Drag all MIDI** in at **bar 1**.
6. Use the **Rebuilt** chips for spill-free drums. Use **Rebuild...** to re-record any part with Groove Agent SE or HALion Sonic.
7. If the tempo feels wrong, press **/2**, **x2**, **< Beat** or **Beat >**.

---

More details and source code: [Stemidi on GitHub](https://github.com/joallulu-sketch/Stemidi)
