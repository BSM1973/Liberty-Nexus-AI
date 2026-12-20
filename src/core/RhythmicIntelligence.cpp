#include "nexus/RhythmicIntelligence.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iomanip>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>
#include <utility>
namespace nexus {
namespace {
double median(std::vector<double> x){
    std::sort(x.begin(),x.end());
    return (x[(x.size()-1)/2]+x[x.size()/2])/2;
}
double gridOffset(std::int64_t tick,int ppq,int divisions){
    const auto unit=static_cast<double>(ppq)/divisions;
    return static_cast<double>(tick)-std::round(tick/unit)*unit;
}
bool near(double actual,double target,double tolerance){return std::abs(actual-target)<=tolerance;}
}
RhythmicAnalysis analyzeRhythm(std::span<const MusicalNote> notes,int ppq,std::span<const MeterSignature> meters){
    if(ppq<1||ppq>32767||notes.size()>4096||meters.size()>128)throw std::invalid_argument("Invalid rhythmic input");
    RhythmicAnalysis out;out.notes=notes.size();
    std::map<std::int64_t,std::pair<int,int>> meterMap;
    for(auto m:meters){
        if(m.tick<0||m.tick>10000000||m.numerator<1||m.numerator>32||m.denominator<1||m.denominator>32||
            (m.denominator&(m.denominator-1)))throw std::invalid_argument("Invalid MIDI meter");
        auto [it,inserted]=meterMap.emplace(m.tick,std::pair{m.numerator,m.denominator});
        if(!inserted&&it->second!=std::pair{m.numerator,m.denominator})throw std::invalid_argument("Conflicting MIDI meters");
    }
    for(auto [tick,m]:meterMap)out.meters.push_back({tick,m.first,m.second});
    if(notes.empty())return out;
    std::set<std::int64_t> uniqueTicks;
    // Each lane is track/channel. Drum pitches are not interpreted as tonal pitches.
    using Lane=std::pair<int,int>;
    std::map<std::pair<std::int64_t,Lane>,std::vector<double>> beatLanes;
    std::map<std::int64_t,std::vector<double>> beatOnsets;
    std::map<std::int64_t,std::vector<std::int64_t>> windows;
    out.minVelocity=127;
    for(auto n:notes){
        if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.channel<1||n.channel>16||n.track<0||n.track>65535||
           n.start<0||n.start>10000000||n.duration<=0||n.duration>10000000-n.start)
            throw std::invalid_argument("Invalid rhythmic note");
        uniqueTicks.insert(n.start);
        if(n.channel==10)++out.percussionNotes;
        out.minVelocity=std::min(out.minVelocity,n.velocity);out.maxVelocity=std::max(out.maxVelocity,n.velocity);
        out.meanVelocity+=n.velocity;
        beatLanes[{n.start/ppq,{n.track,n.channel}}].push_back(static_cast<double>(n.start%ppq)/ppq);
    }
    out.meanVelocity/=notes.size();out.onsets=uniqueTicks.size();
    for(auto n:notes)if(n.velocity>=out.meanVelocity+15)++out.accents;
    const double tolerance=std::max(0.5,ppq/48.0);
    // Pick the coarsest tested grid with >=90% agreement, or report uncertain.
    double bestCoverage=0;
    for(int grid:{1,2,3,4,6,8,12}){
        std::size_t matched=0;
        for(auto tick:uniqueTicks)if(std::abs(gridOffset(tick,ppq,grid))<=tolerance)++matched;
        double coverage=static_cast<double>(matched)/uniqueTicks.size();
        bestCoverage=std::max(bestCoverage,coverage);
        if(!out.subdivision&&coverage>=0.90){out.subdivision=grid;out.gridCoverage=coverage;}
    }
    if(!out.subdivision)out.gridCoverage=bestCoverage;
    if(out.subdivision){
        for(auto tick:uniqueTicks){double offset=gridOffset(tick,ppq,out.subdivision);out.meanOffsetTicks+=offset;out.meanAbsoluteOffsetTicks+=std::abs(offset);}
        out.meanOffsetTicks/=uniqueTicks.size();out.meanAbsoluteOffsetTicks/=uniqueTicks.size();
    }
    const auto fourQuarters=static_cast<std::int64_t>(ppq)*4;
    for(auto tick:uniqueTicks){
        beatOnsets[tick/ppq].push_back(static_cast<double>(tick%ppq)/ppq);
        windows[tick/fourQuarters].push_back(tick%fourQuarters);
    }
    // Complete pairs: beat onset, exactly one interior onset, next beat onset.
    // Triplet-space pairs can also result from dotted or compound rhythms.
    std::vector<double> ratios;
    for(auto& [beat,positions]:beatOnsets){
        auto next=beatOnsets.find(beat+1);
        if(positions.size()==2&&near(positions[0],0,tolerance/ppq)&&next!=beatOnsets.end()&&near(next->second.front(),0,tolerance/ppq)&&
           positions[1]>=0.40&&positions[1]<=0.80)ratios.push_back(positions[1]);
    }
    out.swingPairs=ratios.size();
    if(ratios.size()>=3){
        const auto middle=median(ratios);std::vector<double> deviations;
        for(auto r:ratios)deviations.push_back(std::abs(r-middle));
        const auto consistent=std::count_if(ratios.begin(),ratios.end(),[&](double r){return near(r,middle,0.055);});
        if(consistent*5>=static_cast<std::ptrdiff_t>(ratios.size())*4&&median(deviations)<=0.035){
            out.swingRatio=middle;out.swingCandidate=middle>=0.55&&middle<=0.75;
        }
    }
    // Weak-quarter onset held across the next quarter boundary, with no attack
    // near the boundary (all lanes). This is only a syncopation candidate.
    for(auto n:notes){
        auto next=(n.start/ppq+1)*ppq;
        if(n.start%ppq<=tolerance||next-n.start<=tolerance||n.start+n.duration<=next)continue;
        auto it=uniqueTicks.lower_bound(next-static_cast<std::int64_t>(std::ceil(tolerance)));
        if(it==uniqueTicks.end()||*it>next+tolerance)++out.offbeatSustainCandidates;
    }
    // Repeated onset patterns in complete fixed 4-quarter windows, not inferred measures.
    const std::int64_t lastTick=*uniqueTicks.rbegin();
    std::map<std::vector<std::int64_t>,std::int64_t> seen;
    for(auto& [index,pattern]:windows){
        if((index+1)*fourQuarters>lastTick||pattern.size()<2)continue;
        if(!seen.emplace(pattern,index).second)++out.repeatedWindows;
    }
    // Simultaneous 2:3 grid evidence in different MIDI lanes. A beat counts
    // only when one lane has exactly {0,1/2}, another exactly {0,1/3,2/3}.
    std::map<std::int64_t,unsigned> laneEvidence;
    auto tol=tolerance/ppq;
    for(auto& [key,positions]:beatLanes){
        std::sort(positions.begin(),positions.end());
        positions.erase(std::unique(positions.begin(),positions.end()),positions.end());
        if(positions.size()==2&&near(positions[0],0,tol)&&near(positions[1],0.5,tol))laneEvidence[key.first]|=1;
        if(positions.size()==3&&near(positions[0],0,tol)&&near(positions[1],1.0/3,tol)&&near(positions[2],2.0/3,tol))laneEvidence[key.first]|=2;
    }
    for(auto [beat,flags]:laneEvidence)if(flags==3)++out.mixedTwoThreeBeats;
    return out;
}
std::string rhythmicSummary(const RhythmicAnalysis& r){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(1);
    s<<" Rhythmic MIDI analysis: "<<r.notes<<" notes ("<<r.percussionNotes<<" percussion), "<<r.onsets<<" attack groups.";
    if(r.meters.empty())s<<" Meter unspecified;";
    else{
        s<<" MIDI meter metadata";
        for(std::size_t i=0;i<std::min<std::size_t>(4,r.meters.size());++i){auto m=r.meters[i];s<<" "<<m.tick<<":"<<m.numerator<<"/"<<m.denominator<<";";}
        if(r.meters.size()>4)s<<" additional changes omitted;";
    }
    if(r.subdivision)s<<" grid "<<r.subdivision<<" subdivisions/quarter ("<<100*r.gridCoverage<<"% within tolerance), mean absolute offset "<<r.meanAbsoluteOffsetTicks<<" ticks;";
    else s<<" grid uncertain;";
    s<<" velocity "<<r.minVelocity<<"-"<<r.maxVelocity<<", mean "<<r.meanVelocity<<", "<<r.accents<<" relative accents;";
    if(r.swingCandidate)s<<" swing candidate offbeat at "<<100*r.swingRatio<<"% of quarter ("<<r.swingPairs<<" pairs);";
    else s<<" no consistent swing evidence;";
    s<<" "<<r.offbeatSustainCandidates<<" offbeat sustain candidates, "<<r.repeatedWindows<<" repeated four-quarter windows, "<<r.mixedTwoThreeBeats<<" beats with 2:3 lane-grid evidence.";
    return s.str();
}
}
