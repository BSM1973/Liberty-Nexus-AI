#include "nexus/ResourceCache.h"
#include <cassert>
#include <fstream>
#include <chrono>
#include <stdexcept>
int main(){
    namespace fs=std::filesystem;
    auto d=fs::temp_directory_path()/("nexus-cache-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    fs::create_directory(d);
    struct Cleanup{fs::path p;~Cleanup(){std::error_code e;fs::remove_all(p,e);}} cleanup{d};
    for(auto n:{"a","b"}){std::ofstream f(d/n);f<<"1234";}
    nexus::ResourceCache cache(4,1);int loads=0;
    auto loader=[&]()->nexus::ResourceCache::Resource{++loads;return std::make_shared<int>(42);};
    auto a=cache.acquire(d/"a",loader);auto same=cache.acquire(d/"a",loader);
    assert(a==same&&loads==1&&cache.accountedBytes()==4);
    bool rejected=false;try{cache.acquire(d/"b",loader);}catch(const std::exception&){rejected=true;}assert(rejected);
    a.reset();same.reset();auto b=cache.acquire(d/"b",loader);assert(loads==2);
    cache.clearUnused();assert(cache.accountedBytes()==4);b.reset();cache.clearUnused();assert(cache.accountedBytes()==0);
    auto x=cache.acquire(d/"a",loader);
    {std::ofstream file(d/"a",std::ios::trunc);file<<"12";}
    rejected=false;try{cache.acquire(d/"a",loader);}catch(const std::exception&){rejected=true;}
    assert(rejected&&cache.accountedBytes()==4);
    x.reset();auto refreshed=cache.acquire(d/"a",loader);assert(cache.accountedBytes()==2&&loads==4);
    refreshed.reset();cache.clearUnused();
    rejected=false;
    try{cache.acquire(d/"a",[&]()->nexus::ResourceCache::Resource{
        std::ofstream file(d/"a",std::ios::app);file<<"3";file.close();
        return std::make_shared<int>(43);
    });}catch(const std::exception&){rejected=true;}
    assert(rejected&&cache.accountedBytes()==0);
    rejected=false;try{cache.acquire(d/"a",[]()->nexus::ResourceCache::Resource{throw std::runtime_error("load failure");});}catch(const std::exception&){rejected=true;}
    assert(rejected&&cache.accountedBytes()==0);
    assert(cache.acquire(d/"a",loader)&&cache.accountedBytes()==3);
}
