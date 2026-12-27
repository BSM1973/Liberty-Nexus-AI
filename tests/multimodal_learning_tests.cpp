#include "nexus/MultimodalLearning.h"
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
struct Fake final : InferenceBackend {
    unsigned calls=0;bool rejectHistory=false,rejectStyle=false,fail=false;
    std::string last;
    bool available()const noexcept override{return true;}
    std::string execute(std::string_view prompt,std::string_view agent)override{
        ++calls;last=prompt;assert(agent=="mix");
        if(fail)throw std::runtime_error("cancelled");
        if((rejectHistory&&prompt.find("Unverified history")!=std::string_view::npos)||
           (rejectStyle&&prompt.find("Response format preference")!=std::string_view::npos))throw PromptBudgetExceeded("budget");
        return "response";
    }
};
}
int main(){
    using S=ResponseStyle;
    MultimodalLearning learning;
    LearningScope audio{1,false,true},both{1,true,true},other{2,false,true};
    assert(learning.choose(audio).style==S::balanced&&!learning.choose(audio).learned);
    assert(!learning.feedback(true));
    auto choice=learning.choose(audio,S::concise);assert(choice.style==S::concise&&!choice.learned);
    learning.completed(choice);assert(learning.canRate()&&learning.feedback(true)&&!learning.feedback(true));
    assert(learning.score(audio,S::concise)==1&&learning.choose(audio).style==S::concise&&learning.choose(audio).learned);
    assert(learning.choose(both).style==S::balanced&&learning.choose(other).style==S::balanced);
    learning.completed(learning.choose(audio,S::technical));assert(learning.feedback(true));
    assert(learning.choose(audio).style==S::balanced&&!learning.choose(audio).learned); // tie
    learning.completed(learning.choose(audio,S::technical));assert(learning.feedback(true));
    assert(learning.choose(audio).style==S::technical);
    learning.completed(learning.choose(audio));assert(learning.feedback(false));
    assert(learning.choose(audio).style==S::balanced);
    for(unsigned i=0;i<20;++i){learning.completed(learning.choose(audio,S::stepByStep));assert(learning.feedback(true));}
    assert(learning.score(audio,S::stepByStep)==8&&learning.choose(audio).style==S::stepByStep);
    for(unsigned i=0;i<30;++i){learning.completed(learning.choose(audio,S::stepByStep));assert(learning.feedback(false));}
    assert(learning.score(audio,S::stepByStep)==-8);
    learning.completed(choice);learning.invalidateFeedback();assert(!learning.feedback(true));
    learning.clear();assert(learning.score(audio,S::concise)==0&&learning.choose(audio).style==S::balanced);
    bool rejected=false;try{learning.choose({18,false,false});}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    MultimodalMemory memory;memory.remember("previous goal","previous answer");
    auto p=prepareLearningPrompt("Current request",S::technical,memory,false);
    assert(p.styleApplied&&p.remembered.recalled==1&&p.styled.starts_with("Current request"));
    assert(p.styled.find("technical detail")!=std::string::npos);
    assert(p.styled.find("current request, measurements and safety constraints take precedence")!=std::string::npos);
    auto longPrompt=prepareLearningPrompt(std::string(5999,'x'),S::technical,memory,false);
    assert(!longPrompt.styleApplied&&longPrompt.styled==longPrompt.base&&longPrompt.remembered.recalled==0);
    Fake backend;
    auto r=executeLearningPrompt(backend,"mix",p);
    assert(r.styleApplied&&r.recalled==1&&backend.calls==1);
    backend.rejectHistory=true;
    r=executeLearningPrompt(backend,"mix",p);
    assert(r.styleApplied&&r.recalled==0&&r.historyOmitted&&backend.calls==3);
    backend.rejectStyle=true;
    r=executeLearningPrompt(backend,"mix",p);
    assert(!r.styleApplied&&r.recalled==0&&r.historyOmitted&&backend.calls==6&&backend.last=="Current request");
    backend.fail=true;
    bool failed=false;try{executeLearningPrompt(backend,"mix",p);}catch(const std::runtime_error&){failed=true;}
    assert(failed&&backend.calls==7);
}
