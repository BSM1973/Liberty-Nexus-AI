# v0.6.6 — Advanced neural audio source separation intelligence

The Separate WAV action implements offline DSP harmonic/percussive/residual
decomposition. The user selects a local PCM/float WAV and an export parent.
The input is read only. A unique Nexus-Separation-N directory contains three
float32 WAVs (original sample rate, channel count and length; fact chunk)
and a bilingual measurement manifest. An optional existing local GGUF model
interprets measured results; it does not produce the masks.

Hann STFT uses approximately 35–70 ms power-of-two windows, 75% overlap,
nine-frame temporal and seventeen-bin frequency medians. Common stereo
power-derived masks preserve phase relationships; squared soft masks with
margin 2 reserve ambiguous energy for the residual. Overlap-add normalization
reconstructs both estimates and residual is computed from the original minus
the two rounded float outputs. No clipping, gain normalization, resampling,
source labels, source synthesis or modification of input. The reconstruction
metric measures recombination, not perceptual isolation. Float rounding
prevents an assertion of bit-exact equality to the original PCM.

The render retains nine spectral frames, limits input to 30 seconds and six
million interleaved samples, checks cancellation in frame/packing/I/O loops,
and deletes files created during a failed export. Longer tracks and
unsupported formats must be rejected rather than silently truncated.
The labels are acoustic components, not trained vocals/bass/drums/instrument
stems. Overlapping spectra, reverberation, transients, dense polyphony and
variable tempo can cause leakage. A dedicated audio-trained model and
labelled-source/perceptual evaluation remain future work.

Tests cover stationary sine, impulse, stereo anti-phase mixture, silence,
recombination, duration limit, cancellation, file integrity and non-overwriting
export. NEURAL_SOURCE_SEPARATION_AUDIO_PASS checks a bounded excerpt of the
existing benchmark render and actual GGUF interpretation in addition to
all earlier gates. Physical qualification remains pending.
