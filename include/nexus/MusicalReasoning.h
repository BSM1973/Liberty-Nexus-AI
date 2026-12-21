#pragma once
#include <cstdint>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
namespace nexus {
struct MusicalContext;
// Domain flags identify the analyses used, not independent statistical votes.
enum ReasoningDomain : unsigned {
    harmonyDomain=1, melodyDomain=2, rhythmDomain=4, arrangementDomain=8,
    orchestrationDomain=16, expressionDomain=32, styleDomain=64
};
enum class ReasoningKind {
    melodicResolution, chordDoubling, lowSpacing, repeatedVariation,
    repeatedGroove, styleAndExpression
};
struct ReasoningFinding {
    ReasoningKind kind;
    unsigned domains=0;
    // Tick locations are present only for locally linked evidence.
    std::optional<std::int64_t> tick, relatedTick;
    std::string observation, suggestion;
};
struct ReasoningAnalysis {
    std::vector<ReasoningFinding> findings;
    bool partialEvidence=false;
};
// Derive advisory findings from already validated MIDI analyses; no audio or edits.
ReasoningAnalysis reasonMusically(const MusicalContext&);
std::string reasoningSummary(const ReasoningAnalysis&,unsigned preferredDomains=0,std::size_t maxFindings=3);
}
