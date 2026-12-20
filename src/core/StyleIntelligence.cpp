#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
namespace nexus {
StyleAnalysis analyzeStyle(std::span<const MusicalNote> notes,const MusicalContext& c,std::span<const TempoEvent> tempos){
    if(c.ppq<1||c.ppq>32767||notes.size()>4096||tempos.size()>128)
        throw std::invalid_argument("Invalid style input");
    StyleAnalysis out;
    std::map<std::int64_t,int> tempoMap;
    for(auto e:tempos){
        if(e.tick<0||e.tick>10000000||e.microsecondsPerQuarter<1||e.microsecondsPerQuarter>16777215)
            throw std::invalid_argument("Invalid MIDI tempo");
        auto [it,inserted]=tempoMap.emplace(e.tick,e.microsecondsPerQuarter);
        if(!inserted&&it->second!=e.microsecondsPerQuarter)throw std::invalid_argument("Conflicting MIDI tempos");
    }
    for(auto [tick,us]:tempoMap)out.tempos.push_back({tick,us});
    if(notes.empty())return out;
    std::set<std::int64_t> onsets;
    std::int64_t end=0;
    using Lane=std::pair<int,int>;
    std::map<Lane,std::set<std::int64_t>> kicks,snares;
    std::set<std::int64_t> low,upper;
    const auto q=static_cast<std::int64_t>(c.ppq);
    for(auto n:notes){
        if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.start<0||n.start>10000000||
           n.duration<=0||n.duration>10000000-n.start||n.channel<1||n.channel>16||n.track<0||n.track>65535)
            throw std::invalid_argument("Invalid style note");
        onsets.insert(n.start);end=std::max(end,n.start+n.duration);
        if(n.start%q!=0)continue;
        auto beat=n.start/q;
        if(n.channel==10){
            if(n.pitch==35||n.pitch==36)kicks[{n.track,n.channel}].insert(beat);
            if(n.pitch==38||n.pitch==40)snares[{n.track,n.channel}].insert(beat);
        }else if(n.pitch<55)low.insert(beat);else upper.insert(beat);
    }
    const auto first=*onsets.begin();
    auto active=tempoMap.upper_bound(first);
    out.tempoKnownThroughout=active!=tempoMap.begin();
    if(out.tempoKnownThroughout)--active;
    int previous=0;
    for(auto it=active;it!=tempoMap.end()&&it->first<end;++it){
        const double bpm=60000000.0/it->second;
        out.minBpm=out.minBpm?std::min(*out.minBpm,bpm):bpm;
        out.maxBpm=out.maxBpm?std::max(*out.maxBpm,bpm):bpm;
        if(previous&&previous!=it->second)++out.tempoChanges;
        previous=it->second;
    }
    out.sufficientMaterial=onsets.size()>=8&&end-first>=4*q;
    for(auto& [lane,beats]:kicks){
        (void)lane;std::int64_t last=-2;std::size_t run=0;
        for(auto beat:beats){run=beat==last+1?run+1:1;last=beat;out.quarterKickRun=std::max(out.quarterKickRun,run);}
    }
    for(auto& [lane,beats]:snares){
        (void)lane;std::size_t windows=0;
        for(auto beat:beats)if(beat%4==1&&beats.contains(beat+2)&&!beats.contains(beat-1)&&!beats.contains(beat+1))++windows;
        out.backbeatWindows=std::max(out.backbeatWindows,windows);
    }
    for(auto& chord:c.harmony.chords)
        if(std::popcount(chord.pitchMask)>=4&&!chord.candidates.empty())++out.richChordOnsets;
    if(!out.sufficientMaterial)return out;
    auto stableMeter=[&](int numerator){
        if(c.rhythm.meters.empty()||c.rhythm.meters.front().tick!=0)return false;
        for(auto m:c.rhythm.meters)if(m.tick<end&&(m.numerator!=numerator||m.denominator!=4||m.tick%(numerator*q)!=0))return false;
        return true;
    };
    const bool straight=c.rhythm.gridCoverage>=0.9&&(c.rhythm.subdivision==1||c.rhythm.subdivision==2||c.rhythm.subdivision==4||c.rhythm.subdivision==8);
    const bool tempoBand=out.tempoKnownThroughout&&out.minBpm&&out.maxBpm&&*out.minBpm>=100&&*out.maxBpm<=150;
    if(stableMeter(4)&&straight&&tempoBand&&out.quarterKickRun>=8&&c.rhythm.repeatedWindows>0)
        out.candidates.push_back({"dance-like",{"explicit 4/4; 100-150 BPM","eight consecutive quarter kick-candidate attacks (GM conditional)","straight repeated onset pattern"}});
    if(stableMeter(4)&&straight&&out.backbeatWindows>=2&&c.orchestration.pitchedNotes>0&&out.quarterKickRun<8)
        out.candidates.push_back({"pop-rock-like",{"explicit 4/4; straight grid","two backbeat windows (GM snare conditional)","pitched accompaniment"}});
    if(c.rhythm.swingCandidate&&c.rhythm.swingPairs>=3&&out.richChordOnsets>=2)
        out.candidates.push_back({"swing-jazz-like",{"repeated swing-like timing","two or more recognized four-pitch-class chords"}});
    if(stableMeter(3)){
        std::size_t bars=0;
        for(auto beat:low)if(beat%3==0&&!low.contains(beat+1)&&!low.contains(beat+2)&&upper.contains(beat+1)&&upper.contains(beat+2))++bars;
        if(bars>=3)out.candidates.push_back({"waltz-like",{"explicit 3/4","three recurring bass-downbeat and upper-offbeat patterns"}});
    }
    return out;
}
std::string styleSummary(const StyleAnalysis& a){
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<" Style (MIDI heuristic, not genre identification): ";
    if(a.minBpm){s<<std::fixed<<std::setprecision(1)<<*a.minBpm<<"-"<<*a.maxBpm<<" BPM observed; ";
        if(!a.tempoKnownThroughout)s<<"tempo coverage partial; ";
    }else s<<"tempo unknown; ";
    if(!a.sufficientMaterial)s<<"insufficient material.";
    else if(a.candidates.empty())s<<"no supported profile.";
    else for(const auto& candidate:a.candidates){
        s<<candidate.profile<<" [";
        for(std::size_t i=0;i<candidate.evidence.size();++i)s<<(i?"; ":"")<<candidate.evidence[i];
        s<<"] ";
    }
    return s.str();
}
}
