#include "nexus/MusicalIntelligence.h"
#include <cassert>
#include <cmath>
#include <stdexcept>
#include <vector>
using namespace nexus;
int main(){
    std::vector<MusicalNote> straight;
    for(int i=0;i<=16;++i)straight.push_back({36,i%2?70:110,i*240,80,10,0});
    std::array<MeterSignature,2> meter{{{0,4,4},{1920,3,4}}};
    auto r=analyzeRhythm(straight,480,meter);
    assert(r.subdivision==2&&r.gridCoverage==1&&r.meanAbsoluteOffsetTicks==0);
    assert(r.percussionNotes==17&&r.accents==9&&!r.swingCandidate&&r.repeatedWindows==1);
    assert(r.meters.size()==2&&r.meters[1].numerator==3);
    auto drumOnly=analyzeMusic(straight,480,meter);
    assert(drumOnly.notes==0&&drumOnly.rhythm.notes==17&&drumOnly.harmony.chords.empty());
    assert(musicalPrompt("Analyse groove","drummer",drumOnly).find("17 percussion")!=std::string::npos);
    std::vector<MusicalNote> swing;
    for(int i=0;i<4;++i){swing.push_back({60,90,i*480,100});swing.push_back({62,70,i*480+320,100});}
    swing.push_back({60,90,1920,100});
    auto sw=analyzeRhythm(swing,480);assert(sw.subdivision==3&&sw.swingPairs==4&&sw.swingCandidate&&std::abs(sw.swingRatio-2.0/3)<0.001);
    std::vector<MusicalNote> poly{{36,100,0,80,10,0},{36,100,240,80,10,0},
        {60,90,0,80,1,1},{62,90,160,80,1,1},{64,90,320,80,1,1}};
    assert(analyzeRhythm(poly,480).mixedTwoThreeBeats==1);
    std::vector<MusicalNote> sync{{60,90,240,360},{64,90,960,120}};
    assert(analyzeRhythm(sync,480).offbeatSustainCandidates==1);
    sync.push_back({61,90,480,120});assert(analyzeRhythm(sync,480).offbeatSustainCandidates==0);
    std::vector<MusicalNote> jitter{{60,90,5,120},{62,90,245,120},{64,90,485,120}};
    auto j=analyzeRhythm(jitter,480);assert(j.subdivision==2&&j.meanOffsetTicks==5&&j.meanAbsoluteOffsetTicks==5);
    std::array<MeterSignature,2> conflict{{{0,3,4},{0,4,4}}};
    bool rejected=false;try{analyzeRhythm(straight,480,conflict);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    assert(analyzeRhythm({},480).notes==0);
}
