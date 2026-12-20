#include "nexus/NeuralCoordinator.h"
#include <exception>
#include <unordered_set>
namespace nexus {
NeuralCoordinator::NeuralCoordinator(InferenceBackend* backend) noexcept : backend_(backend) {}
TaskResult NeuralCoordinator::submit(const TaskRequest& request) const {
    if (request.prompt.empty()) return {TaskStatus::failed, "Instruction vide.", {}};
    if (request.agentIds.empty()) return {TaskStatus::failed, "Aucun agent sélectionné.", {}};
    std::unordered_set<std::string> seen;
    TaskResult result{TaskStatus::unavailable, "Aucun modèle IA connecté : exécution indisponible.", {}};
    for (const auto& id : request.agentIds) {
        if (id!="nexus" && !AgentRegistry::find(id)) return {TaskStatus::failed, "Agent inconnu : " + id, {}};
        if (seen.insert(id).second) result.selectedAgents.push_back(id);
    }
    if (!backend_ || !backend_->available()) return result;
    result.message.clear();
    try {
        for (const auto& id : result.selectedAgents) {
            if (!result.message.empty()) result.message += "\n";
            result.message += backend_->execute(musicalPrompt(request.prompt,id,request.musicalContext), id);
        }
        result.status = TaskStatus::completed;
    } catch (const std::exception& e) {
        result.status = TaskStatus::failed;
        result.message = e.what();
    } catch (...) {
        result.status = TaskStatus::failed;
        result.message = "Erreur inconnue du backend IA.";
    }
    return result;
}
}
