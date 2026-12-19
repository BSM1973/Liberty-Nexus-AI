#include "nexus/GgufModel.h"
#include <iostream>
#include <chrono>
#include <string_view>
int main(int argc,char** argv){
    if(argc!=2 && argc!=3) return 2;
    if(argc==3 && std::string_view(argv[2])!="cpu" && std::string_view(argv[2])!="auto") return 2;
    const auto mode=argc==3 && std::string_view(argv[2])=="cpu" ? nexus::ComputeMode::cpu : nexus::ComputeMode::automatic;
    const auto start=std::chrono::steady_clock::now();
    try {
        nexus::LocalInference backend(nexus::makeGgufModel({}, {}, mode));
        backend.load(argv[1]);
        auto result=nexus::NeuralCoordinator(&backend).submit({"Suggest a chord progression in C major.",{"composer"}});
        if(result.status!=nexus::TaskStatus::completed || result.message.empty()) return 1;
        std::cout<<"GPU offload supported: "<<nexus::gpuOffloadAvailable()<<"\n"<<result.message<<"\nElapsed ms: "<<std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now()-start).count()<<"\n";
        return 0;
    } catch(const std::exception& e){ std::cerr<<e.what()<<"\n"; return 1; }
}
