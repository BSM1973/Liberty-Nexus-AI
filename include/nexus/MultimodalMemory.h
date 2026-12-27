#pragma once
#include "nexus/LocalInference.h"
#include <deque>
#include <string>
#include <string_view>
namespace nexus {
inline constexpr std::size_t multimodalMemoryMaxTurns=6;
inline constexpr std::size_t multimodalMemoryMaxRequest=240;
inline constexpr std::size_t multimodalMemoryMaxAnswer=400;
inline constexpr std::size_t multimodalMemoryPromptBytes=480;
struct MemoryPrompt {
    std::string text;
    unsigned recalled=0;
    bool omitted=false;
};
// UI-owned, volatile session state. Only completed successful advisory exchanges.
class MultimodalMemory {
public:
    bool remember(std::string_view request,std::string_view answer);
    void clear() noexcept { turns_.clear(); }
    std::size_t size() const noexcept { return turns_.size(); }
    MemoryPrompt augment(std::string_view base,bool french=true) const;
private:
    struct Turn { std::string request,answer; };
    std::deque<Turn> turns_;
};
struct MemoryReply { std::string text; unsigned recalled=0; bool omitted=false; };
// Retry without history only when the adapter explicitly rejects the prompt budget,
// before generation. Other failures and cancellation propagate unchanged.
MemoryReply executeMemoryPrompt(InferenceBackend&,std::string_view base,std::string_view agent,const MemoryPrompt&);
}
