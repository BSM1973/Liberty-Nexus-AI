#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cassert>
using namespace nexus;
namespace {
const ReasoningFinding* find(const ReasoningAnalysis& r,ReasoningKind k){
    auto it=std::find_if(r.findings.begin(),r.findings.end(),[&](const auto& f){return f.kind==k;});
    return it==r.findings.end()?nullptr:&*it;
}
}
int main(){
    constexpr int q=480;
    const std::array<MusicalNote,14> midi{{
        {64,90,0,480,1,0,40},{67,90,0,480},{71,90,0,480},{72,90,0,480},
        {48,80,480,600},{52,80,480,600},{55,80,480,600},
        {60,90,480,120},{62,90,600,120},{64,90,720,120},
        {36,100,0,60,10,1},{38,80,160,60,10,1},{42,70,320,60,10,1},
        {64,90,0,480,2,2,56}}};
    auto c=analyzeMusic(midi,q);
    auto melodic=find(c.reasoning,ReasoningKind::melodicResolution);
    auto doubling=find(c.reasoning,ReasoningKind::chordDoubling);
    assert(melodic&&melodic->domains==(harmonyDomain|melodyDomain)&&!melodic->tick);
    assert(doubling&&doubling->tick==0&&doubling->domains==(harmonyDomain|orchestrationDomain));
    auto shifted=midi;shifted.back().start=120;
    assert(!find(analyzeMusic(shifted,q).reasoning,ReasoningKind::chordDoubling));
    const std::array<MusicalNote,4> spacing{{{36,90,0,q,1,0},{38,90,0,q,2,1},{41,90,0,q,1,0},{45,90,0,q,1,0}}};
    auto close=analyzeMusic(spacing,q);
    assert(close.orchestration.lowClosePairs>0);
    assert(find(close.reasoning,ReasoningKind::lowSpacing));
    close.harmony.chords[0].tick=1;
    assert(!find(reasonMusically(close),ReasoningKind::lowSpacing));

    std::vector<MusicalNote> pattern;
    for(int beat=0;beat<12;++beat)pattern.push_back({60+beat%4,beat<4?50:90,beat*q,q});
    auto repeats=analyzeMusic(pattern,q);
    auto variation=find(repeats.reasoning,ReasoningKind::repeatedVariation);
    assert(variation&&variation->tick==4*q&&variation->relatedTick==0);
    assert(find(repeats.reasoning,ReasoningKind::repeatedGroove));
    for(auto& n:pattern)n.velocity=90;
    assert(!find(analyzeMusic(pattern,q).reasoning,ReasoningKind::repeatedVariation));

    std::vector<MusicalNote> dance;
    for(int beat=0;beat<12;++beat){
        dance.push_back({36,100,beat*q,120,10,1});
        dance.push_back({42,100,beat*q+q/2,120,10,1});
    }
    const std::array<MeterSignature,1> meters{{{0,4,4}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    auto d=analyzeMusic(dance,q,meters,{},tempos);
    assert(d.notes==0&&find(d.reasoning,ReasoningKind::styleAndExpression));
    assert(!find(analyzeMusic(dance,q,meters).reasoning,ReasoningKind::styleAndExpression));
    for(auto& n:dance)if(n.pitch==42)n.velocity=70;
    assert(!find(analyzeMusic(dance,q,meters,{},tempos).reasoning,ReasoningKind::styleAndExpression));
    auto reversed=midi;std::reverse(reversed.begin(),reversed.end());
    assert(reasoningSummary(analyzeMusic(reversed,q).reasoning)==reasoningSummary(c.reasoning));
    assert(analyzeMusic({},q).reasoning.findings.empty());
    assert(reasoningSummary(analyzeMusic({},q).reasoning).find("insufficient")!=std::string::npos);
    c.arrangement.windowLimitReached=true;
    assert(reasonMusically(c).partialEvidence);
    auto prompt=musicalPrompt("Analyse la musique","orchestrator",c);
    assert(prompt.find("cross-lane unison")<prompt.find("step-resolution"));
    assert(prompt.find("Suggestion:")!=std::string::npos);
    assert(musicalPrompt("Analyse la rythmique","arranger",d).find("Keep precise timing")!=std::string::npos);
    assert(musicalPrompt("Compose","nexus").find("Cross-domain")==std::string::npos);
}
