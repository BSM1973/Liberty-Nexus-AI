#pragma once
#include "nexus/MusicalGeneration.h"
#include <atomic>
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
// Strict PCM16 stereo RIFF inspection, including non-silence and headroom.
void verifyGeneratedAudio(const GeneratedAudio&,const std::atomic_bool* cancelled=nullptr);
}
