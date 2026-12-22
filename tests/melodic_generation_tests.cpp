#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS3\n120\n0 M 0 M 0 0 M 0 1 90 | 60:1 62:1 64:2 | 60:1 62:1 64:2\n2 M 2 M 0 2 M 0 0 80 | 62:1 64:1 66:2 | R:1 74:3\n0 M 0 J 1 7 7 0 3 100 | 48:4 | 95:1 R:2 71:1\n0 M 0 M 0 0 M 0 2 110 | 67:2 R:2 | R:3 72:1\nEND";
}
int main(){
    auto p=parseGenerationPlan(source);
    assert(p.protocolVersion==3&&p.bars[1].melody[1][0].pitch==-1);
    auto a=analyzeGeneratedMelody(p);
    assert(a.notes==15&&a.rests==4&&a.lowest==48&&a.highest==95);
    assert(a.chordTones+a.nonChordTones==a.notes&&a.passingCandidates==3&&a.stepResolutions==3);
    assert(a.exactMotifs==1&&a.transposedMotifs==1);
    assert(generatedMelodySummary(p).find("passing candidates 3")!=std::string::npos);
    auto m=renderGeneration(p);
    std::vector<MusicalNote> melody;
    for(auto n:m.notes)if(n.track==3)melody.push_back(n);
    assert(melody.size()==a.notes);
    assert(melody[0].pitch==60&&melody[0].start==0&&melody[0].duration==240);
    assert(melody[1].pitch==62&&melody[1].start==240&&melody[1].duration==240);
    assert(melody[2].pitch==64&&melody[2].start==480&&melody[2].duration==480);
    auto lead=std::find_if(melody.begin(),melody.end(),[](auto n){return n.start==3120;});
    assert(lead!=melody.end()&&lead->pitch==74&&lead->duration==720);
    for(std::size_t i=1;i<melody.size();++i)assert(melody[i-1].start+melody[i-1].duration<=melody[i].start);
    assert(melody.back().start+melody.back().duration==7680);
    assert(!encodeGeneratedMidi(m).empty()&&encodeGeneratedMidi(m)==encodeGeneratedMidi(renderGeneration(p)));
    const std::array<TempoEvent,1> tempo{{{0,500000}}};
    const std::array<MeterSignature,1> meter{{{0,4,4}}};
    auto c=analyzeMusic(m.notes,m.ppq,meter,{},tempo);
    assert(c.arrangement.laneCount==4&&c.endTick==7680);
    // Exhaust all compositions of four eighth-note units, with pitched/rest combinations.
    std::size_t tested=0;
    for(unsigned breaks=0;breaks<8;++breaks){
        std::vector<int> lengths;int run=1;
        for(int i=0;i<3;++i){if(breaks&(1u<<i)){lengths.push_back(run);run=1;}else ++run;}
        lengths.push_back(run);
        for(unsigned rest=0;rest<(1u<<lengths.size())-1;++rest){
            auto q=p;auto& half=q.bars[0].melody[0];half.clear();
            for(std::size_t i=0;i<lengths.size();++i)half.push_back({rest&(1u<<i)?-1:60+static_cast<int>(i),lengths[i]});
            auto rendered=renderGeneration(q);assert(!encodeGeneratedMidi(rendered).empty());++tested;
        }
    }
    assert(tested==46);
    auto bad=p;bad.bars[0].melody[0]={{-1,4}};rejects([&]{renderGeneration(bad);});
    bad=p;bad.bars[0].melody[0]={{60,3}};rejects([&]{renderGeneration(bad);});
    bad=p;bad.bars[0].melody[0]={{96,4}};rejects([&]{renderGeneration(bad);});
    bad=p;bad.bars[0].melody[0]={{60,1},{61,1},{62,1},{63,1},{64,1}};rejects([&]{renderGeneration(bad);});
    bad=p;bad.bars[0].melody[0]={{60,1},{-1,1},{64,2}};
    assert(analyzeGeneratedMelody(bad).passingCandidates==2);
    auto invalid=source;invalid.replace(invalid.find("60:1"),4,"60:0");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("60:1"),4,"R:4");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find(" | "),3,"  | ");rejects([&]{parseGenerationPlan(invalid);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    assert(generationGrammar().find("NEXUS7")!=std::string_view::npos);
    assert(generationPrompt("Phrase mélodique avec silences","composer").find("pitch:duration")!=std::string::npos);
}
