# v0.6.0 — Neural audio understanding engine

The new Analyze WAV / Analyser WAV action imports an explicitly selected
local RIFF/WAVE file without playback or modification. The core parses
bounded mono/stereo PCM16/24/32 and IEEE float32 (8–192 kHz, maximum 120 s
and 128 MiB). Extensible WAV, compressed audio, RF64 and >2 channels are
not supported in this initial version. Chunk bounds, sample format, finite
float values, rate and alignment are validated; the original file is read
only. Cancellation is checked in file reads and DSP loops.

DSP measurements: sample peak and RMS, crest factor, near-full-scale
sample count, DC offset, stereo correlation and side fraction, six
sampled FFT energy bands and candidate transients based on 10 ms RMS
rises. Tempo is a heuristic from regular onset intervals (60–200 BPM,
at least five candidates and >=80% consistency), not a reliable beat
tracker for arbitrary mixes. Silence and uncertain tempo are reported
without fabricating a BPM. Sample peak is not True Peak.

The assigned local GGUF optionally receives the measured summary and
user goal, never raw samples or file paths. Its interpretation is clearly
labeled unverified and is separate from objective measurements. In the
absence of a model or on inference error, the measurements remain usable.
Work runs off the UI/audio thread. Existing generation/export results,
DSP, dependencies and prior gates are preserved.

Regression tests use nonmusical sine and pulse fixtures, silence,
antiphase signals, 16/24/32-bit PCM, float32, malformed files, cancellation,
and input byte preservation. Real GGUF benchmark verifies numerical
agreement with the existing audio meter and a nonempty local-model
interpretation, requiring NEURAL_AUDIO_UNDERSTANDING_PASS. This is not
physical qualification, nor proof that model suggestions are accurate.
