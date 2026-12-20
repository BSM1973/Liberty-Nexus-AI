#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalNote;
struct MeterSignature {std::int64_t tick=0;int numerator=4,denominator=4;};
struct RhythmicAnalysis {
    std::size_t notes=0,percussionNotes=0,onsets=0,accents=0,offbeatSustainCandidates=0;
    int minVelocity=0,maxVelocity=0,subdivision=0; // subdivisions per quarter; 0 uncertain
    double meanVelocity=0,gridCoverage=0,meanOffsetTicks=0,meanAbsoluteOffsetTicks=0;
    std::size_t swingPairs=0;
    double swingRatio=0; // median offbeat position within quarter, only when consistent
    bool swingCandidate=false;
    std::size_t repeatedWindows=0,mixedTwoThreeBeats=0;
    std::vector<MeterSignature> meters;
};
RhythmicAnalysis analyzeRhythm(std::span<const MusicalNote> notes,int ppq,std::span<const MeterSignature> meters={});
std::string rhythmicSummary(const RhythmicAnalysis&);
}
