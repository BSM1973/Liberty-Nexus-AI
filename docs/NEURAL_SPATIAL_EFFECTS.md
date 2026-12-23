# v0.5.6 — Advanced Neural Audio Effects & Spatial Intelligence

SPACE1 is a fifth grammar-constrained local GGUF pass, based on the user's
goal, tempo, measured stem levels and MIX1 decisions. Seven independent patches
select reverb (0/10/20/32%), feedback stereo delay (0/9/18/28%), mid-side width
(0.5/1/1.35/1.65), and depth (level and low-pass). Two common choices set room
(studio/room/hall/large hall) and delay division (1/16, 1/8, dotted 1/8, 1/4).

The offline DSP runs after track EQ/compression and before the shared mastering
gain. Each track has its own damped comb reverb and cross-feedback stereo delay.
No feedback crosses instruments, and all feedback coefficients are below one.
The dry signal is not delayed. Wet returns alone fade in the final 50 ms so
the original score duration and sample alignment are preserved; tails are not
extended beyond the arrangement. Delay rings are bounded to one second per
channel, room rings to <80 ms each, reused for each lane.

The previous MIX1 API is unchanged. Neutral SPACE1 bypass produces identical
PCM. A common mastering gain still enforces the RMS target and sample ceiling,
and the exact PCM sum of seven processed stems reconstructs the master.
Export preserves SPACE1, MIX1, BPM, levels and aligned WAVs.
Actual GGUF benchmarks require NEURAL_SPATIAL_EFFECTS_PASS. No binaural/3D,
convolution, true-peak, LUFS, or physical listening qualification is claimed.
