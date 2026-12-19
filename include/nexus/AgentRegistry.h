#pragma once
#include <array>
#include <optional>
#include <string_view>
#include <vector>

namespace nexus {
enum class Domain { composition, arrangement, orchestra, mixing, mastering, sound, vocal, rhythm, bass, guitar, midi, spectral, creative, production, reference, education };
struct AgentDescriptor {
    std::string_view id;
    std::string_view displayName;
    Domain domain;
    bool implemented;
};
class AgentRegistry {
public:
    static const std::array<AgentDescriptor, 16>& all() noexcept;
    static std::optional<AgentDescriptor> find(std::string_view id) noexcept;
};
}
