# Esspee 0.4.0 research build

This describes the earlier four-effect implementation. Build its host tests with `make test-legacy` from the repository root. The current Esspee package uses the separate model engine.

Esspee is a chainable Schwung Audio FX API v2 multi-effect container. Its first
effect is an original clean-room Ko-Da-Ma proof of concept built from sanitized
48 kHz measurement specification `KDM-POC-MEASURED-001`, with runtime support
for Schwung's 44.1 kHz host rate.

Scatter is now available as a second, explicitly provisional proof of concept.
Its public controls match Roland's documented TYPE 1–10, DEPTH 10–100,
SCATTER OFF/ON, and SPEED SINGLE/DOUBLE value sets. A 644-segment owned-hardware
sweep plus 20 isolated identifier captures established the first bounded
16-step TYPE source identities in `SCATTER-POC-MEASURED-001`. Absolute tempo
sync, reverse direction, gate lengths, pitch ratios, smoothing, and complete
DEPTH fitting remain provisional.

Slicer is available as a fourth effect, implemented only from approved
sanitized behavioral specification `SLICER-MEASURED-001`. It uses all 32
published 128-bin normalized pattern envelopes and the complete measured raw
curves for free SPEED, synchronized SPEED, DEPTH, and SHUFFLE.

On Move, Esspee uses the same selector pattern as the Airwindows module: turn
the jog wheel to choose an effect, then press it to open that effect's
controls. Only the selected effect's measured/defined parameters are shown;
the host-provided **Swap module** command remains available from the top-level
selector. Changing the selection also refreshes runtime parameter metadata and
the physical knob assignments for the selected effect.

It is intentionally described as a proof of concept, not an exact emulation.
The approved spec establishes bounded external behavior, not proprietary
topology or coefficients.

## Ko-Da-Ma controls

The public TIME control is a 16-value string enum presented with the
SP-404MKII's documented musical-division labels:
`1/32`, `1/16T`, `1/32D`, `1/16`, `1/8T`, `1/16D`, `1/8`, `1/4T`, `1/8D`,
`1/4`, `1/2T`, `1/4D`, `1/2`, `1/1T`, `1/2D`, and `1/1`.
The host-facing enum uses indices 0–15, while serialized state stores the
displayed string. Numeric legacy state above 15 is migrated from the old raw
0–127 mapping.

- `time` / **TIME** selects one of 16 measured integer tap delays using those
  documented SP-404MKII labels. The full
  table spans 3,982–127,966 frames at 48 kHz and is converted through seconds
  at other supported host rates.
- `feedback` / **FEEDBACK** uses the complete sanitized 128-row candidate-count
  mapping to control the repeat tail.
- `send` / **SEND** uses the sanitized 128-row detection/sample lookup for the
  −42 dBFS validation stimulus.
- `l_damp` / **L DAMP** progressively removes low-frequency feedback content.
- `h_damp` / **H DAMP** reduces high-frequency feedback content at lower raw
  settings and approaches flat feedback at raw 127.
- `mode` / **MODE** is SINGLE for raw 0–63 and PAN for raw 64–127.

Factory state is TIME 0, FEEDBACK 0, SEND 127, L DAMP 0, H DAMP 127, MODE 0.
State is saved and restored as a JSON object through the Schwung parameter ABI.

## Slicer controls

- `slicer_pattern` / **PATTERN** is a 32-value menu labeled 1 through 32. The
  host-facing enum uses indices 0–31, mapped to canonical raw values 0, 4, …,
  124. Underlying raw MIDI values retain exact four-value plateaus: 0–3 select
  pattern 1 through 124–127 selecting pattern 32.
- `slicer_speed` / **SPEED** uses the complete 128-row measured timing curve,
  with separate discrete timing plateaus when SYNC is on.
- `slicer_depth` / **DEPTH** uses the complete measured modulation-depth curve.
- `slicer_shuffle` / **SHUFFLE** uses the complete measured attenuation curve.
- `slicer_mode` / **MODE** changes from LEGATO to SLASH at raw 64.
- `slicer_sync` / **SYNC** changes from OFF to ON at raw 64.

Factory state is PATTERN raw 0, SPEED raw 64, DEPTH raw 127, SHUFFLE raw 0,
MODE LEGATO, and SYNC OFF. The pattern cycle at this reference state is
1221 ms. External MIDI-clock scaling is not claimed. The measured MODE boundary
is exact; its transient law is an original approximation using interpolated
envelopes for LEGATO and held envelope bins for SLASH.

