# v0.5.0 — Neural Audio Generation Engine

The first audio stage uses a real GGUF NEXUS9 composition, verified by the
v0.4.9 final gate, to drive an original offline reference synthesizer.
It is **hybrid neural composition + procedural synthesis**, not a trained
waveform model, not recorded instruments, and not a production-quality claim.

The editor offers Generate WAV and Export WAV (FR default), alongside
unchanged MIDI generation/export. WAV generation produces both formats.
The worker owns the bounded allocation and responds to the cancellation flag;
the audio callback is unchanged and remains pass-through. No cloud API,
new dependency, samples, playback engine or external executable is required.

Output: stereo PCM16 RIFF/WAVE, 48 kHz, exactly the 16-bar score duration
using its encoded MIDI tempo. Program-family harmonic profiles, velocity,
note envelopes, percussion, pan, CC1 modulation and CC11 expression influence
the reference signal. Output is attenuated when needed to preserve about
1 dBFS headroom. It is not a mastering or loudness target.

Limits: 64 seconds / 3,072,000 frames / 12,288,044 WAV bytes; mix buffer
24,576,000 bytes; 96 million voice-frame operations. The independent PCM
reader checks the header, stereo format, length, signal, headroom and
reported peak/RMS. No partial WAV is published when cancelled or invalid.

The GGUF generation benchmark requires NEURAL_AUDIO_RENDER_PASS with
measured frames, bytes, peak, RMS and render time. Physical audio quality,
DAW compatibility and actual hardware latency remain unqualified.
