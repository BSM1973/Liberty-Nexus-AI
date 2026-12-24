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
namespace {
// Exact PCM fixture: a single left impulse on one stem, other stems silent.
GeneratedAudio impulse(bool active,unsigned frames=96000){
    GeneratedAudio out;out.frames=frames;
    auto tag=[&](std::string_view s){out.wav.insert(out.wav.end(),s.begin(),s.end());};
    auto le=[&](unsigned v,int n){while(n--){out.wav.push_back(static_cast<std::uint8_t>(v));v>>=8;}};
    tag("RIFF");le(36+frames*4,4);tag("WAVEfmt ");le(16,4);le(1,2);le(2,2);
    le(48000,4);le(192000,4);le(4,2);le(16,2);tag("data");le(frames*4,4);
    for(unsigned i=0;i<frames*2;++i)le(active&&i==0?8192:0,2);
    out.peak=active?.25:0;out.rms=active?.25/std::sqrt(frames*2.0):0;
    return out;
}
GeneratedMultitrack impulseBank(){
    GeneratedMultitrack out;out.mix=impulse(true);
    for(std::size_t k=0;k<7;++k)out.stems[k]=impulse(k==0);
    out.active[0]=true;return out;
}
int sample(const GeneratedAudio& out,unsigned frame,int channel){
    const auto i=44+frame*4+channel*2;const int v=out.wav[i]+256*out.wav[i+1];return v>=32768?v-65536:v;
}
}
GeneratedAudio sine(double frequency,double amplitude,double phase=0){
    auto out=impulse(false,96000);double energy=0;
    for(unsigned i=0;i<out.frames;++i){
        const int v=static_cast<int>(std::lround(32768*amplitude*std::sin(2*3.14159265358979323846*frequency*i/48000+phase)));
        for(unsigned ch=0;ch<2;++ch){unsigned k=44+4*i+2*ch;out.wav[k]=static_cast<std::uint8_t>(v);out.wav[k+1]=static_cast<std::uint8_t>(static_cast<unsigned>(v)>>8);}
        const double x=v/32768.0;out.peak=std::max(out.peak,std::abs(x));energy+=x*x;
    }
    out.rms=std::sqrt(energy/out.frames);return out;
}
int main(){
    const auto tone=sine(997,.1);
    auto a=analyzeAudio(tone);
    assert(std::abs(a.lufs+20)<.15);
    assert(std::abs(a.crestDb-3.01)<.03);
    assert(a.bands[2]+a.bands[3]>.95);
    auto high=analyzeAudio(sine(12000,.7,3.14159265358979323846/4));
    assert(high.truePeak>.65&&high.truePeak<.85);
    assert(!std::isfinite(analyzeAudio(impulse(false)).lufs));
    auto bass=analyzeAudio(sine(70,.1));assert(bass.bands[0]>.85);
    const auto locked=finalizeGeneration(source);
    auto timbre=parseAudioToneDesign("TONE1\n0123 1230 2301 3012 1111 2222 3333\nEND");
    auto inst=parseInstrumentDesign("INST1\n0123 1230 2301 3012 1111 2222 3333\nEND");
    const auto raw=renderMultitrackAudio(locked,timbre,inst);
    const auto bank=mixAndMasterSpatialMultitrack(raw,MixDesign{},SpatialDesign{},120);
    const std::string plan="MASTER1\n00\nEND";
    const auto master=parseMasterDesign(plan);
    assert(serializeMasterDesign(master)==plan);
    assert(masterPrompt("Quiet master",bank).find("Potential shared-band overlaps")!=std::string::npos);
    for(auto invalid:{std::string("MASTER1\n40\nEND"),plan+" ",std::string("MASTER0\n00\nEND")})rejects([&]{parseMasterDesign(invalid);});
    auto out=masterAnalyzedMultitrack(bank,master);
    auto measured=analyzeAudio(out.mix);verifyGeneratedMultitrack(out);
    assert(out.provenance&&out.provenance->frames==raw.mix.frames&&out.provenance->bpm==locked.music.bpm);
    assert(out.mix.frames==bank.mix.frames&&out.professional&&out.spatial&&out.mastering);
    assert(out.active==bank.active&&out.professionalGain>0&&out.professionalGain<=2);
    assert(measured.truePeak<=std::pow(10.,-3./20)&&measured.lufs<=-22.95);
    for(unsigned i=0;i<out.mix.frames;++i)for(int ch=0;ch<2;++ch){int sum=0;for(auto& stem:out.stems)sum+=sample(stem,i,ch);assert(sum==sample(out.mix,i,ch));}
    rejects([&]{masterAnalyzedMultitrack(raw,master);});
    rejects([&]{masterAnalyzedMultitrack(out,master);});
    const auto savedGain=out.professionalGain;out.professionalGain=3;rejects([&]{verifyGeneratedMultitrack(out);});out.professionalGain=savedGain;
    const auto root=std::filesystem::temp_directory_path()/("nexus-master-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{root};
    const auto folder=exportMultitrackAudio(out,root);std::ifstream manifest(folder/"manifest.txt");const std::string text((std::istreambuf_iterator<char>(manifest)),{});
    assert(text.find(plan)!=std::string::npos&&text.find("LUFS-I=")!=std::string::npos);
    std::atomic_bool cancelled{true};bool stopped=false;try{analyzeAudio(tone,&cancelled);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    std::cout<<"997Hz: "<<analysisSummary(a)<<"\nMASTER1: "<<analysisSummary(measured)<<" exact PCM sum verified\n";
}
