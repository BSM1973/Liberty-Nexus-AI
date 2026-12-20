#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalNote;
struct ArrangementLane {
    int track=0,channel=1;
    std::size_t notes=0;
    int lowest=-1,highest=-1;
    std::vector<int> programs; // observed MIDI program numbers, not instrument names
    std::string registerHint;
};
struct ArrangementWindow {
    std::int64_t start=0,end=0;
    bool complete=false;
    std::size_t attacks=0,activeLanes=0;
    double meanVelocity=0;
    unsigned pitchMask=0;
    std::optional<std::int64_t> exactRepeatOf,transposedPatternOf;
};
struct ArrangementTransition {
    std::int64_t tick=0;
    std::size_t enteredLanes=0,exitedLanes=0;
    bool densityContrast=false,pitchContentContrast=false,velocityContrast=false,silenceContrast=false;
};
struct ArrangementAnalysis {
    std::size_t tracks=0,laneCount=0,percussionLanes=0,peakSimultaneousLanes=0;
    std::size_t exactRepeatedWindows=0,transposedWindows=0;
    bool windowLimitReached=false;
    std::vector<ArrangementLane> lanes;
    std::vector<ArrangementWindow> windows;
    std::vector<ArrangementTransition> transitions;
};
ArrangementAnalysis analyzeArrangement(std::span<const MusicalNote> notes,int ppq);
std::string arrangementSummary(const ArrangementAnalysis&);
}
