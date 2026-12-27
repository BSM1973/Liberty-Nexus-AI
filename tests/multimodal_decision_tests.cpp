#include "nexus/MultimodalDecision.h"
#include "nexus/AgentRegistry.h"
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
std::vector<std::uint8_t> clicks(bool active){
    constexpr unsigned rate=8000,frames=rate*6;
    std::vector<std::uint8_t> b;
    auto tag=[&](std::string_view t){b.insert(b.end(),t.begin(),t.end());};
    auto put=[&](unsigned v,unsigned n){while(n--){b.push_back(static_cast<std::uint8_t>(v));v>>=8;}};
    tag("RIFF");put(36+2*frames,4);tag("WAVEfmt ");put(16,4);put(1,2);put(1,2);put(rate,4);put(rate*2,4);put(2,2);put(16,2);tag("data");put(2*frames,4);
    for(unsigned i=0;i<frames;++i)put(active&&i%4000<80?16384:0,2);
    return b;
}
struct Fake final:InferenceBackend{
    bool rejectDecision=false,fail=false;unsigned calls=0;std::string last;
    bool available()const noexcept override{return true;}
    std::string execute(std::string_view p,std::string_view)override{
        ++calls;last=p;if(fail)throw std::runtime_error("cancelled");
        if(rejectDecision&&p.find("Decision guidance")!=p.npos)throw PromptBudgetExceeded("budget");
        return "response";
    }
};
}
int main(){
    using D=DecisionDomain;using A=DecisionAction;using G=DecisionGate;
    auto wav=understandWav(clicks(true));const auto silence=understandWav(clicks(false));
    const std::array<MusicalNote,1> notes{{{60,90,0,960}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    auto midi=analyzeMusic(notes,480,{}, {},tempos);
    midi.harmony.tonalEvidence=true;midi.harmony.rankedKeys={{0,false,.8}};
    wav.tonal.keyCandidate=AudioTonalCandidate{0,false,.8,.1};
    wav.rhythmic.pulses={{120,0,1,1,0}};wav.tempoBpm=120;wav.tempoConfidence=.9;
    auto text=decideMultimodal("mix",nullptr,nullptr);
    assert(text.steps.size()==3&&text.steps[0].domain==D::acoustics&&text.steps[0].gate==G::blocked);
    for(const auto& a:AgentRegistry::all()){
        const auto p=decideMultimodal(a.id,&midi,&wav);assert(p.steps.size()==3);
        assert(p.steps[0].domain!=p.steps[1].domain&&p.steps[0].domain!=p.steps[2].domain&&p.steps[1].domain!=p.steps[2].domain);
    }
    assert(decideMultimodal("nexus",&midi,&wav).steps.front().action==A::verifyCandidate);
    assert(decideMultimodal("composer",&midi,&wav).steps.front().domain==D::key);
    assert(decideMultimodal("mix",&midi,&silence).steps.front().domain==D::acoustics);
    assert(decideMultimodal("midi",nullptr,&wav).steps.front().domain==D::symbolic);
    wav.tonal.keyCandidate=AudioTonalCandidate{2,false,.8,.1};
    auto conflict=decideMultimodal("composer",&midi,&wav);
    assert(conflict.steps.front().domain==D::key&&conflict.steps.front().action==A::checkConflict&&conflict.steps.front().gate==G::blocked);
    wav.tonal.keyCandidate=AudioTonalCandidate{9,true,.8,.1};
    assert(decideMultimodal("composer",&midi,&wav).steps.front().action==A::auditionAlternatives);
    assert(decisionSummary(conflict,true).find("validation humaine")!=std::string::npos);
    bool invalid=false;try{decideMultimodal("unknown",&midi,&wav);}catch(const std::invalid_argument&){invalid=true;}assert(invalid);
    MultimodalMemory memory;memory.remember("previous","answer");
    auto adaptive=adaptMultimodal(&midi,&wav);
    auto p=prepareDecisionPrompt("current request",conflict,adaptive,ResponseStyle::balanced,{},memory,false);
    assert(p.decisionApplied&&p.adaptive.historySuppressed&&p.adaptive.personalized.remembered.recalled==0);
    Fake b;auto r=executeDecisionPrompt(b,"composer",p);
    assert(r.decisionApplied&&r.adaptive.guidanceApplied&&r.adaptive.historyOmitted&&r.adaptive.recalled==0&&b.calls==1);
    b.rejectDecision=true;r=executeDecisionPrompt(b,"composer",p);
    assert(!r.decisionApplied&&!r.adaptive.guidanceApplied&&r.adaptive.historyOmitted&&b.calls==4&&b.last=="current request");
    b.fail=true;bool failed=false;try{executeDecisionPrompt(b,"composer",p);}catch(const std::runtime_error&){failed=true;}assert(failed&&b.calls==5);
    bool observedPriority=false;
    for(unsigned n=5400;n<6000;n+=10){
        const auto base=std::string(n,'x');
        const auto old=prepareAdaptivePrompt(base,adaptive,ResponseStyle::balanced,{},memory,false);
        const auto next=prepareDecisionPrompt(base,conflict,adaptive,ResponseStyle::balanced,{},memory,false);
        if(old.guidanceApplied){assert(next.adaptive.guidanceApplied);observedPriority|=!next.decisionApplied;}
    }
    assert(observedPriority);
    auto full=prepareDecisionPrompt(std::string(5999,'x'),conflict,adaptive,ResponseStyle::balanced,{},memory,false);
    assert(!full.decisionApplied&&full.adaptive.historySuppressed&&full.adaptive.base.size()==5999);
}
