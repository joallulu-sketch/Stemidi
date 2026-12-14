# Stemidi

A VST3 plugin (plus AU on macOS) that separates songs into stems, converts audio to MIDI, and
plays those notes through any VST3 instrument you choose, all inside one insert slot. It works with Cubase
and any other VST3 host.

New to Stemidi? Start with the step-by-step [Stemidi Tutorial](Stemidi%20Tutorial.md).

**Fast: 4 stems** uses [Spleeter](https://huggingface.co/Best-Practice/spleeter-4stems-onnx) for one vocal track, drums, bass and other instruments. The first run downloads about 157 MB of weights plus the runtime if missing. Choose Detail for Demucs, or Detail: 6 for separate guitar and piano. Split drums and drum rebuilding are optional. Speed depends on song length, computer and settings. For native Apple silicon, run Cubase outside Rosetta.

**After dragging:** Insert Stemidi on a destination audio track to hear Gain and Gate live. Gate starts off at -80 dB. Raise it gently until quiet spill recedes. It cannot isolate simultaneous sounds. Edit imported notes in Cubase. To audition live changes, load Stemidi on an empty audio track, choose an instrument or sampler, turn on Play instrument and route the imported MIDI track's output to that VST3 instance if Cubase lists it. Transpose and Dynamics affect subsequent notes, and Mix and Gain affect playback. Do not route the insert's MIDI output back into itself. To revise the detection or cleanup, use Apply changes in the original instance and drag the revised parts back. Files already in Cubase are not linked to the plug-in.

See [performance and isolation measurements](docs/validation-1.4.md) for test conditions and limits.

## What it does

1. **Detect notes.** Three detection modes:
   - **Mono**: melody, bass, vocals and lead lines, using a YIN pitch tracker with octave-error protection.
   - **Poly**: chords on keys or guitar, using harmonic-salience multi-pitch estimation (up to 8 voices).
   - **Drums**: kick, snare and hi-hat hits, mapped to GM notes 36, 38 and 42.
2. **Replace with an instrument.** Load any VST3 instrument (or AU on macOS) inside the plugin. The detected
   notes play it in time with the track, and the *Instrument Mix* knob blends or fully replaces the original audio.
3. **Sampler and previews.** The **Sampler** tab turns any dropped audio (one note or several) into a playable
   instrument. Detected notes, the on-screen keyboard, a stem's **Play** button and **Rebuild...** can use it
   instead of a VST3 instrument. Every replacement can be auditioned inside Stemidi before rendering.
4. **Capture MIDI.**
   - Record the notes while Cubase plays, then drag the result straight onto a Cubase track or export a `.mid` file.
   - You can also drop or choose an audio file to convert it offline.

## Stem separation

The **Stem Separation** tab splits a full mix into stems with Demucs v4 (hybrid transformer), then
converts every stem to its own MIDI track with a detection mode that suits it:

| Stem | Detection | MIDI channel |
|---|---|---|
| Vocals | Mono, C2-G6 | 1 |
| Drums | all drum pieces combined | 10 |
| Drums: Kick / Snare / Toms / Cymbals | own hit detector per piece; toms split into high 50 / mid 47 / floor 43, cymbals into closed hat 42 / open hat 46 / crash 49 / ride 51 | 10 |
| Bass | Mono, B0-G4 | 1 |
| Guitar (6-stem model) | Chord model (Basic Pitch), or Poly | 1 |
| Piano (6-stem model) | Chord model (Basic Pitch), or Poly | 1 |
| Other (synths, brass, strings, organ...) | Chord model (Basic Pitch), or Poly | 1 |

Threshold, sensitivity, min length, dynamics and transpose from panel 1 apply to every stem.

### Tempo detection

With **Use song tempo** on, Stemidi detects the song's tempo and first downbeat and writes all MIDI in that
tempo (the `.mid` files carry it, so Cubase can import it with the MIDI). **Line up bars with Cubase** adds a
short lead-in to every stem and MIDI file so the song's first downbeat lands exactly on a bar line. If the
detection picks half or double time, or bar 1 is a beat off, use **/2**, **x2**, **< Beat**, **Beat >**: they
re-process in seconds because the separation is cached. Turn the option off to keep the Cubase project tempo
(recorded track audio always uses the project tempo, since it already sits on the Cubase timeline).

### Individual drum stems

**Split drums** runs a second model (DrumSep, 167 MB, downloads once) on the drum stem and writes
`Drums - Kick.wav`, `Drums - Snare.wav`, `Drums - Toms.wav`, `Drums - Cymbals.wav`, each with its own MIDI.

### Chord model

**Chord model** transcribes piano, guitar, other with Spotify's Basic Pitch (ICASSP 2022,
Apache-2.0, built in). Note F1 on BabySlakh stems (onset within 50 ms): piano 0.79 vs 0.52 for the live
detector, guitar 0.63 vs 0.42, brass 0.42 vs 0.22, reed 0.32 vs 0.14. Bass and lead lines keep the YIN detector
(bass 0.67 vs 0.64). Sustained strings and pads remain hard for both (turn the option off to compare).

