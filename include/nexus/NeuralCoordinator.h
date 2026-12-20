#pragma once
#include "nexus/AgentRegistry.h"
#include "nexus/MusicalIntelligence.h"
#include <string>
#include <string_view>
#include <vector>
namespace nexus {
enum class TaskStatus { queued, unavailable, completed, failed };
struct TaskRequest { std::string prompt; std::vector<std::string> agentIds; std::optional<MusicalContext> musicalContext={}; };
struct TaskResult { TaskStatus status; std::string message; std::vector<std::string> selectedAgents; };
class InferenceBackend {
public:
    virtual ~InferenceBackend() = default;
    virtual bool available() const noexcept = 0;
    virtual std::string execute(std::string_view prompt, std::string_view agentId) = 0;
};
class NeuralCoordinator {
public:
    explicit NeuralCoordinator(InferenceBackend* backend = nullptr) noexcept;
    TaskResult submit(const TaskRequest& request) const;
private:
    InferenceBackend* backend_;
};
}
