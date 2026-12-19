#include "nexus/ResourceCache.h"
#include <stdexcept>
namespace nexus {
ResourceCache::ResourceCache(std::uintmax_t budget,std::size_t capacity):budget_(budget),capacity_(capacity){}
ResourceCache::Resource ResourceCache::acquire(const std::filesystem::path& path,const std::function<Resource()>& loader){
    auto key=std::filesystem::canonical(path);
    auto size=std::filesystem::file_size(key);
    std::lock_guard lock(mutex_);
    if(auto it=entries_.find(key);it!=entries_.end()){
        it->second.used=++clock_;return it->second.value;
    }
    if(!size||size>budget_||!capacity_)throw std::runtime_error("Budget modèle dépassé.");
    while(entries_.size()>=capacity_||bytes_>budget_-size){
        auto victim=entries_.end();
        for(auto it=entries_.begin();it!=entries_.end();++it)
            if(it->second.value.use_count()==1&&(victim==entries_.end()||it->second.used<victim->second.used))victim=it;
        if(victim==entries_.end())throw std::runtime_error("Ressources neuronales occupées.");
        bytes_-=victim->second.bytes;entries_.erase(victim);
    }
    auto value=loader();
    if(!value)throw std::runtime_error("Chargement modèle impossible.");
    entries_.emplace(key,Entry{value,size,++clock_});bytes_+=size;
    return value;
}
void ResourceCache::clearUnused(){
    std::lock_guard lock(mutex_);
    for(auto it=entries_.begin();it!=entries_.end();)
        if(it->second.value.use_count()==1){bytes_-=it->second.bytes;it=entries_.erase(it);}else ++it;
}
std::uintmax_t ResourceCache::accountedBytes() const {std::lock_guard lock(mutex_);return bytes_;}
}