Fast and Chord model use ONNX Runtime 1.32 (MIT, Microsoft), downloaded once from Microsoft's GitHub release
(39 MB on macOS, 97 MB on Windows). They need an Apple silicon Mac or 64-bit
Windows/Linux; on Intel Macs (or Cubase under Rosetta) Stemidi skips them and works as before.

### Into the project without dragging

- **Double-click an Audio or Rebuilt chip**, or press **Copy audio**: Stemidi copies the stems
  as Steinberg Clipboard VST-XML regions (one track each, with their project position and colour). Click the
  Cubase Project window and press Cmd+V / Ctrl+V.
- **Double-click a MIDI chip**, or press **Import MIDI**: VST-XML has no MIDI parts, so Stemidi
  writes one multi-track MIDI file at absolute project positions, copies its path and explains the
  *File > Import > MIDI File* step (answer *No* to "new project").
- **Chords to chord track** recognises the chords the instruments play (major, minor, 7, maj7, m7, sus2, sus4,
  dim, aug, with inversions from the bass) and copies them as VST-XML chord events for Cubase's chord track.

### Spill removal and rebuilt instruments

- **Clean up spill** (0-100 %) turns down the parts of each stem that are only a faint share of the sound at
  that moment (leakage from a louder instrument), then gates each stem where it isn't playing. Content a stem
  genuinely shares with another stem is left alone, so instruments are not thinned out.
- **Note-guided clean-up** (bass, piano, guitar, other): after transcription each instrument stem keeps the
  harmonics of its own notes and turns the rest down, leaving each note's attack untouched. This trims bleed
  by about 0.5-1 dB in our measurements; the separation itself is the limit, so for fully standalone parts use
  Rebuild with an instrument or the Sampler (below), which replays every note and chord from the MIDI.
- **Rebuild drums from their own hits** picks the cleanest, fullest real hit of every drum and re-triggers it
  at each detected hit with the original dynamics: drum stems with no spill at all, still sounding like the
  original kit. They appear as `Rebuilt Kick.wav`, ... and on each row's **Rebuilt** chip.
- **Rebuild... > Play it through (instrument)** renders any stem's MIDI through the instrument loaded in panel 2
  (with its current preset or kit), or through the Sampler, into `Rebuilt <Stem> (<Instrument>).wav`, on the same
  timeline as the stems. Groove Agent SE (drums) and HALion Sonic (bass, keys, brass, synths, strings) that come
  with Cubase give natural results. Press a row's **Play** button first to audition the sound.

### Light on the CPU

- Live detection skips silent passages and uses optimised transforms: about 60 % less CPU than 1.1 in mono and
  drum modes and about 40 % less in poly mode, with identical results.
- Separation runs at low priority (on Apple Silicon it prefers the efficiency cores) and the **CPU** menu picks
  how many cores it may use: Light (2), Balanced (half, default) or Fastest.
- Results are cached, so re-processing with other options takes seconds instead of minutes.
- The editor only redraws what changed, and hidden tabs stop updating.

Two ways to feed it:

- **Separate Audio File...** (or drop a WAV/AIFF/FLAC/MP3/OGG onto the tab). Stems are saved next to the
  song in `<song> - stems/` as `Vocals.wav`, `Drums.wav`, ... plus `Vocals.mid`, `Drums.mid`, ... and
  `All stems.mid` (one track per stem).
