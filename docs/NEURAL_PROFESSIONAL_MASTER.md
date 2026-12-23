# v0.5.7 — Neural audio analysis and adaptive mastering

MASTER1 is a separate grammar-constrained GGUF pass on real post-SPACE1
measurements: integrated loudness, estimated true peak, crest factor, and
six sampled Hann FFT spectral-energy bands, plus potential shared-band overlap.

At 48 kHz, the stereo loudness meter uses ITU-R BS.1770-5 Annex 1 K-weighting,
400 ms windows at 100 ms hop, absolute and relative gating. The true-peak
estimator uses the Annex 2 four-phase FIR (4x). These are not certified meters;
short/silent sources without gated blocks have unavailable integrated loudness.
See https://www.itu.int/rec/R-REC-BS.1770-5-202311-I/en.

The model selects loudness (-23/-18/-14/-12 LUFS) and estimated true peak
(-3/-2/-1/-0.5 dBTP). A shared bounded static gain (up to 2x) is applied to
the seven PCM stems, with exact integer reconstruction. Existing MIX1 RMS and
sample-peak guards take priority, as does the new estimated peak ceiling.
Targets are not guaranteed: gain does not replace a dynamic limiter.
Overlap flags are spectral heuristics, not perceptual masking or a corrective EQ.
Final measurements and MASTER1 are written to the export manifest. No physical
DAW or full BS.1770 conformance certification has been performed.
