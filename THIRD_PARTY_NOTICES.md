# Third-party notices

Stemidi is Copyright (C) 2026 LU SIMMO LLC and is licensed under the GNU Affero General Public License,
version 3 (see `LICENSE`). It includes or uses the following third-party components, each under its own license.

| Component | Used for | License |
|---|---|---|
| [JUCE 8](https://juce.com) | Plug-in framework, user interface, audio and MIDI | AGPLv3 (or commercial JUCE licence) |
| [Steinberg VST3 SDK](https://github.com/steinbergmedia/vst3sdk) (bundled with JUCE) | VST3 plug-in format and hosting | GPLv3 (or Steinberg VST3 licence) |
| [Apple AudioUnitSDK](https://github.com/apple/AudioUnitSDK) (bundled with JUCE) | AU plug-in format (macOS) | Apache 2.0 |
| [demucs.cpp](https://github.com/sevagh/demucs.cpp) by Sevag H (vendored in `ThirdParty/demucs`, modified) | Stem separation engine | MIT (`ThirdParty/demucs/LICENSE`) |
| [Eigen](https://eigen.tuxfamily.org) | Linear algebra for the separation engine (headers only) | MPL 2.0 |
| [Demucs v4](https://github.com/facebookresearch/demucs) model weights by Meta, converted by the demucs.cpp project | 4-stem and 6-stem separation models (downloaded on first use) | MIT |
| [DrumSep](https://github.com/inagoy/drumsep) model by Iñaki Goyeneche, converted for demucs.cpp | Drum split into kick, snare, toms and cymbals (downloaded on first use) | MIT (`DRUMSEP-LICENSE.txt` in the `models-v1` release) |
| [ONNX Runtime 1.32](https://github.com/microsoft/onnxruntime) by Microsoft (C API headers vendored in `ThirdParty/onnxruntime`) | Runs the vocal and chord models; the library is downloaded on first use from Microsoft's GitHub release | MIT (`ThirdParty/onnxruntime/LICENSE`) |
| [UVR-MDX-NET Karaoke 2](https://github.com/TRvlvr/model_repo/releases/tag/all_public_uvr_models) from [Ultimate Vocal Remover](https://github.com/Anjok07/ultimatevocalremovergui) by Anjok07 and aufr33 | Lead / backing vocal split (downloaded on first use) | MIT; credit to the UVR team |
| [ARA SDK 2.2](https://github.com/Celemony/ARA_SDK) by Celemony (vendored in `ThirdParty/ARA_SDK`) | ARA2 extension: Cubase hands Stemidi the selected audio event | Apache 2.0 (`ThirdParty/ARA_SDK/NOTICE.txt`) |
| [BS-RoFormer SW 6-stem ONNX](https://huggingface.co/elicwhite/bs-roformer-sw-6stem-onnx) (export by elicwhite; architecture [lucidrains/BS-RoFormer](https://github.com/lucidrains/BS-RoFormer); inference code [ZFTurbo/Music-Source-Separation-Training](https://github.com/ZFTurbo/Music-Source-Separation-Training)) | 6-stem separation for audio events (downloaded on first use) | Export and code MIT. The weights were re-hosted by jarredou without a stated licence; provenance is unknown |
| [Basic Pitch](https://github.com/spotify/basic-pitch) by Spotify (model `nmp.onnx`, built into the plug-in; note creation ported to C++) | Polyphonic transcription (chord model) | Apache 2.0 (`ThirdParty/basic-pitch/LICENSE`, `NOTICE`) |

The separation and vocal model files and the ONNX Runtime library are not part of the plug-in binaries; Stemidi
downloads them on first use. The 230 KB Basic Pitch model is embedded in the plug-in.

## Why AGPLv3

The JUCE framework is available under the AGPLv3 or a paid commercial licence, and the VST3 SDK bundled with
JUCE 8.0.4 under GPLv3 or Steinberg's proprietary licence. Distributing Stemidi without commercial licences
therefore requires an AGPLv3-compatible license for the whole plug-in. If LU SIMMO LLC obtains a commercial
JUCE licence (and uses the VST3 SDK under Steinberg's licence), Stemidi can be re-licensed, including as
closed-source.

## Spleeter (Fast, optional download)
Deezer, MIT: https://github.com/deezer/spleeter
ONNX conversion and inference contract: https://huggingface.co/Best-Practice/spleeter-4stems-onnx
The four networks are fetched separately, not embedded in the plug-in.
