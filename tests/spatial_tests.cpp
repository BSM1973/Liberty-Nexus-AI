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
int main(){
    const auto raw=impulseBank();verifyGeneratedMultitrack(raw);
    MixDesign mix;SpatialDesign dry;
    const auto old=mixAndMasterMultitrack(raw,mix);
    const auto bypass=mixAndMasterSpatialMultitrack(raw,mix,dry,120);
    assert(old.mix.wav==bypass.mix.wav&&bypass.spatial&&bypass.spatialBpm==120);
    const std::string plan="SPACE1\n3213 0010 2112 1010 3323 2312 1231\n23\nEND";
    const auto spatial=parseSpatialDesign(plan);
    assert(serializeSpatialDesign(spatial)==plan&&spatial.room==2&&spatial.division==3);
    assert(spatialPrompt("Wide room",120,mix,raw).find("BPM=120")!=std::string::npos);
    for(const auto& bad:std::array<std::string,5>{plan+" ",plan.substr(0,47),"SPACE0"+plan.substr(6),"SPACE1\n4"+plan.substr(8),plan.substr(0,41)+" "+plan.substr(42)})
        rejects([&]{parseSpatialDesign(bad);});
    auto echo=dry;echo.tracks[0].delay=3;echo.division=1;
    const auto delayed=mixAndMasterSpatialMultitrack(raw,mix,echo,120);
    assert(sample(delayed.mix,12000,0)!=0&&sample(delayed.mix,11999,0)==0);
    assert(sample(delayed.mix,24000,1)!=0);
    const auto slow=mixAndMasterSpatialMultitrack(raw,mix,echo,60);
    assert(sample(slow.mix,24000,0)!=0&&sample(slow.mix,12000,0)==0);
    auto room=dry;room.tracks[0].reverb=3;
    const auto reverbed=mixAndMasterSpatialMultitrack(raw,mix,room,120);
    assert(sample(reverbed.mix,1426,0)!=0&&sample(reverbed.mix,1425,0)==0);
    room.room=3;const auto large=mixAndMasterSpatialMultitrack(raw,mix,room,120);
    assert(large.mix.wav!=reverbed.mix.wav);
    auto narrow=dry;narrow.tracks[0].width=0;
    const auto narrowed=mixAndMasterSpatialMultitrack(raw,mix,narrow,120);
    assert(sample(narrowed.mix,0,1)>0&&sample(old.mix,0,1)==0);
    auto distant=dry;distant.tracks[0].depth=3;
    const auto far=mixAndMasterSpatialMultitrack(raw,mix,distant,120);
    assert(sample(far.mix,1,0)!=0&&sample(old.mix,1,0)==0);
    for(unsigned i=0;i<delayed.mix.frames;++i)for(int ch=0;ch<2;++ch){
        int sum=0;for(auto& stem:delayed.stems)sum+=sample(stem,i,ch);
        assert(sum==sample(delayed.mix,i,ch));
    }
    assert(sample(delayed.mix,delayed.mix.frames-1,0)==0&&sample(delayed.mix,delayed.mix.frames-1,1)==0);
    assert(delayed.active==raw.active&&delayed.stems[1].peak==0);
    auto invalid=spatial;invalid.tracks[0].reverb=4;rejects([&]{serializeSpatialDesign(invalid);});
    rejects([&]{mixAndMasterSpatialMultitrack(raw,mix,spatial,0);});
    rejects([&]{mixAndMasterSpatialMultitrack(raw,mix,invalid,120);});
    std::atomic_bool cancelled{true};bool stopped=false;
    try{mixAndMasterSpatialMultitrack(raw,mix,spatial,120,&cancelled);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    const auto locked=finalizeGeneration(source);
    const auto tone=parseAudioToneDesign("TONE1\n0123 1230 2301 3012 1111 2222 3333\nEND");
    const auto inst=parseInstrumentDesign("INST1\n0123 1230 2301 3012 1111 2222 3333\nEND");
    const auto music=renderMultitrackAudio(locked,tone,inst);
    const auto dryMusic=mixAndMasterMultitrack(music,mix);
    auto final=mixAndMasterSpatialMultitrack(music,mix,spatial,locked.plan.bpm);
    verifyGeneratedMultitrack(final);
    assert(final.mix.frames==music.mix.frames&&final.mix.wav!=dryMusic.mix.wav&&final.active==music.active);
    final.spatialBpm=0;rejects([&]{verifyGeneratedMultitrack(final);});final.spatialBpm=120;
    const auto root=std::filesystem::temp_directory_path()/("nexus-space-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(root));
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} cleanup{root};
    const auto folder=exportMultitrackAudio(final,root);std::ifstream manifest(folder/"manifest.txt");
    const std::string text((std::istreambuf_iterator<char>(manifest)),{});
    assert(text.find(plan)!=std::string::npos&&text.find("Spatial BPM=120")!=std::string::npos);
    std::cout<<"SPACE1 fixture: frames="<<final.mix.frames<<" peak="<<final.mix.peak<<" rms="<<final.mix.rms<<" exact PCM sum, delay timing and bypass verified\n";
}
