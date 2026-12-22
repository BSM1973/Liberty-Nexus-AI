#pragma once
#include "nexus/MusicalIntelligence.h"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace nexus {
enum class ChordQuality { major, minor, suspended4, diminished, augmented, suspended2,
    dominant7, major7, minor7, halfDiminished7, diminished7, major6, minor6, add9,
    dominant9, major9, minor9 };
struct GeneratedChord {int root=0;ChordQuality quality=ChordQuality::major;int inversion=0;};
struct TonalTarget {int tonic=0;bool minor=false;};
struct GeneratedMelodyEvent {int pitch=-1;int eighths=1;}; // -1 is an explicit rest
// Four bits map to sixteenth positions 1, e, &, a (least significant first).
struct GeneratedDrumBeat { int kick=0,snare=0,hat=0,tom=0,dynamics=0; };
struct GeneratedDrums { int swing=0;std::array<GeneratedDrumBeat,4> beats{}; };
struct GenerationBar {
    int root=0; // pitch class C=0
    ChordQuality quality=ChordQuality::major;
    int melody1=60,melody2=64,rhythm=0,velocity=90;
    int inversion=0;
    std::optional<GeneratedChord> secondChord;
    std::optional<TonalTarget> target;
    std::array<std::vector<GeneratedMelodyEvent>,2> melody;
    std::optional<GeneratedDrums> drums;
};
enum class SectionRole { intro, verse, preChorus, chorus, bridge, outro };
struct ArrangementCell { int sourceBar=0, layers=15; }; // zero-based source, chords/bass/melody/drums bits 1/2/4/8
struct GeneratedSection { SectionRole role=SectionRole::verse;int energy=1;std::array<ArrangementCell,4> cells{}; };
struct GeneratedSectionMarker { SectionRole role;std::int64_t tick; };
struct OrchestralSection { int layers=0,registerMode=1; }; // strings/winds/brass bits 1/2/4, octave -1/0/+1
struct GeneratedOrchestration {
    std::array<int,6> choices{}; // chords, bass, lead, strings, winds, brass
    std::array<OrchestralSection,4> sections{};
};
struct OrchestralInstrument { int program,low,high;std::string_view name; };
OrchestralInstrument orchestralInstrument(int track,int choice);
struct ExpressionSection { int curve=0,articulation=2,modulation=0,humanization=0; };
struct GeneratedExpression {
    std::array<int,6> profiles{}; // chords, bass, lead, strings, winds, brass
    std::array<ExpressionSection,4> sections{};
};
struct GeneratedStyleSection { int genre=0,strength=0; };
struct GeneratedStyleProfile {
    std::string_view name;
    std::array<int,16> accents; // sixteenth-grid velocity accents
    std::array<int,7> trackBias,gates; // velocity offset and gate percentage by track
    std::array<int,4> drumBias; // kick, snare, hat, tom
};
const GeneratedStyleProfile& generatedStyleProfile(int genre);
struct GeneratedReasoningSection { int goal=0;std::array<int,4> alternative{}; };
struct GeneratedReasoningDecision { int primaryScore=0,alternativeScore=0;bool alternativeSelected=false; };
struct GeneratedReasoningReview {
    std::array<GeneratedSection,4> form{};
    std::array<GeneratedReasoningDecision,4> decisions{};
};
struct GenerationPlan {
    int bpm=120;
    std::array<GenerationBar,4> bars{};
    int protocolVersion=1;
    std::optional<std::array<GeneratedSection,4>> arrangement;
    std::optional<GeneratedOrchestration> orchestration;
    std::optional<GeneratedExpression> expression;
    std::optional<std::array<GeneratedStyleSection,4>> style;
    std::optional<std::array<GeneratedReasoningSection,4>> reasoning;
};
struct GeneratedMusic {
    std::vector<MusicalNote> notes;
    int bpm=120,ppq=480;
    std::int64_t endTick=7680;
    std::vector<GeneratedSectionMarker> sections;
    std::optional<std::array<int,7>> trackPrograms;
    std::vector<ExpressionEvent> controls;
};
std::string_view generationGrammar() noexcept;
std::string generationPrompt(std::string_view request,std::string_view agent,const std::optional<MusicalContext>& context={});
GenerationPlan parseGenerationPlan(std::string_view output);
std::string generatedHarmonySummary(const GenerationPlan&);
struct GeneratedMelodyAnalysis {
    std::size_t notes=0,rests=0,chordTones=0,nonChordTones=0,stepResolutions=0,passingCandidates=0;
    std::size_t exactMotifs=0,transposedMotifs=0,ascending=0,descending=0,repeated=0;
    int lowest=-1,highest=-1;
};
GeneratedMelodyAnalysis analyzeGeneratedMelody(const GenerationPlan&);
std::string generatedMelodySummary(const GenerationPlan&);
struct GeneratedRhythmAnalysis {
    std::size_t kicks=0,snares=0,hats=0,toms=0,ghostSnares=0,accentedHits=0,offbeatHits=0,swungHits=0,patternChanges=0;
};
GeneratedRhythmAnalysis analyzeGeneratedRhythm(const GenerationPlan&);
std::string generatedRhythmSummary(const GenerationPlan&);
struct GeneratedArrangementAnalysis {
    std::size_t bars=0,sections=0,distinctRoles=0,distinctSources=0,layerChanges=0;
    std::array<std::size_t,4> activeBars{};
};
GeneratedArrangementAnalysis analyzeGeneratedArrangement(const GenerationPlan&);
std::string generatedArrangementSummary(const GenerationPlan&);
std::string generatedOrchestrationSummary(const GenerationPlan&);
std::string generatedExpressionSummary(const GenerationPlan&);
std::string generatedStyleSummary(const GenerationPlan&);
GeneratedReasoningReview reviewGeneratedReasoning(const GenerationPlan&);
std::string generatedReasoningSummary(const GenerationPlan&);
GeneratedMusic renderGeneration(const GenerationPlan&);
std::vector<std::uint8_t> encodeGeneratedMidi(const GeneratedMusic&);
// Final live protocol: legacy parsers/renderers remain available for replay.
struct FinalizedGeneration {
    GenerationPlan plan;
    GeneratedMusic music;
    std::vector<std::uint8_t> midi;
};
inline constexpr std::size_t finalGenerationMaxMidiBytes=65536;
// Independent bounded reader: throws on any mismatch with the rendered score.
void verifyFinalGenerationMidi(const GeneratedMusic&,std::span<const std::uint8_t>);
FinalizedGeneration finalizeGeneration(std::string_view output);
}
