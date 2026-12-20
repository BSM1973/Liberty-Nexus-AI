#include "nexus/MusicalIntelligence.h"
#include <cassert>
#include <stdexcept>
#include <vector>
using namespace nexus;
int main(){
    std::vector<MusicalNote> n;
    auto phrase=[&](int t,std::initializer_list<int> pitches){
        for(int p:pitches){n.push_back({p,90,t,120});t+=120;}
    };
    phrase(0,{60,62,64,62});phrase(960,{60,62,64,62});
    phrase(1920,{65,67,69,67});phrase(2880,{60,63,65,63});
    auto m=analyzeMelody(n,480);
    assert(!m.upperLineEstimate&&m.notes==16&&m.phraseCount==4&&m.phrases.size()==4);
    assert(m.exactRepeats==1&&m.transpositions==1&&m.contourVariations==1);
    assert(m.ascending==8&&m.descending==4&&m.steps==11&&m.leaps==1);
    assert(m.unknownHarmony==16&&m.chordTones==0&&m.passingCandidates==0);
    // Sustained C major accompaniment, ascending passing D, returning neighbor F.
    std::vector<MusicalNote> harmony{{48,80,0,720},{52,80,0,720},{55,80,0,720},
        {60,90,0,120},{62,90,120,120},{64,90,240,120},{65,90,360,120},{64,90,480,120}};
    auto a=analyzeMelody(harmony,480);
    assert(a.upperLineEstimate&&a.notes==5&&a.chordTones==3&&a.nonChordTones==2);
    assert(a.passingCandidates==1&&a.neighborCandidates==1&&a.stepResolutions==2);
    // Lower attacks beneath a held upper note do not fabricate new melody notes.
    std::vector<MusicalNote> held{{72,90,0,480},{60,80,120,480},{62,80,240,480}};
    auto b=analyzeMelody(held,480);assert(b.upperLineEstimate&&b.notes==1);
    // A chord ending before resolution must not supply stale harmonic membership.
    harmony[0].duration=harmony[1].duration=harmony[2].duration=200;
    auto ended=analyzeMelody(harmony,480);assert(ended.unknownHarmony==3&&ended.passingCandidates==0&&ended.stepResolutions==0);
    auto integrated=analyzeMusic(n,480);
    assert(musicalPrompt("Analyze melody","composer",integrated).find("Four-note motif candidates: 1 repeats, 1 transposed, 1 contour variants")!=std::string::npos);
    assert(analyzeMelody({},480).notes==0);
    bool rejected=false;try{analyzeMelody(n,0);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    std::vector<MusicalNote> many;for(int i=0;i<4096;++i)many.push_back({60+i%4,90,i*960,120});
    auto large=analyzeMelody(many,480);assert(large.phraseCount==4096&&large.phrases.size()==32&&large.notes==4096);
}
