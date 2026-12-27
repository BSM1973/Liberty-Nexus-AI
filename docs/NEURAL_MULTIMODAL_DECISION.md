# v0.7.7 — Advanced neural multimodal decision intelligence

A local deterministic decision planner chooses three relevant domains
for the selected agent (all 16 agents and Nexus Central). It covers pulse,
key, independent structure, acoustic measurements and symbolic MIDI.
Evidence conflicts and missing prerequisites come first, followed by
alternative audition, candidate verification and advisory inspection.
Agent domain priorities break ties. Gates are prerequisites, verification
or advice, not confidence scores and not commands. Missing evidence is
requested only as relevant to the current task; a candidate is never proof
of synchronization or source identity.

The plan is displayed in French or English on advisory Run, including
text-only and MIDI-only requests. A bounded decision instruction is passed
to the local model if it fits without crowding out the prior adaptive
evidence instruction. The status reports whether it was supplied, not
whether the model complied. Existing adaptation, memory suppression,
learning, personal preferences and source measurements remain intact.
If pre-generation budget rejection persists, the final fallback is the
original evidence prompt without restored history. Other failures and
cancellation are not retried. No automatic editing, generation changes,
DSP changes, new dependencies or network transmission.

Regression tests exercise all 17 agents, missing and silent sources,
conflicting and ambiguous candidates, deterministic ranking, invalid agent
handling, adaptive priority and budget fallback. Real GGUF qualification
requires NEURAL_MULTIMODAL_DECISION_PASS with an actual inference;
semantic adherence and physical native qualification remain separate.
