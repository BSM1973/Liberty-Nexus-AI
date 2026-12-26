# v0.6.7 — Advanced neural audio structure & segmentation intelligence

Analyze WAV now provides a complete, contiguous, non-destructive acoustic
section map using source frame indices (half-open intervals). Up to 160
equal-duration blocks target 0.75 seconds, using exact sample energy, existing
5 ms RMS activity estimates, and the existing at-most-192 FFT snapshots.
Snapshots retain 24 Mel powers plus the out-of-filter share, not notes,
melodies or source identities. Silence and short inputs are represented
without inventing spectral evidence.

Adjacent one-block contrasts combine spectral half-L1 distance (60%),
level difference capped at 18 dB (32%), and activity difference (8%).
A near-inactive/active contrast has score 1. Two-block neighborhoods also
need contrast to reject isolated excursions. Candidate scores are ranked
and spaced by at least two blocks, capped at 32 sections. Endpoints cover
the whole source even if the last sample is between envelope windows.
The change score is a heuristic novelty measure, not a probability.
Quiet-like means fewer than 5% active RMS windows, not guaranteed silence.

Each section receives measured RMS/activity, boundary novelty and spectral
coverage. Representative groups match on spectral distance <= 0.15,
level difference <= 5 dB and activity difference <= 0.15, or both sections
quiet-like. Active segments without spectral evidence do not claim a match.
Repeated labels indicate similar aggregate acoustics, not identical music,
meter, verse, chorus, intro, outro or validated semantic song form.
Short sections, gradual changes, sparse FFT snapshots and overlapping
sources can be missed. The existing GGUF interpretation receives at most
four section intervals and the total count; full detail is in the UI
report. No additional inference model or dependency is required.

The prior audio engines, WAV format validation, 120 s limit and
cancellation are retained. The new benchmark gate requires
NEURAL_AUDIO_STRUCTURE_SEGMENTATION_PASS and verifies contiguous coverage,
bounded descriptors and energy preservation against measured input.
Regression uses stationary tones A-B-A, low-activity gaps, level changes,
steady signals, silence and non-aligned sample lengths. Physical and
semantic corpus qualification remain pending.
