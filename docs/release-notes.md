# Esspee v0.7.0

- Ko-Da-Ma is the delay measured from an SP-404MKII by the 0.4 research
  build again: its SEND and FEEDBACK curves, damping, and MODE PAN with the
  right repeat at half time. Its note lengths now follow the tempo.
- Slicer plays the 32 level patterns measured from the hardware, with the
  measured DEPTH and free SPEED curves. With SYNC on, the SPEED note is four
  steps long (at 1/4 the pattern takes a bar), as measured; it was four times
  slower. PATTERN starts at 1.
- Ha-Dou's tail swims at the measured 2 Hz.
- Scatter is unchanged: the measurements of its step sources do not agree
  with each other well enough to build on.

# Esspee v0.6.0

- Every effect shows the parameters of the SP-404MKII manual's MFX List, up to
  eight per effect, instead of three: for example Super Filter's modulation,
  Tape Echo's heads and wow/flutter, the delays' damping, Reverb's cut filters
  and pre-delay, Cassette Sim's drive, wow/flutter and catch.
- Controls use the manual's scales and value names: 0-100, -100 to +100,
  feedback in percent, note lengths, frequency lists, amp and chord names.
- SYNC is OFF or a note length on TimeCtrlDly, Zan-Zou, DJFX Delay, Slicer,
  Super Filter and To-Gu-Ro; Phaser, Flanger, Wah and Tremolo/Pan have a SYNC
  switch for a free-running RATE.
- Model fixes so those controls do what the manual says: the damping, cut and
  EQ frequency lists, Reverb and Ha-Dou PRE DELAY in milliseconds, Lo-fi
  CUTOFF, Cassette Sim AGE, Filter+Drive LOW FREQ/LOW GAIN, Downer PITCH,
  Wah FLT TYPE, Slicer SHUFFLE and MODE, Zan-Zou MODE, Scatter SPEED, Cloud
  Delay FEEDBACK and LOFI, Stopper FLT MOD and AMP MOD (Stopper now repeats
  every RATE period), Tremolo/Pan SAW2 and TRP, Resonator's 16 chords on up to
  six voices with PANNING, Hyper-Reso's 24 SCALE keys, and six Gt Amp Sim
  AMP TYPE voicings. A control at 0 now means 0 rather than the model's
  default.
- Level fixes: Phaser, Compressor, COMPRESSOR 2 and Vocoder no longer run
  hot or clip at their defaults.
- Settings saved by v0.5 keep their effect; its controls start from defaults.

# Esspee v0.5.0

- 48 effects in one chainable Schwung Audio FX module for Ableton Move.
- Effect-specific controls, saved settings, and host tempo support.
- ARM64 package includes the DSP, shared library, corresponding source,
  and third-party licenses.

The effects use the dm-404 software models. They approximate the behavior of
the SP-404MKII. Automated audio, parameter, and state tests exercise all 48
models at 44.1 and 48 kHz.

This release uses the `esspee` module ID. Chains using the former
`esspee-dm404` preview ID need the new module selected. The older four-effect
Esspee build uses a different preset layout.
