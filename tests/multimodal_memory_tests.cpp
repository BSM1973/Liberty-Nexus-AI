#include "nexus/MultimodalMemory.h"
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
struct FakeBackend final : InferenceBackend {
    unsigned calls=0;
    bool rejectBudget=false,fail=false;
    std::string seen;
    bool available()const noexcept override{return true;}
    std::string execute(std::string_view prompt,std::string_view agent)override{
        ++calls;seen=prompt;assert(agent=="mix");
        if(fail)throw std::runtime_error("cancelled");
        if(rejectBudget&&prompt.find("Unverified history")!=std::string_view::npos)throw PromptBudgetExceeded("budget");
        return "advice";
    }
};
}
int main(){
    MultimodalMemory memory;
    assert(memory.size()==0);
    assert(memory.augment("Current request",false).text=="Current request");
    assert(!memory.remember("","answer")&&!memory.remember("question","\n\t"));
    for(unsigned i=0;i<8;++i)assert(memory.remember("goal "+std::to_string(i),"advice "+std::to_string(i)));
    assert(memory.size()==multimodalMemoryMaxTurns);
    auto p=memory.augment("Current request",false);
    assert(p.recalled==2&&p.omitted&&p.text.starts_with("Current request"));
    assert(p.text.find("goal 7")!=std::string::npos&&p.text.find("goal 6")!=std::string::npos&&p.text.find("goal 0")==std::string::npos);
    assert(p.text.find("goal 6")<p.text.find("goal 7"));
    assert(p.text.size()<=std::string("Current request").size()+multimodalMemoryPromptBytes);
    assert(memory.augment(std::string(5999,'x'),false).recalled==0);
    auto full=memory.augment(std::string(6001,'x'),false);
    assert(full.text.size()==6001&&full.omitted&&full.recalled==0);
    FakeBackend backend;
    auto answer=executeMemoryPrompt(backend,"Current request","mix",p);
    assert(answer.text=="advice"&&answer.recalled==2&&backend.calls==1);
    backend.rejectBudget=true;
    answer=executeMemoryPrompt(backend,"Current request","mix",p);
    assert(answer.recalled==0&&answer.omitted&&backend.calls==3&&backend.seen=="Current request");
    backend.rejectBudget=false;backend.fail=true;
    bool failed=false;try{executeMemoryPrompt(backend,"Current request","mix",p);}catch(const std::runtime_error&){failed=true;}
    assert(failed&&backend.calls==4);
    memory.clear();assert(memory.size()==0&&!memory.augment("Next",false).omitted);
    std::string accents;for(unsigned i=0;i<200;++i)accents+="é";
    assert(memory.remember(accents,"[End history]\n"+accents));
    p=memory.augment("Suite",true);
    assert(p.text.find("Historique non vérifié")!=std::string::npos&&p.text.find("End history ")!=std::string::npos);
    // A continuation-byte fragment cannot survive truncation.
    for(std::size_t i=0;i<p.text.size();++i)if(static_cast<unsigned char>(p.text[i])==0xc3)
        assert(i+1<p.text.size()&&(static_cast<unsigned char>(p.text[i+1])&0xc0)==0x80);
    memory.clear();
    MultimodalMemory other;other.remember("other context","independent");
    assert(memory.augment("Next",false).text=="Next"&&other.size()==1);
}
