#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <stdexcept>
using namespace nexus;
namespace {
bool has(const StyleAnalysis& a,std::string_view name){
    return std::any_of(a.candidates.begin(),a.candidates.end(),[&](const auto& c){return c.profile==name&&!c.evidence.empty();});
}
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}assert(rejected);}
}
int main(){
    constexpr int q=480;
    const std::array<MeterSignature,1> four{{{0,4,4}}},three{{{0,3,4}}};
    const std::array<TempoEvent,1> tempo{{{0,500000}}};
    std::vector<MusicalNote> dance;
    for(int i=0;i<12;++i){
        dance.push_back({36,100,i*q,120,10,1});
        dance.push_back({42,80,i*q+q/2,120,10,1});
    }
    auto d=analyzeMusic(dance,q,four,{},tempo);
    assert(d.notes==0&&d.style.sufficientMaterial&&d.style.quarterKickRun==12);
    assert(d.style.minBpm==120.0&&d.style.maxBpm==120.0&&d.style.tempoKnownThroughout);
    assert(has(d.style,"dance-like"));
    assert(musicalSummary(d).find("dance-like")!=std::string::npos);
    assert(musicalPrompt("Décris le style","nexus",d).find("GM conditional")!=std::string::npos);
    assert(!has(analyzeMusic(dance,q,four).style,"dance-like"));
    assert(!has(analyzeMusic(dance,q,{}, {},tempo).style,"dance-like"));
    const std::array<TempoEvent,3> changing{{{4*q,750000},{0,500000},{0,500000}}};
    auto changed=analyzeMusic(dance,q,four,{},changing).style;
    assert(changed.tempos.size()==2&&changed.tempoChanges==1&&changed.minBpm==80.0&&changed.maxBpm==120.0);
    assert(!has(changed,"dance-like"));
    const std::array<TempoEvent,1> late{{{q,500000}}};
    auto partial=analyzeMusic(dance,q,four,{},late).style;
    assert(!partial.tempoKnownThroughout&&partial.minBpm==120.0&&!has(partial,"dance-like"));
    const std::array<TempoEvent,2> conflict{{{0,500000},{0,600000}}};
    rejects([&]{analyzeMusic(dance,q,four,{},conflict);});
    const std::array<TempoEvent,1> bad{{{0,0}}};
    rejects([&]{analyzeMusic(dance,q,four,{},bad);});
    rejects([&]{analyzeMusic(dance,q,four,{},std::vector<TempoEvent>(129));});
    auto shuffled=dance;std::reverse(shuffled.begin(),shuffled.end());
    assert(styleSummary(analyzeMusic(shuffled,q,four,{},tempo).style)==styleSummary(d.style));
    assert(!analyzeMusic(std::span(dance).first(4),q,four,{},tempo).style.sufficientMaterial);
    const std::array<MeterSignature,2> switching{{{0,4,4},{4*q,3,4}}};
    assert(!has(analyzeMusic(dance,q,switching,{},tempo).style,"dance-like"));

    std::vector<MusicalNote> pop;
    for(int i=0;i<12;++i){
        pop.push_back({60+i%3,90,i*q,200});
        if(i%2==1)pop.push_back({38,100,i*q,80,10,1});
    }
    assert(has(analyzeMusic(pop,q,four).style,"pop-rock-like"));
    for(auto& n:pop)if(n.channel==10)n.channel=9;
    assert(!has(analyzeMusic(pop,q,four).style,"pop-rock-like"));

    std::vector<MusicalNote> waltz;
    for(int i=0;i<9;++i)waltz.push_back({i%3==0?48:64,80,i*q,240});
    assert(has(analyzeMusic(waltz,q,three).style,"waltz-like"));
    assert(!has(analyzeMusic(waltz,q,four).style,"waltz-like"));
    for(auto& n:waltz)n.pitch=64;
    assert(!has(analyzeMusic(waltz,q,three).style,"waltz-like"));

    std::vector<MusicalNote> swing;
    for(int i=0;i<8;++i){
        for(int pitch:{60,64,67,71})swing.push_back({pitch,80,i*q,120});
        swing.push_back({74,70,i*q+320,120});
    }
    assert(has(analyzeMusic(swing,q,four).style,"swing-jazz-like"));
    for(auto& n:swing)if(n.start%q==320)n.start-=80;
    assert(!has(analyzeMusic(swing,q,four).style,"swing-jazz-like"));
    assert(analyzeMusic({},q).style.candidates.empty());
}
