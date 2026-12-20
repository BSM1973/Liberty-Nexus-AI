# v0.3.7 — Advanced Musical Style Intelligence Engine

Offline symbolic MIDI feature analysis, not a trained genre classifier. The profile candidates are non-exclusive, unranked, and accompanied by explicit evidence. No artist recognition, audio analysis, confidence probabilities, or stylistic accuracy claim.

- MIDI tempo meta events (1–16,777,215 microseconds per quarter), bounded to 128; duplicate equal events collapse, contradictory simultaneous events are rejected. BPM range covers only the observed note interval. Missing initial tempo is not replaced with the MIDI default; partial coverage is labeled.
- Minimum evidence: eight distinct note attacks and at least four quarters of material. Otherwise abstain.
- Dance-like: explicit stable 4/4, full observed tempo coverage in 100–150 BPM, straight grid, at least eight consecutive quarter kick-candidate attacks in one MIDI lane, repeated onset windows.
- Pop-rock-like: explicit stable 4/4, straight grid, at least two backbeat windows in one snare-candidate lane, pitched material and no eight-quarter kick run.
- Swing-jazz-like: existing swing timing candidate and at least two recognized chords of four or more distinct pitch classes.
- Waltz-like: explicit stable 3/4 with at least three bars containing a low-pitch downbeat and upper-pitch attacks on beats two and three.
- Channel 10 pitches are interpreted as conditional General MIDI cues, never as proof of the mapped sounds. Meter alignment is relative to tick zero; sparse, shifted, changing-meter or ambiguous excerpts may be missed. Profiles describe arrangements or rhythmic idioms, not definitive genres.

The analysis is available in the existing MIDI import and local neural prompt, including percussion-only files. No changes to the realtime audio callback or pinned dependencies. The benchmark checks a sparse fixture's explicit tempo and correct abstention, and a percussion-only dance-like fixture's candidate, then checks nonempty real-model inference with both contexts. That is an integration smoke test, not a test of the quality of the generated stylistic advice.

Regression tests cover positive and negative profiles, shuffled notes, missing/partial/conflicting tempo, changing meter, invalid limits, and percussion-only input. Physical DAW and independent annotated MIDI corpus qualification remain pending.
