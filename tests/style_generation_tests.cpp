#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS8\nSTYLE\n62 22 31 00\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 48:1 62:1 64:2 | 95:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\n"
    "ORCH\n213230\n10 31 72 00\nEXPR\n012301\n1021 2130 3232 0200\nEND";
}
int main(){
    auto p=parseGenerationPlan(source);assert(p.protocolVersion==8&&p.style);
    assert((*p.style)[0].genre==6&&(*p.style)[1].genre==2&&(*p.style)[3].strength==0);
    auto summary=generatedStyleSummary(p);
    assert(summary.find("Cinematic")!=std::string::npos&&summary.find("Funk")!=std::string::npos&&summary.find("Jazz")!=std::string::npos);
    auto legacy=p;legacy.protocolVersion=7;legacy.style.reset();
    auto old=renderGeneration(legacy),m=renderGeneration(p);
    assert(m.notes.size()==old.notes.size()&&m.controls.size()==old.controls.size());
    assert(m.trackPrograms==old.trackPrograms&&m.endTick==old.endTick&&m.sections.size()==old.sections.size());
    bool changed=false,unchanged=false;
    for(std::size_t i=0;i<m.notes.size();++i){
        auto a=old.notes[i],b=m.notes[i];
        assert(a.start==b.start&&a.pitch==b.pitch&&a.track==b.track&&a.channel==b.channel&&a.program==b.program);
        assert(b.duration>0&&b.duration<=a.duration&&b.velocity>=1&&b.velocity<=127);
        if(a.track==4)assert(a.duration==b.duration);
        if(a.start>=23040){assert(a.velocity==b.velocity&&a.duration==b.duration);unchanged=true;}
        else changed|=a.velocity!=b.velocity||a.duration!=b.duration;
        // Exact full-strength funk gate and beat accent on bass.
        if(a.track==2&&a.start>=7680&&a.start<15360){
            constexpr std::array<int,16> accents{9,-5,3,6,-2,3,8,-4,7,-4,4,7,-2,4,9,-3};
            assert(b.duration==std::max<std::int64_t>(1,a.duration*65/100));
            assert(b.velocity==std::clamp(a.velocity+accents[((a.start+60)/120)%16]+6,1,127));
        }
    }
    assert(changed&&unchanged);
    for(std::size_t i=0;i<m.controls.size();++i){
        auto a=m.controls[i],b=old.controls[i];
        assert(a.track==b.track&&a.channel==b.channel&&a.tick==b.tick&&a.number==b.number&&a.value==b.value&&a.kind==b.kind);
    }
    auto bytes=encodeGeneratedMidi(m);assert(bytes==encodeGeneratedMidi(renderGeneration(p)));
    assert(bytes!=encodeGeneratedMidi(old));
    // All eight styles and all strengths are valid; each strong profile produces distinct export.
    std::vector<std::vector<std::uint8_t>> variants;
    for(int genre=0;genre<8;++genre)for(int strength=0;strength<=2;++strength){
        auto q=p;(*q.style)[1]={genre,strength};
        auto rendered=renderGeneration(q);auto midi=encodeGeneratedMidi(rendered);
        assert(!midi.empty()&&rendered.notes.size()==old.notes.size());
        if(strength==2){assert(std::find(variants.begin(),variants.end(),midi)==variants.end());variants.push_back(std::move(midi));}
    }
    auto bad=p;bad.style.reset();rejects([&]{renderGeneration(bad);});
    bad=p;bad.protocolVersion=7;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.style)[0].genre=8;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.style)[0].strength=3;rejects([&]{renderGeneration(bad);});
    bad=p;for(auto& s:*bad.style)s.strength=0;rejects([&]{renderGeneration(bad);});
    auto invalid=source;invalid.replace(invalid.find("62 22 31 00"),11,"82 22 31 00");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("62 22 31 00"),11,"60 20 30 00");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("STYLE"),5,"STYLF");rejects([&]{parseGenerationPlan(invalid);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    rejects([&]{generatedStyleProfile(-1);});
    assert(generationGrammar().find("NEXUS8")!=std::string_view::npos);
    assert(generationPrompt("Fusion jazz funk","composer").find("Fusion jazz funk")!=std::string::npos);
}
