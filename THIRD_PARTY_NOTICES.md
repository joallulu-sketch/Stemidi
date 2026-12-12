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

The model files are not part of the plug-in binaries; Stemidi downloads them on first use.

## Why AGPLv3

The JUCE framework is available under the AGPLv3 or a paid commercial licence, and the VST3 SDK bundled with
JUCE 8.0.4 under GPLv3 or Steinberg's proprietary licence. Distributing Stemidi without commercial licences
therefore requires an AGPLv3-compatible license for the whole plug-in. If LU SIMMO LLC obtains a commercial
JUCE licence (and uses the VST3 SDK under Steinberg's licence), Stemidi can be re-licensed, including as
closed-source.
