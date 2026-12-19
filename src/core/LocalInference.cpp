#include "nexus/LocalInference.h"
#include <stdexcept>
namespace nexus {
LocalInference::LocalInference(std::unique_ptr<LocalModel> model) : model_(std::move(model)) {}
void LocalInference::load(const std::filesystem::path& path) {
    std::lock_guard lock(mutex_);
    loaded_ = false;
    if (!model_) throw std::runtime_error("Aucun moteur de modèle installé.");
    if (!std::filesystem::is_regular_file(path) || std::filesystem::file_size(path) == 0)
        throw std::runtime_error("Fichier modèle absent ou vide.");
    model_->load(path);
    loaded_ = true;
}
bool LocalInference::available() const noexcept {
    std::lock_guard lock(mutex_);
    return loaded_;
}
std::string LocalInference::execute(std::string_view prompt, std::string_view agent) {
    std::lock_guard lock(mutex_);
    if (!loaded_) throw std::runtime_error("Modèle non chargé.");
    return model_->infer(prompt, agent);
}
std::future<TaskResult> submitLocal(std::shared_ptr<LocalInference> backend, TaskRequest request) {
    return std::async(std::launch::async, [backend = std::move(backend), request = std::move(request)] {
        return NeuralCoordinator(backend.get()).submit(request);
    });
}
}
