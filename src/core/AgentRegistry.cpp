#include "nexus/AgentRegistry.h"
namespace nexus {
const std::array<AgentDescriptor, 16>& AgentRegistry::all() noexcept {
    static constexpr std::array<AgentDescriptor, 16> agents{{
        {"composer","COMPOSER AI",Domain::composition,false},
        {"arranger","ARRANGER AI",Domain::arrangement,false},
        {"orchestrator","ORCHESTRATOR AI",Domain::orchestra,false},
        {"mix","MIX ENGINEER AI",Domain::mixing,false},
        {"mastering","MASTERING AI",Domain::mastering,false},
        {"sound","SOUND DESIGNER AI",Domain::sound,false},
        {"vocal","VOCAL AI",Domain::vocal,false},
        {"drummer","DRUMMER AI",Domain::rhythm,false},
        {"bassist","BASSIST AI",Domain::bass,false},
        {"guitarist","GUITARIST AI",Domain::guitar,false},
        {"midi","MIDI GENIUS AI",Domain::midi,false},
        {"spectral","SPECTRAL AI",Domain::spectral,false},
        {"creative","CREATIVE AI",Domain::creative,false},
        {"producer","PRODUCER AI",Domain::production,false},
        {"reference","REFERENCE AI",Domain::reference,false},
        {"mentor","MENTOR AI",Domain::education,false}
    }};
    return agents;
}
std::optional<AgentDescriptor> AgentRegistry::find(std::string_view id) noexcept {
    for (const auto& agent : all())
        if (agent.id == id) return agent;
    return std::nullopt;
}
}
