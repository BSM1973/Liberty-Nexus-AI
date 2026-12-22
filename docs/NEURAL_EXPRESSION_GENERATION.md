# v0.4.6 — Advanced Neural Musical Expression Generation Engine

NEXUS7 extends NEXUS6 with an EXPR line, six profile digits (chords, bass, lead, strings, winds, brass) and four four-digit section codes. Profiles 0–3 select neutral, soft, strong, expressive respectively. Each section code contains curve 0 flat / 1 crescendo / 2 decrescendo / 3 arch, articulation 0 legato / 1 staccato / 2 tenuto / 3 marcato, modulation depth 0–3, and humanization 0–2. The real model chooses these values; the grammar and parser reject malformed or incomplete plans.

The renderer preserves pitches, programs, tracks, note count, 16-bar form and drum events. Velocity combines per-profile offsets (0/-12/+10/+3), half the section curve, a marcato accent of 8 and deterministic jitter (up to +/-4). Humanization delays pitched non-bass onsets by 0–8 ticks; bass onsets remain synchronized with the original kick-linked pattern. Duration is shortened by the delay, or by the selected 50% staccato / 75% marcato gate; tenuto retains the original note end. Legato can close a gap up to 60 ticks to the next original onset, never beyond its bar. This is bounded symbolic articulation, not a sampled articulation switch or overlapping real-instrument legato.

CC11 and CC1 are exported at every quarter note (16 samples per four-bar section) on each pitched track that has notes in that section. CC11 profile baselines 90/70/108/88 are shaped by curve offsets from -15 to +15 (arch uses two central +13 samples). CC1 depth steps 0/24/48/72 are shaped by the same curve and profile scale 100/75/100/125%; zero depth explicitly resets modulation. All values are clamped to 0–127. Each track's active sections reinitialize controllers; inactive sections are not populated with control events. Note-off, CC, then note-on ordering at equal ticks avoids stuck or prematurely triggered notes. The encoder rejects duplicate controllers at a tick, invalid channels, unsupported controllers or out-of-range values. Maximum 2,016 notes and 768 CC events; NEXUS1–6 export behavior is preserved. No MIDI controllers are added to drums.

The generation token budget is 576 with a 1,472-token input limit to reserve space in the existing 2,048-token context. Ordinary conversational inference retains 1,536 input and 256 output tokens. No new model/dependencies or realtime DSP changes. The model generates control/profile parameters rather than free continuous performance data; interpolation is a deterministic implementation at beat resolution. Actual CC response depends on receiving instruments. Musical quality and physical DAW playback remain unqualified.

Regression tests validate all section modes, independent profile values, exact MIDI note/CC round-trip, controls before simultaneous note-ons, unchanged percussion and bass timing, deterministic rendering, 2,016-note/768-CC maximum, invalid data and older protocol behavior. The real local GGUF benchmark verifies the full source, arrangement and orchestration path plus every transformed note and generated controller against its NEXUS7 plan.

## Windows build recovery

The v0.4.6 Windows plug-in, native inference and real benchmark jobs all failed
while compiling the qualification executable: the Windows SDK's function-like
`min` macro expanded the new `std::min(step, 15-step)` call (MSVC C2589).
macOS CPU/Metal benchmark and the three core jobs passed. The qualification
translation unit now defines NOMINMAX before any headers and checks that no
min/max macros leak from the Windows SDK. No musical calculations, tests,
dependency versions or benchmark gates were removed. A Linux compile-only
reproduction with minimal stand-in Windows headers confirmed the original
macro collision and the corrected source; the actual Windows build is still
required for qualification.
