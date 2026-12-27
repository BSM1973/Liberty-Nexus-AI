#include "nexus/MultimodalLearning.h"
#include <algorithm>
#include <stdexcept>
namespace nexus {
namespace {
std::size_t scopeIndex(LearningScope s){
    if(s.agent<1||s.agent>17)throw std::invalid_argument("Invalid learning agent");
    return (s.agent-1)*4+unsigned(s.midi)+2*unsigned(s.audio);
}
unsigned styleIndex(ResponseStyle s){
    const auto i=static_cast<unsigned>(s);
    if(i>3)throw std::invalid_argument("Invalid response style");
    return i;
}
std::string_view guidance(ResponseStyle s){
    switch(s){
    case ResponseStyle::concise:return "Prefer concise advice, retaining critical caveats.";
    case ResponseStyle::stepByStep:return "Prefer an ordered, practical step-by-step explanation.";
    case ResponseStyle::technical:return "Prefer technical detail and explain uncertainty.";
    default:return {};
    }
}
}
LearningChoice MultimodalLearning::choose(LearningScope scope,std::optional<ResponseStyle> explicitStyle) const{
    const auto& scores=scores_[scopeIndex(scope)];
    if(explicitStyle){styleIndex(*explicitStyle);return {scope,*explicitStyle,false};}
    // Ties between positive styles abstain rather than invent a preference.
    const auto best=std::max_element(scores.begin(),scores.end());
    if(*best<=0||std::count(scores.begin(),scores.end(),*best)>1)return {scope,ResponseStyle::balanced,false};
    return {scope,static_cast<ResponseStyle>(best-scores.begin()),true};
}
void MultimodalLearning::completed(LearningChoice c){
    scopeIndex(c.scope);styleIndex(c.style);eligible_=c;
}
bool MultimodalLearning::feedback(bool useful){
    if(!eligible_)return false;
    const auto c=*eligible_;eligible_.reset();
    auto& score=scores_[scopeIndex(c.scope)][styleIndex(c.style)];
    score=std::clamp(score+(useful?1:-1),-8,8);
    return true;
}
int MultimodalLearning::score(LearningScope s,ResponseStyle style) const{return scores_[scopeIndex(s)][styleIndex(style)];}
void MultimodalLearning::clear() noexcept{scores_={};eligible_.reset();}
std::string_view responseStyleName(ResponseStyle s,bool fr){
    switch(s){
    case ResponseStyle::concise:return fr?"Synthétique":"Concise";
    case ResponseStyle::stepByStep:return fr?"Pas à pas":"Step by step";
    case ResponseStyle::technical:return fr?"Technique":"Technical";
    default:return fr?"Équilibré":"Balanced";
    }
}
LearningPrompt prepareLearningPrompt(std::string_view base,ResponseStyle style,const MultimodalMemory& memory,bool fr){
    styleIndex(style);LearningPrompt p;p.base=base;p.styled=base;
    if(style==ResponseStyle::balanced)p.styleApplied=true;
    else{
        const std::string suffix="\n[Response format preference only; current request, measurements and safety constraints take precedence. "+std::string(guidance(style))+"]";
        if(p.base.size()+suffix.size()<=6000){p.styled+=suffix;p.styleApplied=true;}
    }
    p.remembered=memory.augment(p.styled,fr);
    return p;
}
LearningReply executeLearningPrompt(InferenceBackend& backend,std::string_view agent,const LearningPrompt& p){
    try{
        auto reply=executeMemoryPrompt(backend,p.styled,agent,p.remembered);
        return {std::move(reply.text),reply.recalled,reply.omitted,p.styleApplied};
    }catch(const PromptBudgetExceeded&){
        if(p.styled==p.base)throw;
        // Only a pre-generation budget rejection can fall back to the original.
        return {backend.execute(p.base,agent),0,p.remembered.recalled>0||p.remembered.omitted,false};
    }
}
}
