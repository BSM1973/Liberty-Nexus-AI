#pragma once
#include "nexus/MusicalIntelligence.h"
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
namespace nexus {
enum class ChordQuality { major, minor, suspended4, diminished };
struct GenerationBar {
    int root=0; // pitch class C=0
    ChordQuality quality=ChordQuality::major;
    int melody1=60,melody2=64,rhythm=0,velocity=90;
};
struct GenerationPlan {
    int bpm=120;
    std::array<GenerationBar,4> bars{};
};
struct GeneratedMusic {
    std::vector<MusicalNote> notes;
    int bpm=120,ppq=480;
    std::int64_t endTick=7680;
};
std::string_view generationGrammar() noexcept;
std::string generationPrompt(std::string_view request,std::string_view agent,const std::optional<MusicalContext>& context={});
GenerationPlan parseGenerationPlan(std::string_view output);
GeneratedMusic renderGeneration(const GenerationPlan&);
std::vector<std::uint8_t> encodeGeneratedMidi(const GeneratedMusic&);
}
