# Esspee

Esspee is a chainable stereo Audio FX module for [Schwung](https://schwung.dev/)
on Ableton Move. It offers 48 performance effects using the open-source dm-404
models, including Ko-Da-Ma, Scatter, Slicer, delays, filters, and vinyl effects.
The models approximate the SP-404MKII and run without Roland firmware.

## Install

Use Schwung Manager's **Install Custom Module** to upload
`esspee-module.tar.gz` from the [GitHub releases page](https://github.com/draperjames/esspee/releases).
Esspee appears in the Audio FX list. The release targets Schwung 1.9.4 on
Ableton Move. To install from source on a reachable Move, run
`MOVE_HOST=move.local make install`. This builds the archive, verifies it on
the device, and backs up earlier Esspee installs before replacing them.

## Play

Turn the jog wheel to choose an effect and press it to open its controls.
Each effect exposes the controls supported by the model on its integer scale.
Tempo-aware effects follow Schwung tempo when available. Let audio play before
engaging DJFX Looper, DJFX Delay, or Back Spin so there is audio to replay.

Esspee v0.5.0 uses the `esspee` module ID. For a chain that references the
`esspee-dm404` preview ID, select Esspee and restore its settings. Presets from
the v0.4 four-effect build use a different parameter layout. Keep that build
if you need those presets to recall with the original engine.

## Build and verify

- `make test` runs the 48 models at 44.1 and 48 kHz, checks release metadata,
  and runs the legacy DSP regression suite.
- `make package` uses Docker to build and test the ARM64 Linux archive.
  Outputs are `dist/esspee-module.tar.gz` and its SHA-256 sidecar.
- [Release guide](docs/releasing.md) describes GitHub and Schwung catalog setup.

Esspee includes MIT and LGPL-2.1-only components. The archive includes
corresponding source and a replaceable DaisySP-LGPL shared library. See
[third-party notices](THIRD_PARTY.md). The previous measurements are described
in the [legacy notes](legacy/README.md).

Esspee is an independent project. Roland, SP-404MKII, Ableton, and Move
identify the products it references.
