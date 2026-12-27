#pragma once
#include "nexus/MultimodalMemory.h"
#include <array>
#include <optional>
namespace nexus {
enum class ResponseStyle : unsigned { balanced, concise, stepByStep, technical };
struct LearningScope { unsigned agent=0; bool midi=false,audio=false; };
struct LearningChoice { LearningScope scope; ResponseStyle style=ResponseStyle::balanced; bool learned=false; };
// Volatile, bounded explicit preference profile. Scores are not confidence.
class MultimodalLearning {
public:
    LearningChoice choose(LearningScope,std::optional<ResponseStyle> explicitStyle={}) const;
    void completed(LearningChoice);
    bool feedback(bool useful);
    void invalidateFeedback() noexcept { eligible_.reset(); }
    bool canRate() const noexcept { return eligible_.has_value(); }
    int score(LearningScope,ResponseStyle) const;
    void clear() noexcept;
private:
    // 17 agents x 4 modality combinations x 4 response styles.
    std::array<std::array<int,4>,68> scores_{};
    std::optional<LearningChoice> eligible_;
};
std::string_view responseStyleName(ResponseStyle,bool french=true);
struct LearningPrompt {
    std::string base,styled;
    MemoryPrompt remembered;
    bool styleApplied=false;
};
LearningPrompt prepareLearningPrompt(std::string_view base,ResponseStyle,const MultimodalMemory&,bool french=true);
struct LearningReply { std::string text; unsigned recalled=0; bool historyOmitted=false,styleApplied=false; };
LearningReply executeLearningPrompt(InferenceBackend&,std::string_view agent,const LearningPrompt&);
}
