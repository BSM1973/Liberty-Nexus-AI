# v0.6.5 — Advanced neural timbre & instrument recognition

The non-destructive Analyze WAV path derives aggregate timbre features from
the existing bounded FFT windows: centroid and bandwidth means, narrow-band
energy fraction, and fraction of windows with at least two observed
harmonic partials. The same full-window energy floor and 192-window cap
used by tonal analysis apply. Channel powers are summed independently.

A 24-triangle Mel filterbank spans 40 Hz through min(8 kHz, Nyquist).
For windows with at least 5% of spectral power in those filters, mean
level-normalized log-power DCT c1–c12 coefficients (excluding c0) form a
timbre descriptor. Spectral change reports mean half-L1 difference of
normalized Mel vectors for consecutive eligible frames no more than 250 ms
apart. Silent/out-of-band frames break continuity. No coefficient distance
is claimed to identify a specific instrument.

An explainable acoustic heuristic can propose three broad family hypotheses:
unpitched percussion-like, plucked/struck harmonic-like, or sustained
harmonic-like. At least three eligible windows, 65% Mel coverage and
16 kHz sample rate are required. The rules combine measured narrow-band
or rich-harmonic fractions, spectral flatness and observed envelope
attack/hold/decay, activity and onset density. A stable fundamental with
low Mel change also supports sustained character when a short RMS window
responds to individual low-frequency cycles. Unsupported input is
undetermined. Single tones, stationary broadband noise, mixed signals
and ambiguous envelopes must not be assigned an individual instrument.
Acoustic families are overlapping, not calibrated class probabilities;
samples, synthesis, polyphony and processing cannot be distinguished
reliably by these metrics.

The existing local GGUF pass interprets the measured summary and family
hypothesis, not a new audio-trained neural classifier. The full UI report
includes the 12 coefficients; the model prompt omits that verbose vector
to limit context use. No transcription, source separation, new dependencies,
additional download or audio change is introduced.

Regression tests use nonmusical tones, antiphase rich harmonic signals,
silence, broadband noise, noise bursts and harmonic envelope fixtures.
They also verify level invariance of the descriptor, low-rate abstention,
and finite measurements. The real-model benchmark requires
NEURAL_TIMBRE_INSTRUMENT_AUDIO_PASS. Physical and instrument-labelled
corpus validation remain pending.
