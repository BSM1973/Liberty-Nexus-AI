#include "nexus/MultimodalDecision.h"
#include "nexus/AgentRegistry.h"
#include <algorithm>
#include <stdexcept>
namespace nexus {
namespace {
using D=DecisionDomain;using A=DecisionAction;using G=DecisionGate;
std::array<D,3> priorities(std::string_view agent){
    if(agent=="nexus")return {D::pulse,D::key,D::structure};
    const auto descriptor=AgentRegistry::find(agent);
    if(!descriptor)throw std::invalid_argument("Unknown decision agent");
    switch(descriptor->domain){
    case Domain::composition:case Domain::orchestra:case Domain::creative:return {D::key,D::structure,D::pulse};
    case Domain::arrangement:return {D::structure,D::pulse,D::key};
    case Domain::mixing:case Domain::mastering:case Domain::sound:case Domain::spectral:return {D::acoustics,D::structure,D::pulse};
    case Domain::vocal:return {D::acoustics,D::key,D::pulse};
    case Domain::rhythm:return {D::pulse,D::symbolic,D::structure};
    case Domain::bass:case Domain::guitar:return {D::key,D::pulse,D::symbolic};
    case Domain::midi:return {D::symbolic,D::pulse,D::key};
    case Domain::production:case Domain::reference:return {D::acoustics,D::pulse,D::key};
    case Domain::education:return {D::structure,D::key,D::pulse};
    }
    throw std::invalid_argument("Unknown decision domain");
}
DecisionStep candidate(D d,FusionState s){
    switch(s){
    case FusionState::noEvidence:return {d,A::obtainEvidence,G::blocked};
    case FusionState::divergent:return {d,A::checkConflict,G::blocked};
    case FusionState::ambiguous:return {d,A::auditionAlternatives,G::review};
    case FusionState::compatible:return {d,A::verifyCandidate,G::review};
    case FusionState::audioOnly:case FusionState::midiOnly:return {d,A::inspectSingleSource,G::review};
    }
    throw std::invalid_argument("Unknown evidence state");
}
unsigned severity(DecisionStep s){
    switch(s.action){
    case A::checkConflict:return 0;
    case A::obtainEvidence:return 1;
    case A::auditionAlternatives:return 2;
    case A::verifyCandidate:case A::inspectSingleSource:return 3;
    default:return 4;
    }
}
std::string_view domainName(D d,bool fr){
    switch(d){
    case D::pulse:return fr?"Pulsation":"Pulse";
    case D::key:return fr?"Tonalité":"Key";
    case D::structure:return fr?"Structure":"Structure";
    case D::acoustics:return fr?"Acoustique":"Acoustics";
    case D::symbolic:return fr?"MIDI symbolique":"Symbolic MIDI";
    }
    throw std::invalid_argument("Invalid decision domain");
}
std::string_view actionName(A a,bool fr){
    switch(a){
    case A::obtainEvidence:return fr?"obtenir les éléments manquants si pertinents":"obtain missing evidence if relevant";
    case A::checkConflict:return fr?"vérifier les sources indépendamment":"check sources independently";
    case A::auditionAlternatives:return fr?"écouter les alternatives sans trancher":"audition alternatives without deciding";
    case A::verifyCandidate:return fr?"vérifier la concordance candidate à l’écoute":"verify candidate agreement by listening";
    case A::inspectSingleSource:return fr?"examiner la source disponible uniquement":"inspect available source only";
    case A::inspectSeparately:return fr?"examiner les structures indépendamment, sans alignement":"inspect structure independently, without alignment";
    case A::reviewMeasurements:return fr?"examiner les mesures WAV avant tout réglage":"review WAV measurements before adjustments";
    case A::reviewSymbolic:return fr?"examiner les événements MIDI sans déduire le son":"review MIDI events without inferring sound";
    }
    throw std::invalid_argument("Invalid decision action");
}
std::string_view gateName(G g,bool fr){
    switch(g){
    case G::blocked:return fr?"prérequis":"prerequisite";
    case G::review:return fr?"vérification":"verification";
    case G::advisory:return fr?"conseil":"advice";
    }
    throw std::invalid_argument("Invalid decision gate");
}
}
DecisionPlan decideMultimodal(std::string_view agent,const MusicalContext* midi,const AudioUnderstanding* audio){
    const auto order=priorities(agent);
    const auto evidence=inspectMultimodal(midi,audio);
    const auto fusion=fuseMultimodalContext(midi,audio);
    const bool activeAudio=evidence.comparison&&evidence.comparison->usableAudio;
    DecisionPlan plan;
    for(auto domain:order){
        switch(domain){
        case D::pulse:plan.steps.push_back(candidate(domain,fusion.tempo));break;
        case D::key:plan.steps.push_back(candidate(domain,fusion.tonality));break;
        case D::structure:
            plan.steps.push_back((midi||activeAudio)?DecisionStep{domain,A::inspectSeparately,G::advisory}:DecisionStep{domain,A::obtainEvidence,G::blocked});break;
        case D::acoustics:
            plan.steps.push_back(activeAudio?DecisionStep{domain,A::reviewMeasurements,G::advisory}:DecisionStep{domain,A::obtainEvidence,G::blocked});break;
        case D::symbolic:
            plan.steps.push_back(midi?DecisionStep{domain,A::reviewSymbolic,G::advisory}:DecisionStep{domain,A::obtainEvidence,G::blocked});break;
        }
    }
    std::stable_sort(plan.steps.begin(),plan.steps.end(),[](auto a,auto b){return severity(a)<severity(b);});
    return plan;
}
std::string decisionSummary(const DecisionPlan& plan,bool fr){
    if(plan.steps.size()>3)throw std::invalid_argument("Decision plan too large");
    std::string s=fr?"Décisions proposées (validation humaine, selon pertinence)":"Proposed decisions (human review, as relevant)";
    for(const auto& step:plan.steps){
        s+="\n";s+=domainName(step.domain,fr);s+=" [";s+=gateName(step.gate,fr);s+="] : ";s+=actionName(step.action,fr);
    }
    return s;
}
DecisionPrompt prepareDecisionPrompt(std::string_view base,const DecisionPlan& plan,AdaptivePlan adaptive,ResponseStyle style,PersonalProfile profile,const MultimodalMemory& memory,bool fr){
    DecisionPrompt p;p.base=base;
    auto guided=p.base;
    const auto suffix="\n[Decision guidance: "+decisionSummary(plan,false)+". Current request and measured evidence take precedence. No automatic edits.]";
    // Never crowd out the prior adaptive evidence instruction to add a decision plan.
    p.adaptive=prepareAdaptivePrompt(guided,adaptive,style,profile,memory,fr);
    if(!plan.steps.empty()&&guided.size()+suffix.size()<=6000){
        guided+=suffix;
        auto candidate=prepareAdaptivePrompt(guided,adaptive,style,profile,memory,fr);
        if(!p.adaptive.guidanceApplied||candidate.guidanceApplied){
            p.adaptive=std::move(candidate);p.decisionApplied=true;
        }
    }
    return p;
}
DecisionReply executeDecisionPrompt(InferenceBackend& backend,std::string_view agent,const DecisionPrompt& p){
    try{return {executeAdaptivePrompt(backend,agent,p.adaptive),p.decisionApplied};}
    catch(const PromptBudgetExceeded&){
        if(!p.decisionApplied)throw;
        // Final fallback is the unchanged evidence prompt, with no restored history.
        const auto& personalization=p.adaptive.personalized;
        const bool omitted=p.adaptive.historySuppressed||personalization.remembered.recalled>0||personalization.remembered.omitted;
        return {{backend.execute(p.base,agent),0,omitted,false,false,false},false};
    }
}
}
