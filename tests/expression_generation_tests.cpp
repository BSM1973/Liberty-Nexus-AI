#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS7\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 48:1 62:1 64:2 | 95:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\n"
    "ORCH\n213230\n10 31 72 00\nEXPR\n012301\n1021 2130 3232 0200\nEND";
unsigned read(const std::vector<std::uint8_t>& b,std::size_t& p,int n){
    unsigned v=0;while(n--){assert(p<b.size());v=(v<<8)|b[p++];}return v;
}
unsigned var(const std::vector<std::uint8_t>& b,std::size_t& p){
    unsigned v=0;for(int i=0;i<4;++i){auto n=read(b,p,1);v=(v<<7)|(n&127);if(!(n&128))return v;}assert(false);return 0;
}
}
int main(){
    auto p=parseGenerationPlan(source);assert(p.protocolVersion==7&&p.expression);
    auto base=p;base.protocolVersion=6;base.expression.reset();
    auto old=renderGeneration(base),m=renderGeneration(p);
    assert(old.controls.empty()&&m.notes.size()==old.notes.size()&&m.trackPrograms==old.trackPrograms);
    assert(generatedExpressionSummary(p).find("Crescendo")!=std::string::npos);
    auto cc=[&](int track,int tick,int number,int value){
        return std::count_if(m.controls.begin(),m.controls.end(),[&](auto e){return e.track==track&&e.tick==tick&&e.number==number&&e.value==value;})==1;
    };
    assert(cc(1,0,11,75)&&cc(1,7200,11,105)&&cc(1,0,1,41));
    assert(cc(1,7680,11,105)&&cc(1,14880,11,75));
    assert(cc(1,15360,11,75)&&cc(1,15360+7*480,11,103));
    assert(cc(1,23040,1,0)&&cc(1,23040,11,90));
    assert(cc(5,0,11,73)); // expressive string profile
    assert(std::none_of(m.controls.begin(),m.controls.end(),[](auto e){return e.track==4||e.channel==10;}));
    for(std::size_t i=0;i<m.notes.size();++i){
        auto n=m.notes[i],o=old.notes[i];
        assert(n.pitch==o.pitch&&n.channel==o.channel&&n.track==o.track&&n.program==o.program);
        assert(n.duration>0&&n.start>=o.start&&n.start+n.duration<=m.endTick&&n.velocity>=1&&n.velocity<=127);
        if(o.track==4)assert(n.start==o.start&&n.duration==o.duration&&n.velocity==o.velocity);
        if(o.track==2)assert(n.start==o.start);
        if(o.track!=4&&o.start>=7680&&o.start<15360)assert(n.duration==o.duration/2);
    }
    auto bytes=encodeGeneratedMidi(m);
    assert(bytes==encodeGeneratedMidi(renderGeneration(p)));
    assert(analyzeExpression(m.notes,m.ppq,m.controls,4).controlEvents==m.controls.size());
    // Independently decode note on/off and each CC from all seven tracks.
    std::size_t pos=0;assert(read(bytes,pos,4)==0x4d546864&&read(bytes,pos,4)==6);
    assert(read(bytes,pos,2)==1&&read(bytes,pos,2)==8&&read(bytes,pos,2)==480);
    assert(read(bytes,pos,4)==0x4d54726b);const auto conductor=read(bytes,pos,4);pos+=conductor;
    constexpr std::array<int,7> channels{1,2,3,10,4,5,6};
    std::vector<MusicalNote> decoded;std::vector<ExpressionEvent> controls;
    for(int track=1;track<=7;++track){
        assert(read(bytes,pos,4)==0x4d54726b);const auto size=read(bytes,pos,4);const auto end=pos+size;
        assert(end<=bytes.size());unsigned tick=0;int program=-1;bool eot=false;
        std::map<int,std::pair<int,int>> active;
        int previousKind=-1;unsigned previousTick=0;
        while(pos<end){
            tick+=var(bytes,pos);auto status=read(bytes,pos,1);
            if(status==0xff){auto type=read(bytes,pos,1),len=var(bytes,pos);assert(pos+len<=end);
                if(type==0x2f){assert(len==0&&tick==30720&&pos==end);eot=true;}pos+=len;continue;}
            assert(int(status&15)+1==channels[track-1]);
            if((status&0xf0)==0xc0){program=read(bytes,pos,1);continue;}
            auto number=read(bytes,pos,1),value=read(bytes,pos,1);
            int kind=(status&0xf0)==0x80?0:(status&0xf0)==0xb0?1:2;
            if(tick==previousTick)assert(kind>=previousKind);
            previousTick=tick;previousKind=kind;
            if(kind==1){controls.push_back({tick,track,channels[track-1],ExpressionEventKind::controlChange,int(number),int(value)});continue;}
            if(kind==2){assert(value&&active.emplace(number,std::pair{int(tick),int(value)}).second);}
            else{assert(active.contains(number));auto [start,v]=active.at(number);
                decoded.push_back({int(number),v,start,int(tick)-start,channels[track-1],track,program});active.erase(number);}
        }
        assert(eot&&active.empty()&&program==m.trackPrograms->at(track-1));
    }
    assert(pos==bytes.size()&&decoded.size()==m.notes.size()&&controls.size()==m.controls.size());
    auto key=[](auto n){return std::tuple{n.track,n.channel,n.start,n.pitch,n.velocity,n.duration,n.program};};
    auto cmp=[&](auto x,auto y){return key(x)<key(y);};
    auto expected=m.notes;std::sort(decoded.begin(),decoded.end(),cmp);std::sort(expected.begin(),expected.end(),cmp);
    for(std::size_t i=0;i<decoded.size();++i)assert(key(decoded[i])==key(expected[i]));
    auto ccKey=[](auto e){return std::tuple{e.track,e.channel,e.tick,e.number,e.value,e.kind};};
    auto ccCmp=[&](auto x,auto y){return ccKey(x)<ccKey(y);};
    auto expectedCC=m.controls;std::sort(controls.begin(),controls.end(),ccCmp);std::sort(expectedCC.begin(),expectedCC.end(),ccCmp);
    for(std::size_t i=0;i<controls.size();++i)assert(ccKey(controls[i])==ccKey(expectedCC[i]));
    // Exercise every curve, articulation, modulation and humanization mode.
    for(int curve=0;curve<4;++curve)for(int articulation=0;articulation<4;++articulation)
        for(int mod=0;mod<4;++mod)for(int human=0;human<3;++human){
            auto q=p;q.expression->sections[2]={curve,articulation,mod,human};
            assert(!encodeGeneratedMidi(renderGeneration(q)).empty());
        }
    auto full=p;
    for(auto& b:full.bars){b.rhythm=3;b.root=0;b.quality=ChordQuality::major9;b.inversion=0;b.secondChord=GeneratedChord{0,ChordQuality::major9,0};
        for(auto& h:b.melody)h={{60,1},{62,1},{64,1},{65,1}};
        for(auto& beat:b.drums->beats)beat={15,15,15,15,1};}
    for(auto& s:*full.arrangement)for(auto& cell:s.cells)cell.layers=15;
    for(auto& s:full.orchestration->sections)s={7,1};
    auto dense=renderGeneration(full);
    assert(dense.notes.size()==2016&&dense.controls.size()==768&&!encodeGeneratedMidi(dense).empty());
    auto bad=p;bad.expression.reset();rejects([&]{renderGeneration(bad);});
    bad=p;bad.protocolVersion=6;rejects([&]{renderGeneration(bad);});
    bad=p;bad.expression->profiles[0]=4;rejects([&]{renderGeneration(bad);});
    bad=p;bad.expression->sections[0].humanization=3;rejects([&]{renderGeneration(bad);});
    auto invalid=source;invalid.replace(invalid.find("012301"),6,"412301");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("1021"),4,"1023");rejects([&]{parseGenerationPlan(invalid);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    auto badMidi=m;badMidi.controls.push_back(badMidi.controls.front());rejects([&]{encodeGeneratedMidi(badMidi);});
    badMidi=m;badMidi.controls.front().value=128;rejects([&]{encodeGeneratedMidi(badMidi);});
    badMidi=m;badMidi.controls.front().number=64;rejects([&]{encodeGeneratedMidi(badMidi);});
    badMidi=m;badMidi.controls.front().track=4;rejects([&]{encodeGeneratedMidi(badMidi);});
    assert(generationGrammar().find("NEXUS9")!=std::string_view::npos);
}
