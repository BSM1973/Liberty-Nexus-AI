# v0.3.8 — Advanced Musical Reasoning Engine

Offline cross-domain inference on validated symbolic MIDI analyses. The engine is deterministic and advisory, not a learned reasoning model or autonomous editing agent. The local GGUF model receives the derived context; it is not retrained.

Rules combine or relate evidence from harmony, melody, rhythm, arrangement, orchestration, expression and style:

- Melodic step-resolution candidates with recognized chord observations: review the line against chord alternatives, never automatically correct non-chord notes.
- Aligned cross-lane unison at a recognized chord onset and matching pitch class: audition alternate voicing if the doubling is not intended.
- Low-register overlapping close pitches that are both pitch classes of a recognized chord at the overlap onset: audition spacing, not a claim of acoustic masking.
- Exact repeated four-quarter note pattern with a mean velocity difference of at least 20 on the specific repeat pair: preserve or audition contrast. Not a loudness measurement.
- Repeating onset windows and arrangement patterns in the excerpt: optional variation; not a claim the individual windows coincide or constitute formal sections.
- Dance-like profile plus a measured uniform percussion lane: preserve precise timing if intended, rather than automatically humanizing.

Each finding has a type, contributing domain flags, observation and separate suggestion. Local rules carry exact tick references; global associations deliberately do not. Domain flags are provenance, not independent votes or confidence scores. One example per rule keeps output bounded; a summary includes at most three findings and indicates omission and source truncation. Prompt ordering prioritizes findings relevant to the selected agent's discipline, without changing the observations. No MIDI data means no derived findings. No change to the audio callback, model dependencies, or workflow authorization.

Regression tests include positive and negative rules, mismatched tick, velocity variation, missing tempo, percussion-only material, reordered MIDI, empty material, agent priority and truncation. The real-model smoke benchmark requires cross-domain evidence in its fixtures and nonempty generation with the contextual prompts. It does not evaluate the accuracy or musical quality of generated advice. Independent corpus, human listening and physical host qualification remain pending.
