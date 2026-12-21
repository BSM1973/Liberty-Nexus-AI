#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS2\n120\n0 M 0 J 1 7 7 0 60 64 1 90\n0 M 0 Q 4 9 n 2 64 67 0 80\n7 M 2 7 3 7 J 0 67 71 3 100\n7 M 0 A 3 7 M 2 69 71 2 110\nEND";
struct Shape {ChordQuality quality;std::vector<int> intervals;};
}
int main(){
    auto plan=parseGenerationPlan(source);
    assert(plan.protocolVersion==2&&plan.bars[0].inversion==1&&plan.bars[1].inversion==4);
    assert(plan.bars[2].target->tonic==7&&plan.bars[3].secondChord->inversion==2);
    auto summary=generatedHarmonySummary(plan);
    assert(summary.find("Cmaj7/E")!=std::string::npos&&summary.find("Cmaj9/D")!=std::string::npos);
    assert(summary.find("Tonal target changes (not confirmed modulations): 1")!=std::string::npos);
    assert(summary.find("V-I/i root-motion candidates: 2")!=std::string::npos);
    auto music=renderGeneration(plan);
    assert(music.endTick==7680);
    for(int tick=0;tick<7680;tick+=960){
        auto count=std::count_if(music.notes.begin(),music.notes.end(),[&](auto n){return n.track==1&&n.start==tick&&n.duration==960;});
        assert(count>=3&&count<=5);
    }
    int low=127;
    for(auto n:music.notes)if(n.track==1&&n.start==0)low=std::min(low,n.pitch);
    assert(low%12==4);
    assert(std::any_of(music.notes.begin(),music.notes.end(),[](auto n){return n.track==2&&n.start==0&&n.pitch==40;}));
    assert(!encodeGeneratedMidi(music).empty());
    assert(encodeGeneratedMidi(music)==encodeGeneratedMidi(renderGeneration(plan)));

    const std::array<Shape,17> shapes{{
        {ChordQuality::major,{0,4,7}},{ChordQuality::minor,{0,3,7}},
        {ChordQuality::suspended4,{0,5,7}},{ChordQuality::diminished,{0,3,6}},
        {ChordQuality::augmented,{0,4,8}},{ChordQuality::suspended2,{0,2,7}},
        {ChordQuality::dominant7,{0,4,7,10}},{ChordQuality::major7,{0,4,7,11}},
        {ChordQuality::minor7,{0,3,7,10}},{ChordQuality::halfDiminished7,{0,3,6,10}},
        {ChordQuality::diminished7,{0,3,6,9}},{ChordQuality::major6,{0,4,7,9}},
        {ChordQuality::minor6,{0,3,7,9}},{ChordQuality::add9,{0,4,7,14}},
        {ChordQuality::dominant9,{0,4,7,10,14}},{ChordQuality::major9,{0,4,7,11,14}},
        {ChordQuality::minor9,{0,3,7,10,14}}
    }};
    for(auto& shape:shapes)for(int root=0;root<12;++root)for(std::size_t inv=0;inv<shape.intervals.size();++inv){
        auto p=plan;p.bars[0].root=root;p.bars[0].quality=shape.quality;p.bars[0].inversion=static_cast<int>(inv);
        auto m=renderGeneration(p);
        unsigned mask=0,expected=0;int lowest=127;std::size_t count=0;
        for(auto n:m.notes)if(n.track==1&&n.start==0){
            assert(n.pitch>=48&&n.pitch<=83&&n.duration==960);mask|=1u<<(n.pitch%12);lowest=std::min(lowest,n.pitch);++count;
        }
        for(int interval:shape.intervals)expected|=1u<<((root+interval)%12);
        assert(mask==expected&&count==shape.intervals.size());
        assert(lowest%12==(root+shape.intervals[inv])%12);
        assert(!encodeGeneratedMidi(m).empty());
    }
    auto bad=plan;bad.bars[0].inversion=4;rejects([&]{renderGeneration(bad);});
    bad=plan;bad.bars[0].secondChord.reset();rejects([&]{renderGeneration(bad);});
    bad=plan;bad.bars[0].target->tonic=12;rejects([&]{renderGeneration(bad);});
    auto invalid=source;invalid.replace(invalid.find("J 1"),3,"J 4");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("0 M"),3,"0 X");rejects([&]{parseGenerationPlan(invalid);});
    assert(generationGrammar().find("NEXUS3")!=std::string_view::npos);
    assert(generationPrompt("Accords enrichis en do majeur","nexus").find("NEXUS3")!=std::string::npos);
    const auto legacy=parseGenerationPlan("NEXUS1\n120\n0 M 60 64 0 90\n5 m 65 68 1 80\n7 s 67 72 2 100\n11 d 71 83 3 110\nEND");
    assert(legacy.protocolVersion==1&&!legacy.bars[0].secondChord);
    const auto legacyMusic=renderGeneration(legacy);
    assert(std::count_if(legacyMusic.notes.begin(),legacyMusic.notes.end(),[](auto n){return n.track==1&&n.start==0&&n.duration==1920;})==3);
}
