#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <cassert>
#include <numeric>
#include <stdexcept>
#include <vector>
using namespace nexus;
int main(){
    std::vector<MusicalNote> notes{
        {36,90,0,480,1,0,32},{38,90,0,480,2,1,56},{48,90,0,480,3,2,40},
        {36,90,0,480,4,3,40},{36,90,120,120,1,0,32},{36,90,0,120,10,4},
        {72,90,960,480,1,0,-1}};
    auto o=analyzeOrchestration(notes,480);
    assert(o.pitchedNotes==6&&o.percussionNotes==1&&o.pitchedLanes==4);
    assert(o.knownProgramNotes==5&&o.unknownProgramNotes==1);
    // Each cross-lane pair once, including a non-aligned repeated unison.
    assert(o.unisonPairs==2&&o.alignedUnisons==1);
    assert(o.octavePairs==3&&o.alignedOctaves==2);
    assert(o.lowClosePairs==3);
    assert(o.registerPeakNotes[1]==4&&o.registerPeakNotes[2]==1&&o.registerPeakNotes[4]==1);
    assert(std::accumulate(o.registerNoteTicks.begin(),o.registerNoteTicks.end(),std::int64_t{})==2520);
    assert(o.lanes[0].track==0&&o.lanes[0].peakPolyphony==2&&o.lanes[0].lowest==36&&o.lanes[0].highest==72);
    assert(o.lanes[0].gmFamilyCandidates[0]=="bass"&&o.lanes[0].unknownProgramNotes==1);
    std::vector<MusicalNote> range{{24,90,0,10,1,0,40},{60,90,20,980,1,0,40},{96,90,1000,10,1,0,40}};
    auto tessitura=analyzeOrchestration(range,480);
    assert(tessitura.lanes[0].lowest==24&&tessitura.lanes[0].highest==96&&tessitura.lanes[0].tessituraLow==60&&tessitura.lanes[0].tessituraHigh==60);
    std::vector<MusicalNote> touch{{60,90,0,480,1,0},{60,90,480,480,2,1}};
    auto separated=analyzeOrchestration(touch,480);assert(separated.unisonPairs==0&&separated.registerPeakNotes[3]==1);
    std::vector<MusicalNote> dense;for(int i=0;i<20;++i)dense.push_back({60,90,0,120,1,i});
    auto bounded=analyzeOrchestration(dense,480);assert(bounded.unisonPairs==190&&bounded.overlaps.size()==64&&bounded.overlapExamplesTruncated);
    auto context=analyzeMusic(notes,480);
    assert(musicalPrompt("Suggest orchestration","orchestrator",context).find("cross-lane overlapping unisons 2")!=std::string::npos);
    assert(analyzeOrchestration({},480).pitchedNotes==0);
    notes[0].program=128;bool rejected=false;try{analyzeOrchestration(notes,480);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
