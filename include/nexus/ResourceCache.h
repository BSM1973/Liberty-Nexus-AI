#pragma once
#include <filesystem>
#include <memory>
#include <mutex>
#include <map>
#include <functional>
#include <cstdint>
namespace nexus {
// Non-realtime cache. Budget counts declared file bytes, not actual resident RAM.
class ResourceCache {
public:
    using Resource=std::shared_ptr<void>;
    explicit ResourceCache(std::uintmax_t budget, std::size_t capacity=2);
    Resource acquire(const std::filesystem::path&, const std::function<Resource()>& loader);
    void clearUnused();
    std::uintmax_t accountedBytes() const;
private:
    struct Entry { Resource value; std::uintmax_t bytes; std::uint64_t used; std::filesystem::file_time_type modified; };
    mutable std::mutex mutex_;
    std::map<std::filesystem::path,Entry> entries_;
    std::uintmax_t budget_, bytes_=0;
    std::size_t capacity_;
    std::uint64_t clock_=0;
};
}
