# v0.6.9 — Neural audio understanding engine final lock

Software integrity lock for the v0.6 series. Prior spectral, dynamic, rhythmic,
tonal, timbral, separation, structural and context analysis remain available.
No new model or dependency.

Every WAV analysis passes an aggregate integrity gate before returning:
finite values, frame/channel/rate bounds, normalized energy, bounded evidence,
ordered event positions, segment coverage and consistency of segment RMS
with total RMS. A valid short or silent signal is not forced to have evidence.
Both file readers reject non-regular input paths before opening; existing
128 MiB / 120 s analysis and 30 s / 6 M scalar sample separation limits remain.
The separation file reader retains its existing 24 MB + 1 MiB file limit.

Before creating an export directory, the separation gate parses all three
float WAVs, checks format and dimensions, finite samples, recomputes each
stem RMS and checks recombined RMS against input RMS within the reported
reconstruction error and numerical tolerance. This is not a cryptographic
proof of provenance or a perceptual isolation score. It does not derive
the original per-sample error without the original source.
Existing unique-directory creation and cancellation cleanup are preserved.

The editor now holds a shared scheduler lease across offline WAV analysis
or separation, export and optional local GGUF inference, rather than only
during model inference. This bounds concurrent heavy work within the process
and avoids nested acquisition. Cancellation still uses existing worker
lifetime and task scheduler. Original audio remains untouched. Neural text
is always unverified; unsupported or unavailable interpretation cannot
replace measurements.

CI requires NEURAL_AUDIO_UNDERSTANDING_FINAL_LOCK_PASS in addition to prior
markers; actual model inference and deterministic integrity checks remain
separate. Tests cover invalid measures, corrupted stem floats/metadata,
cancellation, regular-file validation and existing synthetic audio fixtures.
Physical host performance, perceptual separation quality, and semantic
accuracy on a representative corpus remain unqualified. No notarization.
