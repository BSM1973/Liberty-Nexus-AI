#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS6\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 48:1 62:1 64:2 | 95:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\n"
    "ORCH\n213230\n10 31 72 00\nEND";
unsigned read(const std::vector<std::uint8_t>& b,std::size_t& p,int n){
    unsigned v=0;while(n--){assert(p<b.size());v=(v<<8)|b[p++];}return v;
}
unsigned var(const std::vector<std::uint8_t>& b,std::size_t& p){
    unsigned v=0;for(int i=0;i<4;++i){auto n=read(b,p,1);v=(v<<7)|(n&127);if(!(n&128))return v;}assert(false);return 0;
}
}
int main(){
    auto p=parseGenerationPlan(source);assert(p.protocolVersion==6&&p.orchestration);
    const auto m=renderGeneration(p);
    const std::array<int,7> programs{24,33,73,-1,42,73,56};
    const std::array<int,7> channels{1,2,3,10,4,5,6};
    assert(m.trackPrograms&&*m.trackPrograms==programs&&m.endTick==30720);
    assert(generatedOrchestrationSummary(p).find("Cello")!=std::string::npos);
    auto has=[&](int track,int tick,int pitch,int velocity,int duration){
        return std::any_of(m.notes.begin(),m.notes.end(),[&](auto n){return n.track==track&&n.start==tick&&
            n.pitch==pitch&&n.velocity==velocity&&n.duration==duration&&n.program==programs[track-1]&&n.channel==channels[track-1];});
    };
    assert(has(1,0,48,70,960)&&has(5,0,36,58,960)); // soft cello low register
    assert(has(3,7680,60,90,240)&&has(6,7680,60,82,240)); // folded flute, doubled melody
    assert(has(7,23040-1920,60,90,240)); // chorus last source bar, high trumpet
    for(auto n:m.notes){
        assert(n.track>=1&&n.track<=7&&n.channel==channels[n.track-1]&&n.program==programs[n.track-1]);
        if(n.track>4)assert(n.start<23040);
    }
    auto midi=encodeGeneratedMidi(m);assert(midi==encodeGeneratedMidi(renderGeneration(p)));
    std::size_t pos=0;assert(read(midi,pos,4)==0x4d546864&&read(midi,pos,4)==6);
    assert(read(midi,pos,2)==1&&read(midi,pos,2)==8&&read(midi,pos,2)==480);
    assert(read(midi,pos,4)==0x4d54726b);const auto conductor=read(midi,pos,4);pos+=conductor;
    std::vector<MusicalNote> decoded;
    for(int track=1;track<=7;++track){
        assert(read(midi,pos,4)==0x4d54726b);const auto bytes=read(midi,pos,4);const auto end=pos+bytes;
        assert(end<=midi.size());unsigned tick=0;int program=-1;bool eot=false;
        std::map<int,std::pair<int,int>> active;
        while(pos<end){
            tick+=var(midi,pos);auto status=read(midi,pos,1);
            if(status==0xff){auto type=read(midi,pos,1),len=var(midi,pos);assert(pos+len<=end);
                if(type==0x2f){assert(len==0&&tick==30720&&pos==end);eot=true;}pos+=len;continue;}
            assert(int(status&15)+1==channels[track-1]);
            if((status&0xf0)==0xc0){program=read(midi,pos,1);continue;}
            auto pitch=read(midi,pos,1),velocity=read(midi,pos,1);
            if((status&0xf0)==0x90){assert(velocity&&active.emplace(pitch,std::pair{int(tick),int(velocity)}).second);}
            else{assert((status&0xf0)==0x80&&active.contains(pitch));auto [start,v]=active.at(pitch);
                decoded.push_back({int(pitch),v,start,int(tick)-start,channels[track-1],track,program});active.erase(pitch);}
        }
        assert(eot&&active.empty()&&program==programs[track-1]);
    }
    assert(pos==midi.size()&&decoded.size()==m.notes.size());
    auto key=[](auto n){return std::tuple{n.track,n.channel,n.start,n.pitch,n.velocity,n.duration,n.program};};
    auto cmp=[&](auto x,auto y){return key(x)<key(y);};
    auto expected=m.notes;std::sort(decoded.begin(),decoded.end(),cmp);std::sort(expected.begin(),expected.end(),cmp);
    for(std::size_t i=0;i<decoded.size();++i)assert(key(decoded[i])==key(expected[i]));
    // Every palette option, register and layer mask, including empty extra tracks.
    for(int choice=0;choice<4;++choice)for(int reg=0;reg<3;++reg)for(int mask=0;mask<=7;++mask){
        auto q=p;q.orchestration->choices.fill(choice);q.orchestration->sections[0]={mask,reg};
        assert(!encodeGeneratedMidi(renderGeneration(q)).empty());
    }
    auto full=p;
    for(auto& b:full.bars){b.rhythm=3;b.root=0;b.quality=ChordQuality::major9;b.inversion=0;b.secondChord=GeneratedChord{0,ChordQuality::major9,0};
        for(auto& h:b.melody)h={{60,1},{62,1},{64,1},{65,1}};
        for(auto& beat:b.drums->beats)beat={15,15,15,15,1};
    }
    for(auto& s:*full.arrangement)for(auto& c:s.cells)c.layers=15;
    for(auto& s:full.orchestration->sections)s={7,1};
    auto dense=renderGeneration(full);assert(dense.notes.size()==2016&&!encodeGeneratedMidi(dense).empty());
    auto bad=p;bad.orchestration.reset();rejects([&]{renderGeneration(bad);});
    bad=p;bad.protocolVersion=5;rejects([&]{renderGeneration(bad);});
    bad=p;bad.orchestration->choices[0]=4;rejects([&]{renderGeneration(bad);});
    bad=p;bad.orchestration->sections[0]={8,1};rejects([&]{renderGeneration(bad);});
    bad=p;bad.orchestration->sections[0]={7,3};rejects([&]{renderGeneration(bad);});
    bad=p;bad.orchestration->sections={};rejects([&]{renderGeneration(bad);});
    auto invalid=source;invalid.replace(invalid.find("213230"),6,"413230");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("10 31 72 00"),11,"00 00 00 00");rejects([&]{parseGenerationPlan(invalid);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    auto badMidi=m;badMidi.trackPrograms->at(0)=127;rejects([&]{encodeGeneratedMidi(badMidi);});
    badMidi=m;badMidi.notes.front().program=127;rejects([&]{encodeGeneratedMidi(badMidi);});
    badMidi=m;badMidi.notes.front().pitch=0;rejects([&]{encodeGeneratedMidi(badMidi);});
    assert(generationGrammar().find("NEXUS8")!=std::string_view::npos);
}
