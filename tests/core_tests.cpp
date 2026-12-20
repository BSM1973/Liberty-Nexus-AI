#include "nexus/AgentRegistry.h"
#include "nexus/NeuralCoordinator.h"
#include <cassert>
#include <iostream>
#include <stdexcept>
class FakeBackend : public nexus::InferenceBackend {
public:
    bool available() const noexcept override { return true; }
    std::string execute(std::string_view prompt, std::string_view agentId) override {
        return std::string(agentId) + ":" + std::string(prompt);
    }
};
int main() {
    using namespace nexus;
    assert(AgentRegistry::all().size() == 16);
    assert(AgentRegistry::find("composer").has_value());
    assert(!AgentRegistry::find("nonexistent").has_value());
    NeuralCoordinator offline;
    assert(offline.submit({"Compose",{"composer"}}).status == TaskStatus::unavailable);
    assert(offline.submit({"",{"composer"}}).status == TaskStatus::failed);
    assert(offline.submit({"Compose",{"unknown"}}).status == TaskStatus::failed);
    FakeBackend backend;
    NeuralCoordinator connected(&backend);
    auto response = connected.submit({"Compose",{"composer","composer","arranger"}});
    assert(response.status == TaskStatus::completed);
    assert(response.selectedAgents.size() == 2);
    assert(response.message.find("composer:Compose") != std::string::npos);
    const std::vector<MusicalNote> notes{{60,90,0,480},{64,90,0,480},{67,90,0,480}};
    auto context=analyzeMusic(notes,480);
    auto contextual=connected.submit({"Arrange",{"nexus","arranger"},context});
    assert(contextual.status==TaskStatus::completed);
    assert(contextual.selectedAgents.size()==2);
    assert(contextual.message.find("0:C major")!=std::string::npos);
    assert(contextual.message.find("Prioritize sections")!=std::string::npos);
    std::cout << "NEXUS core tests passed\n";
}
