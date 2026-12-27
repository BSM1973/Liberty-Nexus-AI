#include "nexus/MultimodalAdaptive.h"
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
    bool rejectGuidance=false,fail=false;
    unsigned calls=0;std::string last;
    bool available()const noexcept override{return true;}
    std::string execute(std::string_view p,std::string_view)override{
        ++calls;last=p;
        if(fail)throw std::runtime_error("cancelled");
        if(rejectGuidance&&p.find("Adaptive evidence policy")!=p.npos)throw PromptBudgetExceeded("budget");
        return "response";
    }
};
}
int main(){
    using M=AdaptiveMode;using S=ResponseStyle;
    auto wav=understandWav(clicks(true));const auto silence=understandWav(clicks(false));
    const std::array<MusicalNote,1> notes{{{60,90,0,960}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    auto midi=analyzeMusic(notes,480,{}, {},tempos);
    auto text=adaptMultimodal(nullptr,nullptr);assert(text.mode==M::textOnly&&text.allowHistory());
    assert(adaptMultimodal(&midi,nullptr).mode==M::partial);
    assert(adaptMultimodal(&midi,&silence).mode==M::inactiveAudio);
    assert(adaptMultimodal(nullptr,&silence).mode==M::inactiveAudio);
    midi.harmony.tonalEvidence=true;midi.harmony.rankedKeys={{0,false,.8}};
    wav.tonal.keyCandidate=AudioTonalCandidate{0,false,.8,.1};
    wav.rhythmic.pulses={{120,0,1,1,0}};wav.tempoBpm=120;wav.tempoConfidence=.9;
    assert(adaptMultimodal(&midi,nullptr).mode==M::singleSource);
    assert(adaptMultimodal(nullptr,&wav).mode==M::singleSource);
    assert(adaptMultimodal(&midi,&wav).mode==M::crossCheck);
    wav.rhythmic.pulses={{60,0,1,1,0}};
    auto conflict=adaptMultimodal(&midi,&wav);assert(conflict.mode==M::conflict&&!conflict.allowHistory());
    wav.rhythmic.pulses={{120,0,1,1,0}};wav.tonal.keyCandidate=AudioTonalCandidate{2,false,.8,.1};
    assert(adaptMultimodal(&midi,&wav).mode==M::conflict);
    assert(adaptiveSummary(conflict,true).find("historique écarté")!=std::string::npos);
    MultimodalMemory history;history.remember("previous","unverified answer");
    PersonalProfile profile{WorkflowFocus::production,ExperienceLevel::advanced};
    auto p=prepareAdaptivePrompt("current request",conflict,S::technical,profile,history,false);
    assert(p.guidanceApplied&&p.historySuppressed&&p.personalized.remembered.recalled==0&&history.size()==1);
    assert(p.personalized.personalized.find("Preserve competing candidates")!=std::string::npos);
    Fake b;auto r=executeAdaptivePrompt(b,"mix",p);
    assert(r.guidanceApplied&&r.profileApplied&&r.styleApplied&&r.historyOmitted&&r.recalled==0&&b.calls==1);
    b.rejectGuidance=true;r=executeAdaptivePrompt(b,"mix",p);
    assert(!r.guidanceApplied&&!r.profileApplied&&!r.styleApplied&&r.historyOmitted&&b.calls==5&&b.last=="current request");
    b.fail=true;bool failed=false;try{executeAdaptivePrompt(b,"mix",p);}catch(const std::runtime_error&){failed=true;}assert(failed&&b.calls==6);
    auto normal=prepareAdaptivePrompt("current request",text,S::balanced,{},history,false);
    assert(normal.guidanceApplied&&!normal.historySuppressed&&normal.personalized.remembered.recalled==1);
    auto full=prepareAdaptivePrompt(std::string(5999,'x'),conflict,S::technical,profile,history,false);
    assert(!full.guidanceApplied&&full.historySuppressed&&full.personalized.remembered.recalled==0&&full.personalized.learning.base.size()==5999);
    auto invalid=wav;invalid.structure.segments.clear();bool rejected=false;try{adaptMultimodal(&midi,&invalid);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
