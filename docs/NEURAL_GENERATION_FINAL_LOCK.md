# v0.4.9 — Neural Musical Generation Engine Final Lock

The live GGUF grammar remains NEXUS9; no new model protocol or dependency.
The final gate parses the model response, requires all generation stages,
renders the chosen musical form and encodes a Type 1 MIDI file. The editor
only exposes bytes after an independent bounded reader matches the score:
480 PPQ, 16 bars, seven musical tracks plus conductor, tempo and meter,
section markers, instruments, note starts/ends, velocities and CC1/CC11,
canonical deltas, exact track termination, no trailing bytes. The cap is 64 KiB.
Existing NEXUS1–8 parsing/rendering remains available; live generation is NEXUS9 only.
Cancellation still suppresses publication of MIDI in the editor.

Regression tests cover deterministic export, protocol downgrade, malformed
responses, truncated/oversized/corrupt MIDI and score mismatches. The actual
GGUF qualification must also emit NEURAL_GENERATION_FINAL_LOCK_PASS.

This is a software integrity gate, not a physical audio or DAW qualification.
The benchmark does not establish real-world musical quality, latency,
Apple Silicon performance or Windows host compatibility.
