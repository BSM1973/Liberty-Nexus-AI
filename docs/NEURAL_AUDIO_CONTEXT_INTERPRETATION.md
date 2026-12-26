# v0.6.8 — Advanced neural audio context & musical interpretation

The local WAV report now includes a deterministic context layer and a compact
evidence prompt for optional local GGUF inference. It counts active and
quiet-like candidate sections and recurring active acoustic groups. No song
form, musical intention, or source identity is established by group recurrence.

If a MIDI context is already imported, the worker snapshots only its aggregate
reference: an explicitly observed, constant tempo covering the MIDI excerpt
and the favored tonal hypothesis if sufficient symbolic evidence exists.
No note sequence, filenames or MIDI event data are passed to the audio prompt.
The MIDI and WAV may be unrelated: no temporal alignment or identity is assumed.
Clear MIDI to analyze without reference.

Pulse compatibility means at least one reported audio candidate within 5% of
the MIDI tempo; half/double compatibility uses 5% relative tolerance around
the respective factors. Direct compatibility takes precedence. The legacy
tempo is considered only with regularity >= 0.8. Different candidates do not
prove an error; missing evidence remains undetermined. Tonal comparison checks
only candidate tonic and mode, not chords, modulation or transcription.
Silence/insufficient activity abstains.

The report retains the complete prior measurements, no audio is rewritten,
and optional neural text is always labeled unverified. The compact model
prompt includes selected spectral, dynamic, rhythmic, tonal, timbral and
structural observations, not the complete numeric report. Model output may
still hallucinate; no semantic correctness or physical qualification is
claimed. No new dependency or model is introduced.

Regression tests cover recurring sections, silence, missing/variable MIDI
tempo, matching and mismatched hypotheses, half/double ambiguity, and prompt
constraints. The real GGUF benchmark requires NEURAL_AUDIO_CONTEXT_INTERPRETATION_PASS
and nonempty interpretation while checking context invariants, not semantic
accuracy. Physical Apple Silicon/Windows and corpus validation remain pending.
