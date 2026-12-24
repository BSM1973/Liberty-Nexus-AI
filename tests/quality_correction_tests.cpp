#include "nexus/AudioGeneration.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <chrono>
#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
GeneratedAudio fixture(double hz,double amplitude,bool burst=false){
    GeneratedAudio out;out.frames=48000;
    auto tag=[&](std::string_view s){out.wav.insert(out.wav.end(),s.begin(),s.end());};
    auto le=[&](unsigned v,int n){while(n--){out.wav.push_back(static_cast<std::uint8_t>(v));v>>=8;}};
    tag("RIFF");le(36+out.frames*4,4);tag("WAVEfmt ");le(16,4);le(1,2);le(2,2);
    le(48000,4);le(192000,4);le(4,2);le(16,2);tag("data");le(out.frames*4,4);
    double energy=0;
    for(unsigned i=0;i<out.frames;++i){
        const auto v=static_cast<int>(std::lround(32768*amplitude*(burst&&i>=4800?.05:1.)*std::sin(2*3.14159265358979323846*hz*i/48000)));
        le(static_cast<unsigned>(v),2);le(static_cast<unsigned>(v),2);
        const auto x=v/32768.;energy+=x*x;out.peak=std::max(out.peak,std::abs(x));
    }
    out.rms=std::sqrt(energy/out.frames);return out;
}
GeneratedMultitrack bank(double hz,double amplitude,bool burst=false){
    GeneratedMultitrack b;b.mix=fixture(hz,amplitude,burst);b.stems[0]=b.mix;b.active[0]=true;
    for(unsigned k=1;k<7;++k)b.stems[k]=fixture(0,0);
    b.mastering=MixDesign{};b.mastering->target=3;b.mastering->ceiling=3;
    b.professional=MasterDesign{3,3};return b;
}
}
int main(){
    const std::string plan="QUALITY1\n3000 0000 0000 0000 0000 0000 0000\n31\nEND";
    auto cut=parseQualityDesign(plan);assert(serializeQualityDesign(cut)==plan);
    for(auto invalid:{plan+" ",std::string("QUALITY1\n4000 0000 0000 0000 0000 0000 0000\n31\nEND"),std::string("QUALITY1\n3000x0000 0000 0000 0000 0000 0000\n31\nEND")})rejects([&]{parseQualityDesign(invalid);});
    auto input=bank(70,.2);
    assert(qualityPrompt("Clean low frequencies",input).find("Potential shared-band overlaps")!=std::string::npos);
    auto neutral=correctAudioQuality(input,QualityDesign{});verifyGeneratedMultitrack(neutral);assert(neutral.mix.wav==input.mix.wav);
    auto reduced=correctAudioQuality(input,cut);verifyGeneratedMultitrack(reduced);
    assert(reduced.mix.rms<input.mix.rms*.7&&reduced.mix.frames==input.mix.frames&&reduced.active==input.active);
    assert(reduced.mix.wav==reduced.stems[0].wav);
    auto compressedPlan=QualityDesign{};compressedPlan.tracks[0].compression=3;
    auto compressed=correctAudioQuality(input,compressedPlan);assert(compressed.mix.rms<input.mix.rms*.8);
    auto two=bank(997,.3,true);two.stems[1]=two.stems[0];two.active[1]=true;
    for(unsigned i=44;i<two.mix.wav.size();i+=2){
        const int u=two.mix.wav[i]+256*two.mix.wav[i+1];const int v=2*(u>=32768?u-65536:u);
        two.mix.wav[i]=static_cast<std::uint8_t>(v);two.mix.wav[i+1]=static_cast<std::uint8_t>(static_cast<unsigned>(v)>>8);
    }
    two.mix.peak*=2;two.mix.rms*=2;verifyGeneratedMultitrack(two);
    auto shared=QualityDesign{};shared.ceiling=0;
    auto linked=correctAudioQuality(two,shared);verifyGeneratedMultitrack(linked);
    assert(linked.active==two.active&&linked.stems[0].wav==linked.stems[1].wav&&linked.limiterMinGain<1);
    auto burst=bank(997,.7,true);auto lim=QualityDesign{};lim.ceiling=0;
    auto limited=correctAudioQuality(burst,lim);auto measured=analyzeAudio(limited.mix);
    assert(limited.limiterMinGain<.9&&measured.truePeak<=std::pow(10.,-6./20)&&limited.qualityGain<=1);
    verifyGeneratedMultitrack(limited);
    assert(limited.mix.wav==limited.stems[0].wav&&limited.mix.frames==burst.mix.frames);
    rejects([&]{correctAudioQuality(limited,lim);});
    auto invalid=limited;invalid.qualityGain=2;rejects([&]{verifyGeneratedMultitrack(invalid);});
    invalid=limited;invalid.quality.reset();rejects([&]{verifyGeneratedMultitrack(invalid);});
    auto unmastered=input;unmastered.professional.reset();rejects([&]{correctAudioQuality(unmastered,lim);});
    std::atomic_bool cancel{true};bool stopped=false;try{correctAudioQuality(input,lim,&cancel);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    auto root=std::filesystem::temp_directory_path()/("nexus-quality-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{root};
    const auto path=exportMultitrackAudio(limited,root);std::ifstream f(path/"manifest.txt");const std::string manifest((std::istreambuf_iterator<char>(f)),{});
    assert(manifest.find(serializeQualityDesign(lim))!=std::string::npos&&manifest.find("Limiter minimum gain=")!=std::string::npos);
    // Full production sequence using a non-musical sine fixture; all stages
    // must preserve render provenance, duration, and sample-exact reconstruction.
    auto raw=bank(997,.2);raw.mastering.reset();raw.professional.reset();
    raw.provenance=AudioRenderProvenance{AudioToneDesign{},InstrumentDesign{},raw.mix.frames,120};
    rejects([&]{verifyFinalAudio(raw);});
    auto mixed=mixAndMasterSpatialMultitrack(raw,MixDesign{},SpatialDesign{},120);
    rejects([&]{mixAndMasterMultitrack(mixed,MixDesign{});});
    rejects([&]{verifyFinalAudio(mixed);});
    auto mastered=masterAnalyzedMultitrack(mixed,MasterDesign{});
    rejects([&]{verifyFinalAudio(mastered);});
    auto locked=correctAudioQuality(mastered,QualityDesign{});
    const auto report=verifyFinalAudio(locked);assert(std::isfinite(report.lufs)&&locked.mix.frames==raw.mix.frames);
    assert(locked.provenance&&locked.provenance->bpm==120);
    auto tampered=locked;tampered.provenance.reset();rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.provenance->frames++;rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.provenance->bpm=121;rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.provenance->tone[0].color=4;rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.provenance->instruments[0].body=-1;rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.spatial.reset();tampered.spatialBpm=0;rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.mix.wav[24]^=1;rejects([&]{verifyFinalAudio(tampered);});
    tampered=locked;tampered.stems[0].wav[45]^=1;rejects([&]{verifyFinalAudio(tampered);});
    stopped=false;try{verifyFinalAudio(locked,&cancel);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    auto finalPath=exportMultitrackAudio(locked,root);
    std::ifstream finalFile(finalPath/"manifest.txt");const std::string finalManifest((std::istreambuf_iterator<char>(finalFile)),{});
    for(auto marker:{"Final audio gate=PASS","Human audio qualification=PENDING","TONE1","INST1","MIX1","SPACE1","MASTER1","QUALITY1"})
        assert(finalManifest.find(marker)!=std::string::npos);
    std::ifstream finalWav(finalPath/"00-Mix.wav",std::ios::binary);
    const std::vector<std::uint8_t> diskBytes((std::istreambuf_iterator<char>(finalWav)),{});
    assert(diskBytes==locked.mix.wav);
    const auto count=std::distance(std::filesystem::directory_iterator(root),std::filesystem::directory_iterator{});
    stopped=false;try{exportMultitrackAudio(locked,root,&cancel);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    assert(count==std::distance(std::filesystem::directory_iterator(root),std::filesystem::directory_iterator{}));
    std::cout<<"Final lock: "<<analysisSummary(report)<<"\n";
    std::cout<<"EQ RMS ratio="<<reduced.mix.rms/input.mix.rms<<" compression RMS ratio="<<compressed.mix.rms/input.mix.rms<<" limiter min gain="<<limited.limiterMinGain<<" "<<analysisSummary(measured)<<"\n";
}
