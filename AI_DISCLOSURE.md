# AI assistance disclosure

OpenAI Codex assisted with the initial project scaffold, original C
implementation, tests, build scripts, and documentation.

The initial scaffold agent was restricted to approved inventory and official
metadata plus public Schwung/build examples. The Ko-Da-Ma implementation pass
was restricted to sanitized specification `KDM-POC-MEASURED-001`, its approved
machine-readable mapping, the existing project, and vendored public ABI
headers. It did not inspect firmware, proprietary code, decompiler output,
reconstruction scripts, raw measurements, measurement scripts, or research
evidence. The resulting DSP is an original proof of concept; behavior not
established by the sanitized specification is labeled in source and docs.

The Slicer implementation pass was independently restricted to approved
sanitized specification `SLICER-MEASURED-001`, its approved machine-readable
companion, the existing project, and public project documentation. It did not
inspect any raw measurement, research-evidence, firmware, binary, disassembly,
decompiler, reconstruction, or analyzer artifact. Its tables are a mechanical
transcription of the approved behavioral lookups; unmeasured transient and
clock behavior is explicitly identified as an original approximation.

For Esspee v0.5.0, Codex adapted the public MIT-licensed dm-404 effects for
Schwung, implemented the host adapter and package, ran automated tests, and
prepared the release. See THIRD_PARTY.md for upstream revisions and licenses.
The dm-404 models are software approximations of the original hardware.

For Esspee v0.6.0, Anthropic's Claude compared the controls and models with
the parameter lists in Roland's public SP-404MKII reference manual (MFX List),
exposed the manual's parameters, extended the vendored dm-404 models where
they ignored or mis-scaled one, and ran automated and on-device tests. No
firmware, binary or decompiled code was used.

For Esspee v0.7.0, Claude put the Ko-Da-Ma and Slicer measurements of the 0.4
research build (`src/dsp`) back into the current models and made them follow
the host tempo.
