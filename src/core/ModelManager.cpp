#include "nexus/ModelManager.h"
#include "nexus/AgentRegistry.h"
#include <fstream>
#include <stdexcept>
namespace nexus {
ModelInfo ModelManager::importModel(const std::filesystem::path& path) {
    auto canonical=std::filesystem::canonical(path);
    if(!std::filesystem::is_regular_file(canonical)) throw std::runtime_error("Fichier modèle invalide.");
    auto bytes=std::filesystem::file_size(canonical);
    std::ifstream in(canonical,std::ios::binary);
    char magic[4]{};
    if(bytes<24 || !in.read(magic,4) || std::string_view(magic,4)!="GGUF")
        throw std::runtime_error("En-tête GGUF invalide.");
    for(const auto& [id,model]:models_) if(model.path==canonical) return model;
    ModelInfo info{"model-"+std::to_string(nextId_++),canonical,bytes};
    models_.emplace(info.id,info);
    return info;
}
void ModelManager::assign(std::string_view agent,std::string_view model){
    if(agent!="nexus" && !AgentRegistry::find(agent)) throw std::runtime_error("Agent inconnu.");
    if(!models_.contains(std::string(model))) throw std::runtime_error("Modèle inconnu.");
    assignments_[std::string(agent)]=std::string(model);
}
bool ModelManager::remove(std::string_view model){
    auto id=std::string(model);
    if(!models_.erase(id)) return false;
    for(auto it=assignments_.begin();it!=assignments_.end();){
        if(it->second==id) it=assignments_.erase(it); else ++it;
    }
    return true;
}
std::optional<ModelInfo> ModelManager::assigned(std::string_view agent) const {
    auto it=assignments_.find(std::string(agent));
    if(it==assignments_.end()) return std::nullopt;
    return models_.at(it->second);
}
std::vector<ModelInfo> ModelManager::models() const {
    std::vector<ModelInfo> result;
    for(const auto& [id,model]:models_) result.push_back(model);
    return result;
}
}
