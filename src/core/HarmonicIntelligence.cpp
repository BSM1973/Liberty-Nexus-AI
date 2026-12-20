#include "nexus/HarmonicIntelligence.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string_view>
#include <utility>
namespace nexus {
namespace {
constexpr std::array<std::string_view,12> pitchNames{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
constexpr unsigned rotate(unsigned m,int r){return ((m<<r)|(m>>(12-r)))&4095u;}
constexpr unsigned bit(int interval){return 1u<<interval;}
constexpr unsigned majorScale=bit(0)|bit(2)|bit(4)|bit(5)|bit(7)|bit(9)|bit(11);
constexpr unsigned minorScale=bit(0)|bit(2)|bit(3)|bit(5)|bit(7)|bit(8)|bit(10);
constexpr unsigned majorTriad=bit(0)|bit(4)|bit(7),minorTriad=bit(0)|bit(3)|bit(7);
constexpr unsigned dimTriad=bit(0)|bit(3)|bit(6),augTriad=bit(0)|bit(4)|bit(8);
struct Shape { unsigned mask; std::string_view name; };
constexpr std::array shapes{
    Shape{majorTriad,""}, Shape{minorTriad,"m"}, Shape{dimTriad,"dim"}, Shape{augTriad,"aug"},
    Shape{bit(0)|bit(2)|bit(7),"sus2"},Shape{bit(0)|bit(5)|bit(7),"sus4"},
    Shape{majorTriad|bit(10),"7"},Shape{majorTriad|bit(11),"maj7"},
    Shape{minorTriad|bit(10),"m7"},Shape{minorTriad|bit(11),"mMaj7"},
    Shape{dimTriad|bit(10),"m7b5"},Shape{dimTriad|bit(9),"dim7"},
    Shape{augTriad|bit(11),"augMaj7"},Shape{augTriad|bit(10),"7#5"},
    Shape{majorTriad|bit(9),"6"},Shape{minorTriad|bit(9),"m6"},
    Shape{majorTriad|bit(2),"add9"},Shape{minorTriad|bit(2),"m(add9)"},
    Shape{majorTriad|bit(10)|bit(2),"9"},Shape{majorTriad|bit(11)|bit(2),"maj9"},
    Shape{minorTriad|bit(10)|bit(2),"m9"},Shape{majorTriad|bit(10)|bit(2)|bit(5),"11"},
    Shape{majorTriad|bit(10)|bit(2)|bit(5)|bit(9),"13"}
};
struct Evidence {
    std::array<double,12> weights{};
    double total=0;
    int first=-1,last=-1;
    std::int64_t firstTick=0,lastTick=0;
    unsigned mask=0;
    void add(const MusicalNote& n){
        const int pc=n.pitch%12;
        const double w=static_cast<double>(n.duration);
        weights[pc]+=w;total+=w;mask|=bit(pc);
        if(first<0||n.start<firstTick||(n.start==firstTick&&n.pitch<first)){first=n.pitch;firstTick=n.start;}
        if(last<0||n.start>lastTick||(n.start==lastTick&&n.pitch<last)){last=n.pitch;lastTick=n.start;}
    }
};
std::vector<TonalCandidate> rank(const Evidence& e){
    std::vector<TonalCandidate> result;
    if(e.total==0)return result;
    for(int r=0;r<12;++r)for(bool minor:{false,true}){
        auto scale=rotate(minor?minorScale:majorScale,r);
        double inScale=0;for(int p=0;p<12;++p)if(scale&bit(p))inScale+=e.weights[p];
        const double endpoints=(e.first%12==r?0.035:0.0)+(e.last%12==r?0.065:0.0);
        const double score=0.65*inScale/e.total+0.20*e.weights[r]/e.total+
            0.05*e.weights[(r+7)%12]/e.total+endpoints;
        result.push_back({r,minor,score});
    }
    std::sort(result.begin(),result.end(),[](auto a,auto b){
        if(a.score!=b.score)return a.score>b.score;
        if(a.tonic!=b.tonic)return a.tonic<b.tonic;
        return a.minor<b.minor;
    });
    return result;
}
bool adequate(const Evidence& e,const std::vector<TonalCandidate>& keys){
    return std::popcount(e.mask)>=5&&keys.size()>1&&keys[0].score>=0.65&&keys[0].score-keys[1].score>=0.035;
}
std::string keyName(const TonalCandidate& k){return std::string(pitchNames[k.tonic])+(k.minor?" minor":" major");}
std::string rootDegree(int root,const TonalCandidate& key){
    constexpr std::array<std::string_view,12> majorDegrees{"I","bII","II","bIII","III","IV","#IV","V","bVI","VI","bVII","VII"};
    constexpr std::array<std::string_view,12> minorDegrees{"I","bII","II","III","#III","IV","#IV","V","VI","#VI","VII","#VII"};
    return std::string((key.minor?minorDegrees:majorDegrees)[(root-key.tonic+12)%12]);
}
struct Event {std::int64_t tick;int pitch,delta;};
}
bool isRecognizedChordMask(unsigned mask) noexcept {
    for(int root=0;root<12;++root)for(auto shape:shapes)if(mask==rotate(shape.mask,root))return true;
    return false;
}
HarmonicAnalysis analyzeHarmony(std::span<const MusicalNote> notes,int ppq){
    if(ppq<1||ppq>32767||notes.size()>4096)throw std::invalid_argument("Invalid harmonic input");
    HarmonicAnalysis out;Evidence global;std::map<std::int64_t,Evidence> windows;
    const auto window=static_cast<std::int64_t>(ppq)*8;
    std::vector<Event> events;events.reserve(notes.size()*2);
    for(const auto& n:notes){
        if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||n.start<0||n.start>10000000||
            n.duration<=0||n.duration>10000000-n.start)throw std::invalid_argument("Invalid harmonic note");
        global.add(n);windows[n.start/window].add(n);
        events.push_back({n.start,n.pitch,1});events.push_back({n.start+n.duration,n.pitch,-1});
    }
    auto ranked=rank(global);out.tonalEvidence=adequate(global,ranked);
    if(ranked.size()>3)ranked.resize(3);
    out.rankedKeys=std::move(ranked);
    std::optional<TonalCandidate> previousKey;std::int64_t previousWindow=-2;
    for(auto& [index,e]:windows){
        auto local=rank(e);
        if(adequate(e,local)){
            const auto k=local.front();
            if(previousKey&&index==previousWindow+1&&(k.tonic!=previousKey->tonic||k.minor!=previousKey->minor)&&out.possibleShifts.size()<16)
                out.possibleShifts.push_back({index*window,*previousKey,k});
            previousKey=k;previousWindow=index;
        }else previousKey.reset();
    }
    std::sort(events.begin(),events.end(),[](auto a,auto b){return a.tick<b.tick;});
    std::array<int,128> active{};std::vector<int> previousPitches;
    for(std::size_t i=0;i<events.size();){
        auto tick=events[i].tick;bool attack=false;
        do{auto e=events[i++];active[e.pitch]+=e.delta;attack|=e.delta>0;}while(i<events.size()&&events[i].tick==tick);
        if(!attack){if(std::none_of(active.begin(),active.end(),[](int count){return count>0;}))previousPitches.clear();continue;}
        std::vector<int> pitches;unsigned mask=0;
        for(int p=0;p<128;++p)if(active[p]>0){pitches.push_back(p);mask|=bit(p%12);}
        HarmonicChord c;c.tick=tick;c.pitchMask=mask;c.bass=pitches.empty()?-1:pitches.front();
        int uniqueRoot=-1;unsigned matches=0;
        for(int r=0;r<12;++r)for(auto shape:shapes)if(mask==rotate(shape.mask,r)){
            std::string label=std::string(pitchNames[r])+std::string(shape.name);
            if(c.bass%12!=r)label+="/"+std::string(pitchNames[c.bass%12]);
            c.candidates.push_back(std::move(label));uniqueRoot=r;++matches;
        }
        // Never bridge melody, unrecognized sonorities or silence when describing voice movement.
        if(!matches){previousPitches.clear();continue;}
        if(matches==1)c.root=uniqueRoot;
        if(!previousPitches.empty()){
            c.bassMotion=c.bass-previousPitches.front();
            if(pitches.size()==previousPitches.size()){
                int distance=0;for(std::size_t j=0;j<pitches.size();++j)distance+=std::abs(pitches[j]-previousPitches[j]);
                c.sortedPitchMotion=distance;
            }
        }
        if(out.tonalEvidence){
            auto key=out.rankedKeys.front();auto scale=rotate(key.minor?minorScale:majorScale,key.tonic);
            c.outsideScale=(mask&~scale)!=0;
            // Do not infer a borrowed function without context (minor dominant can be harmonic minor).
            c.possibleModalMixture=c.outsideScale&&!key.minor&&(mask&~rotate(minorScale,key.tonic))==0;
            if(c.root){
                c.degree=rootDegree(*c.root,key);
                const auto offset=(*c.root-key.tonic+12)%12;
                if(offset==0)c.functionHint="tonic candidate";
                else if(offset==7)c.functionHint="dominant candidate";
                else if(!c.outsideScale&&(offset==2||offset==5))c.functionHint="predominant candidate";
                else if(!key.minor&&!c.outsideScale&&offset==11)c.functionHint="dominant-family candidate";
            }
        }
        previousPitches=std::move(pitches);
        if(out.chords.size()<128)out.chords.push_back(std::move(c));else out.chordLimitReached=true;
    }
    return out;
}
std::string harmonicSummary(const HarmonicAnalysis& h){
    std::ostringstream s;
    s<<" Advanced harmony (symbolic heuristics):";
    if(h.rankedKeys.empty())return s.str()+" no tonal evidence.";
    if(h.tonalEvidence)s<<" favored key hypothesis "<<keyName(h.rankedKeys.front())<<" (not established);";
    else s<<" tonic uncertain;";
    s<<" ranked candidates";
    for(auto k:h.rankedKeys)s<<" "<<keyName(k)<<";";
    s<<" sounding chords at note attacks:";
    if(h.chords.empty())s<<" none recognized;";
    for(std::size_t i=0;i<std::min<std::size_t>(6,h.chords.size());++i){
        auto& c=h.chords[i];s<<" "<<c.tick<<":";
        for(std::size_t j=0;j<std::min<std::size_t>(3,c.candidates.size());++j){if(j)s<<" or ";s<<c.candidates[j];}
        if(c.candidates.size()>3)s<<" or others";
        if(!c.root)s<<" (ambiguous)";
        if(!c.degree.empty())s<<" root degree "<<c.degree;
        if(!c.functionHint.empty())s<<" "<<c.functionHint;
        if(c.outsideScale)s<<" outside key scale";
        if(c.possibleModalMixture)s<<" possible parallel-minor borrowing";
        if(c.sortedPitchMotion)s<<" pitch-motion proxy "<<*c.sortedPitchMotion<<" semitones";
        s<<";";
    }
    if(h.chords.size()>6||h.chordLimitReached)s<<" more chords omitted;";
    if(!h.possibleShifts.empty()){auto shift=h.possibleShifts.front();s<<" possible local key shift at "<<shift.tick<<" from "<<keyName(shift.from)<<" to "<<keyName(shift.to)<<" (not confirmed modulation);";}
    return s.str();
}
}
