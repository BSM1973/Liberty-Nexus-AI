#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalNote;
enum class MotifKind { repeat, transposition, contourVariation };
struct MelodicMotif {
    std::int64_t firstTick=0, repeatTick=0;
    MotifKind kind=MotifKind::repeat;
    int transposition=0;
};
struct MelodicPhrase {
    std::int64_t start=0,end=0;
    std::size_t notes=0;
    int firstPitch=0,lastPitch=0,lowest=0,highest=0;
};
struct MelodicAnalysis {
    bool upperLineEstimate=false;
    std::size_t notes=0,phraseCount=0,ascending=0,descending=0,repeated=0,steps=0,leaps=0;
    int lowest=-1,highest=-1,largestLeap=0;
    std::size_t exactRepeats=0,transpositions=0,contourVariations=0;
    std::size_t chordTones=0,nonChordTones=0,unknownHarmony=0,stepResolutions=0,passingCandidates=0,neighborCandidates=0;
    std::vector<MelodicPhrase> phrases;
    std::vector<MelodicMotif> motifs;
};
MelodicAnalysis analyzeMelody(std::span<const MusicalNote> notes,int ppq);
std::string melodicSummary(const MelodicAnalysis&);
}
