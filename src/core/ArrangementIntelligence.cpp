#include "nexus/ArrangementIntelligence.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>
namespace nexus {
namespace {
using Lane=std::pair<int,int>;
using Cell=std::tuple<int,int,std::int64_t,int,std::int64_t,int>;
using Pattern=std::vector<Cell>;
struct LaneStats {ArrangementLane data;std::set<int> programs;};
struct WindowData {
    ArrangementWindow data;
    std::set<Lane> active;
    Pattern pattern;
    std::int64_t velocitySum=0;
};
struct Event {std::int64_t tick;Lane lane;int delta;};
Pattern transpositionShape(const Pattern& source){
    // Normalize all pitched lanes by the same reference pitch. Preserve drums,
    // lane identities, onset offsets and durations. No per-lane transposition.
    int reference=-1;
    for(auto [track,channel,tick,pitch,duration,program]:source)if(channel!=10){reference=pitch;break;}
    if(reference<0)return {};
    auto result=source;
    for(auto& cell:result)if(std::get<1>(cell)!=10)std::get<3>(cell)-=reference;
    return result;
}
}
ArrangementAnalysis analyzeArrangement(std::span<const MusicalNote> notes,int ppq){
    if(ppq<1||ppq>32767||notes.size()>4096)throw std::invalid_argument("Invalid arrangement input");
    ArrangementAnalysis out;
    if(notes.empty())return out;
    std::map<Lane,LaneStats> lanes;std::set<int> tracks;
    std::vector<Event> events;events.reserve(notes.size()*2);
    std::int64_t first=10000000,last=0;
    for(auto n:notes){
        if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.channel<1||n.channel>16||n.track<0||n.track>65535||
           n.program< -1||n.program>127||n.start<0||n.start>10000000||n.duration<=0||n.duration>10000000-n.start)
            throw std::invalid_argument("Invalid arrangement note");
        Lane key{n.track,n.channel};tracks.insert(n.track);
        auto& lane=lanes[key];auto& l=lane.data;l.track=n.track;l.channel=n.channel;
        ++l.notes;
        if(n.channel!=10){l.lowest=l.lowest<0?n.pitch:std::min(l.lowest,n.pitch);l.highest=std::max(l.highest,n.pitch);}
        if(n.program>=0)lane.programs.insert(n.program);
        first=std::min(first,n.start);last=std::max(last,n.start+n.duration);
        events.push_back({n.start,key,1});events.push_back({n.start+n.duration,key,-1});
    }
    out.tracks=tracks.size();out.laneCount=lanes.size();
    for(auto& [key,stats]:lanes){
        auto& l=stats.data;
        l.programs.assign(stats.programs.begin(),stats.programs.end());
        if(l.channel==10){l.registerHint="percussion channel";++out.percussionLanes;}
        else if(l.highest<=55)l.registerHint="low register";
        else if(l.lowest>=60)l.registerHint="upper register";
        else l.registerHint="middle or broad register";
        out.lanes.push_back(std::move(l));
    }
    std::sort(out.lanes.begin(),out.lanes.end(),[](auto& a,auto& b){
        if(a.notes!=b.notes)return a.notes>b.notes;
        return std::pair{a.track,a.channel}<std::pair{b.track,b.channel};
    });
    // Exact simultaneous activity uses half-open note intervals [start,end).
    std::sort(events.begin(),events.end(),[](auto a,auto b){return a.tick<b.tick;});
    std::map<Lane,int> sounding;
    for(std::size_t i=0;i<events.size();){
        auto tick=events[i].tick;
        do{auto e=events[i++];sounding[e.lane]+=e.delta;}while(i<events.size()&&events[i].tick==tick);
        std::size_t live=0;
        for(auto it=sounding.begin();it!=sounding.end();){
            if(!it->second)it=sounding.erase(it);else{++live;++it;}
        }
        out.peakSimultaneousLanes=std::max(out.peakSimultaneousLanes,live);
    }
    // Bounded four-quarter windows, aligned to MIDI tick zero. These are not
    // inferred measures, especially in changing or non-4/4 meters.
    const std::int64_t width=static_cast<std::int64_t>(ppq)*4;
    const auto firstIndex=first/width,lastIndex=(last-1)/width;
    const auto total=lastIndex-firstIndex+1;
    const auto maxWindows=std::min<std::int64_t>(total,256);
    // Bound the number of replicated note/window cells, including carried notes.
    // Count occupancy with a difference array before allocating patterns.
    constexpr std::int64_t cellBudget=131072;
    std::array<std::int64_t,257> deltas{};
    for(auto n:notes){
        auto begin=n.start/width-firstIndex;
        auto end=std::min(maxWindows-1,(n.start+n.duration-1)/width-firstIndex);
        if(begin<=end){++deltas[static_cast<std::size_t>(begin)];--deltas[static_cast<std::size_t>(end+1)];}
    }
    std::int64_t count=0,live=0,cells=0;
    for(;count<maxWindows;++count){
        live+=deltas[static_cast<std::size_t>(count)];
        if(cells+live>cellBudget)break;
        cells+=live;
    }
    out.windowLimitReached=total>count;
    std::vector<WindowData> windows(static_cast<std::size_t>(count));
    for(std::int64_t j=0;j<count;++j){
        auto& w=windows[static_cast<std::size_t>(j)].data;
        w.start=(firstIndex+j)*width;w.end=std::min(w.start+width,last);w.complete=w.end-w.start==width;
    }
    for(auto n:notes){
        auto begin=std::max<std::int64_t>(0,n.start/width-firstIndex);
        auto end=std::min(count-1,(n.start+n.duration-1)/width-firstIndex);
        for(auto j=begin;j<=end;++j){
            auto& w=windows[static_cast<std::size_t>(j)];
            w.active.insert({n.track,n.channel});
            if(n.channel!=10)w.data.pitchMask|=1u<<(n.pitch%12);
            // Include carried notes to avoid treating identical attacks over
            // different sustained accompaniment as exact repeats.
            w.pattern.emplace_back(n.track,n.channel,n.start-w.data.start,n.pitch,n.duration,n.program);
            if(n.start>=w.data.start&&n.start<w.data.end){
                ++w.data.attacks;w.velocitySum+=n.velocity;
            }
        }
    }
    std::map<Pattern,std::int64_t> exact,normalized;
    for(std::size_t i=0;i<windows.size();++i){
        auto& w=windows[i];auto& d=w.data;d.activeLanes=w.active.size();
        if(d.attacks)d.meanVelocity=static_cast<double>(w.velocitySum)/d.attacks;
        if(d.complete&&d.attacks>=2){
            std::sort(w.pattern.begin(),w.pattern.end());
            auto shape=transpositionShape(w.pattern);
            auto ex=exact.find(w.pattern);
            if(ex!=exact.end()){d.exactRepeatOf=ex->second;++out.exactRepeatedWindows;}
            else if(!shape.empty()){
                auto tr=normalized.find(shape);
                if(tr!=normalized.end()){d.transposedPatternOf=tr->second;++out.transposedWindows;}
            }
            exact.try_emplace(w.pattern,d.start);
            if(!shape.empty())normalized.try_emplace(std::move(shape),d.start);
        }
        if(i>0){
            auto& prior=windows[i-1];auto& p=prior.data;ArrangementTransition t;t.tick=d.start;
            for(auto lane:w.active)if(!prior.active.contains(lane))++t.enteredLanes;
            for(auto lane:prior.active)if(!w.active.contains(lane))++t.exitedLanes;
            t.silenceContrast=w.active.empty()!=prior.active.empty();
            if(d.complete&&p.complete){
                auto low=std::min(d.attacks,p.attacks),high=std::max(d.attacks,p.attacks);
                t.densityContrast=high>=4&&high>=2*std::max<std::size_t>(1,low);
                t.velocityContrast=d.attacks>=3&&p.attacks>=3&&std::abs(d.meanVelocity-p.meanVelocity)>=20;
            }
            auto combined=d.pitchMask|p.pitchMask;
            if(std::popcount(d.pitchMask)>=3&&std::popcount(p.pitchMask)>=3)
                t.pitchContentContrast=std::popcount(d.pitchMask&p.pitchMask)*2<std::popcount(combined);
            // Strong structural changes only; a change in pitch content alone
            // may simply be the next chord in a progression.
            if(t.enteredLanes||t.exitedLanes||t.silenceContrast||
               (static_cast<int>(t.densityContrast)+static_cast<int>(t.velocityContrast)+static_cast<int>(t.pitchContentContrast)>=2))
                out.transitions.push_back(t);
        }
        out.windows.push_back(d);
    }
    return out;
}
std::string arrangementSummary(const ArrangementAnalysis& a){
    std::ostringstream s;
    s<<" Arrangement MIDI analysis: "<<a.tracks<<" tracks, "<<a.laneCount<<" track/channel lanes, "<<a.percussionLanes
     <<" percussion lanes, peak "<<a.peakSimultaneousLanes<<" simultaneous lanes.";
    if(!a.laneCount)return s.str();
    s<<" Lane observations:";
    for(std::size_t i=0;i<std::min<std::size_t>(4,a.lanes.size());++i){
        auto& l=a.lanes[i];s<<" T"<<l.track+1<<"/ch"<<l.channel<<" "<<l.notes<<" notes, "<<l.registerHint;
        if(l.channel!=10)s<<" "<<l.lowest<<"-"<<l.highest;
        if(!l.programs.empty())s<<" MIDI program "<<l.programs.front()<<(l.programs.size()>1?" (+changes)":"");
        s<<";";
    }
    if(a.lanes.size()>4)s<<" more lanes omitted;";
    s<<" "<<a.windows.size()<<" four-quarter windows, "<<a.exactRepeatedWindows<<" exact repeated windows, "<<a.transposedWindows<<" transposed patterns, "<<a.transitions.size()<<" structural-change candidates.";
    if(a.windowLimitReached)s<<" Window coverage truncated.";
    if(!a.transitions.empty()){
        auto t=a.transitions.front();s<<" First change at tick "<<t.tick<<": +"<<t.enteredLanes<<"/-"<<t.exitedLanes<<" lanes;";
        if(t.densityContrast)s<<" density contrast;";
        if(t.silenceContrast)s<<" silence boundary;";
    }
    s<<" No verse/chorus or actual instrument labels inferred.";
    return s.str();
}
}
