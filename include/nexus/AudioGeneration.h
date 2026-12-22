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
// Offline reference synthesizer driven by a verified neural NEXUS9 score.
GeneratedAudio renderNeuralAudio(const FinalizedGeneration&,const std::atomic_bool* cancelled=nullptr);
// Strict PCM16 stereo RIFF inspection, including non-silence and headroom.
void verifyGeneratedAudio(const GeneratedAudio&,const std::atomic_bool* cancelled=nullptr);
}
