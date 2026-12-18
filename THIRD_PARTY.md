# Third-party components

The following public ABI headers are redistributed under the MIT License:

- `src/dsp/host/plugin_api_v1.h`
- `src/dsp/host/audio_fx_api_v2.h`

They were copied without modification from Schwung commit
`120ba662c8f8f11836b9d76d4e60815f26305c99`:

<https://github.com/charlesvestal/schwung>

Copyright (c) 2025–2026 Charles Vestal. The applicable MIT license is copied
at `LICENSES/SCHWUNG-MIT.txt`.

The earlier four-effect DSP in `src/dsp/` uses original implementations.

## Esspee model engine

Esspee v0.5 and later use these public source dependencies:

| Component | Upstream revision | License |
| --- | --- | --- |
| [dm-404 effects](https://github.com/nickpetty/dm-404/tree/cbccf0d04b71adf38607ded77507219f319b250f/core/fx) | `cbccf0d04b71adf38607ded77507219f319b250f` | MIT |
| [DaisySP](https://github.com/electro-smith/DaisySP/tree/2c72eaf9eac5fc0dca1919d65d606da907832618) | `2c72eaf9eac5fc0dca1919d65d606da907832618` | MIT |
| [DaisySP-LGPL](https://github.com/electro-smith/DaisySP-LGPL/tree/c89d380c62620d6fee9105c5035e081c9b7ea843) | `c89d380c62620d6fee9105c5035e081c9b7ea843` | LGPL-2.1-only |

Esspee modifies its vendored dm-404 models (`src/models/vendor/dm404`) so the
parameters it exposes follow the SP-404MKII manual: value lists, scales,
switches the upstream models ignored, and output levels. Its Ko-Da-Ma and
Slicer models are replaced by Esspee's own hardware measurements (`src/dsp`). The
model code uses direct includes for the components built here. The vendored
DaisySP noise generator uses defined unsigned wraparound, the pitch shifter
initializes per-instance modulation state, and the DaisySP-LGPL compressor
initializes the fields its setters read. The
module's control catalog uses the public upstream effect names and control
metadata; which six parameters an effect shows, their ranges and their
start values follow the SP-404MKII's parameter table. Auto Pitch, Harmony,
Vocoder and SBF are Esspee's own models (`voice.h`, `fx_pitch.cpp`,
`fx_filter.cpp`). The linked
DaisySP-LGPL compressor and reverb ship as a replaceable
`libesspee-daisy.so` next to the plugin. The release archive includes
corresponding source, build scripts, and license texts. The package has no
dependency on Roland firmware.
