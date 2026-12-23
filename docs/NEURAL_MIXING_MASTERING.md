# v0.5.5 — Advanced Neural Mixing & Mastering

A fourth grammar-constrained GGUF inference, MIX1, uses the user's goal and
measured peak and RMS of the generated master and seven stems. Seven bounded
patches choose track gain (-6/-3/0/+3 dB), stereo balance, EQ and stereo-linked
compression. The two master digits choose a target RMS (-24/-20/-16/-12 dBFS)
and sample peak ceiling (-6/-3/-2/-1 dBFS). The global gain is capped at 4x;
the ceiling of both stems and mix takes priority over reaching target RMS.

The DSP runs offline on the worker, with per-track first-order tone filtering,
5 ms attack/80 ms release envelope compression, and one shared master gain.
The PCM16 master remains the exact sum of the exported post-mix stems; inactive
tracks stay silent and all WAVs share their original frame count. Export includes
the MIX1 plan and achieved RMS and sample-peak levels, with existing folder
collision avoidance and cancellation. The previous rendering APIs are preserved.
The source bank is moved into the DSP, with each source WAV released as it is
converted to floats; the float buffers and eight output payloads remain bounded
by the 64-second maximum (~270.4 MB, excluding other allocations and model).

This is model-directed procedural DSP, not a neural audio waveform or mastering
network. RMS is not LUFS, and the sample peak ceiling is not true-peak limiting.
No claim of professional listening quality or physical DAW qualification is made.
The actual model benchmark requires NEURAL_MIX_MASTER_PASS in generation profiles.
