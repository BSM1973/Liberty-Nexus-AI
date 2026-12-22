#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS4\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 60:1 62:1 64:2 | 67:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\nEND";
}
int main(){
    const auto p=parseGenerationPlan(source);
    assert(p.protocolVersion==4&&p.bars[0].drums->swing==2);
    auto a=analyzeGeneratedRhythm(p);
    assert(a.kicks==7&&a.snares==5&&a.hats==18&&a.toms==5);
    assert(a.ghostSnares==1&&a.accentedHits==8&&a.patternChanges==2);
    assert(a.swungHits==4&&a.offbeatHits==15);
    assert(generatedRhythmSummary(p).find("ghost snare 1")!=std::string::npos);
    assert(analyzeGeneratedMelody(p).notes==10);
    auto m=renderGeneration(p);
    auto hit=[&](int pitch,int tick,int velocity,int track=4){
        return std::count_if(m.notes.begin(),m.notes.end(),[&](auto n){
            return n.track==track&&n.pitch==pitch&&n.start==tick&&n.velocity==velocity;
        })==1;
    };
    assert(hit(36,0,102)&&hit(42,0,82)&&hit(42,240,82));
    assert(hit(38,720,55)&&hit(36,1120,90)&&hit(36,1360,90));
    assert(hit(45,1600,92)); // low tom at second swung slot
    assert(hit(43,1120,85,2)&&hit(43,1360,85,2)); // bass follows kick within G chord
    assert(hit(36,0,85,2)&&hit(43,960,85,2));
    assert(!encodeGeneratedMidi(m).empty()&&encodeGeneratedMidi(m)==encodeGeneratedMidi(renderGeneration(p)));
    for(auto n:m.notes)assert(n.start>=0&&n.duration>0&&n.start+n.duration<=7680);
    // Exhaust mask values, swing settings and dynamics in each lane.
    for(int mask=0;mask<=15;++mask)for(int swing=0;swing<=2;++swing)for(int dyn=0;dyn<=2;++dyn){
        auto q=p;q.bars[0].drums->swing=swing;q.bars[0].drums->beats[0]={mask,mask,mask,mask,dyn};
        assert(!encodeGeneratedMidi(renderGeneration(q)).empty());
    }
    // Maximum-density plan remains exportable with 392 notes.
    auto full=p;
    for(auto& b:full.bars){
        b.rhythm=3;b.root=0;b.quality=ChordQuality::major9;b.inversion=0;
        b.secondChord=GeneratedChord{0,ChordQuality::major9,0};
        for(auto& h:b.melody)h={{60,1},{62,1},{64,1},{65,1}};
        for(auto& beat:b.drums->beats)beat={15,15,15,15,1};
    }
    auto dense=renderGeneration(full);
    assert(dense.notes.size()==392&&!encodeGeneratedMidi(dense).empty());
    auto invalid=p;invalid.bars[0].drums.reset();rejects([&]{renderGeneration(invalid);});
    invalid=p;invalid.bars[0].drums->beats={};rejects([&]{renderGeneration(invalid);});
    invalid=p;invalid.bars[0].drums->swing=3;rejects([&]{renderGeneration(invalid);});
    invalid=p;invalid.bars[0].drums->beats[0].hat=16;rejects([&]{renderGeneration(invalid);});
    invalid=p;invalid.bars[0].drums->beats[0].dynamics=-1;rejects([&]{renderGeneration(invalid);});
    invalid=p;invalid.protocolVersion=3;rejects([&]{renderGeneration(invalid);});
    auto bad=source;bad.replace(bad.find("10501"),5,"g0501");rejects([&]{parseGenerationPlan(bad);});
    bad=source;bad.replace(bad.find("10501"),5,"10503");rejects([&]{parseGenerationPlan(bad);});
    bad=source;bad.replace(bad.find("10501 04002 a0000 000f1"),23,"00000 00000 00000 00000");rejects([&]{parseGenerationPlan(bad);});
    bad=source;bad.replace(bad.find("10501"),5,"1050");rejects([&]{parseGenerationPlan(bad);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    assert(generationGrammar().find("NEXUS7")!=std::string_view::npos);
}
