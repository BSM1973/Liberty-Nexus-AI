#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <vector>
using namespace nexus;
static void chord(std::vector<MusicalNote>& n,int tick,std::initializer_list<int> pitches,int duration=480){
    for(auto p:pitches)n.push_back({p,90,tick,duration});
}
static bool has(const HarmonicChord& c,const char* name){return std::find(c.candidates.begin(),c.candidates.end(),name)!=c.candidates.end();}
int main(){
    std::vector<MusicalNote> n;
    chord(n,0,{64,67,72,83}); // Cmaj7/E
    chord(n,480,{55,59,62,65}); // G7
    chord(n,960,{60,64,67,69}); // C6 or Am7/C
    chord(n,1440,{60,64,67,70,74}); // C9
    auto a=analyzeHarmony(n,480);
    assert(a.chords.size()==4);
    assert(has(a.chords[0],"Cmaj7/E")&&a.chords[0].root==0);
    assert(has(a.chords[1],"G7")&&a.chords[1].root==7);
    assert(has(a.chords[2],"C6")&&has(a.chords[2],"Am7/C")&&!a.chords[2].root);
    assert(has(a.chords[3],"C9"));
    assert(a.chords[1].bassMotion==-9&&a.chords[1].sortedPitchMotion.has_value());
    std::vector<MusicalNote> sustain{{60,90,0,960},{64,90,240,480},{67,90,480,480}};
    auto held=analyzeHarmony(sustain,480);
    assert(held.chords.size()==1&&held.chords[0].tick==480&&has(held.chords[0],"C"));
    std::vector<MusicalNote> progression;
    auto phrase=[&](int start,int transpose){
        for(int i=0;i<4;++i){
            const int root[4]={60,65,67,60};const int r=root[i]+transpose;
            chord(progression,start+i*960,{r,r+4,r+7},960);
        }
    };
    phrase(0,0);phrase(3840,2);
    auto first=analyzeHarmony(std::span<const MusicalNote>(progression.data(),12),480);
    assert(first.tonalEvidence&&first.rankedKeys.front().tonic==0&&!first.rankedKeys.front().minor);
    assert(first.chords[0].degree=="I"&&first.chords[1].degree=="IV"&&first.chords[2].degree=="V");
    assert(first.chords[0].functionHint=="tonic candidate"&&first.chords[1].functionHint=="predominant candidate"&&first.chords[2].functionHint=="dominant candidate");
    auto shifted=analyzeHarmony(progression,480);
    assert(shifted.possibleShifts.size()==1&&shifted.possibleShifts[0].to.tonic==2);
    std::vector<MusicalNote> one{{60,90,0,480}};
    assert(!analyzeHarmony(one,480).tonalEvidence);
    std::vector<MusicalNote> augmented;chord(augmented,0,{60,64,68});
    auto aug=analyzeHarmony(augmented,480);assert(aug.chords.size()==1&&!aug.chords[0].root&&aug.chords[0].candidates.size()==3);
    std::vector<MusicalNote> silence;chord(silence,0,{60,64,67},120);chord(silence,480,{62,65,69});
    auto separated=analyzeHarmony(silence,480);assert(separated.chords.size()==2&&!separated.chords[1].bassMotion);
    std::vector<MusicalNote> dense;for(int i=0;i<140;++i)chord(dense,i*480,{60,64,67});
    auto bounded=analyzeHarmony(dense,480);assert(bounded.chords.size()==128&&bounded.chordLimitReached);
    auto enriched=analyzeMusic(n,480);
    assert(musicalPrompt("Analyze progression","composer",enriched).find("Cmaj7/E")!=std::string::npos);
    bool rejected=false;try{analyzeHarmony(n,0);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
