#include "nexus/MultimodalIntelligence.h"
#include <cassert>
#include <cmath>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}assert(rejected);}
std::vector<std::uint8_t> clicks(bool active){
    constexpr unsigned rate=8000,frames=rate*6;
    std::vector<std::uint8_t> b;
    auto tag=[&](std::string_view t){b.insert(b.end(),t.begin(),t.end());};
    auto put=[&](unsigned v,unsigned n){while(n--){b.push_back(static_cast<std::uint8_t>(v));v>>=8;}};
    tag("RIFF");put(36+2*frames,4);tag("WAVEfmt ");put(16,4);put(1,2);put(1,2);put(rate,4);put(rate*2,4);put(2,2);put(16,2);tag("data");put(2*frames,4);
    for(unsigned i=0;i<frames;++i)put(active&&i%4000<80?16384:0,2);
    return b;
}
}
int main(){
    const auto wav=understandWav(clicks(true)),silence=understandWav(clicks(false));
    const std::array<MusicalNote,1> notes{{{60,90,0,960}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    const auto midi=analyzeMusic(notes,480,{}, {},tempos),missingTempo=analyzeMusic(notes,480);
    const auto text=inspectMultimodal(nullptr,nullptr);
    assert(!text.audioPresent&&!text.midiPresent&&!text.comparison);
    assert(multimodalPrompt("Advice","mix",nullptr,nullptr,false)==musicalPrompt("Advice","mix"));
    assert(multimodalPrompt("Advice","mix",&midi,nullptr,false)==musicalPrompt("Advice","mix",midi));
    const auto audio=inspectMultimodal(nullptr,&wav);
    assert(audio.audioPresent&&!audio.midiPresent&&audio.comparison&&!audio.comparison->referencePresent);
    const auto fused=inspectMultimodal(&midi,&wav);
    assert(fused.audioPresent&&fused.midiPresent&&fused.midiReference->constantBpm==120);
    assert(fused.comparison->pulse==AudioContextAgreement::compatible);
    assert(inspectMultimodal(&missingTempo,&wav).comparison->pulse==AudioContextAgreement::undetermined);
    assert(inspectMultimodal(&midi,&silence).comparison->pulse==AudioContextAgreement::undetermined);
    const auto p=multimodalPrompt("Explain dynamics","mix",&midi,&wav,false);
    assert(p.find("Explain dynamics")!=std::string::npos&&p.find("Symbolic MIDI context")!=std::string::npos);
    assert(p.find("MIDI 120.00 BPM")!=std::string::npos&&p.find("identity and synchronization not established")!=std::string::npos);
    assert(p.find("No transcription")!=std::string::npos&&p.size()<=6000);
    assert(multimodalPrompt("Next question","mix",&midi,&wav,false).find("Next question")!=std::string::npos);
    assert(multimodalPrompt("Conseil","mix",nullptr,&wav,true).find("MIDI absent")!=std::string::npos);
    assert(multimodalSummary(&midi,nullptr,true).find("WAV : absent")!=std::string::npos);
    assert(multimodalSummary(nullptr,&wav,true).find("MIDI : absent")!=std::string::npos);
    rejects([&]{multimodalPrompt("","mix",&midi,&wav);});
    rejects([&]{multimodalPrompt(std::string(1001,'x'),"mix",&midi,&wav);});
    auto bad=wav;bad.structure.segments.clear();rejects([&]{inspectMultimodal(&midi,&bad);});
    MusicalContext invalid;rejects([&]{inspectMultimodal(&invalid,&wav);});
}
