# v0.5.3 — Advanced Neural Instrument Generation Engine

The third local GGUF inference uses the strict INST1 grammar: seven
serializable four-digit instrument definitions (excitation, body, motion,
release), conditioned by the user's request, verified orchestration,
style and TONE1. The NEXUS9 score and its MIDI bytes do not change.

The offline engine builds family-specific procedural voice signatures
(keys, plucked strings, bowed strings, woodwinds, brass, percussion).
The 19 pitched GM programs and four synthesized drum voices use different
modal settings and/or drum resonance frequencies. Excitation adds filtered
texture, body selects a bounded note-tracking modal contribution, motion
varies amplitude and resonance phase, release changes the note-end envelope.
All states are per voice and deterministic; no feedback, remote audio
service or sampled material. The mix retains exact score duration. A core
API can also isolate one active lane at that same duration for future stem
export; the current UI exports the full mix only.

The WAV action uses NEXUS9, TONE1 and INST1 on the same cached model under
the existing scheduler. An invalid patch or cancellation fails closed.
The French/English output exposes all three responses and instrument
parameters. Reference (v0.5.0), advanced (v0.5.1) and TONE1 (v0.5.2)
renderers remain independently available for qualification.

NEURAL_INSTRUMENT_GENERATION_PASS requires actual GGUF INST1 inference,
canonical patch roundtrip, verified non-silent audio, the same frame
count and a different PCM result from TONE1. Existing PCM caps, headroom
and cancellation remain.

These are synthesized virtual voice definitions, not trained waveform
generation, real acoustic recordings, or realtime playable instruments.
Actual listening and physical DAW qualification remain pending.
