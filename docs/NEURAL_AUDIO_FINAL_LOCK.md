# v0.5.9 — Neural audio generation engine final lock

Production audio is accepted only after the TONE1/INST1 render provenance,
MIX1, SPACE1, MASTER1 and QUALITY1 stages are present and validated. The
render provenance carries the selected tone/instrument patches, original
frame count and score tempo; the gate rejects a changed duration, tempo
mismatch, invalid patch or missing stage. The existing independent MIDI gate
remains in force at render time. The final gate checks PCM format, sample
peaks on stems, RMS, estimated 4x true peak, finite integrated loudness,
alignment, activity flags and exact integer summation of all seven stems.
No new synthesis or musical-generation behavior is introduced.

The plugin releases each model before loading the next stage and invokes the
complete gate before passing the immutable WAV/MIDI/stem results to the UI.
The stem export revalidates complete production banks; the manifest records
TONE1, INST1 and all subsequent decisions, tempo and final gate status.
Intermediate banks can still be exported and are explicitly marked
INTERMEDIATE. A final manifest is not a cryptographic signature.

Regression tests exercise the chain using a sine test signal, missing stages,
corrupt PCM/header, inconsistent provenance, repeat mixing, cancellation,
export bytes and manifest. CI must now see NEURAL_AUDIO_FINAL_LOCK_PASS in
the actual GGUF generation benchmark in addition to every previous marker.
No dependency pins, build matrices, or benchmark thresholds are changed.

The gate is a software integrity/quality constraint, not perceptual approval,
certification of True Peak metering, real-time host qualification, or a
physical Mac/Windows qualification. Human listening and hardware testing
remain pending.
