# v0.5.8 — Advanced neural audio quality & intelligent correction
QUALITY1 follows MIX1, SPACE1 and MASTER1 in the offline audio path. The local
GGUF model chooses a bounded correction profile from the measured mix, per-stem
spectral fractions, peak and RMS, and the requested goal. DSP applies it to
existing PCM stems; the model does not directly run the signal processor.

- Strict grammar: seven four-digit patches (low, mid, high attenuation and
  compression strength), then two digits (ceiling and release), then END.
- Complementary first-order crossovers at 250 Hz and 3500 Hz; cut-only 0 to
  4.5 dB per band, independently stereo-linked compression (off to 3:1).
  Neutral patches bypass filtering; inactive stems remain silent.
- Linked offline limiter: 5 ms blocks, one-block preview, 30–160 ms release.
  All stems receive the same gain envelope; 4x BS.1770 example-FIR estimate on
  their sum and sample peaks on individual stems constrain the limiter.
- Re-scan after gain modulation, apply a bounded shared safety gain, quantize
  stems, build mix from their exact PCM sum, and verify inherited limits.
- Export manifest records the validated profile, minimum linked limiter gain
  and final safety gain. MASTER1 and SPACE1 metadata are preserved.
- Regression covers grammar, neutral bypass, EQ, compression, true-peak
  ceiling, silent stems, cancellation, reapplication and export metadata.
  Real-model CI requires NEURAL_AUDIO_QUALITY_PASS; it does not replace the
  previous gates.

Limitations: overlap is a spectral heuristic, not a psychoacoustic model.
The 4x meter is an estimate, not a certified true-peak meter. The limiter
operates offline on the aligned stem bank; it is not a real-time host insert.
Correction can reduce LUFS below the prior goal; peak/RMS safety takes priority.
No subjective listening or physical Mac/Windows qualification is implied.
