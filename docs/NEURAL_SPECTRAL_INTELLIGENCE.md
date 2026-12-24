# v0.6.1 — Advanced neural spectral intelligence

Extends Analyze WAV without modifying the source or generation pipeline.
The six-band v0.6.0 measurement remains unchanged. The additional spectrum
uses Hann windows, channel power summation, and a bounded sampled Welch-style
estimate (up to 192 windows; FFT 2048–32768; bin spacing <=6 Hz across the
supported rates). It reports 31 nominal third-octave bands, energy outside
the band edges, spectral centroid, 85% rolloff and spectral flatness. Band
fractions share the same non-DC total; low sample rates flag partial/absent
coverage rather than implying full bandwidth. Bands with no FFT bin are also marked. Silence has no spectral result.

Persistent narrow peaks are candidates based on >=60% active-window
persistence, >=10 dB prominence over a nearby spectral floor and >=0.5%
of total energy. At most six are reported with interpolated frequency,
relative prominence and energy fraction. In sparse or short material
the detector may abstain. A candidate may be an intentional fundamental,
so the optional 1–3 dB attenuation is an audition suggestion only:
no filter is applied and no defect is asserted. This is a heuristic,
not a room measurement, hearing test or certified resonance detector.

The existing optional GGUF interpretation receives the expanded measured
report and explicit caution against equating narrow peaks with defects;
there is no additional model download or inference stage. The interface
remains bilingual. Regression covers sine/persistent low-frequency signal,
broadband noise, stereo antiphase, silence, low sample rates, ultrasonic
content, normalized band fractions and old WAV functionality. Real model
benchmark requires NEURAL_SPECTRAL_INTELLIGENCE_PASS as well as previous
markers. No dependency or timeout changes; physical qualification pending.
