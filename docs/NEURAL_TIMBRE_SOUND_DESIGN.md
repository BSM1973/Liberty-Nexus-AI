# v0.5.2 — Advanced Neural Timbre & Sound Design Engine

A second local GGUF inference, constrained by the exact TONE1 grammar,
selects seven lane patches (28 choices: color, lowpass, attack, width).
The prompt uses the original user request plus verified orchestration,
style and expression. It cannot change NEXUS9 or its MIDI bytes. Each
patch modifies actual synthesis, including partial coloration, key-tracked
bounded filtering, attack envelope, stereo width, and soft saturation on
rich patches. Original reference and advanced modes remain unchanged.

The WAV action runs both inferences under the existing scheduler lease,
using the same cached GGUF model. Invalid/incomplete tone output or
cancellation fails the WAV operation, without publishing partial output.
The UI shows the seven chosen patches and raw TONE1 response. Existing
MIDI-only action does not invoke sound design.

The real-model benchmark requires NEURAL_TIMBRE_DESIGN_PASS: seven parsed
patches, non-silent verified WAV, identical frame count and different PCM
relative to v0.5.1. Tests exercise each control, strict grammar, A/B
preservation, deterministic export, and cancellation.

This is model-selected procedural sound design, not trained neural waveform
generation, sampled instruments, or a physical acoustic qualification.
