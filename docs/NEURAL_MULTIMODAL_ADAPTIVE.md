# v0.7.6 — Advanced neural multimodal adaptive intelligence

A deterministic, evidence-led advisory policy selects one of six modes on
each Run: text only, single source with tempo/key candidates, candidate
agreement in both domains, incomplete evidence, ambiguous/divergent
candidates, or insufficient active WAV. These are routing categories,
not confidence scores, ground truth, source identity or synchronization.

Incomplete, conflicting or inactive-audio modes do not recall or store
advisory history; they still allow explicit response-format feedback.
Other modes retain the v0.7.3 bounded history behavior. A profile and
learned format remain advice preferences, never musical evidence. The
mode is displayed before the generated interpretation and the final reply
reports whether the added adaptive instruction fit the model budget.

The adaptive instruction is short and prioritized ahead of optional style,
profile and history. On pre-generation budget rejection, fallbacks drop
history, profile, style and finally the adaptive instruction. The original
evidence prompt is preserved, and suppressed history is never reintroduced.
Other failures and cancellation propagate. No changes to MIDI/audio
generation, DSP measurements, source separation or real-time processing.

Tests exercise all six modes with synthetic WAV and MIDI contexts,
ambiguous and divergent candidates, invalid context rejection, history
suppression, profile interoperability, budget fallback and cancellation.
Future real GGUF qualification requires NEURAL_MULTIMODAL_ADAPTIVE_PASS
with an actual inference; injection is not verification of model behavior.
Native plugin builds and physical qualification are separate.
