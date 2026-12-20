#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalContext;
struct MusicalNote;
struct TempoEvent { std::int64_t tick=0; int microsecondsPerQuarter=500000; };
struct StyleCandidate {
    std::string profile;
    std::vector<std::string> evidence;
};
struct StyleAnalysis {
    std::vector<TempoEvent> tempos;
    std::optional<double> minBpm,maxBpm;
    std::size_t tempoChanges=0,quarterKickRun=0,backbeatWindows=0,richChordOnsets=0;
    bool tempoKnownThroughout=false,sufficientMaterial=false;
    std::vector<StyleCandidate> candidates;
};
// Uses only symbolic observations; candidates are overlapping heuristic profiles.
StyleAnalysis analyzeStyle(std::span<const MusicalNote>,const MusicalContext&,std::span<const TempoEvent> tempos={});
std::string styleSummary(const StyleAnalysis&);
}
