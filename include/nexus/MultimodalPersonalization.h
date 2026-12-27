#pragma once
#include "nexus/MultimodalLearning.h"
namespace nexus {
enum class WorkflowFocus : unsigned { neutral, creative, production, teaching };
enum class ExperienceLevel : unsigned { neutral, beginner, intermediate, advanced };
struct PersonalProfile {
    WorkflowFocus focus=WorkflowFocus::neutral;
    ExperienceLevel level=ExperienceLevel::neutral;
    bool active() const noexcept { return focus!=WorkflowFocus::neutral||level!=ExperienceLevel::neutral; }
    bool operator==(const PersonalProfile&) const = default;
};
std::string_view workflowFocusName(WorkflowFocus,bool french=true);
std::string_view experienceLevelName(ExperienceLevel,bool french=true);
// Strict, versioned, bounded portable profile; no session history or media.
std::string serializePersonalProfile(PersonalProfile);
std::optional<PersonalProfile> parsePersonalProfile(std::string_view) noexcept;
struct PersonalizationPrompt {
    LearningPrompt learning;
    std::string personalized;
    MemoryPrompt remembered;
    bool profileRequested=false,profileApplied=false;
};
PersonalizationPrompt preparePersonalizationPrompt(std::string_view base,ResponseStyle,PersonalProfile,const MultimodalMemory&,bool french=true);
struct PersonalizationReply {
    std::string text;
    unsigned recalled=0;
    bool historyOmitted=false,styleApplied=false,profileApplied=false;
};
PersonalizationReply executePersonalizationPrompt(InferenceBackend&,std::string_view agent,const PersonalizationPrompt&);
}
