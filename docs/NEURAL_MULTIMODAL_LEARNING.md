# v0.7.4 — Advanced neural multimodal learning engine

An explicit local preference mechanism adapts response format, not musical
facts. Choose Automatic, Balanced, Concise, Step by step or Technical before
Run. Rate a successful response once using Useful or Needs work. Scores
are bounded from -8 to +8, independent for each of the 17 agents and the
four source combinations (text, MIDI, WAV, MIDI+WAV). A positive unique
highest score selects the automatic style; ties or absence of positive
feedback fall back to Balanced. Explicit selection overrides the profile.
Scores are not confidence, model accuracy, or musical skill. No free-text
inference of personality, nor change to weights or training data.

Only completed, uncancelled advisory Run responses with applied style
are eligible. The actual choice that produced the response is rated,
not a later dropdown selection. New tasks, agent or model changes and
source replacement/clearing invalidate pending feedback. Preferences
remain within their agent/modality scope for the session until Reset profile
or editor destruction. No persistence, network transfer or new dependency.

The selected style adds a short bounded instruction to the existing
multimodal prompt before session recall. Explicit current requests,
measurements and safety constraints take precedence over style. If the
exact model token budget rejects the context before generation, retry
without history, then without style if necessary; generic failures and
cancellation are not retried. The response shows the format actually used
and history count; it cannot be rated for an omitted style. Explicit
MIDI/WAV generation protocols and DSP analysis are unchanged, including
the initial Analyze WAV report. No audio or MIDI edits are performed.

Future GGUF benchmark requires NEURAL_MULTIMODAL_LEARNING_PASS on a
seeded feedback profile and applied prompt, not proof of model compliance.
Core tests cover scope isolation, saturation, ties, reset, one-shot
feedback, explicit override and budget fallback. Native plugin builds,
real GGUF inference and physical qualification remain pending when
hosted CI is skipped to preserve credits.
