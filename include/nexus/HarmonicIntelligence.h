#pragma once
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalNote;
struct TonalCandidate {
    int tonic=0;
    bool minor=false;
    double score=0; // heuristic, not probability
};
struct HarmonicChord {
    std::int64_t tick=0;
    int bass=-1;
    unsigned pitchMask=0;
    std::vector<std::string> candidates;
    std::optional<int> root; // absent if competing interpretations
    std::string degree; // root degree, not a proven harmonic function
    std::string functionHint; // conventional possibility, not contextual proof
    bool outsideScale=false;
    bool possibleModalMixture=false;
    std::optional<int> bassMotion;
    std::optional<int> sortedPitchMotion; // proxy, not voice tracking
};
struct TonalShift {
    std::int64_t tick=0;
    TonalCandidate from,to;
};
struct HarmonicAnalysis {
    std::vector<TonalCandidate> rankedKeys;
    bool tonalEvidence=false;
    std::vector<HarmonicChord> chords;
    std::vector<TonalShift> possibleShifts;
    bool chordLimitReached=false;
};
bool isRecognizedChordMask(unsigned mask) noexcept;
HarmonicAnalysis analyzeHarmony(std::span<const MusicalNote> notes,int ppq);
std::string harmonicSummary(const HarmonicAnalysis&);
}
