# v0.6.2 — Advanced neural transient & dynamic intelligence

The existing local Analyze WAV action now reports temporal dynamics alongside
the unchanged coarse spectrum, 31-band high-resolution spectrum and tempo.
No file processing, audio modification, generation change, dependency change
or extra model download is involved.

Full (approximately) 5 ms RMS windows are collected during the existing PCM
scan. Activity uses the higher of -70 dBFS and 1% of the maximum window RMS.
Report includes active fraction, P10/P50/P95 active-window levels in dBFS and
P95-P10 spread (not standardized EBU LRA). Shorter final partial windows are
excluded from the statistics. Candidate onsets use a 20 ms local baseline,
level rise, relative level floor and 80 ms refractory time. This complements
but does not alter the previous tempo heuristic.

Only complete isolated envelopes with quiet observed before and after are
eligible for median 10–90% rise duration, time >=70% of local peak, and 90–10%
fall duration. The 5 ms resolution, polyphonic mixtures and truncated events
limit inference: these are envelope estimates, not instrument ADSR parameters.
Undetermined measures are explicitly reported rather than fabricated.

When >=20 active windows and >=6 dB P95-P50 difference are measured, the
report offers conservative compression audition settings (1.5:1 or 2:1,
threshold -60 to -3 dBFS, attack 10–35 ms, release 60–200 ms).
No compressor is applied. The optional existing local GGUF pass receives
the extended measured report, distinguishing suggestions from facts.

Tests use nonmusical test tones, isolated amplitude ramps, stepped levels,
short signals, silence, and prior WAV fixtures. The existing actual-model
benchmark now also requires NEURAL_TRANSIENT_DYNAMIC_PASS. Physical and
perceptual qualification remain pending.
