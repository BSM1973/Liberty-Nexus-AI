# v0.7.5 — Advanced neural multimodal personalization engine

Explicit, global advisory preferences: neutral/creative/production/teaching
focus and neutral/beginner/intermediate/advanced experience. They operate
with the prior scoped feedback-based response format. The user can set,
reset, manually save and manually load a small versioned local profile.
The profile contains only two enum values, no identity, file paths,
model settings, audio, MIDI, prompts, history or learned scores. No
automatic persistence or network transfer. Reset clears the active
profile and learning scores, not copies the user previously exported.
Invalid or oversized imports leave the current profile intact.
Changing the active profile clears advisory history and pending feedback.

Only advisory Run requests use personalization, never generation,
measurements, DSP analysis or source separation. Existing explicit
requests, measurements and safety constraints take precedence.
Prompt budget preserves the prior style first, then adds profile and
history if space permits. On explicit pre-generation budget rejection,
drop history, then profile, then style; do not retry other failures.
The response reports whether the profile was applied; injection into
the prompt is not proof of model adherence.

The GGUF qualification requires a profile serialization round trip and
an actual personalized inference, with marker
NEURAL_MULTIMODAL_PERSONALIZATION_PASS. Local core regression covers
all profile values, malformed inputs, neutral behavior, bounded prompt
and budget fallback. Native host and real GGUF qualification remain
separate and must be measured, not inferred from these tests.
