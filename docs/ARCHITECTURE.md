# LIBERTY NEXUS AI — v0.1 Architecture
## Scope
C++20 multi-agent orchestration contracts, a fixed registry of 16 specialist agents and a central NEXUS coordinator (17 intelligence roles in the product vision). JUCE GUI and audio passthrough plugin scaffolding.
## Honesty and availability
No trained model is shipped at this stage. All specialist agents are registered as `implemented=false`. The real coordinator refuses to claim execution unless an inference backend is connected. The test fake backend is exclusively used in unit tests.
## Realtime policy
Audio callbacks do not load models, allocate model tensors, call network functions, take locks, run inference or wait for other threads. Future model inference belongs to background workers with bounded message queues and explicit state lifetimes.
## Security
No remote service, keys, telemetry or uploaded audio in v0.1. Any future model usage must document licensing, consent, privacy and resource constraints.
## Packaging
CMake builds the standard C++20 engine/tests by default. `-DNEXUS_BUILD_PLUGIN=ON` opts into downloading pinned JUCE 8.0.10 and building VST3 plus Standalone on Windows; AU/VST3/Standalone on Mac. Release Center signing and notarization only after qualification.
## Development plan
v0.2 brings actual inference backend selection, model validation and background execution, not visual mock outputs.
