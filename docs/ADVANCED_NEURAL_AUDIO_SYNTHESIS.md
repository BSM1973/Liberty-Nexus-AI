# v0.5.1 — Advanced Neural Audio Synthesis Engine

The verified GGUF NEXUS9 output now controls four synthesis profiles through
its model-selected genre/strength, section energy and articulation. It also
provides the instrument program, pitch, velocity and CC1/CC11 data. The
advanced renderer revalidates the plan against the locked MIDI bytes before
using the conditioning. No grammar or neural dependency is changed.

* Six-partial additive oscillator with frequency guards, velocity-dependent
  brightness and a decaying transient spectral contribution.
* Individual instrument profiles; detuned secondary oscillator for strings.
* Smooth attack/release envelopes, section-dependent stereo pan width and
  pitch-dependent placement.
* Continuous 12 ms smoothing of expression and modulation changes.
* Filtered noise attacks and resonant synthesized percussion bodies.
* Reference (v0.5.0) renderer remains available for A/B regression;
  advanced is the default WAV export.

Existing 48 kHz stereo PCM16, exact duration, 64-second maximum, work cap,
cancellation, headroom and independent PCM verification remain. No DSP or
inference is run in the DAW audio callback. The actual GGUF benchmark runs
both renderers, requires different PCM at the same duration, and records
NEURAL_ADVANCED_SYNTHESIS_PASS with measured RMS/peak.

This is still a procedural synthesizer conditioned by a real neural
composition, not a trained neural waveform decoder, a multisample library
or a validated acoustic simulation. Physical listening, DAW qualification
and sonic realism are pending.
