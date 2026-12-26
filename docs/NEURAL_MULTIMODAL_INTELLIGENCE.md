# v0.7.0 — Neural multimodal intelligence engine

Text, symbolic MIDI context and measured WAV evidence now share an explicit
local context router. Text-only and text+MIDI inference preserve the established
agent-specific musical prompt. With WAV, the router validates the previous
software integrity gate, includes compact WAV observations, independent MIDI
aggregates and candidate tempo/key comparison, then asks the assigned local
GGUF model for evidence-bound advice in the selected language. Missing or
conflicting evidence is identified rather than filled in.

The editor retains one immutable aggregate WAV analysis in memory for subsequent
Run requests, together with the existing imported MIDI context. No raw audio
or file path is sent to the model. The display identifies the active files;
Clear WAV and Clear MIDI independently remove their context. A successful,
uncancelled analysis replaces the previous WAV snapshot; failed/cancelled
analysis keeps it. The snapshot is not persisted to project/settings or disk.
A follow-up does not reopen the source; analyze again after changes. There is
no retained chat history: each request is independent.

The existing shared scheduler controls worker inference and analysis. Empty
WAV analysis goals use a default interpretation request; no model is required
to obtain deterministic analysis. WAV-assisted text requests are limited to
1000 bytes, full prompt to 6000 bytes, with the existing GGUF exact token gate.
The UI labels WAV-assisted neural text (including partial output) unverified.
Run now preserves existing generated exports; explicit generation resets those
buffers as before to bound memory. Structured MIDI/audio generation does not
consume the cached WAV, preserving prior contracts. No DSP, model, dependency,
live DAW integration, raw audio encoder or transcription added.

The real GGUF benchmark runs the fused prompt in its existing interpretation
slot, with a new mandatory NEURAL_MULTIMODAL_INTELLIGENCE_PASS marker. Tests
cover all presence combinations, independent reference, missing tempo, silence,
invalid evidence, prompt bounds and repeat requests. Semantic model fidelity,
physical host tests and visual UI qualification remain pending.
