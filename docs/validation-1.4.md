# Stemidi 1.4 test notes

The offline engine ran on a two-CPU Linux sandbox, not in Cubase or on a physical Mac. Models were already on disk. Times include reading the mix, tempo, separation or cache read, spill suppression, note extraction and file output. Background compilation overlapped parts of both runs. These are single observations, not guaranteed times.

| Input | Fast, fresh separation | Reuse cached separation |
|---|---:|---:|
| Liz Nelson, Rainfall, 284.91 s (MedleyDB sample) | 79.2 s | 51.1 s |

Settings: four full-precision Spleeter networks, CPU Fastest, 80% cleanup, chord model enabled, no extra drum pass. Both runs wrote four WAVs and a multitrack MIDI file. The test reported 1,608 vocal notes, 2,062 Other notes and 9 bass notes. This recording contains singers and guitars, not a separate bass or drum performance. The drum row was marked silent; the bass events are likely false detections. Passing file generation does not certify transcription accuracy.

## Isolation check

On the first 60 seconds, sum the three singer references and two guitar references into two mono signals. Remove the export lead-in (64,139 samples), fit both signals to each mono estimate by least squares, and take 10 log10 of fitted target power over fitted interference power. Compare the raw Fast output with its 80% cleaned version. This is a custom leakage proxy, not a standardized benchmark or a comparison with another product.

| Stem | Before | After | Waveform SDR before / after |
|---|---:|---:|---:|
| Vocals | 31.0 dB | 33.4 dB | 12.4 / 12.2 dB |
| Other (guitars) | 27.2 dB | 30.4 dB | 15.5 / 13.0 dB |

Isolation improved but waveform fidelity declined, especially on guitar. Try 30 to 50% for delicate parts. These measurements compare cleanup on and off, not 1.4 against 1.3.

## Controls

The processor test changed all 12 editor sliders and checked the associated parameters. It also checked neutral dry audio, output gain, gate action, MIDI input to sampler without MIDI echo, preview, and clipboard XML generation. These are programmatic checks, not mouse gestures or paste tests in Cubase. A dropped file is independent; live controls work on the destination insert or via MIDI routing.

Model documentation: https://huggingface.co/Best-Practice/spleeter-4stems-onnx
