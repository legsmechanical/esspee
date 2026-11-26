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
