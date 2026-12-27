#pragma once
#include "nexus/NeuralCoordinator.h"
#include <filesystem>
#include <future>
#include <memory>
#include <mutex>
#include <stdexcept>
namespace nexus {
// Only raised before model generation when the prompt/token budget is rejected.
class PromptBudgetExceeded : public std::runtime_error {
public: using std::runtime_error::runtime_error;
};
// Adapter contract: implementations must actually load and execute a model.
class LocalModel {
public:
    virtual ~LocalModel() = default;
    virtual void load(const std::filesystem::path&) = 0;
    virtual std::string infer(std::string_view prompt, std::string_view agent) = 0;
};
class LocalInference final : public InferenceBackend {
public:
    explicit LocalInference(std::unique_ptr<LocalModel> model);
    void load(const std::filesystem::path& path);
    bool available() const noexcept override;
    std::string execute(std::string_view prompt, std::string_view agent) override;
private:
    std::unique_ptr<LocalModel> model_;
    mutable std::mutex mutex_;
    bool loaded_ = false;
};
// Call from control/UI threads only. Owns backend for the duration of the job.
std::future<TaskResult> submitLocal(std::shared_ptr<LocalInference> backend, TaskRequest request);
}
