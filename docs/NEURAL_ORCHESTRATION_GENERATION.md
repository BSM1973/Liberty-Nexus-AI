# v0.4.5 — Advanced Neural Orchestration Generation Engine

NEXUS6 retains the four neural source bars and explicitly generated sixteen-bar form, then requires ORCH, one six-digit palette line and four two-digit section codes. Each digit chooses one of four instruments for its role; the fixed zero-based GM program tables are:

- Chords: 0/4/24/48 (piano, electric piano, nylon guitar, strings)
- Bass: 32/33/34/35 (acoustic, finger, pick, fretless)
- Lead: 0/40/71/73 (piano, violin, clarinet, flute)
- Strings: 40/41/42/48 (violin, viola, cello, ensemble)
- Winds: 68/70/71/73 (oboe, bassoon, clarinet, flute)
- Brass: 56/57/60/61 (trumpet, trombone, horn, ensemble)

Each section code is a mask 0–7 (1 strings, 2 winds, 4 brass) and register 0/1/2 (low/mid/high). At least one section must activate an orchestral layer. The model chooses the palette, orchestral layers and register, independently of the underlying four-part layer mask. The renderer derives string sustains from the source chords, wind doublings from the source melody and brass accents from source chords (duration capped at 240 ticks). Extra layers have deterministic velocity offsets -12/-8/-4 after section energy and octave shifts -12/0/+12, followed by octave folding to conservative role-specific register bands. The primary three pitched parts also use the selected GM programs and fold into their respective bands. This preserves pitch classes; it may change inversion or absolute register.

The exported type-1 MIDI file has seven named parts on channels 1,2,3,10,4,5,6, plus the conductor track with section markers. Empty inactive tracks are retained. The encoder validates the allowed program, channel, register and note pairing for each track. Maximum 2,016 notes over 16 bars. Older NEXUS1–5 plans continue to use their original four-part rendering and five-track SMF layout. The grammar-constrained token cap is 512 (maximum input 1,536, context 2,048); ordinary text inference is unchanged.

This is symbolic orchestration, not a trained orchestral audio synthesizer: additional lines are derived from existing phrases and chords, not free independent counterpoint. GM programs depend on the receiving instrument; ranges are representative constraints, not proof of playability for real solo instruments, and polyphonic patches may be needed. No claim of realistic audio, mix balance, stylistic achievement, or physical DAW qualification.

Tests check all palette choices, masks and registers, exact note and program round-trip, channels, maximum-density export, invalid plans, and legacy compatibility. The real GGUF benchmark verifies the original source and arrangement checks, then every orchestrated event, selected patch and seven-part export against the emitted NEXUS6 plan. Both CPU jobs and separate Metal context/score jobs remain mandatory.
