#pragma once
#include "nexus/HarmonicIntelligence.h"
#include "nexus/MelodicIntelligence.h"
#include "nexus/RhythmicIntelligence.h"
#include "nexus/ArrangementIntelligence.h"
#include "nexus/OrchestrationIntelligence.h"
#include "nexus/ExpressionIntelligence.h"
#include "nexus/StyleIntelligence.h"
#include "nexus/MusicalReasoning.h"
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace nexus {
// Offline symbolic analysis; never call from the audio thread.
// Pitch 0..127, velocity 1..127, PPQ ticks; channel 10 is excluded from pitch analysis.
struct MusicalNote { int pitch, velocity; std::int64_t start, duration; int channel=1, track=0, program=-1; };
struct ChordObservation { std::int64_t tick; std::string name; };
struct MusicalContext {
    std::size_t notes=0, onsets=0, offQuarterOnsets=0;
    int ppq=0, lowest=-1, highest=-1;
    std::int64_t endTick=0; // entire excerpt, including percussion
    bool monophonic=false;
    std::size_t ascending=0, descending=0, repeated=0;
    std::array<std::size_t,12> pitchClasses{};
    std::vector<std::string> compatibleScales;
    std::vector<ChordObservation> chords;
    HarmonicAnalysis harmony;
    MelodicAnalysis melody;
    RhythmicAnalysis rhythm;
    ArrangementAnalysis arrangement;
    OrchestrationAnalysis orchestration;
    ExpressionAnalysis expression;
    StyleAnalysis style;
    ReasoningAnalysis reasoning;
};
MusicalContext analyzeMusic(std::span<const MusicalNote> notes,int ppq,std::span<const MeterSignature> meters={},std::span<const ExpressionEvent> events={},std::span<const TempoEvent> tempos={});
std::string musicalSummary(const MusicalContext& context);
std::string musicalPrompt(std::string_view request,std::string_view agent,
                          const std::optional<MusicalContext>& context={});
}
