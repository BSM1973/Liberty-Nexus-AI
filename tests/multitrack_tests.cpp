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
    auto bank=renderMultitrackAudio(locked,tone,inst);
    verifyGeneratedMultitrack(bank);
    assert(bank.mix.frames==1536000&&std::count(bank.active.begin(),bank.active.end(),true)==7);
    const auto pcm=[](const GeneratedAudio& audio,std::size_t offset){
        const int raw=audio.wav[offset]+256*audio.wav[offset+1];
        return raw>=32768?raw-65536:raw;
    };
    const auto old=renderInstrumentAudio(locked,tone,inst);
    for(std::size_t i=44;i<bank.mix.wav.size();i+=2){
        int sum=0;for(const auto& stem:bank.stems)sum+=pcm(stem,i);
        assert(sum==pcm(bank.mix,i));
        if(bank.gain==1)assert(std::abs(sum-pcm(old,i))<=5);
    }
    bank.stems[0].wav[44]^=1;rejects([&]{verifyGeneratedMultitrack(bank);});bank.stems[0].wav[44]^=1;
    bank.active[0]=false;rejects([&]{verifyGeneratedMultitrack(bank);});bank.active[0]=true;
    ++bank.stems[0].frames;rejects([&]{verifyGeneratedMultitrack(bank);});--bank.stems[0].frames;
    const auto gain=bank.gain;bank.gain=0;rejects([&]{verifyGeneratedMultitrack(bank);});bank.gain=gain;
    auto sparse=locked;
    for(auto& sec:*sparse.plan.arrangement)for(auto& cell:sec.cells)cell.layers=8;
    for(auto& sec:sparse.plan.orchestration->sections)sec.layers=0;
    sparse.plan.orchestration->sections[0].layers=1;
    sparse.music=renderGeneration(sparse.plan);sparse.midi=encodeGeneratedMidi(sparse.music);
    const auto drums=renderMultitrackAudio(sparse,tone,inst);
    verifyGeneratedMultitrack(drums);
    assert(std::count(drums.active.begin(),drums.active.end(),true)==2&&drums.active[3]&&drums.active[4]);
    for(std::size_t i=44;i<drums.mix.wav.size();i+=2)assert(pcm(drums.stems[3],i)+pcm(drums.stems[4],i)==pcm(drums.mix,i));
    rejects([&]{verifyGeneratedAudio(drums.stems[0]);});
    const auto root=std::filesystem::temp_directory_path()/("nexus-stems-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{root};
    std::filesystem::create_directory(root/"Nexus-Stems-1");
    std::ofstream(root/"Nexus-Stems-1"/"sentinel")<<"keep";
    std::ofstream(root/"Nexus-Stems-2")<<"keep";
    const auto folder=exportMultitrackAudio(bank,root);
    assert(folder==root/"Nexus-Stems-3");
    assert(std::filesystem::exists(root/"Nexus-Stems-1"/"sentinel"));
    assert(std::filesystem::is_regular_file(root/"Nexus-Stems-2"));
    const std::array names{"01-Accords.wav","02-Basse.wav","03-Melodie.wav","04-Batterie.wav","05-Cordes.wav","06-Bois.wav","07-Cuivres.wav"};
    const auto read=[](const std::filesystem::path& path){std::ifstream f(path,std::ios::binary);return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(f),{});};
    assert(read(folder/"00-Mix.wav")==bank.mix.wav);
    for(std::size_t i=0;i<names.size();++i)assert(read(folder/names[i])==bank.stems[i].wav);
    assert(std::filesystem::file_size(folder/"manifest.txt")>0);
    std::atomic_bool cancelled{true};
    bool stopped=false;try{exportMultitrackAudio(bank,root,&cancelled);}catch(const std::runtime_error&){stopped=true;}
    assert(stopped&&!std::filesystem::exists(root/"Nexus-Stems-4"));
    stopped=false;try{renderMultitrackAudio(locked,tone,inst,&cancelled);}catch(const std::runtime_error&){stopped=true;}
    assert(stopped);
    std::cout<<"Multitrack: frames="<<bank.mix.frames<<" active=7 shared_gain="<<bank.gain<<" peak="<<bank.mix.peak<<" exact reconstruction verified\n";
}
