#include "nexus/MusicalIntelligence.h"
#include <cassert>
#include <stdexcept>
#include <vector>
using namespace nexus;
int main(){
    std::vector<MusicalNote> notes;
    auto section=[&](int tick,int shift){
        notes.push_back({48+shift,90,tick,480,1,0,33});
        notes.push_back({60+shift,90,tick,480,2,1,0});
        notes.push_back({36,100,tick,120,10,2});
        notes.push_back({50+shift,90,tick+960,960,1,0,33});
        notes.push_back({62+shift,90,tick+960,960,2,1,0});
        notes.push_back({38,85,tick+960,120,10,2});
    };
    section(0,0);section(1920,0);section(3840,2);
    notes.push_back({72,60,5760,1920,2,1,5});
    auto a=analyzeArrangement(notes,480);
    assert(a.tracks==3&&a.laneCount==3&&a.percussionLanes==1&&a.peakSimultaneousLanes==3);
    assert(a.windows.size()==4&&a.exactRepeatedWindows==1&&a.transposedWindows==1);
    assert(a.windows[1].exactRepeatOf==0&&a.windows[2].transposedPatternOf==0);
    assert(a.transitions.size()==1&&a.transitions[0].tick==5760&&a.transitions[0].exitedLanes==2);
    assert(a.lanes[0].channel==2&&a.lanes[0].programs.size()==2);
    auto integrated=analyzeMusic(notes,480);
    assert(musicalPrompt("Analyze arrangement","arranger",integrated).find("1 transposed patterns")!=std::string::npos);
    std::vector<MusicalNote> held{{48,80,0,3840,1,0},{60,80,1920,1920,2,1}};
    auto h=analyzeArrangement(held,480);
    assert(h.windows.size()==2&&h.windows[1].activeLanes==2&&h.peakSimultaneousLanes==2);
    assert(h.transitions.size()==1&&h.transitions[0].enteredLanes==1);
    std::vector<MusicalNote> sparse{{60,90,0,120},{60,90,100000,120}};
    auto truncated=analyzeArrangement(sparse,1);assert(truncated.windowLimitReached&&truncated.windows.size()==256);
    std::vector<MusicalNote> touch{{60,90,0,480,1,0},{64,90,480,480,2,1}};
    assert(analyzeArrangement(touch,480).peakSimultaneousLanes==1);
    std::vector<MusicalNote> changedPrograms{{60,90,0,960,1,0,0},{62,90,960,960,1,0,0},
        {60,90,1920,960,1,0,5},{62,90,2880,960,1,0,5}};
    auto changed=analyzeArrangement(changedPrograms,480);assert(changed.exactRepeatedWindows==0&&changed.transposedWindows==0);
    assert(analyzeArrangement({},480).laneCount==0);
    notes[0].program=128;bool rejected=false;try{analyzeArrangement(notes,480);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