- **Record track audio during Capture**, then turn on Capture, play the song once in Cubase from start to
  end and press **Separate Recorded Audio**. The MIDI keeps the project position where the recording started.
  Results go to `Documents/Stemidi Stems/`. Up to 10 minutes per take; a jump or loop ends the take.

Each stem row has **MIDI** and **Audio** chips you drag straight onto Cubase tracks, and **View** loads the
stem's notes into the MIDI Capture tab (to quantize, export or audition them through the hosted instrument).
**Drag all MIDI** / **Drag all audio** drop every stem at once, one track each. Drop all parts at the same bar
as the song so they stay in sync (or use Keep project position).

Models: the 4-stem model (84 MB, best quality) or 6-stem model (55 MB, adds guitar and piano) downloads
once on first use from Hugging Face into
`~/Library/Application Support/Stemidi/Models` (macOS) or `%APPDATA%\Stemidi\Models` (Windows).
Offline? Download `ggml-model-htdemucs-4s-f16.bin` or `ggml-model-htdemucs-6s-f16.bin` from
https://huggingface.co/datasets/Retrobear/demucs.cpp and drop it onto the plug-in window.

Separation runs on the CPU in the background (offline, not real time). The extra drum pass can take longer than the first separation. Vocal and
drum MIDI from a separated stem is much cleaner than from the full mix; chords in "Other" remain the hardest.

![Stem separation tab](docs/screenshot-stems.png)

## Installing in Cubase

| OS | Copy `Stemidi.vst3` to |
|---|---|
| Windows | `C:\Program Files\Common Files\VST3\` |
| macOS | `/Library/Audio/Plug-Ins/VST3/` (and `Stemidi.component` to `/Library/Audio/Plug-Ins/Components/`) |

Restart Cubase. If the plugin doesn't appear, open **Studio > VST Plug-in Manager**, click **Rescan**,
and check the blocklist. On macOS, if Gatekeeper blocks an unsigned build, run
`xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Stemidi.vst3`.

## Using it in Cubase

### Replace an audio track with a VST instrument (live)
1. On the audio track, add **Stemidi** as an **Insert** effect (category *Analyzer*).
2. Pick a **Detection Mode** that matches the material: Mono for bass or vocal, Poly for piano or guitar chords, Drums for a drum loop.
3. Click **Choose Instrument > Scan for plug-ins...**, run the scan once, close the scanner, then pick your
   instrument from the menu (for example HALion Sonic, Groove Agent or Retrologue). **Open Editor** shows its panel.
4. Press play. Set **Instrument Mix** to 100% to hear only the instrument, or lower it to layer the instrument with the original.
5. Adjust detection:
   - **Threshold**: raise it if room noise or bleed triggers notes.
   - **Sensitivity**: raise it to catch soft notes; lower it if you get extra notes.
   - **Lowest/Highest**: limit the pitch range to the instrument you're converting.
   - **Min Length**: drops short glitches.

The plugin reports its latency (about 107 ms at 48 kHz) to Cubase, and Cubase's delay compensation keeps
the generated instrument in time with the rest of the project during playback. When monitoring a live input,
use Cubase's **Constrain Delay Compensation** button or monitor the dry signal.

### Turn it into real MIDI on the Cubase timeline
1. Enable **Capture while Cubase plays**, then play the section you want to convert.
2. Optional: choose **Quantize** (1/4 down to 1/32, or triplets) for the export.
3. Get the MIDI into the project:
   - **Drag**: grab **Drag MIDI to Cubase** and drop it onto an instrument or MIDI track. With
     *Keep project position* on, the part starts at bar 1, so drop it at bar 1 (or the left locator) and the notes
     line up with the audio.
   - **Export**: click **Export .mid** and use **File > Import > MIDI File** in Cubase.
4. Assign any VST instrument to that track as usual. You can now edit the notes in the Key Editor.

You can also click **Analyse Audio File** (or drag a WAV, AIFF, FLAC, MP3 or OGG file onto the plugin window) to
convert a whole file offline. Positions assume the file starts at bar 1 at the current project tempo.

### Live MIDI routing (optional)
**Send MIDI out** sends the detected notes on the plugin's MIDI output on the chosen **MIDI Ch**. In hosts that
expose MIDI outputs from insert effects, you can select that output as the input of a MIDI or instrument track.
If your Cubase version doesn't list it, use the built-in instrument or the drag-and-drop workflow above.

## Controls

| Control | What it does |
|---|---|
| Detection Mode | Mono / Poly / Drums |
| Threshold (dB) | Input level below which the plugin treats audio as silence |
| Sensitivity (%) | Higher values detect softer or less clear notes |
| Min Length (ms) | Minimum note duration |
| Dynamics (%) | 0 = every note at velocity 100; 100 = full dynamic range from the input level |
| Lowest / Highest | Pitch range searched |
| Max Voices | Poly mode only: maximum notes per chord |
| Transpose | Shifts the generated notes in semitones (for example, play bass audio an octave up on a synth) |
| Play instrument | Turns the hosted instrument on or off |
| Instrument Mix | 0% = original audio only, 100% = instrument only |
| MIDI Ch | Channel used for the MIDI output and exported files |
| Quantize / Keep project position | Export options |

All controls are automatable in Cubase. The chosen instrument, its settings and any captured MIDI are saved
with your Cubase project.

## Accuracy and limitations

The included test (`AnalyzerTest`) measures detection on synthetic material at 44.1, 48 and 96 kHz:

| Material | Recall | Precision | Avg onset error |
|---|---|---|---|
| Mono melody (sawtooth, C2–C6, legato and repeats) | 100% | 94–96% | ~4 ms |
| Mono bass (plucked, E1–B2) | 88–100% | 88–100% | ~1 ms |
| Poly 4-note chords (with octave doublings) | 63–69% | 87–96% | ~2 ms |
| Drums (kick / snare / hat, incl. simultaneous hits) | 90–100% | 82–93% | <1 ms |

- **Poly mode can't separate a note from the same note an octave above.** Octave doublings in a chord are usually
  merged into one note, and dense mixes are harder than solo instruments. Use it on isolated stems for best results.
- **Mono mode expects one note at a time.** Reverb tails and heavy distortion reduce accuracy.
- **Live drum mode classifies into three classes only**: kick, snare and hi-hat. For toms and cymbals, use
  Stem Separation with Split drums.
- On a synthetic test song (`A2MStemTest`), drum-piece MIDI from separated stems found 24/24 kicks and 24/24
  snares within 20 ms (about 1 ms average error) and 89/96 hi-hats.

## Building from source

Requirements: CMake 3.22+, a C++17 compiler (Visual Studio 2022, Xcode 14+, or GCC/Clang on Linux).

```
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

