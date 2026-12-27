#include "nexus/MultimodalPersonalization.h"
#include <stdexcept>
namespace nexus {
namespace {
constexpr std::string_view signature="NEXUS-PROFILE-1\n";
bool valid(PersonalProfile p) noexcept {return unsigned(p.focus)<=3&&unsigned(p.level)<=3;}
std::string_view focusGuidance(WorkflowFocus f){
    switch(f){
    case WorkflowFocus::creative:return "Prioritize creative options and reversible experiments.";
    case WorkflowFocus::production:return "Prioritize practical DAW production and verification.";
    case WorkflowFocus::teaching:return "Prioritize explanations suitable for teaching and exercises.";
    default:return {};
    }
}
std::string_view levelGuidance(ExperienceLevel l){
    switch(l){
    case ExperienceLevel::beginner:return "Explain unfamiliar terms without assuming prior knowledge.";
    case ExperienceLevel::intermediate:return "Assume basic music and DAW knowledge.";
    case ExperienceLevel::advanced:return "Assume advanced music and DAW knowledge, without omitting uncertainty.";
    default:return {};
    }
}
}
std::string_view workflowFocusName(WorkflowFocus f,bool fr){
    switch(f){
    case WorkflowFocus::creative:return fr?"Création":"Creative";
    case WorkflowFocus::production:return fr?"Production":"Production";
    case WorkflowFocus::teaching:return fr?"Formation":"Teaching";
    default:return fr?"Approche neutre":"Neutral focus";
    }
}
std::string_view experienceLevelName(ExperienceLevel l,bool fr){
    switch(l){
    case ExperienceLevel::beginner:return fr?"Débutant":"Beginner";
    case ExperienceLevel::intermediate:return fr?"Intermédiaire":"Intermediate";
    case ExperienceLevel::advanced:return fr?"Avancé":"Advanced";
    default:return fr?"Niveau neutre":"Neutral level";
    }
}
std::string serializePersonalProfile(PersonalProfile p){
    if(!valid(p))throw std::invalid_argument("Invalid personalization profile");
    return std::string(signature)+char('0'+unsigned(p.focus))+"\n"+char('0'+unsigned(p.level))+"\n";
}
std::optional<PersonalProfile> parsePersonalProfile(std::string_view s) noexcept{
    if(s.size()!=signature.size()+4||!s.starts_with(signature))return {};
    s.remove_prefix(signature.size());
    if(s[0]<'0'||s[0]>'3'||s[1]!='\n'||s[2]<'0'||s[2]>'3'||s[3]!='\n')return {};
    return PersonalProfile{static_cast<WorkflowFocus>(s[0]-'0'),static_cast<ExperienceLevel>(s[2]-'0')};
}
PersonalizationPrompt preparePersonalizationPrompt(std::string_view base,ResponseStyle style,PersonalProfile profile,const MultimodalMemory& memory,bool fr){
    if(!valid(profile))throw std::invalid_argument("Invalid personalization profile");
    PersonalizationPrompt p;
    p.learning=prepareLearningPrompt(base,style,memory,fr);
    p.personalized=p.learning.styled;
    p.profileRequested=profile.active();
    if(profile.active()){
        std::string suffix="\n[Explicit user preferences; advice only. Current request, measurements and safety constraints take precedence. ";
        suffix+=focusGuidance(profile.focus);suffix+=" ";suffix+=levelGuidance(profile.level);suffix+="]";
        if(p.personalized.size()+suffix.size()<=6000){
            p.personalized+=suffix;p.profileApplied=true;
        }
    }
    p.remembered=memory.augment(p.personalized,fr);
    return p;
}
PersonalizationReply executePersonalizationPrompt(InferenceBackend& backend,std::string_view agent,const PersonalizationPrompt& p){
    if(!p.profileApplied){
        auto r=executeLearningPrompt(backend,agent,p.learning);
        return {std::move(r.text),r.recalled,r.historyOmitted,r.styleApplied,false};
    }
    try{
        auto r=executeMemoryPrompt(backend,p.personalized,agent,p.remembered);
        return {std::move(r.text),r.recalled,r.omitted,p.learning.styleApplied,true};
    }catch(const PromptBudgetExceeded&){
        // History was already tried/removed. Never re-add it when falling back.
        const bool omitted=p.remembered.recalled>0||p.remembered.omitted;
        try{return {backend.execute(p.learning.styled,agent),0,omitted,p.learning.styleApplied,false};}
        catch(const PromptBudgetExceeded&){
            if(p.learning.styled==p.learning.base)throw;
            return {backend.execute(p.learning.base,agent),0,omitted,false,false};
        }
    }
}
}
