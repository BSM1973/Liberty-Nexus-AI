#include "nexus/AudioGeneration.h"
#include <chrono>
#include <cmath>
#include <thread>
#include <iostream>
#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS9\nSTYLE\n62 22 31 00\nGOALS\n4105\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 48:1 62:1 64:2 | 95:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\n"
    "ORCH\n213230\n10 31 72 00\nEXPR\n012301\n1021 2130 3232 0200\nALT\n1111 1234 4321 1234\nEND";
}
#include <fstream>
#include <iterator>
int main(){
    const auto locked=finalizeGeneration(source);
    const auto tone=parseAudioToneDesign("TONE1\n0123 1230 2301 3012 1111 2222 3333\nEND");
    const auto inst=parseInstrumentDesign("INST1\n0123 1230 2301 3012 1111 2222 3333\nEND");
    const auto raw=renderMultitrackAudio(locked,tone,inst);
    const std::string plan="MIX1\n0131 2132 3200 2113 1301 2120 1232\n23\nEND";
    const auto mix=parseMixDesign(plan);
    assert(serializeMixDesign(mix)==plan&&mix.target==2&&mix.ceiling==3);
    assert(mixPrompt("Warm mix",raw).find("Measured master")!=std::string::npos);
    assert(mixGrammar().find("MIX1")!=std::string_view::npos);
    for(const auto& bad:std::array<std::string,5>{plan+" ",plan.substr(0,45),"MIX0"+plan.substr(4),"MIX1\n4"+plan.substr(6),plan.substr(0,39)+" "+plan.substr(40)})
        rejects([&]{parseMixDesign(bad);});
    auto mastered=mixAndMasterMultitrack(raw,mix);
    verifyGeneratedMultitrack(mastered);
    assert(mastered.mix.frames==raw.mix.frames&&mastered.mix.wav!=raw.mix.wav);
    assert(mastered.mastering&&serializeMixDesign(*mastered.mastering)==plan);
    assert(mastered.mix.peak<=std::pow(10.,-1./20)+1./32768);
    assert(mastered.mix.rms<=std::pow(10.,-16./20)+.0002);
    assert(mastered.active==raw.active&&mastered.gain>0&&mastered.gain<=4);
    mastered.mastering->target=4;rejects([&]{verifyGeneratedMultitrack(mastered);});mastered.mastering=mix;
    if(mastered.mix.peak>.51){mastered.mastering->ceiling=0;rejects([&]{verifyGeneratedMultitrack(mastered);});mastered.mastering=mix;}
    const auto pcm=[](const GeneratedAudio& audio,std::size_t offset){const int v=audio.wav[offset]+256*audio.wav[offset+1];return v>=32768?v-65536:v;};
    for(std::size_t i=44;i<mastered.mix.wav.size();i+=2){
        int sum=0;for(const auto& stem:mastered.stems)sum+=pcm(stem,i);
        assert(sum==pcm(mastered.mix,i));
    }
    const auto neutral=parseMixDesign("MIX1\n2110 2110 2110 2110 2110 2110 2110\n03\nEND");
    const auto baseline=mixAndMasterMultitrack(raw,neutral);
    for(int param=0;param<4;++param){
        auto changed=neutral;auto& p=changed.tracks[0];
        switch(param){case 0:p.gain=0;break;case 1:p.balance=3;break;case 2:p.eq=3;break;case 3:p.compression=3;break;}
        auto result=mixAndMasterMultitrack(raw,changed);
        assert(result.stems[0].wav!=baseline.stems[0].wav);
    }
    auto quieter=mix;quieter.ceiling=0;
    auto quiet=mixAndMasterMultitrack(raw,quieter);
    assert(quiet.mix.peak<=std::pow(10.,-6./20)+1./32768);
    auto invalid=mix;invalid.target=4;rejects([&]{serializeMixDesign(invalid);});
    rejects([&]{mixAndMasterMultitrack(raw,invalid);});
    auto sparse=locked;
    for(auto& sec:*sparse.plan.arrangement)for(auto& cell:sec.cells)cell.layers=8;
    for(auto& sec:sparse.plan.orchestration->sections)sec.layers=0;
    sparse.plan.orchestration->sections[0].layers=1;
    sparse.music=renderGeneration(sparse.plan);sparse.midi=encodeGeneratedMidi(sparse.music);
    const auto silent=mixAndMasterMultitrack(renderMultitrackAudio(sparse,tone,inst),mix);
    assert(!silent.active[0]&&silent.stems[0].peak==0&&silent.stems[0].frames==silent.mix.frames);
    const auto root=std::filesystem::temp_directory_path()/("nexus-mix-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{root};
    const auto folder=exportMultitrackAudio(mastered,root);
    std::ifstream manifest(folder/"manifest.txt");const std::string text((std::istreambuf_iterator<char>(manifest)),{});
    assert(text.find(plan)!=std::string::npos&&text.find("Master RMS dBFS=")!=std::string::npos);
    std::atomic_bool cancelled{true};bool stopped=false;
    try{mixAndMasterMultitrack(raw,mix,&cancelled);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    std::cout<<"MIX1 fixture: frames="<<mastered.mix.frames<<" peak="<<mastered.mix.peak<<" rms="<<mastered.mix.rms<<" gain="<<mastered.gain<<" exact PCM sum verified\n";
}
