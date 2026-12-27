#include "nexus/MultimodalAdaptive.h"
#include <stdexcept>
namespace nexus {
namespace {
bool disputed(FusionState s){return s==FusionState::ambiguous||s==FusionState::divergent;}
std::string_view guidance(AdaptiveMode mode){
    switch(mode){
    case AdaptiveMode::textOnly:return "No media evidence: give conditional advice, never measured claims.";
    case AdaptiveMode::singleSource:return "Use only the supplied source; do not infer properties of the absent source.";
    case AdaptiveMode::crossCheck:return "Candidate agreement is tentative; verify both sources independently.";
    case AdaptiveMode::partial:return "Evidence incomplete: distinguish known and unknown; request relevant missing evidence.";
    case AdaptiveMode::conflict:return "Preserve competing candidates; prioritize independent verification over correction.";
    case AdaptiveMode::inactiveAudio:return "Insufficient active WAV: abstain on acoustic interpretation; keep MIDI separate.";
    }
    throw std::invalid_argument("Invalid adaptive mode");
}
}
AdaptivePlan adaptMultimodal(const MusicalContext* midi,const AudioUnderstanding* audio){
    const auto evidence=inspectMultimodal(midi,audio);
    if(!midi&&!audio)return {AdaptiveMode::textOnly};
    if(audio&&!evidence.comparison->usableAudio)return {AdaptiveMode::inactiveAudio};
    const auto f=fuseMultimodalContext(midi,audio);
    if(disputed(f.tempo)||disputed(f.tonality))return {AdaptiveMode::conflict};
    if(midi&&audio){
        if(f.tempo==FusionState::compatible&&f.tonality==FusionState::compatible)return {AdaptiveMode::crossCheck};
        return {AdaptiveMode::partial};
    }
    if(f.tempo==FusionState::noEvidence||f.tonality==FusionState::noEvidence)return {AdaptiveMode::partial};
    return {AdaptiveMode::singleSource};
}
std::string adaptiveSummary(AdaptivePlan p,bool fr){
    std::string s=fr?"Adaptation : ":"Adaptation: ";
    switch(p.mode){
    case AdaptiveMode::textOnly:s+=fr?"conseils conditionnels (texte seul)":"conditional advice (text only)";break;
    case AdaptiveMode::singleSource:s+=fr?"source unique, pas de déduction sur la source absente":"single source, no inference about the absent source";break;
    case AdaptiveMode::crossCheck:s+=fr?"concordance candidate, à vérifier":"candidate agreement, verify independently";break;
    case AdaptiveMode::partial:s+=fr?"données partielles, éléments manquants à vérifier":"partial evidence, identify missing evidence";break;
    case AdaptiveMode::conflict:s+=fr?"candidats en conflit, vérification indépendante":"conflicting candidates, independent verification";break;
    case AdaptiveMode::inactiveAudio:s+=fr?"activité WAV insuffisante, abstention acoustique":"insufficient active WAV, abstain on acoustic interpretation";break;
    default:throw std::invalid_argument("Invalid adaptive mode");
    }
    if(!p.allowHistory())s+=fr?" ; historique écarté.":"; history excluded.";
    return s;
}
AdaptivePrompt prepareAdaptivePrompt(std::string_view base,AdaptivePlan plan,ResponseStyle style,PersonalProfile profile,const MultimodalMemory& memory,bool fr){
    AdaptivePrompt p;p.base=base;p.plan=plan;
    const auto suffix="\n[Adaptive evidence policy: "+std::string(guidance(plan.mode))+"]";
    auto guided=p.base;
    if(guided.size()+suffix.size()<=6000){guided+=suffix;p.guidanceApplied=true;}
    MultimodalMemory empty;
    p.historySuppressed=!plan.allowHistory()&&memory.size()>0;
    p.personalized=preparePersonalizationPrompt(guided,style,profile,plan.allowHistory()?memory:empty,fr);
    return p;
}
AdaptiveReply executeAdaptivePrompt(InferenceBackend& backend,std::string_view agent,const AdaptivePrompt& p){
    try{
        auto r=executePersonalizationPrompt(backend,agent,p.personalized);
        return {std::move(r.text),r.recalled,r.historyOmitted||p.historySuppressed,r.styleApplied,r.profileApplied,p.guidanceApplied};
    }catch(const PromptBudgetExceeded&){
        if(!p.guidanceApplied)throw;
        // The original already distinguishes observations and suggestions. Final
        // fallback preserves it unaltered and never restores suppressed history.
        const bool omitted=p.historySuppressed||p.personalized.remembered.recalled>0||p.personalized.remembered.omitted;
        return {backend.execute(p.base,agent),0,omitted,false,false,false};
    }
}
}
