# v0.6.3 — Advanced neural rhythmic audio intelligence

The non-destructive Analyze WAV path adds candidate onset times (5 ms RMS,
20 ms local baseline, 60 ms refractory period), onset density, median
inter-onset interval and median absolute deviation. The prior 10 ms tempo
heuristic, spectrum, dynamic analysis and render path remain intact.

The new bounded grid search scans 40–240 BPM, refines periods with observed
intervals and span, estimates phase relative to file start, and requires at
least five occupied slots, 80% aligned onsets and 55% occupied slots.
Up to three distinct pulse candidates are ranked by alignment, occupancy and
median timing residual. Missing pulses can be tolerated. An alternating
long/short ratio requires consistent order, at least four pairs and stable
pair duration/ratio. It does not certify musical swing, time signature,
downbeats, instrument identities or a unique BPM. Sparse or irregular input
can remain undetermined. The detector depends on amplitude rises; legato,
overlapping sources, quiet attacks, tempo changes and subdivision ambiguity
limit reliability.

The report and existing local GGUF interpretation include these metrics.
No file processing, transcription, generation, new dependency or network
model download is introduced. Cancellation is checked during scanning and
candidate search. Existing byte/duration limits bound resource use.

Regression fixtures use nonmusical measurement pulses: stable 120 BPM,
missing pulse, alternating 3:2 gaps, irregular gaps, 137 BPM at 44.1 kHz,
steady tone and silence. The real-model benchmark requires
NEURAL_RHYTHMIC_AUDIO_INTELLIGENCE_PASS in addition to prior markers; physical
and perceptual qualification remain pending.
