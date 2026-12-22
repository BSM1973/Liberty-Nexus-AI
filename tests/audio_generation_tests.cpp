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
int main(){
    const auto locked=finalizeGeneration(source);
    auto audio=renderNeuralAudio(locked);
    const auto reference=renderNeuralAudio(locked,nullptr,AudioSynthesisMode::reference);
    assert(reference.frames==audio.frames&&reference.wav!=audio.wav);
    verifyGeneratedAudio(reference);
    const std::string tone="TONE1\n0123 1230 2301 3012 1111 2222 3333\nEND";
    auto design=parseAudioToneDesign(tone);
    assert(design[0].color==0&&design[0].width==3&&design[6].filter==3);
    assert(audioTonePrompt("Warm narrow bass",locked.plan).find("Warm narrow bass")!=std::string::npos);
    assert(audioToneSummary(design).find("Sound design TONE1")!=std::string::npos);
    assert(audioToneGrammar().find("TONE1")!=std::string_view::npos);
    for(const auto& badTone:std::array<std::string,5>{tone+" ",tone.substr(0,43),"TONE0"+tone.substr(5),"TONE1\n4123"+tone.substr(10),"TONE1\n0123:"+tone.substr(11)})
        rejects([&]{parseAudioToneDesign(badTone);});
    const auto designed=renderDesignedAudio(locked,design);
    verifyGeneratedAudio(designed);
    const std::string instrumentText="INST1\n0123 1230 2301 3012 1111 2222 3333\nEND";
    auto instruments=parseInstrumentDesign(instrumentText);
    assert(serializeInstrumentDesign(instruments)==instrumentText);
    assert(instruments[0].excitation==0&&instruments[0].release==3&&instruments[6].body==3);
    assert(instrumentPrompt("Original instruments",locked.plan,design).find("Original instruments")!=std::string::npos);
    assert(instrumentSummary(instruments).find("Instruments INST1")!=std::string::npos);
    assert(instrumentGrammar().find("INST1")!=std::string_view::npos);
    for(const auto& badPatch:std::array<std::string,5>{instrumentText+" ",instrumentText.substr(0,43),
         "INST0"+instrumentText.substr(5),"INST1\n4123"+instrumentText.substr(10),"INST1\n0123:"+instrumentText.substr(11)})
        rejects([&]{parseInstrumentDesign(badPatch);});
    const auto instrumentMix=renderInstrumentAudio(locked,design,instruments);
    verifyGeneratedAudio(instrumentMix);
    assert(instrumentMix.frames==designed.frames&&instrumentMix.wav!=designed.wav);
    assert(renderInstrumentAudio(locked,design,instruments).wav==instrumentMix.wav);
    // Solo lane retains arrangement duration, isolates the instrument, and
    // demonstrates that all four generated controls affect actual samples.
    const auto solo=renderInstrumentAudio(locked,design,instruments,nullptr,1);
    verifyGeneratedAudio(solo);
    assert(solo.frames==instrumentMix.frames&&solo.wav!=instrumentMix.wav);
    auto unrelated=instruments;unrelated[1].body=(unrelated[1].body+1)%4;
    assert(renderInstrumentAudio(locked,design,unrelated,nullptr,1).wav==solo.wav);
    for(int lane=2;lane<=7;++lane){
        const auto isolated=renderInstrumentAudio(locked,design,instruments,nullptr,lane);
        verifyGeneratedAudio(isolated);
        assert(isolated.frames==instrumentMix.frames&&isolated.wav!=solo.wav);
    }
    for(int parameter=0;parameter<4;++parameter){
        auto changed=instruments;auto& patch=changed[0];
        switch(parameter){case 0:patch.excitation=3;break;case 1:patch.body=3;break;case 2:patch.motion=0;break;case 3:patch.release=0;break;}
        const auto modified=renderInstrumentAudio(locked,design,changed,nullptr,1);
        assert(modified.frames==solo.frames&&modified.wav!=solo.wav);
    }
    auto invalidInstrument=instruments;invalidInstrument[0].body=4;
    rejects([&]{renderInstrumentAudio(locked,design,invalidInstrument);});
    rejects([&]{serializeInstrumentDesign(invalidInstrument);});
    rejects([&]{renderInstrumentAudio(locked,design,instruments,nullptr,8);});
    std::atomic_bool instrumentsCancelled{true};bool instrumentStopped=false;
    try{renderInstrumentAudio(locked,design,instruments,&instrumentsCancelled);}catch(const std::runtime_error&){instrumentStopped=true;}
    assert(instrumentStopped);
    // TONE1 v0.5.2 measurements remain stable.
    assert(std::abs(designed.peak-.359283)<.00008&&std::abs(designed.rms-.0362494)<.00001);
    std::cout<<"INST1 fixture: frames="<<instrumentMix.frames<<" peak="<<instrumentMix.peak<<" rms="<<instrumentMix.rms<<"\n";

    assert(designed.frames==audio.frames&&designed.wav!=audio.wav);
    assert(renderDesignedAudio(locked,design).wav==designed.wav);
    // Each of the four controls changes actual PCM on an active chord lane.
    for(int parameter=0;parameter<4;++parameter){
        auto changed=design;
        auto& patch=changed[0];
        switch(parameter){case 0:patch.color=3;break;case 1:patch.filter=3;break;case 2:patch.attack=0;break;case 3:patch.width=0;break;}
        auto rendered=renderDesignedAudio(locked,changed);
        assert(rendered.frames==designed.frames&&rendered.wav!=designed.wav);
    }
    auto invalidTone=design;invalidTone[0].color=-1;
    rejects([&]{renderDesignedAudio(locked,invalidTone);});
    std::atomic_bool toneCancelled{true};
    bool toneStopped=false;try{renderDesignedAudio(locked,design,&toneCancelled);}catch(const std::runtime_error&){toneStopped=true;}
    assert(toneStopped);
    // Prior advanced renderer's measured output remains stable.
    assert(std::abs(audio.peak-.390778)<.00008&&std::abs(audio.rms-.0374655)<.00001);
    std::cout<<"TONE1 fixture: frames="<<designed.frames<<" peak="<<designed.peak<<" rms="<<designed.rms<<"\n";

    // v0.5.0 fixture measurements, tolerant of libm differences.
    assert(std::abs(reference.peak-.331879)<.00008);
    assert(std::abs(reference.rms-.0385978)<.00001);
    auto profiles=audioSynthesisProfiles(locked.plan);
    assert(profiles[0].attackScale>profiles[1].attackScale);
    assert(profiles[0].releaseScale>profiles[1].releaseScale);
    for(const auto& p:profiles){
        assert(p.brightness>.5&&p.brightness<1.6&&p.width>.5&&p.width<1.6);
        assert(p.attackScale>.3&&p.attackScale<2&&p.releaseScale>.3&&p.releaseScale<2.2);
    }
    auto neutral=locked.plan;
    (*neutral.style)[0]={0,0};const auto pop=audioSynthesisProfiles(neutral)[0];
    (*neutral.style)[0]={6,0};const auto cinematic=audioSynthesisProfiles(neutral)[0];
    assert(pop.brightness==cinematic.brightness&&pop.attackScale==cinematic.attackScale&&pop.width==cinematic.width);
    (*neutral.style)[0].strength=2;
    assert(audioSynthesisProfiles(neutral)[0].attackScale>cinematic.attackScale);
    (*neutral.style)[0].genre=8;
    rejects([&]{audioSynthesisProfiles(neutral);});
    // A changed model response cannot silently color a different locked score.
    auto mismatched=locked;mismatched.plan.bpm=132;
    rejects([&]{renderNeuralAudio(mismatched);});
    rejects([&]{renderNeuralAudio(locked,nullptr,static_cast<AudioSynthesisMode>(99));});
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
    std::cout<<"Audio fixture: frames="<<audio.frames<<" peak="<<audio.peak<<" rms="<<audio.rms<<" reference_rms="<<reference.rms<<" max_frames="<<different.frames<<"\n";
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
