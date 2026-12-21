#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string plan="NEXUS1\n120\n0 M 60 64 0 90\n5 m 65 68 1 80\n7 s 67 72 2 100\n11 d 71 83 3 110\nEND";
unsigned read(const std::vector<std::uint8_t>& b,std::size_t& p,int n){
    unsigned v=0;while(n--){assert(p<b.size());v=(v<<8)|b[p++];}return v;
}
unsigned var(const std::vector<std::uint8_t>& b,std::size_t& p){
    unsigned v=0;for(int i=0;i<4;++i){auto n=read(b,p,1);v=(v<<7)|(n&127);if(!(n&128))return v;}assert(false);return 0;
}
}
int main(){
    auto p=parseGenerationPlan(plan);
    assert(p.bpm==120&&p.bars[1].quality==ChordQuality::minor&&p.bars[3].root==11&&p.bars[3].melody2==83);
    auto m=renderGeneration(p);
    assert(m.ppq==480&&m.endTick==7680&&!m.notes.empty());
    const std::array<TempoEvent,1> tempo{{{0,500000}}};
    const std::array<MeterSignature,1> meter{{{0,4,4}}};
    auto c=analyzeMusic(m.notes,m.ppq,meter,{},tempo);
    assert(c.arrangement.laneCount==4&&c.rhythm.percussionNotes>0&&c.endTick==7680);
    auto midi=encodeGeneratedMidi(m);
    assert(midi==encodeGeneratedMidi(renderGeneration(p)));
    // Independent minimal SMF reader verifies track boundaries, delta times, tempo,
    // meta event lengths, matched note-on/off pairs and exact note round-trip.
    std::size_t pos=0;assert(read(midi,pos,4)==0x4d546864&&read(midi,pos,4)==6);
    assert(read(midi,pos,2)==1&&read(midi,pos,2)==5&&read(midi,pos,2)==480);
    std::vector<MusicalNote> decoded;
    constexpr std::array<int,4> channels{1,2,3,10};
    for(int track=0;track<5;++track){
        assert(read(midi,pos,4)==0x4d54726b);const auto size=read(midi,pos,4);const auto end=pos+size;
        assert(end<=midi.size());unsigned tick=0;int program=-1;
        std::map<int,std::pair<int,int>> active;
        bool eot=false;
        while(pos<end){
            tick+=var(midi,pos);auto status=read(midi,pos,1);
            if(status==0xff){
                auto type=read(midi,pos,1),len=var(midi,pos);assert(pos+len<=end);
                if(type==0x51){assert(track==0&&len==3&&read(midi,pos,3)==500000);continue;}
                if(type==0x2f){assert(len==0&&tick==7680&&pos==end);eot=true;}
                pos+=len;continue;
            }
            assert(track>0&&int(status&15)+1==channels[track-1]);
            if((status&0xf0)==0xc0){program=read(midi,pos,1);continue;}
            auto pitch=read(midi,pos,1),velocity=read(midi,pos,1);
            if((status&0xf0)==0x90){assert(velocity&&active.emplace(pitch,std::pair{int(tick),int(velocity)}).second);}
            else{assert((status&0xf0)==0x80&&active.contains(pitch));auto [start,v]=active.at(pitch);
                decoded.push_back({int(pitch),v,start,int(tick)-start,channels[track-1],track,program});active.erase(pitch);}
        }
        assert(eot&&active.empty()&&pos==end);
    }
    assert(pos==midi.size()&&decoded.size()==m.notes.size());
    auto key=[](auto n){return std::tuple{n.track,n.channel,n.start,n.pitch,n.velocity,n.duration,n.program};};
    auto order=[&](auto a,auto b){return key(a)<key(b);};
    std::sort(decoded.begin(),decoded.end(),order);std::sort(m.notes.begin(),m.notes.end(),order);
    for(std::size_t i=0;i<decoded.size();++i)assert(key(decoded[i])==key(m.notes[i]));
    rejects([&]{parseGenerationPlan(plan.substr(0,plan.size()-3));});
    rejects([&]{parseGenerationPlan(plan+"\n");});
    rejects([&]{parseGenerationPlan("comment\n"+plan);});
    auto bad=plan;bad.replace(bad.find("0 M"),3,"12 M");rejects([&]{parseGenerationPlan(bad);});
    bad=plan;bad.replace(bad.find("60 64"),5,"59 64");rejects([&]{parseGenerationPlan(bad);});
    bad=plan;bad.replace(bad.find("120"),3,"-0");rejects([&]{parseGenerationPlan(bad);});
    bad=plan;bad.replace(bad.find("M"),1,"X");rejects([&]{parseGenerationPlan(bad);});
    auto invalid=p;invalid.bars[0].velocity=0;rejects([&]{renderGeneration(invalid);});
    auto duplicate=m;duplicate.notes.push_back(duplicate.notes.front());rejects([&]{encodeGeneratedMidi(duplicate);});
    auto outOfRange=m;outOfRange.notes.front().duration=999999;rejects([&]{encodeGeneratedMidi(outOfRange);});
    auto wrongTrack=m;wrongTrack.notes.front().track=0;rejects([&]{encodeGeneratedMidi(wrongTrack);});
    assert(generationPrompt("Compose en ré mineur","composer",c).find("Compose en ré mineur")!=std::string::npos);
    rejects([&]{generationPrompt("","nexus");});rejects([&]{generationPrompt(std::string(1001,'a'),"nexus");});
}
