#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace nexus {
inline constexpr std::size_t audioUnderstandingMaxBytes=128ull*1024*1024;
inline constexpr unsigned audioUnderstandingMaxSeconds=120;
struct SpectralPeak {
    double hz=0, prominenceDb=0, persistence=0, energyFraction=0;
    // Audition-only suggestion, never a correction applied to the file.
    double auditionCutDb=0;
};
struct SpectralDetail {
    unsigned fftSize=0, activeWindows=0;
    double resolutionHz=0, centroidHz=0, rolloff85Hz=0, flatness=0, outsideFraction=0;
    std::array<double,31> energyFractions{}, centersHz{};
    std::array<bool,31> covered{};
    std::vector<SpectralPeak> peaks;
};
struct CompressionAudition {
    double thresholdDbfs=0, ratio=1, attackMs=0, releaseMs=0;
};
struct DynamicDetail {
    double windowMs=0, activeFraction=0;
    unsigned windows=0, activeWindows=0, onsetCandidates=0, completeEvents=0;
    // Percentiles of active RMS windows, not LUFS or certified LRA.
    double p10Dbfs=0, p50Dbfs=0, p95Dbfs=0, rangeDb=0;
    std::optional<double> attackMs, sustainMs, releaseMs;
    std::optional<CompressionAudition> compression;
};
struct PulseCandidate {
    double bpm=0, phaseSeconds=0, alignment=0, occupancy=0, medianErrorMs=0;
};
struct RhythmicDetail {
    double resolutionMs=0, eventsPerSecond=0;
    std::vector<double> onsetSeconds;
    std::optional<double> medianIntervalMs, intervalMadMs, alternatingRatio;
    std::vector<PulseCandidate> pulses;
};
struct AudioTonalCandidate {
    unsigned pitchClass=0; // 0=C, 1=C#, ... 11=B
    bool minor=false;
    double score=0, margin=0;
};
struct TonalDetail {
    unsigned sampledWindows=0, tonalWindows=0, fundamentalWindows=0;
    std::array<double,12> pitchClassEnergy{};
    std::optional<double> stableFundamentalHz, stableFundamentalCents;
    std::optional<AudioTonalCandidate> keyCandidate;
};
enum class AudioInstrumentFamily { unpitchedPercussionLike, pluckedOrStruckLike, sustainedHarmonicLike };
struct AudioTimbreDetail {
    unsigned sampledWindows=0, melWindows=0, fluxPairs=0;
    double meanCentroidHz=0, meanBandwidthHz=0, narrowEnergyFraction=0, richHarmonicFraction=0;
    double melUpperHz=0;
    std::array<double,12> meanMfcc{}; // c1..c12, log normalized Mel powers, no c0
    std::optional<double> meanMelChange;
    std::optional<AudioInstrumentFamily> family;
};
struct AudioStructureSegment {
    std::uint64_t startFrame=0,endFrame=0; // half-open, contiguous source frame indices
    double rms=0,activeFraction=0,changeScore=0;
    unsigned similarityGroup=0,spectralWindows=0;
    bool quietLike=false;
};
struct AudioStructureDetail {
    double resolutionSeconds=0;
    unsigned blockCount=0,spectralWindows=0;
    std::vector<AudioStructureSegment> segments;
};
struct AudioUnderstanding {
    unsigned sampleRate=0, channels=0, bits=0;
    std::uint64_t frames=0, clippedSamples=0;
    double peak=0, rms=0, crestDb=0, dc=0, stereoCorrelation=0, sideFraction=0;
    std::array<double,6> bands{};
    SpectralDetail spectral;
    DynamicDetail dynamics;
    RhythmicDetail rhythmic;
    TonalDetail tonal;
    AudioTimbreDetail timbre;
    AudioStructureDetail structure;
    std::vector<double> transients;
    std::optional<double> tempoBpm;
    double tempoConfidence=0;
};
// Software integrity gate; does not certify semantic or perceptual accuracy.
void validateAudioUnderstanding(const AudioUnderstanding&);
// Context comparison uses independent aggregate evidence, never alignment or identity.
struct MusicalContext;
struct AudioContextReference {
    std::optional<double> constantBpm;
    std::optional<AudioTonalCandidate> key;
};
enum class AudioContextAgreement { undetermined, compatible, subdivisionCompatible, differentCandidates };
struct AudioContextDetail {
    bool referencePresent=false, usableAudio=false;
    unsigned activeSections=0, quietSections=0, recurringGroups=0;
    AudioContextAgreement pulse=AudioContextAgreement::undetermined;
    AudioContextAgreement key=AudioContextAgreement::undetermined;
    std::optional<double> comparedAudioBpm;
};
AudioContextReference audioContextReference(const MusicalContext&);
AudioContextDetail interpretAudioContext(const AudioUnderstanding&,const std::optional<AudioContextReference>& reference={});
std::string audioContextSummary(const AudioUnderstanding&,const std::optional<AudioContextReference>& reference={},bool french=true);
std::string audioContextPrompt(const AudioUnderstanding&,const std::optional<AudioContextReference>& reference,std::string_view goal,bool french=true);
// Offline bounded DSP decomposition, not a learned vocal/instrument separator.
inline constexpr unsigned audioSeparationMaxSeconds=30;
inline constexpr std::size_t audioSeparationMaxSamples=6000000;
struct AudioSeparationResult {
    unsigned sampleRate=0, channels=0, fftSize=0;
    std::uint64_t frames=0;
    // Harmonic, percussive, residual; IEEE float32 WAV, original rate/channels.
    std::array<std::vector<std::uint8_t>,3> wav;
    std::array<double,3> rms{};
    double inputRms=0, maxReconstructionError=0;
};
// Revalidates stem bytes, RMS and recombined RMS without claiming source isolation.
void validateAudioSeparation(const AudioSeparationResult&,const std::atomic_bool* cancelled=nullptr);
AudioSeparationResult separateWav(std::span<const std::uint8_t>,const std::atomic_bool* cancelled=nullptr);
AudioSeparationResult separateWavFile(const std::filesystem::path&,const std::atomic_bool* cancelled=nullptr);
std::filesystem::path exportSeparatedAudio(const AudioSeparationResult&,const std::filesystem::path& parent,const std::atomic_bool* cancelled=nullptr);
std::string sourceSeparationSummary(const AudioSeparationResult&,bool french=true);
std::string sourceSeparationPrompt(const AudioSeparationResult&,bool french=true);
// Local RIFF/WAVE PCM16/24/32 or IEEE float32, mono/stereo only; never writes input.
AudioUnderstanding understandWav(std::span<const std::uint8_t>,const std::atomic_bool* cancelled=nullptr);
AudioUnderstanding understandWavFile(const std::filesystem::path&,const std::atomic_bool* cancelled=nullptr);
std::string structureUnderstandingSummary(const AudioStructureDetail&,unsigned sampleRate,bool french=true);
std::string timbreUnderstandingSummary(const AudioTimbreDetail&,bool french=true);
std::string tonalUnderstandingSummary(const TonalDetail&,bool french=true);
std::string rhythmicUnderstandingSummary(const RhythmicDetail&,bool french=true);
std::string dynamicUnderstandingSummary(const DynamicDetail&,bool french=true);
std::string spectralUnderstandingSummary(const SpectralDetail&,bool french=true);
std::string audioUnderstandingSummary(const AudioUnderstanding&,bool french=true);
std::string audioUnderstandingPrompt(const AudioUnderstanding&,std::string_view goal,bool french=true);
}
