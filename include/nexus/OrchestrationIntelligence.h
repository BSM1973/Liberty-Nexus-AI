#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalNote;
struct OrchestralLane {
    int track=0,channel=1;
    std::size_t notes=0,peakPolyphony=0;
    int lowest=-1,highest=-1,tessituraLow=-1,tessituraHigh=-1;
    std::vector<std::string> gmFamilyCandidates;
    std::size_t unknownProgramNotes=0;
};
enum class OrchestralOverlapKind { unison, octave, lowCloseSpacing };
struct OrchestralOverlap {
    std::int64_t start=0,duration=0;
    int firstTrack=0,firstChannel=1,firstPitch=0;
    int secondTrack=0,secondChannel=1,secondPitch=0;
    OrchestralOverlapKind kind=OrchestralOverlapKind::unison;
    bool alignedAttacks=false;
};
struct OrchestrationAnalysis {
    std::size_t pitchedNotes=0,percussionNotes=0,pitchedLanes=0;
    std::size_t knownProgramNotes=0,unknownProgramNotes=0;
    // Duration-weighted MIDI pitch bands: <=35, 36-47, 48-59, 60-71, 72-83, >=84.
    std::array<std::int64_t,6> registerNoteTicks{};
    std::array<std::size_t,6> registerPeakNotes{};
    std::size_t unisonPairs=0,octavePairs=0,alignedUnisons=0,alignedOctaves=0,lowClosePairs=0;
    bool overlapExamplesTruncated=false;
    std::vector<OrchestralLane> lanes;
    std::vector<OrchestralOverlap> overlaps;
};
OrchestrationAnalysis analyzeOrchestration(std::span<const MusicalNote> notes,int ppq);
std::string orchestrationSummary(const OrchestrationAnalysis&);
}
