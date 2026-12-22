# v0.4.8 — Advanced Neural Musical Reasoning Generation Engine

NEXUS9 extends NEXUS8 with GOALS before the source composition and ALT after expression. The model selects four goal digits (one per four-bar section), then generates the original source material, primary arrangement and four alternative source-bar sequences. Each ALT sequence has exactly four source references 1–4. The model makes explicit musical decisions; the evaluator does not request or expose private chain-of-thought.

The bounded deterministic review compares two candidates per section, using the existing four source motifs and unchanged layer masks, energy, orchestration, expression and style. It selects the alternate only if its integer heuristic score is strictly larger; ties preserve the primary. Review proceeds left to right with the last selected source motif informing the next transition. The final MIDI is generated from the selected form. The source notes, instruments, section roles and layer masks are not rewritten; the selected sequence may repeat/reorder them, changing the resulting notes and controller activity.

The six goals are:
- Cohesion (0): sum of shared pitch classes between each preceding final chord and subsequent opening chord (three points per common pitch class), minus shortest circular root distance.
- Build (1): 3 × (final minus first bar note density) + third minus second density - total absolute density variation.
- Contrast (2): four points per distinct source, plus total absolute density variation and six points if the opening source differs from the previously selected section's final source.
- Tonic resolution (3): 20 for final root matching its stated tonic, six extra for a supported tonic major/minor quality, four for a preceding dominant root in the final source bar, plus one quarter of continuity score. A heuristic tonal closure candidate, not confirmed functional harmony.
- Motif repetition (4): ten points for each repeated source beyond the distinct source count, plus four each for matching first/third and second/fourth sources.
- Release (5): reverse of build's directional density term, still penalizing total absolute variation.

Density counts actual source notes on the selected parts, including independently enabled orchestral doublings. Harmonic transition and cadence scores inspect latent source chord plans even when harmonic tracks are muted. Scores compare the two alternatives for the same goal only: they are not probabilities, learned preferences, aesthetic verdicts, or a global optimization of all 16 bars. Identical alternatives are permitted and tie. The result panel displays both scores, chosen candidate and selected source sequence; arrangement statistics reflect that selected form.

The existing 16-bar 4/4 form, seven parts, 2,016-note and 768-controller ceilings and backward compatibility NEXUS1–8 remain. To accommodate the longer grammar, the generation output cap is 640 tokens and the generation input cap is 1,408 in the existing 2,048-token context; ordinary analysis limits are unchanged. No model or dependency update.

Regression tests cover candidate selection, ties, objective modes, direction-sensitive density, tonic closure, exact selected MIDI equivalence, malformed goals/alternatives and legacy plans. The real GGUF benchmark validates all earlier stages on the original NEXUS8 candidate and checks the actual NEXUS9 review and final MIDI against the selected candidate. Physical qualification and musical quality remain pending.
