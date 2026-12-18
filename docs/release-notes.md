# Esspee v0.8.2

- Controls read in the unit's own units: Filter+Drive CUTOFF and LOW FREQ
  and Crusher FILTER in Hz, SBF GAIN in dB, delay TIME in ms (TimeCtrlDly,
  Tape Echo, DJFX Delay), Chorus RATE and DJFX LENGTH in seconds, and
  BALANCE as dry-wet (100-0 to 0-100).
- Gains show dB, feedback %, PRE DELAY ms, Chromatic PS pitch semitones,
  Cassette Sim AGE years, and the frequency lists Hz.
- Delay TIME follows the unit's millisecond scale; it ran up to 20 ms off
  in the middle of the range.
- Settings saved by earlier versions keep their effect; its controls start
  from the start values.

# Esspee v0.8.1

- Stopper holds its stop, as the unit does: the sound slows over RATE and
  stays stopped. HOLD (the unit's hidden switch, here a sixth control, ON as
  on the unit) set to OFF repeats the stop every RATE as before; back to ON
  starts a new stop.
- To-Gu-Ro changes the playback speed, swinging it around normal at RATE by
  DEPTH, with FLT MOD and AMP MOD following the speed. It was a filter and
  level wobble without any speed change.
- Zan-Zou delays the side signal (left minus right), so mono sound passes
  untouched as the manual says, with its own taps, pans, feedback and
  damping; the unit's second, mid delay is there at its level of 0.
- WrmSaturator follows the unit's own chain: lows cut before the drive
  stage and put back after it by EQ LOW, a high cut ahead of it, and the
  unit's SENSE and POST GAIN around it. EQ LOW and EQ HIGH sit at the unit's
  frequencies (200 Hz and 3.8 kHz).
- Super Filter has the -36 dB slope, FLT GAIN and ATTACK of the unit's
  hidden settings.
- 404 VinylSim adds the once-a-turn scratch of the unit's DISC TYPE (LP).
- Isolator shows dB, -INF to +12, as the unit does.
- COMPRESSOR 2 no longer clips at TONE -100; Resonator tops out 3 dB under
  full scale; its LOW CUT reads the right list.
- Checked against Roland's documents and left as they were: Tape Echo's
  heads at 1 : 2 : 3, 404 VinylSim without a compressor.

# Esspee v0.8.0

- Every effect has the six controls of the SP-404MKII's own panel, in its
  order, with the unit's ranges, value lists and start values. The start
  values of the parameters without a control are the unit's as well.
  Isolator and Auto Pitch are the exceptions: they start neutral.
- Auto Pitch is real pitch correction: it follows the sung note and pulls it
  toward KEY by AT PITCH, PITCH and FORMANT move the voice and its character
  separately, and ROBOT holds one note.
- Harmony adds up to three voices: Root, P5, Oct, UpDn, UpDnP5, 3rd, 5thUp,
  5thDn, 7thUp, 7thDn. In a KEY the thirds and sevenths fit the scale.
  PITCH, FORMANT and AT PITCH work on it as on Auto Pitch.
- Vocoder: NOTE is a step of SCALE, CHORD uses the list above, and FORMANT
  and TONE are new.
- Slicer: each pattern is 16 steps over one SPEED note, with the edges the
  hardware gives them. ATTACK is no longer a control (the unit has none).
- SBF is a bank of resonant bands at a note and its overtones rather than
  notches, with TYPE SBF1-6 and GAIN in the unit's dB.
- COMPRESSOR 2 has MODE (COMP, LIMIT). Gt Amp Sim's AMP TYPE is the unit's
  own six, and DRIVE, BASS, MIDDLE and TREBLE use its ranges.
- Isolator, Crusher FILTER, SBF GAIN and the synced RATE of Wah and
  Tremolo/Pan follow the unit's scales. Crusher's rate runs 12 kHz to 720 Hz.
- Lo-fi PRE FILT 2-6 add the input compressor; POST FILT can be off or a
  high-pass. Equalizer's Q values, SX Reverb's pre-delay and TYPE, Chromatic
  PS FINE and Tape Echo's distortion read their real ranges.
- Scatter leaves the first turn of its loop untouched and starts ON, as the
  unit does. Its patterns are still Esspee's own.
- Phaser at 8 and 12 stages and Ha-Dou at TIME 100 no longer clip.
- Ko-Da-Ma starts with SEND at 0, as the unit does: raise SEND to hear it.
- Settings saved by earlier versions keep their effect; its controls start
  from the new start values.

# Esspee v0.7.0

- Ko-Da-Ma is the delay measured from an SP-404MKII by the 0.4 research
  build again: its SEND and FEEDBACK curves, damping, and MODE PAN with the
  right repeat at half time. Its note lengths now follow the tempo.
- Slicer plays the 32 level patterns measured from the hardware, with the
  measured DEPTH and free SPEED curves. PATTERN starts at 1. (This build read
  the measurement as one turn of each pattern where it holds three, so its
  patterns and their length were wrong; v0.8.0 corrects it.)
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
