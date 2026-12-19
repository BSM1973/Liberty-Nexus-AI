#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>
#include <cstdint>
namespace nexus {
struct ModelInfo {
    std::string id;
    std::filesystem::path path;
    std::uintmax_t bytes;
};
class ModelManager {
public:
    // Control thread only. Registers external files without copying or downloading.
    ModelInfo importModel(const std::filesystem::path&);
    void assign(std::string_view agent, std::string_view model);
    bool remove(std::string_view model);
    std::optional<ModelInfo> assigned(std::string_view agent) const;
    std::vector<ModelInfo> models() const;
private:
    std::map<std::string, ModelInfo> models_;
    std::map<std::string, std::string> assignments_;
    std::uint64_t nextId_=1;
};
}
