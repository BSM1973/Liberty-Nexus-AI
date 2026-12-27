#pragma once
#include "nexus/MultimodalIntelligence.h"
#include "nexus/MultimodalPersonalization.h"
namespace nexus {
enum class AdaptiveMode { textOnly, singleSource, crossCheck, partial, conflict, inactiveAudio };
struct AdaptivePlan {
    AdaptiveMode mode=AdaptiveMode::textOnly;
    bool allowHistory() const noexcept {
        return mode==AdaptiveMode::textOnly||mode==AdaptiveMode::singleSource||mode==AdaptiveMode::crossCheck;
    }
};
AdaptivePlan adaptMultimodal(const MusicalContext*,const AudioUnderstanding*);
std::string adaptiveSummary(AdaptivePlan,bool french=true);
struct AdaptivePrompt {
    std::string base;
    PersonalizationPrompt personalized;
    AdaptivePlan plan;
    bool guidanceApplied=false,historySuppressed=false;
};
AdaptivePrompt prepareAdaptivePrompt(std::string_view base,AdaptivePlan,ResponseStyle,PersonalProfile,const MultimodalMemory&,bool french=true);
struct AdaptiveReply {
    std::string text;
    unsigned recalled=0;
    bool historyOmitted=false,styleApplied=false,profileApplied=false,guidanceApplied=false;
};
AdaptiveReply executeAdaptivePrompt(InferenceBackend&,std::string_view agent,const AdaptivePrompt&);
}
