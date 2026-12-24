#pragma once
#include "nexus/MusicalGeneration.h"
#include <atomic>
#include <limits>
#include <filesystem>
namespace nexus {
inline constexpr unsigned audioGenerationSampleRate=48000;
inline constexpr unsigned audioGenerationMaxFrames=64*audioGenerationSampleRate;
struct GeneratedAudio {
    std::vector<std::uint8_t> wav;
    unsigned frames=0;
    double peak=0,rms=0;
};
enum class AudioSynthesisMode {reference,advanced};
struct AudioSynthesisProfile {
    double brightness=1,attackScale=1,releaseScale=1,width=1,transient=1;
};
// Four section-level synth profiles derived from the validated NEXUS9 model output.
std::array<AudioSynthesisProfile,4> audioSynthesisProfiles(const GenerationPlan&);
// Offline synthesizer driven by a verified neural NEXUS9 score.
// Reference mode retains the v0.5.0 renderer for A/B regression.
GeneratedAudio renderNeuralAudio(const FinalizedGeneration&,const std::atomic_bool* cancelled=nullptr,
                                AudioSynthesisMode mode=AudioSynthesisMode::advanced);
// Independent grammar-constrained sound design, one patch per MIDI lane.
struct AudioTonePatch {int color=1,filter=1,attack=1,width=1;};
using AudioToneDesign=std::array<AudioTonePatch,7>;
std::string_view audioToneGrammar() noexcept;
std::string audioTonePrompt(std::string_view request,const GenerationPlan&);
AudioToneDesign parseAudioToneDesign(std::string_view);
std::string audioToneSummary(const AudioToneDesign&);
GeneratedAudio renderDesignedAudio(const FinalizedGeneration&,const AudioToneDesign&,
                                  const std::atomic_bool* cancelled=nullptr);
// Independent instrument construction; parameters are reusable, not sampled audio.
struct InstrumentPatch {int excitation=1,body=1,motion=1,release=1;};
using InstrumentDesign=std::array<InstrumentPatch,7>;
std::string_view instrumentGrammar() noexcept;
std::string instrumentPrompt(std::string_view request,const GenerationPlan&,const AudioToneDesign&);
InstrumentDesign parseInstrumentDesign(std::string_view);
std::string serializeInstrumentDesign(const InstrumentDesign&);
std::string instrumentSummary(const InstrumentDesign&);
// soloLane=0 mixes the arrangement; 1..7 isolates an active instrument lane,
// retaining the original tempo and duration. No score mutation.
GeneratedAudio renderInstrumentAudio(const FinalizedGeneration&,const AudioToneDesign&,const InstrumentDesign&,
                                     const std::atomic_bool* cancelled=nullptr,int soloLane=0);
// MIX1: bounded choices for each lane and a shared RMS/peak mastering profile.
struct MixPatch {int gain=2,balance=1,eq=1,compression=0;};
struct MixDesign {std::array<MixPatch,7> tracks{};int target=1,ceiling=3;};
std::string_view mixGrammar() noexcept;
MixDesign parseMixDesign(std::string_view);
std::string serializeMixDesign(const MixDesign&);
std::string mixSummary(const MixDesign&);
// SPACE1: per-track sends, stereo width, depth, plus room and rhythmic division.
struct SpatialPatch {int reverb=0,delay=0,width=1,depth=0;};
struct SpatialDesign {std::array<SpatialPatch,7> tracks{};int room=1,division=1;};
std::string_view spatialGrammar() noexcept;
SpatialDesign parseSpatialDesign(std::string_view);
std::string serializeSpatialDesign(const SpatialDesign&);
std::string spatialSummary(const SpatialDesign&);
struct MasterDesign {int loudness=1,truePeak=1;};
struct AudioAnalysis {
    double lufs=-std::numeric_limits<double>::infinity(), truePeak=0, crestDb=0;
    std::array<double,6> bands{};
};
std::string_view masterGrammar() noexcept;
MasterDesign parseMasterDesign(std::string_view);
std::string serializeMasterDesign(const MasterDesign&);
AudioAnalysis analyzeAudio(const GeneratedAudio&,const std::atomic_bool* cancelled=nullptr);
std::string analysisSummary(const AudioAnalysis&);
struct QualityPatch {int low=0,mid=0,high=0,compression=0;};
struct QualityDesign {std::array<QualityPatch,7> tracks{};int ceiling=3,release=1;};
std::string_view qualityGrammar() noexcept;
QualityDesign parseQualityDesign(std::string_view);
std::string serializeQualityDesign(const QualityDesign&);
// Render provenance is carried unchanged through every offline processing stage.
struct AudioRenderProvenance {
    AudioToneDesign tone;
    InstrumentDesign instruments;
    unsigned frames=0;
    int bpm=0;
};
struct GeneratedMultitrack {
    GeneratedAudio mix;
    std::array<GeneratedAudio,7> stems;
    std::array<bool,7> active{};
    double gain=1;
    std::optional<MixDesign> mastering;
    std::optional<SpatialDesign> spatial;
    int spatialBpm=0;
    std::optional<MasterDesign> professional;
    double professionalGain=1;
    std::optional<QualityDesign> quality;
    double qualityGain=1, limiterMinGain=1;
    std::optional<AudioRenderProvenance> provenance;
};
GeneratedMultitrack renderMultitrackAudio(const FinalizedGeneration&,const AudioToneDesign&,
                                          const InstrumentDesign&,const std::atomic_bool* cancelled=nullptr);
std::string mixPrompt(std::string_view request,const GeneratedMultitrack&);
GeneratedMultitrack mixAndMasterMultitrack(GeneratedMultitrack source,const MixDesign&,
                                          const std::atomic_bool* cancelled=nullptr);
std::string spatialPrompt(std::string_view request,int bpm,const MixDesign&,const GeneratedMultitrack&);
GeneratedMultitrack mixAndMasterSpatialMultitrack(GeneratedMultitrack source,const MixDesign&,
    const SpatialDesign&,int bpm,const std::atomic_bool* cancelled=nullptr);
std::string spectralOverlapSummary(const GeneratedMultitrack&,const std::atomic_bool* cancelled=nullptr);
std::string masterPrompt(std::string_view request,const GeneratedMultitrack&,const std::atomic_bool* cancelled=nullptr);
GeneratedMultitrack masterAnalyzedMultitrack(GeneratedMultitrack source,const MasterDesign&,const std::atomic_bool* cancelled=nullptr);
std::string qualityPrompt(std::string_view request,const GeneratedMultitrack&,const std::atomic_bool* cancelled=nullptr);
GeneratedMultitrack correctAudioQuality(GeneratedMultitrack source,const QualityDesign&,const std::atomic_bool* cancelled=nullptr);
void verifyGeneratedMultitrack(const GeneratedMultitrack&,const std::atomic_bool* cancelled=nullptr);
// Strict production gate, in addition to the generic (intermediate) validation.
AudioAnalysis verifyFinalAudio(const GeneratedMultitrack&,const std::atomic_bool* cancelled=nullptr);
// Create a fresh numbered subdirectory; never overwrite existing files.
// On failure/cancellation, remove only the files and directory created by this call.
std::filesystem::path exportMultitrackAudio(const GeneratedMultitrack&,const std::filesystem::path& parent,
                                           const std::atomic_bool* cancelled=nullptr);
// Strict PCM16 stereo RIFF inspection, including non-silence and headroom.
void verifyGeneratedAudio(const GeneratedAudio&,const std::atomic_bool* cancelled=nullptr);
}


