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
firmware, binary or decompiled code was used for that release.

For Esspee v0.7.0, Claude put the Ko-Da-Ma and Slicer measurements of the 0.4
research build (`src/dsp`) back into the current models and made them follow
the host tempo.


For Esspee v0.8.0, Claude read the parameter table of the SP-404MKII system
program (version 5.52, a copy the maintainer owns, unpacked with dm-404's
public tools): each effect's parameter names, ranges, start values, panel
assignments and value lists, and what the display reads at a few points of
the non-linear scales. That is data about the controls. No effect code was
read from it: the unit's effects run on a DSP chip whose program is not in
readable form. How the effects behave comes from Roland's public manuals for
the SP-404MKII and for other Roland products with the same effects, and from
Esspee's own hardware measurements. Claude wrote the pitch tracker and
formant-preserving shifter (`voice.h`) and the new Auto Pitch, Harmony,
Vocoder and SBF models from those descriptions; they are original code and
approximations. The Slicer's patterns were re-read from the 0.4 measurements.

For Esspee v0.8.1, Claude rewrote Stopper, To-Gu-Ro, Zan-Zou, WrmSaturator
and Super Filter from the same two sources: the structure the unit's
parameters and their set values imply, and Roland's descriptions of the same
effects on other products. They remain approximations.
