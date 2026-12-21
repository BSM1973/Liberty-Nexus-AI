# v0.3.9 — Musical Intelligence Engine Final Lock

Final software consolidation of the existing symbolic MIDI analytics and local GGUF integration, not physical or human musical qualification.

- MAIN must pass Nexus CI and Real Neural Benchmark on the preceding revision before integration. No new dependency revisions or audio callback changes.
- Arrangement retains up to 256 four-quarter windows and now budgets 131,072 overlapping note/window cells (including carried notes), selecting a deterministic complete prefix rather than storing partial windows. The global track/lane and simultaneous activity observations still cover the entire input. Window truncation is disclosed.
- MIDI import remains capped at 2 MiB and adds a 256-track and 65,536-event traversal cap after JUCE parsing. Existing note, expression, tempo and meter limits remain. A failed import explicitly reports whether the previous MIDI context is retained.
- Excerpt end tick now includes drums, even when no pitched notes exist.
- Reasoning now flags omitted melodic phrase and motif instances as partial evidence.
- The full human-readable summary remains available. When instruction + guidance + detailed summary exceeds a soft 4,600-byte threshold, the model prompt instead supplies a compact, labeled cross-domain summary, retaining the entire instruction and one prioritized reasoning finding. This is a byte policy, not a tokenizer guarantee. Existing 8,192-byte and actual 1,536-token GGUF limits stay fail-closed; long requests can still be rejected. No silent UTF-8 clipping or auto-editing.
- The lock suite exercises dense sustained inputs, deterministic prefix coverage, all domains, invalid event limits, permutation, percussion duration and compact prompt routing. Real-model smoke includes a compact prompt generation; it is not a judgment of musical correctness.

The four style candidates and cross-domain advice remain heuristic. Independent MIDI corpus evaluation, actual DAW/plugin physical use, and listening qualification remain pending. A green build does not prove these properties.
