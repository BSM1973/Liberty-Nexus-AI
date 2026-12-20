#include "nexus/ExpressionIntelligence.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <tuple>
#include <utility>
namespace nexus {
namespace {
using Lane=std::pair<int,int>;
using CurveKey=std::tuple<int,int,ExpressionEventKind,int>;
struct CurveState {ExpressionCurve curve;int last=0;};
struct PedalEvent {std::int64_t tick;int state;};
const char* curveName(ExpressionEventKind kind){
    switch(kind){
        case ExpressionEventKind::controlChange:return "CC";
        case ExpressionEventKind::pitchBend:return "pitch bend raw";
        case ExpressionEventKind::channelPressure:return "channel pressure";
        case ExpressionEventKind::polyPressure:return "poly pressure note";
    }
    return "unknown";
}
}
ExpressionAnalysis analyzeExpression(std::span<const MusicalNote> notes,int ppq,std::span<const ExpressionEvent> events,int gridDivisions){
    constexpr std::array<int,8> grids{0,1,2,3,4,6,8,12};
    if(ppq<1||ppq>32767||notes.size()>4096||events.size()>16384||
       std::find(grids.begin(),grids.end(),gridDivisions)==grids.end())throw std::invalid_argument("Invalid expression input");
    ExpressionAnalysis out;out.notes=notes.size();out.events=events.size();
    std::map<Lane,std::vector<MusicalNote>> lanes;
    for(auto n:notes){
        if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.channel<1||n.channel>16||n.track<0||n.track>65535||
           n.start<0||n.start>10000000||n.duration<=0||n.duration>10000000-n.start)
            throw std::invalid_argument("Invalid expressive note");
        lanes[{n.track,n.channel}].push_back(n);
    }
    // Preserve source order for same-tick controller events.
    std::vector<ExpressionEvent> sorted(events.begin(),events.end());
    for(auto e:sorted){
        if(e.track<0||e.track>65535||e.channel<1||e.channel>16||e.tick<0||e.tick>10000000)
            throw std::invalid_argument("Invalid expression event");
        switch(e.kind){
            case ExpressionEventKind::controlChange:case ExpressionEventKind::polyPressure:
                if(e.number<0||e.number>127||e.value<0||e.value>127)throw std::invalid_argument("Invalid controller/pressure");
                break;
            case ExpressionEventKind::channelPressure:
                if(e.number!=0||e.value<0||e.value>127)throw std::invalid_argument("Invalid channel pressure");
                break;
            case ExpressionEventKind::pitchBend:
                if(e.number!=0||e.value<0||e.value>16383)throw std::invalid_argument("Invalid pitch bend");
                break;
            default:throw std::invalid_argument("Invalid expression kind");
        }
    }
    std::stable_sort(sorted.begin(),sorted.end(),[](auto a,auto b){return a.tick<b.tick;});
    std::map<CurveKey,CurveState> curves;
    std::map<Lane,std::vector<PedalEvent>> pedal;
    for(auto e:sorted){
        auto key=CurveKey{e.track,e.channel,e.kind,e.number};auto& c=curves[key];auto& r=c.curve;
        if(!r.events){r.track=e.track;r.channel=e.channel;r.kind=e.kind;r.number=e.number;r.minValue=r.maxValue=e.value;}
        else{
            if(e.value>c.last)++r.rises;else if(e.value<c.last)++r.falls;
            r.minValue=std::min(r.minValue,e.value);r.maxValue=std::max(r.maxValue,e.value);
        }
        ++r.events;c.last=e.value;
        switch(e.kind){
            case ExpressionEventKind::controlChange:
                ++out.controlEvents;
                if(e.number==64){
                    auto& p=pedal[{e.track,e.channel}];const int state=e.value>=64?1:0;
                    // The initial pedal state is unknown, not an observed transition.
                    if(!p.empty()&&p.back().state>=0&&p.back().state!=state){
                        if(state)++out.pedalDownTransitions;else ++out.pedalUpTransitions;
                    }
                    p.push_back({e.tick,state});
                }
                // Reset All Controllers invalidates known sustain state; do not assume synth behavior.
                if(e.number==121)pedal[{e.track,e.channel}].push_back({e.tick,-1});
                break;
            case ExpressionEventKind::pitchBend:++out.pitchBendEvents;break;
            case ExpressionEventKind::channelPressure:++out.channelPressureEvents;break;
            case ExpressionEventKind::polyPressure:++out.polyPressureEvents;break;
        }
    }
    out.totalCurves=curves.size();
    // Prioritize expressive CCs, then pitch/pressure, then other CCs, deterministically.
    std::vector<ExpressionCurve> ordered;ordered.reserve(curves.size());
    for(auto& [key,v]:curves)ordered.push_back(v.curve);
    auto priority=[](const ExpressionCurve& c){
        if(c.kind!=ExpressionEventKind::controlChange)return 1;
        switch(c.number){case 1:case 7:case 11:case 64:case 74:return 0;default:return 2;}
    };
    std::stable_sort(ordered.begin(),ordered.end(),[&](auto& a,auto& b){return priority(a)<priority(b);});
    out.curveExamplesTruncated=ordered.size()>128;
    if(out.curveExamplesTruncated)ordered.resize(128);
    out.curves=std::move(ordered);
    for(auto& [key,ns]:lanes){
        ExpressiveLane l;l.track=key.first;l.channel=key.second;l.notes=ns.size();l.minVelocity=127;l.gridMeasured=gridDivisions!=0;
        std::sort(ns.begin(),ns.end(),[](auto a,auto b){return a.start==b.start?a.pitch<b.pitch:a.start<b.start;});
        double velocitySum=0,velocitySquares=0;
        auto p=pedal.find(key);
        for(auto n:ns){
            l.minVelocity=std::min(l.minVelocity,n.velocity);l.maxVelocity=std::max(l.maxVelocity,n.velocity);
            velocitySum+=n.velocity;velocitySquares+=n.velocity*n.velocity;
            if(gridDivisions){
                double unit=static_cast<double>(ppq)/gridDivisions;
                l.meanAbsoluteGridOffset+=std::abs(n.start-std::round(n.start/unit)*unit);
            }
            if(l.channel!=10&&p!=pedal.end()){
                const auto end=n.start+n.duration;
                auto it=std::lower_bound(p->second.begin(),p->second.end(),end,[](auto x,auto tick){return x.tick<tick;});
                // Same-tick pedal changes and unknown initial state are intentionally unclassified.
                if(it!=p->second.begin()&&(it==p->second.end()||it->tick!=end)&&(it-1)->state==1)
                    ++out.observedPedalHeldNoteOffs;
            }
        }
        l.meanVelocity=velocitySum/ns.size();l.velocityDeviation=std::sqrt(std::max(0.0,velocitySquares/ns.size()-l.meanVelocity*l.meanVelocity));
        if(gridDivisions)l.meanAbsoluteGridOffset/=ns.size();
        l.uniformPerformanceHint=ns.size()>=4&&gridDivisions&&l.meanAbsoluteGridOffset<=0.5&&l.velocityDeviation<=2;
        struct Group {std::size_t first,count;std::int64_t previousEnd;double meanVelocity;};
        std::vector<Group> groups;std::int64_t priorEnd=0;
        for(std::size_t i=0;i<ns.size();){
            auto begin=i;double sum=0;auto tick=ns[i].start;auto earlier=priorEnd;
            do{sum+=ns[i].velocity;priorEnd=std::max(priorEnd,ns[i].start+ns[i].duration);++i;}while(i<ns.size()&&ns[i].start==tick);
            groups.push_back({begin,i-begin,earlier,sum/(i-begin)});
        }
        for(std::size_t i=1;i<groups.size();++i){
            auto g=groups[i-1],next=groups[i];auto a=ns[g.first],b=ns[next.first];
            const auto distance=b.start-a.start;
            // Do not infer note articulation from percussion, chords, polyphonic
            // texture, or long rests. These are geometric candidates only.
            if(l.channel!=10){
                if(g.count!=1||next.count!=1||g.previousEnd>a.start||distance>2LL*ppq)++l.ambiguousTransitions;
                else if(a.duration*2<=distance)++l.shortDetached;
                else if(a.duration<=distance&&a.duration*10>=distance*9)++l.connected;
                else if(a.pitch!=b.pitch&&a.duration>distance&&a.duration*4<=distance*5)++l.smallOverlap;
                else ++l.ambiguousTransitions;
            }
            if(i>=2){
                auto prev=groups[i-2];auto first=ns[prev.first];
                double x=prev.meanVelocity,y=g.meanVelocity,z=next.meanVelocity;
                if(distance<=2LL*ppq&&a.start-first.start<=2LL*ppq){
                    if(x<y&&y<z&&z-x>=12)++l.risingVelocityPhrases;
                    if(x>y&&y>z&&x-z>=12)++l.fallingVelocityPhrases;
                }
            }
        }
        out.shortDetached+=l.shortDetached;out.connected+=l.connected;out.smallOverlap+=l.smallOverlap;out.ambiguousTransitions+=l.ambiguousTransitions;
        out.lanes.push_back(l);
    }
    std::sort(out.lanes.begin(),out.lanes.end(),[](auto a,auto b){
        if(a.notes!=b.notes)return a.notes>b.notes;
        return Lane{a.track,a.channel}<Lane{b.track,b.channel};
    });
    return out;
}
std::string expressionSummary(const ExpressionAnalysis& x){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(1);
    s<<" Expression MIDI analysis: "<<x.notes<<" notes, "<<x.events<<" controller/pressure events.";
    if(x.notes)s<<" Articulation geometry candidates: "<<x.shortDetached<<" detached, "<<x.connected<<" connected, "<<x.smallOverlap<<" small overlaps, "<<x.ambiguousTransitions<<" unclassified.";
    for(std::size_t i=0;i<std::min<std::size_t>(2,x.lanes.size());++i){
        auto l=x.lanes[i];s<<" T"<<l.track+1<<"/ch"<<l.channel<<" velocity "<<l.minVelocity<<"-"<<l.maxVelocity<<" (SD "<<l.velocityDeviation<<"), "<<l.risingVelocityPhrases<<" rising/"<<l.fallingVelocityPhrases<<" falling triples";
        if(l.gridMeasured)s<<", grid deviation "<<l.meanAbsoluteGridOffset<<" ticks";
        if(l.uniformPerformanceHint)s<<", uniform timing/velocity; consider optional humanization";
        s<<";";
    }
    s<<" CC/bend/channel-pressure/poly-pressure events "<<x.controlEvents<<"/"<<x.pitchBendEvents<<"/"<<x.channelPressureEvents<<"/"<<x.polyPressureEvents<<";";
    for(std::size_t i=0;i<std::min<std::size_t>(4,x.curves.size());++i){
        auto c=x.curves[i];s<<" T"<<c.track+1<<"/ch"<<c.channel<<" "<<curveName(c.kind);
        if(c.kind==ExpressionEventKind::controlChange||c.kind==ExpressionEventKind::polyPressure)s<<c.number;
        s<<" "<<c.minValue<<"-"<<c.maxValue<<" (up/down "<<c.rises<<"/"<<c.falls<<");";
    }
    if(x.totalCurves>4)s<<" more curves omitted;";
    s<<" pedal-down/up transitions "<<x.pedalDownTransitions<<"/"<<x.pedalUpTransitions<<", "<<x.observedPedalHeldNoteOffs<<" note-offs with observed pedal down.";
    s<<" No verified articulation patch, bend range, loudness or playback edits.";
    return s.str();
}
}
