#include "nexus/OrchestrationIntelligence.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <iomanip>
#include <locale>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>
namespace nexus {
namespace {
using Lane=std::pair<int,int>;
constexpr std::array<std::string_view,16> gmFamilies{
    "piano","chromatic percussion","organ","guitar","bass","strings","ensemble","brass",
    "reed","pipe","synth lead","synth pad","synth effects","ethnic","percussive","sound effects"
};
int band(int pitch){return pitch<=35?0:std::min(5,1+(pitch-36)/12);}
struct LaneStats {
    OrchestralLane lane;
    std::array<std::int64_t,128> duration{};
    std::int64_t total=0;
    unsigned families=0;
};
struct Event {std::int64_t tick;Lane lane;int pitch,delta;};
int quantile(const LaneStats& lane,int numerator){
    auto threshold=(lane.total*numerator+9)/10;
    std::int64_t total=0;
    for(int p=0;p<128;++p){total+=lane.duration[p];if(total>=threshold)return p;}
    return -1;
}
}
OrchestrationAnalysis analyzeOrchestration(std::span<const MusicalNote> input,int ppq){
    if(ppq<1||ppq>32767||input.size()>4096)throw std::invalid_argument("Invalid orchestration input");
    OrchestrationAnalysis out;
    std::map<Lane,LaneStats> lanes;
    std::vector<MusicalNote> notes;notes.reserve(input.size());
    std::vector<Event> events;events.reserve(input.size()*2);
    for(auto n:input){
        if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.channel<1||n.channel>16||n.track<0||n.track>65535||
           n.program< -1||n.program>127||n.start<0||n.start>10000000||n.duration<=0||n.duration>10000000-n.start)
            throw std::invalid_argument("Invalid orchestration note");
        if(n.channel==10){++out.percussionNotes;continue;}
        ++out.pitchedNotes;notes.push_back(n);
        Lane key{n.track,n.channel};auto& stats=lanes[key];auto& l=stats.lane;l.track=n.track;l.channel=n.channel;
        ++l.notes;l.lowest=l.lowest<0?n.pitch:std::min(l.lowest,n.pitch);l.highest=std::max(l.highest,n.pitch);
        stats.duration[n.pitch]+=n.duration;stats.total+=n.duration;
        if(n.program>=0){stats.families|=1u<<(n.program/8);++out.knownProgramNotes;}
        else{++l.unknownProgramNotes;++out.unknownProgramNotes;}
        out.registerNoteTicks[band(n.pitch)]+=n.duration;
        events.push_back({n.start,key,n.pitch,1});events.push_back({n.start+n.duration,key,n.pitch,-1});
    }
    out.pitchedLanes=lanes.size();
    std::sort(events.begin(),events.end(),[](auto a,auto b){return a.tick<b.tick;});
    std::array<int,6> registers{};
    std::map<Lane,int> active;
    for(std::size_t i=0;i<events.size();){
        auto tick=events[i].tick;std::vector<Lane> touched;
        do{auto e=events[i++];active[e.lane]+=e.delta;registers[band(e.pitch)]+=e.delta;touched.push_back(e.lane);}while(i<events.size()&&events[i].tick==tick);
        // Measure only after all starts/ends at the same tick are resolved.
        for(auto key:touched){
            auto& lane=lanes.at(key).lane;
            lane.peakPolyphony=std::max(lane.peakPolyphony,static_cast<std::size_t>(active.at(key)));
        }
        for(std::size_t r=0;r<registers.size();++r)out.registerPeakNotes[r]=std::max(out.registerPeakNotes[r],static_cast<std::size_t>(registers[r]));
    }
    for(auto& [key,stats]:lanes){
        auto& l=stats.lane;l.tessituraLow=quantile(stats,1);l.tessituraHigh=quantile(stats,9);
        for(std::size_t i=0;i<gmFamilies.size();++i)if(stats.families&(1u<<i))l.gmFamilyCandidates.emplace_back(gmFamilies[i]);
        out.lanes.push_back(std::move(l));
    }
    std::sort(out.lanes.begin(),out.lanes.end(),[](const auto& a,const auto& b){
        if(a.notes!=b.notes)return a.notes>b.notes;
        return Lane{a.track,a.channel}<Lane{b.track,b.channel};
    });
    std::sort(notes.begin(),notes.end(),[](auto a,auto b){
        if(a.start!=b.start)return a.start<b.start;
        if(a.track!=b.track)return a.track<b.track;
        if(a.channel!=b.channel)return a.channel<b.channel;
        if(a.pitch!=b.pitch)return a.pitch<b.pitch;
        return a.duration<b.duration;
    });
    std::vector<const MusicalNote*> sounding;sounding.reserve(notes.size());
    const auto alignment=std::max<std::int64_t>(1,ppq/48);
    const auto closeDuration=std::max<std::int64_t>(1,ppq/8);
    auto record=[&](const MusicalNote& a,const MusicalNote& b,std::int64_t overlap,OrchestralOverlapKind kind,bool aligned){
        if(out.overlaps.size()<64)out.overlaps.push_back({b.start,overlap,a.track,a.channel,a.pitch,b.track,b.channel,b.pitch,kind,aligned});
        else out.overlapExamplesTruncated=true;
    };
    for(const auto& n:notes){
        sounding.erase(std::remove_if(sounding.begin(),sounding.end(),[&](auto p){return p->start+p->duration<=n.start;}),sounding.end());
        for(auto p:sounding){
            if(p->track==n.track&&p->channel==n.channel)continue;
            const auto overlap=std::min(p->start+p->duration,n.start+n.duration)-n.start;
            const int interval=std::abs(p->pitch-n.pitch);
            const bool aligned=n.start-p->start<=alignment;
            if(interval==0){
                ++out.unisonPairs;if(aligned)++out.alignedUnisons;
                record(*p,n,overlap,OrchestralOverlapKind::unison,aligned);
            }else if(interval%12==0){
                ++out.octavePairs;if(aligned)++out.alignedOctaves;
                record(*p,n,overlap,OrchestralOverlapKind::octave,aligned);
            }else if(p->pitch<=48&&n.pitch<=48&&interval<=3&&overlap>=closeDuration){
                ++out.lowClosePairs;record(*p,n,overlap,OrchestralOverlapKind::lowCloseSpacing,aligned);
            }
        }
        sounding.push_back(&n);
    }
    return out;
}
std::string orchestrationSummary(const OrchestrationAnalysis& o){
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<" Orchestration MIDI analysis: "<<o.pitchedLanes<<" pitched lanes, "<<o.pitchedNotes<<" pitched notes.";
    if(!o.pitchedNotes)return s.str()+" No pitched orchestration evidence.";
    s<<" Observed pitch ranges and duration-weighted 10-90% tessituras:";
    for(std::size_t i=0;i<std::min<std::size_t>(3,o.lanes.size());++i){
        auto& l=o.lanes[i];s<<" T"<<l.track+1<<"/ch"<<l.channel<<" "<<l.lowest<<"-"<<l.highest
          <<" (typical "<<l.tessituraLow<<"-"<<l.tessituraHigh<<", peak "<<l.peakPolyphony<<" notes)";
        if(!l.gmFamilyCandidates.empty()){
            s<<" GM-if-mapped family";
            for(std::size_t j=0;j<std::min<std::size_t>(2,l.gmFamilyCandidates.size());++j)s<<" "<<l.gmFamilyCandidates[j];
        }
        if(l.unknownProgramNotes)s<<" program partly/fully unknown";
        s<<";";
    }
    if(o.lanes.size()>3)s<<" more lanes omitted;";
    std::int64_t total=0;for(auto ticks:o.registerNoteTicks)total+=ticks;
    s<<" Register note-time shares (<=35/36-47/48-59/60-71/72-83/>=84):"<<std::fixed<<std::setprecision(0);
    for(auto v:o.registerNoteTicks)s<<" "<<100.0*v/total<<"%";
    s<<"; cross-lane overlapping unisons "<<o.unisonPairs<<" ("<<o.alignedUnisons<<" aligned), octaves "<<o.octavePairs
     <<" ("<<o.alignedOctaves<<" aligned), low-close spacing candidates "<<o.lowClosePairs<<".";
    if(!o.overlaps.empty()){
        auto& x=o.overlaps.front();
        s<<" First overlap tick "<<x.start<<" pitches "<<x.firstPitch<<"/"<<x.secondPitch<<".";
    }
    s<<" No verified instrument ranges, acoustic masking or loudness measurements.";
    return s.str();
}
}
