#pragma once
#include "nexus/MultimodalAdaptive.h"
namespace nexus {
enum class DecisionDomain { pulse, key, structure, acoustics, symbolic };
enum class DecisionAction { obtainEvidence, checkConflict, auditionAlternatives,
    verifyCandidate, inspectSingleSource, inspectSeparately, reviewMeasurements, reviewSymbolic };
enum class DecisionGate { blocked, review, advisory };
struct DecisionStep {
    DecisionDomain domain;
    DecisionAction action;
    DecisionGate gate; // prerequisite, verification or advisory action; not probability.
};
struct DecisionPlan {
    std::vector<DecisionStep> steps; // ordered, max 3, no commands
};
DecisionPlan decideMultimodal(std::string_view agent,const MusicalContext*,const AudioUnderstanding*);
std::string decisionSummary(const DecisionPlan&,bool french=true);
struct DecisionPrompt {
    std::string base;
    AdaptivePrompt adaptive;
    bool decisionApplied=false;
};
DecisionPrompt prepareDecisionPrompt(std::string_view base,const DecisionPlan&,AdaptivePlan,ResponseStyle,PersonalProfile,const MultimodalMemory&,bool french=true);
struct DecisionReply {
    AdaptiveReply adaptive;
    bool decisionApplied=false;
};
DecisionReply executeDecisionPrompt(InferenceBackend&,std::string_view agent,const DecisionPrompt&);
}