JUCE 8.0.4 is downloaded automatically, or placed in `./JUCE`. The VST3 is written to
`build/Stemidi_artefacts/Release/VST3/`.

Add `-DA2M_BUILD_HOST_TEST=ON` to also build an end-to-end test. That test loads the built VST3 the way a DAW does, loads a
test synth inside it, feeds a melody, and checks the MIDI timing and the instrument's pitch:

```
build/A2MHostTest_artefacts/Release/A2MHostTest build/.../Stemidi.vst3 "build/.../A2M Test Synth.vst3"
```

The GitHub Actions workflow in `.github/workflows/build.yml` builds Windows and macOS (universal) binaries on every push. It
runs both tests and [pluginval](https://github.com/Tracktion/pluginval) at strictness 5, and uploads the plugins as artifacts.
Tagging a commit `v1.0.0` publishes a release.

## License

Copyright (C) 2026 LU SIMMO LLC.

Stemidi is free software: you can redistribute it and/or modify it under the terms of the
[GNU Affero General Public License version 3](LICENSE) as published by the Free Software Foundation.
It is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied
warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE. See `LICENSE` for details.

Stemidi is built with JUCE (AGPLv3 / commercial) and the VST3 SDK (GPLv3 / Steinberg licence). Stem separation uses
[demucs.cpp](https://github.com/sevagh/demucs.cpp) by Sevag H (MIT), [Eigen](https://eigen.tuxfamily.org) (MPL2),
the Demucs v4 weights from Meta's [Demucs](https://github.com/facebookresearch/demucs) (MIT), and the
[DrumSep](https://github.com/inagoy/drumsep) model by Iñaki Goyeneche (MIT). See
[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for the full list.
