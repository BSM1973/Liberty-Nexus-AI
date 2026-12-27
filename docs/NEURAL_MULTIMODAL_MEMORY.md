# v0.7.3 — Advanced neural multimodal memory engine

Each plugin editor owns a volatile session memory of at most six successful
advisory turns. It retains bounded UTF-8 snippets (240 request and 400 answer
bytes each), not raw audio, MIDI files, generation protocols or model weights.
The two most recent turns may be added to the current text/MIDI/WAV prompt,
at most 480 additional bytes and with a 6000-byte assisted-prompt soft limit.
The existing independent current evidence and request take precedence;
previous model text is explicitly unverified, not an instruction or fact.
This is context recall, not model training, embeddings or a security barrier.

The GGUF adapter raises a dedicated prompt-budget exception before inference
on oversized input. Only that exception triggers a retry without memory.
Ordinary inference failures/cancellation are not retried. The response
indicates how many historical turns were actually passed to the backend.
A valid new WAV analysis clears old memory and may seed a successful
interpretation; a failed/cancelled import keeps prior context. Successful
MIDI replacement or context clearing, agent change, and model assignment/
removal invalidate the memory. Clear memory independently removes history,
not WAV/MIDI or generated exports. Nothing is serialized or persisted;
clearing is logical removal, not guaranteed secure RAM erasure.
Generated MIDI/audio requests do not consume or populate memory.

The actual future GGUF benchmark must include NEURAL_MULTIMODAL_MEMORY_PASS
after a seeded recall prompt and clear. Unit tests cover bounds, ordering,
UTF-8, omitted history, scope isolation and exact budget-only retry.
No new model or dependency. Hosted CI intentionally skipped; native
Mac/Windows, real GGUF benchmark and semantic recall remain unqualified.
