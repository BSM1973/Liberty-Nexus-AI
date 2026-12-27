#pragma once
#include "nexus/AudioUnderstanding.h"
#include "nexus/MusicalIntelligence.h"
namespace nexus {
// Evidence fusion only: no note transcription, raw audio embedding or source identity.
struct MultimodalEvidence {
    bool midiPresent=false,audioPresent=false;
    std::optional<AudioContextReference> midiReference;
    std::optional<AudioContextDetail> comparison;
};
// Independent candidates are not calibrated probabilities or proof of alignment.
enum class FusionState { noEvidence, audioOnly, midiOnly, compatible, ambiguous, divergent };
enum class FusionRelation { notCompared, direct, halfOrDouble, relativeKey, parallelKey, different };
struct FusionPulse {
    double bpm=0;
    bool advanced=false,legacy=false;
    FusionRelation relation=FusionRelation::notCompared;
};
struct ContextFusion {
    FusionState tempo=FusionState::noEvidence,tonality=FusionState::noEvidence;
    std::optional<double> midiBpm;
    std::vector<FusionPulse> audioPulses;
    std::optional<AudioTonalCandidate> audioKey,midiKey;
    FusionRelation keyRelation=FusionRelation::notCompared;
    // Different domains: acoustic groups and symbolic repeat windows are not aligned.
    std::optional<unsigned> recurringAudioGroups;
    std::optional<std::size_t> repeatedMidiWindows;
};
ContextFusion fuseMultimodalContext(const MusicalContext* midi,const AudioUnderstanding* audio);
std::string contextFusionSummary(const ContextFusion&,bool french=true);
// A bounded advisory plan, derived from evidence, never a DAW command.
enum class MultimodalReasoningDomain { pulse, key, structure };
enum class MultimodalReasoningAction { obtainEvidence, useAudioCandidate, useMidiCandidate,
    retainTentative, auditionAlternatives, inspectDifference, inspectSeparately };
struct MultimodalReasoningStep {
    MultimodalReasoningDomain domain;
    MultimodalReasoningAction action;
    FusionState evidence;
    unsigned priority=0; // ordering only, not confidence
};
struct MultimodalReasoning {
    std::vector<MultimodalReasoningStep> steps;
};
MultimodalReasoning reasonMultimodal(const ContextFusion&);
std::string multimodalReasoningSummary(const MultimodalReasoning&,bool french=true);
MultimodalEvidence inspectMultimodal(const MusicalContext* midi,const AudioUnderstanding* audio);
std::string multimodalSummary(const MusicalContext* midi,const AudioUnderstanding* audio,bool french=true);
std::string multimodalPrompt(std::string_view request,std::string_view agent,
                             const MusicalContext* midi,const AudioUnderstanding* audio,bool french=true);
}
