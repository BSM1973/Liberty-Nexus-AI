# v0.7.1 — Advanced neural multimodal context fusion engine

A deterministic fusion layer exposes evidence per domain rather than
collapsing independent WAV and MIDI observations into a global confidence.
It keeps the existing audio integrity and context gates. All advanced audio
pulse candidates and the legacy candidate with regularity >= 0.8 are retained
(up to four); exact numerical duplicates within 1e-6 BPM share provenance.
Grid and legacy are two methods applied to the same audio, not independent
votes. MIDI tempo is considered only when explicitly constant and documented
throughout its active excerpt.

Each audio candidate is compared to the MIDI tempo within 5% relative
tolerance, testing direct, half/double, or different. Only all-direct
candidates are called compatible; any half/double or mixture of direct
and different candidates remains ambiguous, and all-different is divergent.
Missing evidence is audio-only, MIDI-only or unavailable. Candidate keys
use identical tonic/mode, relative major/minor, parallel major/minor, or
different. Relative/parallel hypotheses are ambiguous, not confirmation.
The previous best-match summary remains for historical compatibility;
the advanced summary explicitly preserves alternatives and takes precedence
for interpretation. No weights, calibrated confidence or majority vote.

Acoustic recurrence groups and MIDI symbolic repeat windows are reported
independently, without comparing their counts or inferring a song form.
No inferred synchronization, common source identity or note sequence.
No raw file data are sent to the model. The same compact fusion summary
is displayed in deterministic WAV analysis and in subsequent Run requests
even if model interpretation fails. The GGUF output remains unverified.
Text-only/MIDI-only requests and explicit generation retain prior contracts.

Unit tests exercise all availability states, duplicate provenance, alternate
pulse hypotheses, low regularity, relative/parallel keys in both directions,
silence and missing tempo. The real GGUF benchmark must include the new
NEURAL_MULTIMODAL_CONTEXT_FUSION_PASS marker. No new dependency or model;
semantic accuracy, representative corpus and physical platform qualification
remain pending.
