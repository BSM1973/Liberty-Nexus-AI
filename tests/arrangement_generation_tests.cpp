#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <map>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS5\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 60:1 62:1 64:2 | 67:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\nEND";
unsigned read(const std::vector<std::uint8_t>& b,std::size_t& p,int n){
    unsigned v=0;while(n--){assert(p<b.size());v=(v<<8)|b[p++];}return v;
}
unsigned var(const std::vector<std::uint8_t>& b,std::size_t& p){
    unsigned v=0;for(int i=0;i<4;++i){auto n=read(b,p,1);v=(v<<7)|(n&127);if(!(n&128))return v;}assert(false);return 0;
}
}
int main(){
    auto p=parseGenerationPlan(source);assert(p.protocolVersion==5&&p.arrangement);
    auto a=analyzeGeneratedArrangement(p);
    assert(a.bars==16&&a.sections==4&&a.distinctRoles==4&&a.distinctSources==4);
    assert(a.layerChanges==4&&a.activeBars[0]==14&&a.activeBars[1]==10&&a.activeBars[2]==9&&a.activeBars[3]==12);
    auto summary=generatedArrangementSummary(p);assert(summary.find("Chorus (9-12)")!=std::string::npos);
    auto base=p;base.protocolVersion=4;base.arrangement.reset();
    auto motifs=renderGeneration(base),m=renderGeneration(p);
    assert(m.endTick==30720&&m.sections.size()==4&&m.sections[3].tick==23040);
    // Compare every selected event with its exact source, and reject extras.
    std::size_t count=0;int dest=0;
    for(auto s:*p.arrangement)for(auto cell:s.cells){
        for(auto n:motifs.notes)if(n.start/1920==cell.sourceBar&&(cell.layers&(1<<(n.track-1)))){
            ++count;auto tick=n.start%1920+dest*1920;auto v=std::clamp(n.velocity+(s.energy-1)*12,1,127);
            assert(std::count_if(m.notes.begin(),m.notes.end(),[&](auto x){
                return x.start==tick&&x.duration==n.duration&&x.velocity==v&&x.pitch==n.pitch&&
                    x.channel==n.channel&&x.track==n.track&&x.program==n.program;
            })==1);
        }
        ++dest;
    }
    assert(count==m.notes.size());
    auto midi=encodeGeneratedMidi(m);assert(midi==encodeGeneratedMidi(renderGeneration(p)));
    // Independent conductor reader verifies SMF format, sections and marker ticks.
    std::size_t pos=0;assert(read(midi,pos,4)==0x4d546864&&read(midi,pos,4)==6);
    assert(read(midi,pos,2)==1&&read(midi,pos,2)==5&&read(midi,pos,2)==480);
    assert(read(midi,pos,4)==0x4d54726b);const auto size=read(midi,pos,4);const auto end=pos+size;
    std::array<std::string,4> names{"Intro","Verse","Chorus","Outro"};std::size_t mark=0;unsigned tick=0;bool eot=false;
    while(pos<end){
        tick+=var(midi,pos);assert(read(midi,pos,1)==0xff);auto type=read(midi,pos,1),len=var(midi,pos);assert(pos+len<=end);
        if(type==6){assert(mark<4&&tick==mark*7680);assert(std::string(midi.begin()+pos,midi.begin()+pos+len)==names[mark]);++mark;}
        if(type==0x2f){assert(len==0&&tick==30720&&pos==end);eot=true;}pos+=len;
    }
    assert(mark==4&&eot);
    // Decode the four instrument tracks independently, including end ticks.
    std::vector<MusicalNote> decoded;
    constexpr std::array<int,4> channels{1,2,3,10};
    for(int track=1;track<=4;++track){
        assert(read(midi,pos,4)==0x4d54726b);const auto bytes=read(midi,pos,4);const auto trackEnd=pos+bytes;
        assert(trackEnd<=midi.size());unsigned at=0;int program=-1;bool ended=false;
        std::map<int,std::pair<int,int>> active;
        while(pos<trackEnd){
            at+=var(midi,pos);auto status=read(midi,pos,1);
            if(status==0xff){
                auto type=read(midi,pos,1),len=var(midi,pos);assert(pos+len<=trackEnd);
                if(type==0x2f){assert(len==0&&at==30720&&pos==trackEnd);ended=true;}
                pos+=len;continue;
            }
            assert(int(status&15)+1==channels[track-1]);
            if((status&0xf0)==0xc0){program=read(midi,pos,1);continue;}
            auto pitch=read(midi,pos,1),velocity=read(midi,pos,1);
            if((status&0xf0)==0x90){assert(velocity&&active.emplace(pitch,std::pair{int(at),int(velocity)}).second);}
            else{assert((status&0xf0)==0x80&&active.contains(pitch));auto [start,v]=active.at(pitch);
                decoded.push_back({int(pitch),v,start,int(at)-start,channels[track-1],track,program});active.erase(pitch);}
        }
        assert(ended&&active.empty()&&pos==trackEnd);
    }
    assert(pos==midi.size()&&decoded.size()==m.notes.size());
    auto key=[](auto n){return std::tuple{n.track,n.channel,n.start,n.pitch,n.velocity,n.duration,n.program};};
    auto cmp=[&](auto x,auto y){return key(x)<key(y);};
    std::sort(decoded.begin(),decoded.end(),cmp);auto expected=m.notes;std::sort(expected.begin(),expected.end(),cmp);
    for(std::size_t i=0;i<decoded.size();++i)assert(key(decoded[i])==key(expected[i]));
    // All nonzero masks are legal, including arrangements that leave tracks empty.
    for(int mask=1;mask<=15;++mask)for(int energy=0;energy<3;++energy){
        auto q=p;for(auto& section:*q.arrangement){section.energy=energy;for(auto& cell:section.cells)cell.layers=mask;}
        assert(!encodeGeneratedMidi(renderGeneration(q)).empty());
    }
    auto full=p;
    for(auto& b:full.bars){b.rhythm=3;b.root=0;b.quality=ChordQuality::major9;b.inversion=0;b.secondChord=GeneratedChord{0,ChordQuality::major9,0};
        for(auto& h:b.melody)h={{60,1},{62,1},{64,1},{65,1}};
        for(auto& beat:b.drums->beats)beat={15,15,15,15,1};
    }
    for(auto& s:*full.arrangement)for(auto& c:s.cells)c.layers=15;
    auto dense=renderGeneration(full);assert(dense.notes.size()==1568&&!encodeGeneratedMidi(dense).empty());
    auto bad=p;bad.arrangement.reset();rejects([&]{renderGeneration(bad);});
    bad=p;bad.protocolVersion=4;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.arrangement)[0].cells[0].sourceBar=4;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.arrangement)[0].cells[0].layers=0;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.arrangement)[0].energy=3;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.arrangement)[0].role=static_cast<SectionRole>(99);rejects([&]{renderGeneration(bad);});
    auto invalid=source;invalid.replace(invalid.find("I 0 11"),6,"X 0 11");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("I 0 11"),6,"I 0 10");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("I 0 11"),6,"I 0 51");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("FORM"),4,"F0RM");rejects([&]{parseGenerationPlan(invalid);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    auto invalidMidi=m;invalidMidi.sections[1].tick+=1;rejects([&]{encodeGeneratedMidi(invalidMidi);});
    invalidMidi=m;invalidMidi.endTick=7680;rejects([&]{encodeGeneratedMidi(invalidMidi);});
    assert(generationGrammar().find("NEXUS7")!=std::string_view::npos);
}
