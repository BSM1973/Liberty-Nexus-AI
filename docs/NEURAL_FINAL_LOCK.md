# v0.2.9 — Neural Engine Final Lock (candidate)
- JUCE 8.0.10 and llama.cpp b5046 resolved to immutable commit IDs in CMake. No dependency upgrade.
- Cache validates canonical file size and modification time, refuses stale leased resources, and rejects changes during loading. This is not a cryptographic file-identity guarantee; replace model files only while unused.
- Scheduler leases retain shared state, and priority/FIFO, cancellation and queue saturation are covered by regression tests.
- GGUF loading and decoding use cooperative cancellation callbacks; a progress callback can stop generation before the next decode. Some Metal operations may not be interruptible. Editor destruction still joins the worker; no hard real-time guarantee.
- The CPU and GPU caches are separate and their budgets account for file bytes, not actual unified memory or VRAM. Physical testing is required.
- CI short profile is an actual model smoke test, not a full benchmark, audio-host qualification or musical evaluation.
- Full lock requires actual M2 Ultra and Windows x64 measurements: sustained inference, peak RAM/VRAM, cancellation and close latency, CPU/GPU comparison, multi-instance stability in Logic/Bitwig, and zero audio dropouts at supported buffer sizes. Do not equate green CI with physical qualification.
