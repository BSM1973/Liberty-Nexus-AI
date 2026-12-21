#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>
#include <tuple>
namespace nexus {
namespace {
constexpr int ppq=480,barTicks=4*ppq,totalTicks=4*barTicks;
constexpr std::array<int,9> tempos{60,72,84,96,108,120,132,144,160};
constexpr std::array<int,6> velocities{60,70,80,90,100,110};
template<class T,std::size_t N> bool contains(const std::array<T,N>& choices,T value){
    return std::find(choices.begin(),choices.end(),value)!=choices.end();
}
[[noreturn]] void reject(){throw std::invalid_argument("Plan musical invalide ou incomplet.");}
int number(std::string_view s){
    if(s.empty()||!std::all_of(s.begin(),s.end(),[](char c){return c>='0'&&c<='9';}))reject();
    int n=0;auto [p,ec]=std::from_chars(s.data(),s.data()+s.size(),n);
    if(ec!=std::errc{}||p!=s.data()+s.size()||s.empty()||(s.size()>1&&s.front()=='0'))reject();
    return n;
}
std::string_view take(std::string_view& text,char delimiter){
    auto pos=text.find(delimiter);if(pos==std::string_view::npos)reject();
    auto v=text.substr(0,pos);text.remove_prefix(pos+1);return v;
}
void validate(const GenerationPlan& p){
    if(!contains(tempos,p.bpm))reject();
    for(auto b:p.bars){
        if(b.root<0||b.root>11||b.melody1<60||b.melody1>83||b.melody2<60||b.melody2>83||
           b.rhythm<0||b.rhythm>3||!contains(velocities,b.velocity))reject();
        switch(b.quality){case ChordQuality::major:case ChordQuality::minor:case ChordQuality::suspended4:case ChordQuality::diminished:break;default:reject();}
    }
}
using Bytes=std::vector<std::uint8_t>;
void be(Bytes& b,unsigned n,int count){for(int i=count-1;i>=0;--i)b.push_back(static_cast<std::uint8_t>(n>>(i*8)));}
void vlq(Bytes& b,unsigned n){
    std::array<std::uint8_t,4> v{};int i=3;v[i]=n&127;
    while((n>>=7)!=0){if(i==0)reject();v[--i]=static_cast<std::uint8_t>((n&127)|128);}
    b.insert(b.end(),v.begin()+i,v.end());
}
void chunk(Bytes& b,std::string_view id,const Bytes& data){
    b.insert(b.end(),id.begin(),id.end());be(b,static_cast<unsigned>(data.size()),4);b.insert(b.end(),data.begin(),data.end());
}
void eot(Bytes& b,unsigned delta){vlq(b,delta);b.insert(b.end(),{0xff,0x2f,0});}
}
std::string_view generationGrammar() noexcept {
    return R"GRAM(root ::= "NEXUS1\n" tempo "\n" bar "\n" bar "\n" bar "\n" bar "\nEND"
tempo ::= "60" | "72" | "84" | "96" | "108" | "120" | "132" | "144" | "160"
bar ::= pc " " quality " " pitch " " pitch " " rhythm " " velocity
pc ::= [0-9] | "10" | "11"
quality ::= "M" | "m" | "s" | "d"
pitch ::= [67] [0-9] | "8" [0-3]
rhythm ::= [0-3]
velocity ::= "60" | "70" | "80" | "90" | "100" | "110"
)GRAM";
}
std::string generationPrompt(std::string_view request,std::string_view agent,const std::optional<MusicalContext>& context){
    if(request.empty()||request.size()>1000)throw std::invalid_argument("Objectif de génération vide ou supérieur à 1000 octets.");
    std::string p="Compose an original four-bar 4/4 MIDI sketch. Output only NEXUS1, newline, BPM, newline, then exactly four lines: root pitch class (C=0 to B=11), chord quality M major/m minor/s sus4/d diminished, two melody MIDI pitches 60-83, rhythm 0 sustained/1 quarter/2 offbeat/3 eighths, velocity 60/70/80/90/100/110. Separate fields by single spaces. Finish with END. Choose BPM from 60,72,84,96,108,120,132,144,160. Each bar has chord, bass, melodic and percussion parts. No prose. Musical goal: ";
    p+=request;
    // Use existing context guidance, but never treat it as a generated score.
    return musicalPrompt(p,agent,context);
}
GenerationPlan parseGenerationPlan(std::string_view output){
    if(output.size()>256||take(output,'\n')!="NEXUS1")reject();
    GenerationPlan p;p.bpm=number(take(output,'\n'));
    for(auto& b:p.bars){
        auto line=take(output,'\n');
        b.root=number(take(line,' '));
        auto quality=take(line,' ');
        if(quality=="M")b.quality=ChordQuality::major;
        else if(quality=="m")b.quality=ChordQuality::minor;
        else if(quality=="s")b.quality=ChordQuality::suspended4;
        else if(quality=="d")b.quality=ChordQuality::diminished;
        else reject();
        b.melody1=number(take(line,' '));b.melody2=number(take(line,' '));
        b.rhythm=number(take(line,' '));b.velocity=number(line);
    }
    if(output!="END")reject();
    validate(p);return p;
}
GeneratedMusic renderGeneration(const GenerationPlan& p){
    validate(p);GeneratedMusic music;music.bpm=p.bpm;
    auto add=[&](int pitch,int velocity,int start,int length,int channel,int track,int program){
        music.notes.push_back({pitch,std::clamp(velocity,1,127),start,length,channel,track,program});
    };
    for(int i=0;i<4;++i){
        auto b=p.bars[static_cast<std::size_t>(i)];const int base=i*barTicks,v=b.velocity;
        int third=4,fifth=7;
        if(b.quality==ChordQuality::minor||b.quality==ChordQuality::diminished)third=3;
        if(b.quality==ChordQuality::suspended4)third=5;
        if(b.quality==ChordQuality::diminished)fifth=6;
        for(int interval:{0,third,fifth})add(48+b.root+interval,v-8,base,barTicks,1,1,0);
        const int bassCount=b.rhythm==0?1:4;
        for(int beat=0;beat<bassCount;++beat)add(36+b.root,v-5,base+beat*ppq,bassCount==1?barTicks:ppq-30,2,2,33);
        const int count=b.rhythm==0?2:b.rhythm==3?8:4;
        const int step=barTicks/count;
        for(int m=0;m<count;++m){
            int offset=b.rhythm==2?ppq/2:0;
            add(m%2==0?b.melody1:b.melody2,v,base+m*step+offset,b.rhythm==2?ppq/2-20:step-20,3,3,0);
        }
        // Fixed percussion accompaniment selected by the neural rhythm code.
        for(int beat=0;beat<4;++beat){
            if(beat%2==0||b.rhythm==3)add(36,v,base+beat*ppq,90,10,4,-1);
            if(beat%2==1)add(38,v-5,base+beat*ppq,90,10,4,-1);
            add(42,v-20,base+beat*ppq+ppq/2,80,10,4,-1);
        }
    }
    return music;
}
std::vector<std::uint8_t> encodeGeneratedMidi(const GeneratedMusic& music){
    if(music.ppq!=ppq||music.endTick!=totalTicks||!contains(tempos,music.bpm)||music.notes.empty()||music.notes.size()>256)reject();
    struct Event{int tick,kind,pitch,velocity;};
    std::array<std::vector<Event>,4> events;
    constexpr std::array<int,4> channels{1,2,3,10},programs{0,33,0,-1};
    for(auto n:music.notes){
        if(n.track<1||n.track>4||n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||
           n.start<0||n.start>=totalTicks||n.duration<=0||n.duration>totalTicks-n.start)reject();
        auto i=static_cast<std::size_t>(n.track-1);
        if(n.channel!=channels[i]||n.program!=programs[i])reject();
        events[i].push_back({static_cast<int>(n.start),1,n.pitch,n.velocity});
        events[i].push_back({static_cast<int>(n.start+n.duration),0,n.pitch,0});
    }
    Bytes out,header;be(header,1,2);be(header,5,2);be(header,ppq,2);chunk(out,"MThd",header);
    Bytes conductor{0,0xff,0x51,3};be(conductor,60000000u/static_cast<unsigned>(music.bpm),3);
    conductor.insert(conductor.end(),{0,0xff,0x58,4,4,2,24,8});eot(conductor,totalTicks);chunk(out,"MTrk",conductor);
    constexpr std::array<std::string_view,4> names{"Chords","Bass","Melody","Drums"};
    for(std::size_t i=0;i<events.size();++i){
        auto& ev=events[i];if(ev.empty())reject();
        std::sort(ev.begin(),ev.end(),[](auto a,auto b){return std::tuple{a.tick,a.kind,a.pitch,a.velocity}<std::tuple{b.tick,b.kind,b.pitch,b.velocity};});
        Bytes t{0,0xff,3,static_cast<std::uint8_t>(names[i].size())};
        t.insert(t.end(),names[i].begin(),names[i].end());
        if(programs[i]>=0)t.insert(t.end(),{0,static_cast<std::uint8_t>(0xc0+channels[i]-1),static_cast<std::uint8_t>(programs[i])});
        std::array<bool,128> active{};int last=0;
        for(auto e:ev){
            if(active[e.pitch]==(e.kind==1))reject();
            active[e.pitch]=e.kind==1;
            vlq(t,e.tick-last);last=e.tick;
            t.insert(t.end(),{static_cast<std::uint8_t>((e.kind?0x90:0x80)+channels[i]-1),static_cast<std::uint8_t>(e.pitch),static_cast<std::uint8_t>(e.velocity)});
        }
        eot(t,totalTicks-last);chunk(out,"MTrk",t);
    }
    return out;
}
}
