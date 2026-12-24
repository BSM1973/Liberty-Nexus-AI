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
struct AudioUnderstanding {
    unsigned sampleRate=0, channels=0, bits=0;
    std::uint64_t frames=0, clippedSamples=0;
    double peak=0, rms=0, crestDb=0, dc=0, stereoCorrelation=0, sideFraction=0;
    std::array<double,6> bands{};
    std::vector<double> transients;
    std::optional<double> tempoBpm;
    double tempoConfidence=0;
};
// Local RIFF/WAVE PCM16/24/32 or IEEE float32, mono/stereo only; never writes input.
AudioUnderstanding understandWav(std::span<const std::uint8_t>,const std::atomic_bool* cancelled=nullptr);
AudioUnderstanding understandWavFile(const std::filesystem::path&,const std::atomic_bool* cancelled=nullptr);
std::string audioUnderstandingSummary(const AudioUnderstanding&,bool french=true);
std::string audioUnderstandingPrompt(const AudioUnderstanding&,std::string_view goal,bool french=true);
}
