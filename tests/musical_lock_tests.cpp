#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <numeric>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}assert(rejected);}
}
int main(){
    constexpr int q=480;
    // The full global lane sweep is preserved; only bounded pattern coverage is reduced.
    std::vector<MusicalNote> held(4096);
    for(std::size_t i=0;i<held.size();++i)held[i]={60,90,0,10000000,1,static_cast<int>(i)};
    auto a=analyzeArrangement(held,1);
    assert(a.windowLimitReached&&a.windows.size()==32&&a.peakSimultaneousLanes==4096);
    assert(a.windows[31].start==124&&a.windows[31].activeLanes==4096);
    std::reverse(held.begin(),held.end());
    auto reversed=analyzeArrangement(held,1);
    assert(arrangementSummary(a)==arrangementSummary(reversed));
    // A dense excerpt with all domains and valid tempo/controller data.
    std::vector<MusicalNote> notes;
    std::vector<ExpressionEvent> expression;
    for(int beat=0;beat<48;++beat){
        for(int p:{48,60,64,67,71})notes.push_back({p,80,beat*q,q,1,p%4,p%128});
        notes.push_back({36,100,beat*q,120,10,5});
        notes.push_back({42,100,beat*q+240,120,10,5});
        expression.push_back({beat*q,0,1,ExpressionEventKind::controlChange,11,beat%128});
    }
    const std::array<MeterSignature,1> meters{{{0,4,4}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    auto c=analyzeMusic(notes,q,meters,expression,tempos);
    assert(c.notes==240&&c.rhythm.notes==336&&c.rhythm.percussionNotes==96);
    assert(std::accumulate(c.pitchClasses.begin(),c.pitchClasses.end(),std::size_t{})==c.notes);
    assert(c.expression.notes==c.rhythm.notes&&c.orchestration.pitchedNotes==c.notes);
    auto request=std::string("Analyse ce passage musical en français. ");
    for(int i=0;i<100;++i)request+="Respecte la dynamique et le groove. ";
    auto prompt=musicalPrompt(request,"nexus",c);
    assert(prompt.starts_with(request)&&prompt.size()<=8192);
    assert(prompt.find("Compact MIDI summary (details omitted; not audio)")!=std::string::npos);
    for(auto marker:{"Harmony:","Melody:","Rhythm:","Arrangement:","Orchestration:","Expression:","Style:","Cross-domain MIDI reasoning"})
        assert(prompt.find(marker)!=std::string::npos);
    assert(prompt.find("dance-like")!=std::string::npos);
    assert(musicalSummary(c).find("Advanced harmony")!=std::string::npos);
    // Exact duration includes percussion beyond the pitched material.
    const std::array<MusicalNote,2> mixed{{{60,90,0,q},{36,90,2*q,q,10}}};
    assert(analyzeMusic(mixed,q).endTick==3*q);
    auto percussion=analyzeMusic(std::span(mixed).last(1),q);
    assert(percussion.notes==0&&percussion.endTick==3*q&&percussion.harmony.chords.empty());
    assert(musicalSummary(percussion).find("excerpt end tick 1440")!=std::string::npos);
    assert(analyzeMusic({},q).endTick==0);
    rejects([&]{analyzeMusic(notes,0);});
    rejects([&]{analyzeMusic(std::vector<MusicalNote>(4097),q);});
    auto invalid=notes;invalid.back().duration=10000001;
    rejects([&]{analyzeMusic(invalid,q);});
    invalid=notes;invalid.back().program=128;
    rejects([&]{analyzeMusic(invalid,q);});
    invalid=notes;invalid.back().channel=17;
    rejects([&]{analyzeMusic(invalid,q);});
    rejects([&]{analyzeMusic(notes,q,meters,std::vector<ExpressionEvent>(16385));});
    rejects([&]{analyzeMusic(notes,q,std::vector<MeterSignature>(129));});
    rejects([&]{analyzeMusic(notes,q,meters,expression,std::vector<TempoEvent>(129));});
    rejects([&]{musicalPrompt(std::string(6001,'a'),"nexus",c);});
    assert(musicalPrompt("Composition libre","nexus").find("No MIDI or audio analysis supplied")!=std::string::npos);
}