New saved state stores PATTERN as its quoted display label (`"1"`…`"32"`).
Legacy saved state with an unquoted numeric PATTERN is always interpreted as
the old raw 0–127 value, so all four members of every plateau migrate exactly.
For live ABI calls, 0–31 are enum indices; legacy raw values 32–127 remain
accepted. Raw DSP callers continue to use `slicer_set_param` with 0–127.

## Measurement-backed behavior

The implementation preserves these bounded sanitized findings:

- Representative TIME raw values 0/32/64/96/127 produce first taps at
  3,982/10,654/23,998/63,982/127,966 frames.
- MODE changes at raw 64. At measured TIME raw 0, left remains 3,982 frames
  while right changes from 3,982 to 1,997 frames.
- A single-channel excitation keeps the dry candidate on that channel and
  produces delayed candidates on both returns.
- All 118 numeric SEND rows reproduce their reported integer first-tap sample;
  raw 0–9 remain below detection in this bounded validation mapping.
- All 128 FEEDBACK rows reproduce their reported median candidate count under
  the specified −42 dBFS, TIME raw 0 validation conditions.
- H DAMP raw 0 has stronger measured high-band inter-repeat loss than raw 127.

## Original choices and limits

The sanitized spec does not establish internal DSP topology or universal
tolerances. The following are original, conservative choices in this module:

- mono delay send, a shaped baseline second repeat, and independent stereo
  tail storage;
- piecewise feedback curve and maximum stable gain;
- one-pole low-shelf repeat shaper and all coefficients;
- wet gain scale;
- 10 ms-class gain smoothing and a 20 ms delay-tap crossfade;
- proportional PAN timing extrapolation outside the measured TIME raw 0 case;
- hard-bounded internal feedback saturation.

Tempo and MIDI-clock behavior, fractional delay, parameter combinations,
automation transitions, hardware variance, and exact bypass behavior remain
unestablished. TIME therefore uses only the captured fixed lookup—not a claim
of tempo-synchronized behavior. L DAMP raw 0–49 had no waveform-backed
spectral measurements; its behavior here is original and provisional.

The H/L DAMP implementation now uses the complete sanitized H-DAMP map and the
waveform-backed L-DAMP 50–127 map as low/mid/high-band targets. The automated
full-map diagnostic reports RMS spectral deviations of 1.972 dB for H DAMP and
1.765 dB for waveform-backed L DAMP, with worst mapped deviations of 6.226 dB
and 3.191 dB respectively. These are implementation regression bounds, not
hardware-variance claims. L DAMP 0–49 still lacks waveform-backed measurements
and remains provisional.

## Realtime and architecture

`src/dsp/esspee.c` implements the Audio FX v2 container, lifecycle, selector,
state, and host parameters. `src/dsp/ko_da_ma.c` contains the original effect.
`src/dsp/slicer.c` contains the table-driven Slicer implementation and
`src/dsp/slicer_tables.inc` is a mechanical transcription of the approved
sanitized tables.
Each instance preallocates its mono send-delay and stereo repeat memory during
creation and frees it during destruction. `process_block` performs no allocation, deallocation,
logging, locking, file I/O, or system calls.

The public v2 ABI exposes `host_api_v1.sample_rate`. Module initialization
accepts 44,100 or 48,000 Hz and rejects null hosts and other rates. Every
measured delay is converted with nearest-frame integer rounding:
`(frames_at_48k × host_rate + 24000) / 48000`. The maximum delay buffer, 10 ms
gain smoother, 20 ms tap crossfade, and damping pole are derived from the
instance rate; the one-pole coefficient preserves its decay per second rather
than reusing a 48 kHz coefficient. The vendored public
ABI does not state that callbacks for one instance may run concurrently.
Esspee therefore follows the serialized-callback contract implied by that API:
the host must not call `set_param`, `process_block`, or destruction concurrently
for the same instance. No potentially locking atomics are added to the realtime
path. Filter and delay state below `1e-20` is flushed to zero to prevent
denormal slowdowns on long tails.

The module declares `requires_continuous_processing` so feedback tails continue
through silent input. Audio is processed in place as stereo interleaved signed
16-bit samples with finite checks, bounded feedback, and saturation-safe output
conversion.
