# v0.6.4 — Advanced neural pitch & tonal audio intelligence

Analyze WAV now adds aggregate tonal evidence, using the existing bounded
high-resolution FFT (up to 192 windows, channel powers summed independently).
Only full windows above the analysis energy floor are eligible. Narrow peaks
are interpolated on log power and limited to 12 prominent candidates per
window. The 12 pitch-class energy bins use A=440 Hz and a 35-cent mapping
tolerance, normalized per qualifying window. They include harmonic energy,
not separated musical notes. No time-ordered pitch or note transcription
is emitted.

A 50–1800 Hz candidate fundamental must be present in the spectrum itself.
Its integer-harmonic family must explain at least 80% of narrow peak power
and 70% of full spectral power. A stable aggregate frequency is reported
only with at least three eligible fundamental windows, at least half the
eligible windows containing a candidate, and 80% of those candidates
within 35 cents of the median. The offset is measured against the nearest
equal-tempered semitone, not a global tuning error.

The original heuristic major/minor scoring profiles require at least four
tonal windows, at least half the eligible windows, five pitch classes with
at least 3.5% evidence each, no stable fundamental, a score of at least
0.55 and a runner-up margin of at least 0.065. Scores are similarities,
not calibrated probabilities. Notes, isolated triads, silence, noise and
ambiguous material may remain undetermined. Harmonics, detuning, mixtures,
changing keys and sampling coverage limit accuracy. No pitch correction
or changes to input audio are performed.

The existing GGUF interpretation receives these measured features, explicitly
as candidates rather than a certified key. No new dependency or model is
added. Tests cover laboratory tones, detuning, antiphase harmonic signals,
silence, noise, isolated triads and stationary multisine calibration.
The real-model benchmark requires NEURAL_PITCH_TONAL_AUDIO_PASS. Physical
and perceptual qualification remain pending.
