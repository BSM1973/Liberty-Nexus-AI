#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS9\nSTYLE\n62 22 31 00\nGOALS\n4105\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 48:1 62:1 64:2 | 95:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\n"
    "ORCH\n213230\n10 31 72 00\nEXPR\n012301\n1021 2130 3232 0200\nALT\n1111 1234 4321 1234\nEND";
}
int main(){
    const auto locked=finalizeGeneration(source);
    assert(locked.plan.protocolVersion==9&&locked.music.endTick==30720);
    assert(locked.music.sections.size()==4&&locked.music.trackPrograms&&!locked.music.controls.empty());
    assert(locked.midi.size()<=finalGenerationMaxMidiBytes);
    assert(locked.midi==finalizeGeneration(source).midi);
    assert(locked.midi==encodeGeneratedMidi(renderGeneration(parseGenerationPlan(source))));
    verifyFinalGenerationMidi(locked.music,locked.midi);
    // Boundaries: missing header, truncated data, oversized data, trailing content.
    for(auto count:std::array<std::size_t,6>{0,1,13,14,locked.midi.size()/2,locked.midi.size()-1})
        rejects([&]{verifyFinalGenerationMidi(locked.music,std::span(locked.midi).first(count));});
    auto mutated=locked.midi;mutated.push_back(0);
    rejects([&]{verifyFinalGenerationMidi(locked.music,mutated);});
    mutated.resize(finalGenerationMaxMidiBytes+1);
    rejects([&]{verifyFinalGenerationMidi(locked.music,mutated);});
    // Header fields, chunk lengths, conductor, and sampled music event bytes.
    for(std::size_t i=0;i<locked.midi.size();i+=(i<100?1:97)){
        mutated=locked.midi;mutated[i]^=1;
        rejects([&]{verifyFinalGenerationMidi(locked.music,mutated);});
    }
    auto wrong=locked.music;wrong.bpm=132;
    rejects([&]{verifyFinalGenerationMidi(wrong,locked.midi);});
    wrong=locked.music;wrong.notes.front().velocity=1+(wrong.notes.front().velocity%127);
    rejects([&]{verifyFinalGenerationMidi(wrong,locked.midi);});
    wrong=locked.music;wrong.controls.front().value=(wrong.controls.front().value+1)%128;
    rejects([&]{verifyFinalGenerationMidi(wrong,locked.midi);});
    wrong=locked.music;wrong.sections.front().tick=1;
    rejects([&]{verifyFinalGenerationMidi(wrong,locked.midi);});
    // Previous plan protocols are still readable, but cannot enter the live final gate.
    const std::string legacy="NEXUS1\n120\n0 M 60 64 0 90\n5 m 65 68 1 80\n7 s 67 72 2 100\n11 d 71 83 3 110\nEND";
    assert(!encodeGeneratedMidi(renderGeneration(parseGenerationPlan(legacy))).empty());
    rejects([&]{finalizeGeneration(legacy);});
    rejects([&]{finalizeGeneration(source.substr(0,source.size()-1));});
    rejects([&]{finalizeGeneration(source+" extra");});
    rejects([&]{finalizeGeneration(std::string(1025,'X'));});
    auto bad=source;bad.replace(bad.find("4105"),4,"9105");
    rejects([&]{finalizeGeneration(bad);});
}
