#include "nexus/MultimodalPersonalization.h"
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
struct Fake final:InferenceBackend{
    bool rejectHistory=false,rejectProfile=false,rejectStyle=false,fail=false;
    unsigned calls=0;std::string last;
    bool available()const noexcept override{return true;}
    std::string execute(std::string_view p,std::string_view) override{
        ++calls;last=p;
        if(fail)throw std::runtime_error("cancelled");
        if((rejectHistory&&p.find("Unverified history")!=p.npos)||(rejectProfile&&p.find("Explicit user preferences")!=p.npos)||(rejectStyle&&p.find("Response format preference")!=p.npos))throw PromptBudgetExceeded("budget");
        return "response";
    }
};
}
int main(){
    using F=WorkflowFocus;using L=ExperienceLevel;using S=ResponseStyle;
    for(unsigned f=0;f<4;++f)for(unsigned l=0;l<4;++l){
        PersonalProfile p{static_cast<F>(f),static_cast<L>(l)};
        assert(parsePersonalProfile(serializePersonalProfile(p))==p);
    }
    assert(!parsePersonalProfile("NEXUS-PROFILE-2\n0\n0\n"));
    assert(!parsePersonalProfile("NEXUS-PROFILE-1\n4\n0\n"));
    assert(!parsePersonalProfile("NEXUS-PROFILE-1\n1\n2\nextra"));
    assert(!parsePersonalProfile("NEXUS-PROFILE-1\n1\n2"));
    assert(!parsePersonalProfile(std::string(10000,'x')));
    bool rejected=false;try{serializePersonalProfile({static_cast<F>(4),L::neutral});}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    MultimodalMemory memory;memory.remember("previous","answer");
    PersonalProfile profile{F::teaching,L::advanced};
    auto p=preparePersonalizationPrompt("current request",S::technical,profile,memory,false);
    assert(p.profileRequested&&p.profileApplied&&p.learning.styleApplied&&p.remembered.recalled==1);
    assert(p.personalized.starts_with("current request")&&p.personalized.find("teaching")!=p.personalized.npos&&p.personalized.find("advanced music")!=p.personalized.npos);
    auto neutral=preparePersonalizationPrompt("current request",S::technical,{},memory,false);
    assert(!neutral.profileRequested&&!neutral.profileApplied&&neutral.personalized==neutral.learning.styled);
    auto full=preparePersonalizationPrompt(std::string(5999,'x'),S::technical,profile,memory,false);
    assert(full.profileRequested&&!full.profileApplied&&!full.learning.styleApplied&&full.personalized.size()==5999);
    Fake b;
    auto r=executePersonalizationPrompt(b,"mix",p);assert(r.profileApplied&&r.styleApplied&&r.recalled==1&&b.calls==1);
    b.rejectHistory=true;r=executePersonalizationPrompt(b,"mix",p);assert(r.profileApplied&&r.styleApplied&&r.historyOmitted&&r.recalled==0&&b.calls==3);
    b.rejectProfile=true;r=executePersonalizationPrompt(b,"mix",p);assert(!r.profileApplied&&r.styleApplied&&r.historyOmitted&&b.calls==6);
    b.rejectStyle=true;r=executePersonalizationPrompt(b,"mix",p);assert(!r.profileApplied&&!r.styleApplied&&r.historyOmitted&&b.calls==10&&b.last=="current request");
    b.fail=true;bool failed=false;try{executePersonalizationPrompt(b,"mix",p);}catch(const std::runtime_error&){failed=true;}assert(failed&&b.calls==11);
}
