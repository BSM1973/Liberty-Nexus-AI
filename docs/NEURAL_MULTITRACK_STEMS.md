# v0.5.4 — Advanced Neural Multitrack Audio & Stem Generation

NEXUS9, TONE1 and INST1 remain model-driven. A single offline synthesis pass
produces seven aligned instrument lanes (chords, bass, melody, drums, strings,
woodwinds and brass). This is synthesized multitrack audio, not source separation
or a neural waveform model.

Each WAV is stereo PCM16 at 48 kHz, with identical frame counts and origin. An
inactive instrument receives a silent aligned WAV. All channels use one common
attenuation (never per-track normalization); the master consists of the exact
integer sum of the quantized stems, with headroom. The validator checks RIFF,
levels, activity flags and sample-by-sample reconstruction. Legacy mono-lane
and mix rendering APIs remain unchanged.

The 64-second maximum caps the raw float buffers and eight WAV payloads at
approximately 270.4 MB combined (excluding model weights and other overhead).
Rendering and multitrack export run on the editor worker; cancellation is
checked during rendering, verification and file writing. A fresh numbered
Nexus-Stems directory contains 00-Mix.wav, seven named stems and manifest.txt.
On failure/cancellation, cleanup of newly created files is attempted; existing
exports are never intentionally overwritten.

CI must build and test both target platforms and run the actual GGUF benchmark
with NEURAL_MULTITRACK_STEMS_PASS. No physical listening, DAW or memory/latency
qualification is implied by these automated checks.
