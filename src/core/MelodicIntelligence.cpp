#include "nexus/MelodicIntelligence.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <array>
#include <cstdlib>
#include <functional>
#include <map>
#include <queue>
#include <sstream>
#include <stdexcept>
#include <utility>
namespace nexus {
namespace {
struct Selected {MusicalNote note;};
struct Event {std::int64_t tick;int pc,delta;};
bool step(int n){return std::abs(n)==1||std::abs(n)==2;}
int sign(int n){return (n>0)-(n<0);}
using Signature=std::array<std::int64_t,6>;
Signature signature(const std::vector<Selected>& line,std::size_t begin,bool contour){
    Signature key{};
    for(std::size_t j=0;j<3;++j){
        auto a=line[begin+j].note,b=line[begin+j+1].note;
        key[j]=contour?sign(b.pitch-a.pitch):b.pitch-a.pitch;
        key[j+3]=b.start-a.start;
    }
    return key;
}
}
MelodicAnalysis analyzeMelody(std::span<const MusicalNote> input,int ppq){
    if(ppq<1||ppq>32767||input.size()>4096)throw std::invalid_argument("Invalid melodic input");
    MelodicAnalysis out;
    if(input.empty())return out;
    std::vector<MusicalNote> notes(input.begin(),input.end());
    for(const auto& n:notes)if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||
        n.start<0||n.start>10000000||n.duration<=0||n.duration>10000000-n.start)
        throw std::invalid_argument("Invalid melodic note");
    std::sort(notes.begin(),notes.end(),[](auto a,auto b){
        if(a.start!=b.start)return a.start<b.start;
        if(a.pitch!=b.pitch)return a.pitch>b.pitch;
        if(a.duration!=b.duration)return a.duration>b.duration;
        return a.velocity>b.velocity;
    });
    // Select highest newly attacked sounding pitch only. Do not invent a note when
    // a sustained upper note releases and exposes a lower held note.
    using Ending=std::pair<std::int64_t,int>;
    std::priority_queue<Ending,std::vector<Ending>,std::greater<Ending>> endings;
    std::array<int,128> active{};
    std::vector<Selected> line;std::vector<bool> selected(notes.size(),false);
    for(std::size_t i=0;i<notes.size();){
        auto tick=notes[i].start;
        while(!endings.empty()&&endings.top().first<=tick){
            --active[endings.top().second];endings.pop();
        }
        auto end=i+1;while(end<notes.size()&&notes[end].start==tick)++end;
        int highest=-1;for(int p=127;p>=0;--p)if(active[p]>0){highest=p;break;}
        if(!endings.empty()||end-i>1)out.upperLineEstimate=true;
        if(notes[i].pitch>=highest){line.push_back({notes[i]});selected[i]=true;}
        for(auto j=i;j<end;++j){
            ++active[notes[j].pitch];endings.push({notes[j].start+notes[j].duration,notes[j].pitch});
        }
        i=end;
    }
    out.notes=line.size();out.lowest=127;out.highest=0;
    for(std::size_t i=0;i<line.size();++i){
        auto& n=line[i].note;
        if(i+1<line.size())n.duration=std::min(n.duration,line[i+1].note.start-n.start);
        out.lowest=std::min(out.lowest,n.pitch);out.highest=std::max(out.highest,n.pitch);
    }
    // Accompaniment membership is evaluated at each chosen melody attack.
    // Exclude every chosen melody note, and never infer chord membership from a
    // melody note itself or from a chord that is no longer sounding.
    std::vector<Event> events;events.reserve(notes.size()*2);
    for(std::size_t i=0;i<notes.size();++i)if(!selected[i]){
        auto n=notes[i];events.push_back({n.start,n.pitch%12,1});events.push_back({n.start+n.duration,n.pitch%12,-1});
    }
    std::sort(events.begin(),events.end(),[](auto a,auto b){return a.tick<b.tick;});
    std::array<int,12> pitchCounts{};std::vector<unsigned> harmony(line.size());
    std::vector<bool> chordTone(line.size(),false);
    std::size_t e=0;
    for(std::size_t i=0;i<line.size();++i){
        const auto n=line[i].note;
        while(e<events.size()&&events[e].tick<=n.start){auto x=events[e++];pitchCounts[x.pc]+=x.delta;}
        unsigned mask=0;for(int p=0;p<12;++p)if(pitchCounts[p]>0)mask|=1u<<p;
        if(!isRecognizedChordMask(mask)){++out.unknownHarmony;continue;}
        harmony[i]=mask;chordTone[i]=(mask&(1u<<(n.pitch%12)))!=0;
        if(chordTone[i])++out.chordTones;else ++out.nonChordTones;
    }
    std::vector<std::size_t> phraseIds(line.size());
    std::map<Signature,std::size_t> exact,contours;
    const auto restThreshold=std::max<std::int64_t>(1,ppq/2);
    MelodicPhrase phrase{};
    auto finishPhrase=[&]{
        ++out.phraseCount;
        if(out.phrases.size()<32)out.phrases.push_back(phrase);
    };
    for(std::size_t i=0;i<line.size();++i){
        auto n=line[i].note;
        bool start=i==0||n.start-(line[i-1].note.start+line[i-1].note.duration)>=restThreshold;
        if(start){
            if(i)finishPhrase();
            phrase={n.start,n.start+n.duration,1,n.pitch,n.pitch,n.pitch,n.pitch};
        }else{
            ++phrase.notes;phrase.end=n.start+n.duration;phrase.lastPitch=n.pitch;
            phrase.lowest=std::min(phrase.lowest,n.pitch);phrase.highest=std::max(phrase.highest,n.pitch);
            int delta=n.pitch-line[i-1].note.pitch;
            if(delta>0)++out.ascending;else if(delta<0)++out.descending;else ++out.repeated;
            if(step(delta))++out.steps;else if(std::abs(delta)>2)++out.leaps;
            out.largestLeap=std::max(out.largestLeap,std::abs(delta));
        }
        phraseIds[i]=out.phraseCount;
        if(i>0&&!start&&harmony[i]&&harmony[i]==harmony[i-1]&&chordTone[i]&&!chordTone[i-1]&&step(n.pitch-line[i-1].note.pitch))
            ++out.stepResolutions;
        if(i>=2&&phraseIds[i]==phraseIds[i-2]&&harmony[i]&&harmony[i]==harmony[i-1]&&harmony[i]==harmony[i-2]&&
           chordTone[i]&&!chordTone[i-1]&&chordTone[i-2]){
            int d1=line[i-1].note.pitch-line[i-2].note.pitch,d2=n.pitch-line[i-1].note.pitch;
            if(step(d1)&&step(d2)){
                if(sign(d1)==sign(d2))++out.passingCandidates;
                else if(n.pitch==line[i-2].note.pitch)++out.neighborCandidates;
            }
        }
        // Fixed four-note windows; compare only non-overlapping occurrences
        // inside phrases, with exact onset intervals. Contour is a weak variation hint.
        if(i>=3&&phraseIds[i]==phraseIds[i-3]){
            auto begin=i-3;auto key=signature(line,begin,false);auto contour=signature(line,begin,true);
            auto ex=exact.find(key),cv=contours.find(contour);
            auto record=[&](std::size_t first,MotifKind kind){
                int transpose=line[begin].note.pitch-line[first].note.pitch;
                if(kind==MotifKind::repeat)++out.exactRepeats;
                else if(kind==MotifKind::transposition)++out.transpositions;
                else ++out.contourVariations;
                if(out.motifs.size()<32)out.motifs.push_back({line[first].note.start,line[begin].note.start,kind,transpose});
            };
            if(ex!=exact.end()&&ex->second+4<=begin){
                record(ex->second,line[ex->second].note.pitch==line[begin].note.pitch?MotifKind::repeat:MotifKind::transposition);
            }else if(cv!=contours.end()&&cv->second+4<=begin&&signature(line,cv->second,false)!=key){
                record(cv->second,MotifKind::contourVariation);
            }
            exact.try_emplace(key,begin);contours.try_emplace(contour,begin);
        }
    }
    finishPhrase();
    return out;
}
std::string melodicSummary(const MelodicAnalysis& m){
    if(!m.notes)return " Melodic analysis: no notes.";
    std::ostringstream s;
    s<<" Melodic analysis ("<<(m.upperLineEstimate?"upper-line heuristic, not isolated melody":"monophonic notes")<<"): "<<m.notes
     <<" notes, range MIDI "<<m.lowest<<"-"<<m.highest<<", "<<m.phraseCount<<" rest-separated phrase candidates; "
     <<m.ascending<<" ascending, "<<m.descending<<" descending, "<<m.repeated<<" repeated intervals; "<<m.steps<<" steps, "<<m.leaps<<" leaps; largest interval "<<m.largestLeap<<" semitones.";
    s<<" Four-note motif candidates: "<<m.exactRepeats<<" repeats, "<<m.transpositions<<" transposed, "<<m.contourVariations<<" contour variants.";
    if(!m.phrases.empty()){
        const auto& p=m.phrases.front();
        s<<" First phrase ticks "<<p.start<<"-"<<p.end<<", MIDI "<<p.firstPitch<<" to "<<p.lastPitch<<".";
    }
    if(!m.motifs.empty()){
        const auto& motif=m.motifs.front();
        s<<" First motif match ticks "<<motif.firstTick<<" and "<<motif.repeatTick<<".";
    }
    s<<" Against recognized sounding accompaniment: "<<m.chordTones<<" chord tones, "<<m.nonChordTones<<" non-chord tones, "
     <<m.unknownHarmony<<" unclassified; "<<m.stepResolutions<<" step resolutions, "<<m.passingCandidates<<" passing, "<<m.neighborCandidates<<" neighbor candidates.";
    return s.str();
}
}
