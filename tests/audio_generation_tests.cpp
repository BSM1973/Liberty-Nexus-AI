#include "nexus/AudioGeneration.h"
#include <chrono>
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
int main(){
    const auto locked=finalizeGeneration(source);
    auto audio=renderNeuralAudio(locked);
    assert(audio.frames==32*audioGenerationSampleRate);
    assert(audio.wav.size()==44ull+audio.frames*4ull&&audio.peak>0&&audio.peak<.892&&audio.rms>0);
    verifyGeneratedAudio(audio);
    const auto duplicate=renderNeuralAudio(locked);
    assert(duplicate.wav==audio.wav&&duplicate.peak==audio.peak&&duplicate.rms==audio.rms);
    bool stereo=false;
    for(std::size_t i=44;i<audio.wav.size();i+=4)
        if(audio.wav[i]!=audio.wav[i+2]||audio.wav[i+1]!=audio.wav[i+3]){stereo=true;break;}
    assert(stereo);
    // Tempo, model-selected instruments and expression influence real PCM.
    auto other=source;other.replace(other.find("213230"),6,"000000");
    auto different=renderNeuralAudio(finalizeGeneration(other));
    assert(different.frames==audio.frames&&different.wav!=audio.wav);
    other=source;other.replace(other.find("1021"),4,"0000");
    different=renderNeuralAudio(finalizeGeneration(other));
    assert(different.wav!=audio.wav);
    other=source;other.replace(other.find("120"),3,"160");
    different=renderNeuralAudio(finalizeGeneration(other));
    assert(different.frames==24*audioGenerationSampleRate);
    other=source;other.replace(other.find("120"),3,"60");
    different=renderNeuralAudio(finalizeGeneration(other));
    assert(different.frames==audioGenerationMaxFrames&&different.wav.size()==12288044);
    std::cout<<"Audio fixture: frames="<<audio.frames<<" peak="<<audio.peak<<" rms="<<audio.rms<<" max_frames="<<different.frames<<"\n";
    // Reject malformed source MIDI, bad protocol and corrupted WAV.
    auto invalid=locked;invalid.midi[0]^=1;
    rejects([&]{renderNeuralAudio(invalid);});
    invalid=locked;invalid.plan.protocolVersion=8;
    rejects([&]{renderNeuralAudio(invalid);});
    auto bad=audio;bad.wav[24]^=1;
    rejects([&]{verifyGeneratedAudio(bad);});
    bad=audio;bad.wav.pop_back();
    rejects([&]{verifyGeneratedAudio(bad);});
    bad=audio;bad.wav[44]=255;bad.wav[45]=127;
    rejects([&]{verifyGeneratedAudio(bad);});
    bad=audio;std::fill(bad.wav.begin()+44,bad.wav.end(),0);
    rejects([&]{verifyGeneratedAudio(bad);});
    std::atomic_bool cancelled{true};
    bool stopped=false;try{renderNeuralAudio(locked,&cancelled);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    cancelled.store(false);stopped=false;
    std::thread cancel([&]{std::this_thread::sleep_for(std::chrono::milliseconds(2));cancelled.store(true);});
    try{renderNeuralAudio(locked,&cancelled);}catch(const std::runtime_error&){stopped=true;}
    cancel.join();assert(stopped);
}
