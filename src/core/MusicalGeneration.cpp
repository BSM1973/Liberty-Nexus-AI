#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <array>
#include <charconv>
#include <stdexcept>
#include <tuple>
#include <sstream>
#include <limits>
#include <cmath>
#include <bit>
#include <utility>
namespace nexus {
namespace {
constexpr int ppq=480,barTicks=4*ppq,totalTicks=4*barTicks,arrangedTicks=16*barTicks;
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
struct ChordSpec {ChordQuality quality;std::string_view code,name;std::array<int,5> intervals;std::size_t count;};
constexpr std::array<ChordSpec,17> chords{{
    {ChordQuality::major,"M","",{0,4,7},3},
    {ChordQuality::minor,"m","m",{0,3,7},3},
    {ChordQuality::suspended4,"s","sus4",{0,5,7},3},
    {ChordQuality::diminished,"d","dim",{0,3,6},3},
    {ChordQuality::augmented,"a","aug",{0,4,8},3},
    {ChordQuality::suspended2,"t","sus2",{0,2,7},3},
    {ChordQuality::dominant7,"7","7",{0,4,7,10},4},
    {ChordQuality::major7,"J","maj7",{0,4,7,11},4},
    {ChordQuality::minor7,"n","m7",{0,3,7,10},4},
    {ChordQuality::halfDiminished7,"h","m7b5",{0,3,6,10},4},
    {ChordQuality::diminished7,"o","dim7",{0,3,6,9},4},
    {ChordQuality::major6,"6","6",{0,4,7,9},4},
    {ChordQuality::minor6,"x","m6",{0,3,7,9},4},
    {ChordQuality::add9,"A","add9",{0,4,7,14},4},
    {ChordQuality::dominant9,"9","9",{0,4,7,10,14},5},
    {ChordQuality::major9,"Q","maj9",{0,4,7,11,14},5},
    {ChordQuality::minor9,"z","m9",{0,3,7,10,14},5}
}};
const ChordSpec& spec(ChordQuality quality){
    auto it=std::find_if(chords.begin(),chords.end(),[&](auto& c){return c.quality==quality;});
    if(it==chords.end())reject();
    return *it;
}
ChordQuality qualityOf(std::string_view code){
    auto it=std::find_if(chords.begin(),chords.end(),[&](auto& c){return c.code==code;});
    if(it==chords.end())reject();
    return it->quality;
}
void validateChord(GeneratedChord c){
    if(c.root<0||c.root>11||c.inversion<0||static_cast<std::size_t>(c.inversion)>=spec(c.quality).count)reject();
}
constexpr std::array<char,6> roleCodes{'I','V','P','C','B','O'};
constexpr std::array<std::string_view,6> roleNames{"Intro","Verse","Pre-Chorus","Chorus","Bridge","Outro"};
std::size_t roleIndex(SectionRole role){
    const auto i=static_cast<std::size_t>(role);
    if(i>=roleNames.size())reject();
    return i;
}
SectionRole parseRole(std::string_view code){
    if(code.size()!=1)reject();
    auto i=std::find(roleCodes.begin(),roleCodes.end(),code.front());
    if(i==roleCodes.end())reject();
    return static_cast<SectionRole>(i-roleCodes.begin());
}
int hexDigit(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;reject();}
constexpr std::array<int,6> pitchedTracks{1,2,3,5,6,7};
constexpr std::array<int,7> midiChannels{1,2,3,10,4,5,6};
constexpr std::array<std::array<OrchestralInstrument,4>,6> palette{{
    {{{0,48,83,"Piano"},{4,48,83,"Electric Piano"},{24,48,83,"Nylon Guitar"},{48,48,83,"String Ensemble"}}},
    {{{32,36,47,"Acoustic Bass"},{33,36,47,"Finger Bass"},{34,36,47,"Pick Bass"},{35,36,47,"Fretless Bass"}}},
    {{{0,48,95,"Piano"},{40,55,95,"Violin"},{71,50,95,"Clarinet"},{73,60,95,"Flute"}}},
    {{{40,55,91,"Violin"},{41,48,84,"Viola"},{42,36,72,"Cello"},{48,48,84,"String Ensemble"}}},
    {{{68,58,88,"Oboe"},{70,34,72,"Bassoon"},{71,50,88,"Clarinet"},{73,60,96,"Flute"}}},
    {{{56,55,84,"Trumpet"},{57,40,72,"Trombone"},{60,41,76,"French Horn"},{61,48,84,"Brass Section"}}}
}};
std::size_t paletteIndex(int track){
    auto it=std::find(pitchedTracks.begin(),pitchedTracks.end(),track);
    if(it==pitchedTracks.end())reject();
    return static_cast<std::size_t>(it-pitchedTracks.begin());
}
int inRegister(int pitch,OrchestralInstrument instrument){
    while(pitch<instrument.low)pitch+=12;
    while(pitch>instrument.high)pitch-=12;
    return pitch;
}
constexpr std::array<GeneratedStyleProfile,8> styles{{
    {"Pop",       {8,-3,2,-3,3,-2,2,-2,6,-3,2,-3,3,-2,2,-2},  {0,2,4,0,-2,-2,0}, {90,90,95,100,100,95,90}, {2,4,0,0}},
    {"Rock",      {8,-4,0,-3,10,-4,1,-3,8,-4,0,-3,10,-4,1,-3},{2,5,3,2,-3,-3,2}, {90,85,90,100,95,90,80},  {5,8,0,3}},
    {"Funk",      {9,-5,3,6,-2,3,8,-4,7,-4,4,7,-2,4,9,-3},   {2,6,1,1,-1,1,3},  {60,65,80,100,85,80,65},  {4,3,5,0}},
    {"Jazz",      {1,-3,2,5,5,-4,1,7,0,-3,2,5,6,-4,1,7},     {-2,1,4,-2,0,3,-1}, {80,95,95,100,95,95,75},  {-6,0,6,-3}},
    {"Hip-hop",   {10,-4,1,-3,2,-4,5,-2,8,-3,0,-4,5,-3,3,-2}, {-2,6,1,1,-2,-2,-2},{85,95,90,100,100,90,90}, {8,5,-2,0}},
    {"Electronic",{12,-4,2,-4,12,-4,3,-4,12,-4,2,-4,12,-4,3,-4},{0,5,2,2,-1,-1,0},{75,80,85,100,95,85,75},  {8,2,3,0}},
    {"Cinematic", {5,-1,0,-1,0,-1,0,-1,3,-1,0,-1,0,-1,0,-1},  {0,-2,1,-3,5,3,5}, {100,100,100,100,100,100,95},{-3,-4,-5,3}},
    {"Latin",     {7,0,2,5,0,-3,7,0,4,6,0,-3,7,0,3,5},       {3,4,2,0,-2,2,4},  {75,80,90,100,95,90,75},  {1,2,5,7}}
}};
void validate(const GenerationPlan& p){
    if(!contains(tempos,p.bpm)||(p.protocolVersion<1||p.protocolVersion>9))reject();
    if(p.protocolVersion>=5){
        if(!p.arrangement)reject();
        for(const auto& section:*p.arrangement){
            (void)roleIndex(section.role);
            if(section.energy<0||section.energy>2)reject();
            for(auto cell:section.cells)if(cell.sourceBar<0||cell.sourceBar>3||cell.layers<1||cell.layers>15)reject();
        }
    }else if(p.arrangement)reject();
    if(p.protocolVersion>=6){
        if(!p.orchestration)reject();
        for(auto choice:p.orchestration->choices)if(choice<0||choice>3)reject();
        bool active=false;
        for(auto section:p.orchestration->sections){
            if(section.layers<0||section.layers>7||section.registerMode<0||section.registerMode>2)reject();
            active|=section.layers!=0;
        }
        if(!active)reject();
    }else if(p.orchestration)reject();
    if(p.protocolVersion>=7){
        if(!p.expression)reject();
        for(auto profile:p.expression->profiles)if(profile<0||profile>3)reject();
        for(auto e:p.expression->sections){
            if(e.curve<0||e.curve>3||e.articulation<0||e.articulation>3||
               e.modulation<0||e.modulation>3||e.humanization<0||e.humanization>2)reject();
        }
    }else if(p.expression)reject();
    if(p.protocolVersion>=8){
        if(!p.style)reject();
        bool active=false;
        for(auto section:*p.style){
            if(section.genre<0||section.genre>7||section.strength<0||section.strength>2)reject();
            active|=section.strength!=0;
        }
        if(!active)reject();
    }else if(p.style)reject();
    if(p.protocolVersion==9){
        if(!p.reasoning)reject();
        for(const auto& goal:*p.reasoning){
            if(goal.goal<0||goal.goal>5)reject();
            for(auto bar:goal.alternative)if(bar<0||bar>3)reject();
        }
    }else if(p.reasoning)reject();
    for(const auto& b:p.bars){
        if(b.melody1<60||b.melody1>83||b.melody2<60||b.melody2>83||
           b.rhythm<0||b.rhythm>3||!contains(velocities,b.velocity))reject();
        validateChord({b.root,b.quality,b.inversion});
        for(const auto& half:b.melody){
            if(p.protocolVersion<3){if(!half.empty())reject();continue;}
            if(half.empty()||half.size()>4)reject();
            int eighths=0;bool pitched=false;
            for(auto e:half){
                if((e.pitch!=-1&&(e.pitch<48||e.pitch>95))||e.eighths<1||e.eighths>4)reject();
                eighths+=e.eighths;pitched|=e.pitch!=-1;
            }
            if(eighths!=4||!pitched)reject();
        }
        if(p.protocolVersion>=4){
            if(!b.drums||b.drums->swing<0||b.drums->swing>2)reject();
            bool active=false;
            for(auto d:b.drums->beats){
                for(int mask:{d.kick,d.snare,d.hat,d.tom})if(mask<0||mask>15)reject();
                if(d.dynamics<0||d.dynamics>2)reject();
                active|=(d.kick|d.snare|d.hat|d.tom)!=0;
            }
            if(!active)reject();
        }else if(b.drums)reject();
        if(p.protocolVersion==1){
            if(b.secondChord||b.target||b.inversion!=0||
               (b.quality!=ChordQuality::major&&b.quality!=ChordQuality::minor&&b.quality!=ChordQuality::suspended4&&b.quality!=ChordQuality::diminished))reject();
        }else{
            if(!b.secondChord||!b.target||b.target->tonic<0||b.target->tonic>11)reject();
            validateChord(*b.secondChord);
        }
    }
}
constexpr std::array<std::string_view,12> pitchNames{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
int bassClass(GeneratedChord c){return (c.root+spec(c.quality).intervals[static_cast<std::size_t>(c.inversion)])%12;}
std::string chordName(GeneratedChord c){
    std::string name(pitchNames[static_cast<std::size_t>(c.root)]);name+=spec(c.quality).name;
    if(c.inversion){name+="/";name+=pitchNames[static_cast<std::size_t>(bassClass(c))];}
    return name;
}
// Construct ascending voicings with the selected inversion as the lowest note.
// The optional octave placement minimizes a symmetric nearest-note distance;
// this is register smoothing, not proof of voice-by-voice counterpoint.
std::vector<int> voicing(GeneratedChord c,const std::vector<int>& previous){
    auto shape=spec(c.quality);std::vector<int> base;
    for(std::size_t i=0;i<shape.count;++i){
        auto index=(static_cast<std::size_t>(c.inversion)+i)%shape.count;
        int pitch=48+c.root+shape.intervals[index];
        while(!base.empty()&&pitch<=base.back())pitch+=12;
        base.push_back(pitch);
    }
    std::vector<int> best;int bestCost=std::numeric_limits<int>::max();
    auto nearest=[](const std::vector<int>& a,const std::vector<int>& b){
        int sum=0;for(int x:a){int distance=128;for(int y:b)distance=std::min(distance,std::abs(x-y));sum+=distance;}return sum;
    };
    for(int octave:{0,-12,12,-24}){
        auto candidate=base;for(auto& n:candidate)n+=octave;
        if(candidate.front()<48||candidate.back()>83)continue;
        int cost=previous.empty()?std::abs(octave):nearest(previous,candidate)+nearest(candidate,previous);
        if(cost<bestCost){bestCost=cost;best=std::move(candidate);}
    }
    if(best.empty())reject();
    return best;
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
OrchestralInstrument orchestralInstrument(int track,int choice){
    if(choice<0||choice>3)reject();
    return palette[paletteIndex(track)][static_cast<std::size_t>(choice)];
}
const GeneratedStyleProfile& generatedStyleProfile(int genre){
    if(genre<0||genre>=static_cast<int>(styles.size()))reject();
    return styles[static_cast<std::size_t>(genre)];
}
std::string_view generationGrammar() noexcept {
    return R"GRAM(root ::= "NEXUS9\nSTYLE\n" styleform "\nGOALS\n" goal goal goal goal "\n" tempo "\n" bar "\n" bar "\n" bar "\n" bar "\nFORM\n" section "\n" section "\n" section "\n" section "\nORCH\n" choice choice choice choice choice choice "\n" orchestralform "\nEXPR\n" choice choice choice choice choice choice "\n" expr " " expr " " expr " " expr "\nALT\n" alternative " " alternative " " alternative " " alternative "\nEND"
tempo ::= "60" | "72" | "84" | "96" | "108" | "120" | "132" | "144" | "160"
bar ::= pc " " mode " " chord " " chord " " rhythm " " velocity " | " h4 " | " h4 " | " swing " " drumbar
pc ::= [0-9] | "10" | "11"
mode ::= "M" | "m"
chord ::= pc " " (triad " " [0-2] | tetrad " " [0-3] | pentad " " [0-4])
triad ::= "M" | "m" | "s" | "d" | "a" | "t"
tetrad ::= "7" | "J" | "n" | "h" | "o" | "6" | "x" | "A"
pentad ::= "9" | "Q" | "z"
pitch ::= "48" | "49" | [5-8] [0-9] | "9" [0-5]
tone ::= pitch | "R"
h4 ::= pitch ":4" | pitch ":3" " " tone ":1" | pitch ":2" " " a2 | pitch ":1" " " a3 | "R:3 " pitch ":1" | "R:2 " h2 | "R:1 " h3
h3 ::= pitch ":3" | pitch ":2" " " tone ":1" | pitch ":1" " " a2 | "R:2 " pitch ":1" | "R:1 " h2
h2 ::= pitch ":2" | pitch ":1" " " tone ":1" | "R:1 " pitch ":1"
a3 ::= tone ":3" | tone ":2" " " tone ":1" | tone ":1" " " a2
a2 ::= tone ":2" | tone ":1" " " tone ":1"
swing ::= [0-2]
hex ::= [0-9a-f]
nz ::= [1-9a-f]
dyn ::= [0-2]
beat ::= hex hex hex hex dyn
active ::= nz hex hex hex dyn | "0" nz hex hex dyn | "00" nz hex dyn | "000" nz dyn
drumbar ::= active " " beat " " beat " " beat | beat " " active " " beat " " beat | beat " " beat " " active " " beat | beat " " beat " " beat " " active
section ::= role " " energy " " cell " " cell " " cell " " cell
role ::= [IVPCBO]
energy ::= [0-2]
cell ::= [1-4] nz
choice ::= [0-3]
orch ::= [0-7] [0-2]
orchactive ::= [1-7] [0-2]
orchestralform ::= orchactive " " orch " " orch " " orch | orch " " orchactive " " orch " " orch | orch " " orch " " orchactive " " orch | orch " " orch " " orch " " orchactive
expr ::= choice choice choice [0-2]
stylecode ::= [0-7] [0-2]
styleactive ::= [0-7] [1-2]
styleform ::= styleactive " " stylecode " " stylecode " " stylecode | stylecode " " styleactive " " stylecode " " stylecode | stylecode " " stylecode " " styleactive " " stylecode | stylecode " " stylecode " " stylecode " " styleactive
goal ::= [0-5]
alternative ::= [1-4] [1-4] [1-4] [1-4]
rhythm ::= [0-3]
velocity ::= "60" | "70" | "80" | "90" | "100" | "110"
)GRAM";
}
std::string generationPrompt(std::string_view request,std::string_view agent,const std::optional<MusicalContext>& context){
    if(request.empty()||request.size()>1000)throw std::invalid_argument("Objectif de génération vide ou supérieur à 1000 octets.");
    std::string p="Create an original sixteen-bar 4/4 arrangement from four generated source bars. Output NEXUS9, newline, STYLE, newline, four two-digit style codes (one per future four-bar section): first digit 0 pop/1 rock/2 funk/3 jazz/4 hip-hop/5 electronic/6 cinematic/7 Latin; second digit 0 neutral/1 subtle/2 strong. At least one nonzero strength. Select based on the request, use fusion only where appropriate. Then GOALS on its own line, then four goal digits: 0 cohesion, 1 build density, 2 contrast, 3 tonic resolution, 4 motif repetition, 5 release density. One goal per section. Then BPM, newline, four source lines: intended tonic pitch class (C=0 to B=11), mode M/m, first chord root quality inversion, second chord root quality inversion, accompaniment rhythm 0-3, velocity 60/70/80/90/100/110, space | space, first melody half, space | space, second melody half, space | space, swing digit 0 straight/1 light/2 strong, then four five-character beat codes separated by spaces. Each beat code is four lowercase hex masks (kick, snare, closed hat, low tom) then dynamics digit (0 normal, 1 accent, 2 ghost snare). Mask bits 1,2,4,8 are sixteenth positions 1,e,&,a; combine bits (f=all, 0=silent). Example 10500 = kick on 1, no snare, hats on 1 and &, no tom, normal. 04002 = ghost snare on &, other lanes silent. At least one drum hit per bar. Vary patterns, syncopations and tom fills. Bass rhythm 0=sustained, 1/2=quarter pulses, 3=kick-linked within chord boundaries. Choose genre-appropriate original harmonic vocabulary, rhythm and phrasing: pop melodic hooks, rock backbeat, funk syncopation, jazz extended chords and swing, hip-hop sparse groove, electronic steady pulse, cinematic sustained textures, Latin syncopated percussion (not authentic genre guarantees). Each chord and melody half lasts two beats (four eighth-note units). In each melody half write 1-4 events separated by spaces, pitch:duration (MIDI 48-95 or R rest, duration 1-4 eighths, total exactly 4, at least one pitch). Use varied phrases, motifs, chord tones, passing notes and stepwise resolutions where appropriate. Quality codes: M major, m minor, s sus4, d diminished, a augmented, t sus2 (inversions 0-2); 7 dominant7, J major7, n minor7, h half-diminished7, o diminished7, 6 major6, x minor6, A add9 (0-3); 9 dominant9, Q major9, z minor9 (0-4). After four source bars write FORM on its own line, then four section lines (each four bars). Each line: role I intro/V verse/P prechorus/C chorus/B bridge/O outro, energy 0 soft/1 normal/2 strong, then four two-character cells separated by spaces. Each cell: source bar 1-4 then nonzero lowercase hex layer mask (1 chords, 2 bass, 4 melody, 8 drums; combine, f all). Example I 0 11 21 3b 4f builds layers. Vary order, density and energy; use contrasting sections and returns. Then ORCH on its own line, then six digits (each 0-3) choosing instruments in this order: chords piano/electric piano/nylon guitar/strings; bass acoustic/finger/pick/fretless; lead piano/violin/clarinet/flute; strings violin/viola/cello/ensemble; winds oboe/bassoon/clarinet/flute; brass trumpet/trombone/horn/ensemble. Next line four two-digit section codes: layer mask 0-7 (1 strings sustain chords, 2 winds double melody, 4 brass chord accents; combine), then register 0 low/1 middle/2 high. At least one section has orchestral layers. Example 11 31 72 00. Then EXPR on its own line, six profile digits 0 neutral/1 soft/2 strong/3 expressive for chords,bass,lead,strings,winds,brass. Next line four four-digit section codes: curve 0 flat/1 crescendo/2 decrescendo/3 arch; articulation 0 legato/1 staccato/2 tenuto/3 marcato; CC1 modulation depth 0-3; humanization 0-2. Example 1021 2130 3232 0200. Match phrasing and dynamics to each section. Then ALT on its own line, four four-digit alternative source-bar sequences (1-4), one per section separated by spaces. Preserve each section layer mask and energy. Offer useful alternatives to the primary FORM. Finish END. BPM 60,72,84,96,108,120,132,144,160. No prose. Goal: ";
    p+=request;
    // Use existing context guidance, but never treat it as a generated score.
    return musicalPrompt(p,agent,context);
}
GenerationPlan parseGenerationPlan(std::string_view output){
    if(output.size()>1024)reject();
    auto version=take(output,'\n');
    GenerationPlan p;
    if(version=="NEXUS9")p.protocolVersion=9;
    else if(version=="NEXUS8")p.protocolVersion=8;
    else if(version=="NEXUS7")p.protocolVersion=7;
    else if(version=="NEXUS6")p.protocolVersion=6;
    else if(version=="NEXUS5")p.protocolVersion=5;
    else if(version=="NEXUS4")p.protocolVersion=4;
    else if(version=="NEXUS3")p.protocolVersion=3;
    else if(version=="NEXUS2")p.protocolVersion=2;
    else if(version!="NEXUS1")reject();
    if(p.protocolVersion>=8){
        if(take(output,'\n')!="STYLE")reject();
        auto line=take(output,'\n');std::array<GeneratedStyleSection,4> sections{};
        for(std::size_t i=0;i<4;++i){
            auto code=i<3?take(line,' '):line;
            if(code.size()!=2||code[0]<'0'||code[0]>'7'||code[1]<'0'||code[1]>'2')reject();
            sections[i]={code[0]-'0',code[1]-'0'};
        }
        p.style=sections;
    }
    if(p.protocolVersion==9){
        if(take(output,'\n')!="GOALS")reject();
        auto goals=take(output,'\n');if(goals.size()!=4)reject();
        std::array<GeneratedReasoningSection,4> choices{};
        for(std::size_t i=0;i<4;++i){
            if(goals[i]<'0'||goals[i]>'5')reject();
            choices[i].goal=goals[i]-'0';
        }
        p.reasoning=choices;
    }
    p.bpm=number(take(output,'\n'));
    for(auto& b:p.bars){
        auto line=take(output,'\n');
        if(p.protocolVersion>=2){
            auto tonic=number(take(line,' '));auto mode=take(line,' ');
            if(mode!="M"&&mode!="m")reject();
            b.target=TonalTarget{tonic,mode=="m"};
        }
        b.root=number(take(line,' '));b.quality=qualityOf(take(line,' '));
        if(p.protocolVersion>=2){
            b.inversion=number(take(line,' '));
            auto root=number(take(line,' '));auto quality=qualityOf(take(line,' '));
            b.secondChord=GeneratedChord{root,quality,number(take(line,' '))};
        }
        if(p.protocolVersion<3){
            b.melody1=number(take(line,' '));b.melody2=number(take(line,' '));
            b.rhythm=number(take(line,' '));b.velocity=number(line);
        }else{
            b.rhythm=number(take(line,' '));b.velocity=number(take(line,' '));
            if(take(line,' ')!="|")reject();
            auto split=line.find(" | ");if(split==std::string_view::npos)reject();
            auto second=line.substr(split+3);
            if(p.protocolVersion>=4){
                auto end=second.find(" | ");if(end==std::string_view::npos)reject();
                auto drumText=second.substr(end+3);second=second.substr(0,end);
                GeneratedDrums drums;drums.swing=number(take(drumText,' '));
                for(std::size_t i=0;i<4;++i){
                    auto code=i<3?take(drumText,' '):drumText;
                    if(code.size()!=5||code[4]<'0'||code[4]>'2')reject();
                    drums.beats[i]={hexDigit(code[0]),hexDigit(code[1]),hexDigit(code[2]),hexDigit(code[3]),code[4]-'0'};
                }
                b.drums=drums;
            }
            std::array<std::string_view,2> halves{line.substr(0,split),second};
            for(std::size_t h=0;h<halves.size();++h){
                auto text=halves[h];
                while(!text.empty()){
                    auto space=text.find(' ');
                    auto event=space==std::string_view::npos?text:take(text,' ');
                    if(space==std::string_view::npos)text={};
                    else if(text.empty())reject();
                    auto pitch=take(event,':');
                    b.melody[h].push_back({pitch=="R"?-1:number(pitch),number(event)});
                    if(b.melody[h].size()>4)reject();
                }
            }
        }
    }
    if(p.protocolVersion>=5){
        if(take(output,'\n')!="FORM")reject();
        std::array<GeneratedSection,4> sections{};
        for(auto& section:sections){
            auto line=take(output,'\n');
            section.role=parseRole(take(line,' '));section.energy=number(take(line,' '));
            for(std::size_t i=0;i<4;++i){
                auto cell=i<3?take(line,' '):line;
                if(cell.size()!=2||cell[0]<'1'||cell[0]>'4')reject();
                section.cells[i]={cell[0]-'1',hexDigit(cell[1])};
            }
        }
        p.arrangement=sections;
    }
    if(p.protocolVersion>=6){
        if(take(output,'\n')!="ORCH")reject();
        auto choices=take(output,'\n');if(choices.size()!=6)reject();
        GeneratedOrchestration o;
        for(std::size_t i=0;i<6;++i){
            if(choices[i]<'0'||choices[i]>'3')reject();
            o.choices[i]=choices[i]-'0';
        }
        auto line=take(output,'\n');
        for(std::size_t i=0;i<4;++i){
            auto code=i<3?take(line,' '):line;
            if(code.size()!=2||code[0]<'0'||code[0]>'7'||code[1]<'0'||code[1]>'2')reject();
            o.sections[i]={code[0]-'0',code[1]-'0'};
        }
        p.orchestration=o;
    }
    if(p.protocolVersion>=7){
        if(take(output,'\n')!="EXPR")reject();
        GeneratedExpression expression;
        auto profiles=take(output,'\n');if(profiles.size()!=6)reject();
        for(std::size_t i=0;i<6;++i){
            if(profiles[i]<'0'||profiles[i]>'3')reject();
            expression.profiles[i]=profiles[i]-'0';
        }
        auto line=take(output,'\n');
        for(std::size_t i=0;i<4;++i){
            auto code=i<3?take(line,' '):line;
            if(code.size()!=4||code[0]<'0'||code[0]>'3'||code[1]<'0'||code[1]>'3'||
               code[2]<'0'||code[2]>'3'||code[3]<'0'||code[3]>'2')reject();
            expression.sections[i]={code[0]-'0',code[1]-'0',code[2]-'0',code[3]-'0'};
        }
        p.expression=expression;
    }
    if(p.protocolVersion==9){
        if(take(output,'\n')!="ALT")reject();
        auto line=take(output,'\n');
        for(std::size_t i=0;i<4;++i){
            auto code=i<3?take(line,' '):line;if(code.size()!=4)reject();
            for(std::size_t j=0;j<4;++j){
                if(code[j]<'1'||code[j]>'4')reject();
                (*p.reasoning)[i].alternative[j]=code[j]-'1';
            }
        }
    }
    if(output!="END")reject();
    validate(p);return p;
}
std::string generatedHarmonySummary(const GenerationPlan& p){
    validate(p);std::ostringstream s;
    s<<"Harmonie / Harmony:";
    std::optional<TonalTarget> previousTarget;
    std::optional<GeneratedChord> previous;
    std::size_t targetChanges=0,cadenceCandidates=0;
    for(auto b:p.bars){
        if(b.target){
            if(previousTarget&&(previousTarget->tonic!=b.target->tonic||previousTarget->minor!=b.target->minor))++targetChanges;
            previousTarget=b.target;
            s<<" ["<<pitchNames[static_cast<std::size_t>(b.target->tonic)]<<(b.target->minor?" minor":" major")<<" target]";
        }
        auto report=[&](GeneratedChord c){
            s<<" "<<chordName(c);
            if(previous&&b.target&&c.root==b.target->tonic&&
               (c.quality==ChordQuality::major||c.quality==ChordQuality::minor||c.quality==ChordQuality::major7||c.quality==ChordQuality::minor7||
                c.quality==ChordQuality::major9||c.quality==ChordQuality::minor9)&&
               previous->root==(c.root+7)%12&&
               (previous->quality==ChordQuality::major||previous->quality==ChordQuality::dominant7||previous->quality==ChordQuality::dominant9))
                ++cadenceCandidates;
            previous=c;
        };
        report({b.root,b.quality,b.inversion});if(b.secondChord){s<<" /";report(*b.secondChord);}s<<" ;";
    }
    if(p.protocolVersion>=2)s<<"\nTonal target changes (not confirmed modulations): "<<targetChanges<<"; V-I/i root-motion candidates: "<<cadenceCandidates<<".";
    return s.str();
}
GeneratedMelodyAnalysis analyzeGeneratedMelody(const GenerationPlan& p){
    validate(p);GeneratedMelodyAnalysis a;
    if(p.protocolVersion<3)return a;
    struct Half {const std::vector<GeneratedMelodyEvent>* events;unsigned mask;};
    std::vector<Half> halves;
    for(const auto& b:p.bars){
        const std::array<GeneratedChord,2> cs{{{b.root,b.quality,b.inversion},*b.secondChord}};
        for(std::size_t h=0;h<2;++h){
            auto shape=spec(cs[h].quality);unsigned mask=0;
            for(std::size_t i=0;i<shape.count;++i)mask|=1u<<((cs[h].root+shape.intervals[i])%12);
            halves.push_back({&b.melody[h],mask});
        }
    }
    auto member=[](int pitch,unsigned mask){return pitch>=0&&(mask&(1u<<(pitch%12)));};
    auto step=[](int delta){return std::abs(delta)==1||std::abs(delta)==2;};
    int previous=-1;
    for(std::size_t h=0;h<halves.size();++h){
        const auto& es=*halves[h].events;auto mask=halves[h].mask;
        for(std::size_t i=0;i<es.size();++i){
            auto pitch=es[i].pitch;
            if(pitch<0){++a.rests;previous=-1;continue;}
            ++a.notes;a.lowest=a.lowest<0?pitch:std::min(a.lowest,pitch);a.highest=std::max(a.highest,pitch);
            if(member(pitch,mask))++a.chordTones;else ++a.nonChordTones;
            if(previous>=0){if(pitch>previous)++a.ascending;else if(pitch<previous)++a.descending;else ++a.repeated;}
            previous=pitch;
            if(i>=1&&es[i-1].pitch>=0&&!member(es[i-1].pitch,mask)&&member(pitch,mask)&&step(pitch-es[i-1].pitch))
                ++a.stepResolutions;
            if(i>=2&&es[i-2].pitch>=0&&es[i-1].pitch>=0&&member(es[i-2].pitch,mask)&&!member(es[i-1].pitch,mask)&&member(pitch,mask)){
                int d1=es[i-1].pitch-es[i-2].pitch,d2=pitch-es[i-1].pitch;
                if(step(d1)&&step(d2)&&((d1>0)==(d2>0)))++a.passingCandidates;
            }
        }
        // Compare complete half-phrases by durations, rest positions and pitch
        // differences. Require at least three pitched events; count one match.
        if(std::count_if(es.begin(),es.end(),[](auto e){return e.pitch>=0;})<3)continue;
        bool exact=false,transposed=false;
        for(std::size_t prior=0;prior<h;++prior){
            const auto& old=*halves[prior].events;if(old.size()!=es.size())continue;
            std::optional<int> delta;bool match=true;
            for(std::size_t i=0;i<es.size();++i){
                if(es[i].eighths!=old[i].eighths||((es[i].pitch<0)!=(old[i].pitch<0))){match=false;break;}
                if(es[i].pitch<0)continue;
                int d=es[i].pitch-old[i].pitch;
                if(delta&&*delta!=d){match=false;break;}delta=d;
            }
            if(match&&delta){if(*delta==0)exact=true;else transposed=true;}
        }
        if(exact)++a.exactMotifs;else if(transposed)++a.transposedMotifs;
    }
    return a;
}
std::string generatedMelodySummary(const GenerationPlan& p){
    auto a=analyzeGeneratedMelody(p);
    if(p.protocolVersion<3)return "Melody: legacy alternating-pitch pattern.";
    std::ostringstream s;
    s<<"Melody / Mélodie: "<<a.notes<<" notes, "<<a.rests<<" rests; MIDI "<<a.lowest<<"-"<<a.highest
     <<"; chord/non-chord attacks "<<a.chordTones<<"/"<<a.nonChordTones
     <<"; step-resolution candidates "<<a.stepResolutions<<", passing candidates "<<a.passingCandidates
     <<"; exact/transposed half-phrase motifs "<<a.exactMotifs<<"/"<<a.transposedMotifs
     <<"; up/down/repeated intervals "<<a.ascending<<"/"<<a.descending<<"/"<<a.repeated
     <<". Symbolic observations, not musical-quality scores.";
    return s.str();
}
GeneratedRhythmAnalysis analyzeGeneratedRhythm(const GenerationPlan& p){
    validate(p);GeneratedRhythmAnalysis a;
    if(p.protocolVersion<4)return a;
    std::optional<GeneratedDrums> previous;
    for(const auto& b:p.bars){
        const auto& d=*b.drums;bool changed=previous&&previous->swing!=d.swing;
        for(std::size_t i=0;i<4;++i){
            auto beat=d.beats[i];
            auto count=[](int mask){return static_cast<std::size_t>(std::popcount(static_cast<unsigned>(mask)));};
            a.kicks+=count(beat.kick);a.snares+=count(beat.snare);a.hats+=count(beat.hat);a.toms+=count(beat.tom);
            if(beat.dynamics==2)a.ghostSnares+=count(beat.snare);
            for(int mask:{beat.kick,beat.snare,beat.hat,beat.tom}){
                if(beat.dynamics==1)a.accentedHits+=count(mask);
                a.offbeatHits+=count(mask&14);
                if(d.swing)a.swungHits+=count(mask&10);
            }
            if(previous){
                auto old=previous->beats[i];
                changed|=std::tie(beat.kick,beat.snare,beat.hat,beat.tom,beat.dynamics)!=
                    std::tie(old.kick,old.snare,old.hat,old.tom,old.dynamics);
            }
        }
        if(changed)++a.patternChanges;
        previous=d;
    }
    return a;
}
std::string generatedRhythmSummary(const GenerationPlan& p){
    auto a=analyzeGeneratedRhythm(p);
    if(p.protocolVersion<4)return "Rythme / Rhythm: legacy percussion pattern.";
    std::ostringstream s;
    s<<"Rythme / Rhythm: kick "<<a.kicks<<", snare "<<a.snares<<", hi-hat "<<a.hats<<", toms "<<a.toms
     <<"; ghost snare "<<a.ghostSnares<<", accents "<<a.accentedHits
     <<"; offbeat attacks "<<a.offbeatHits<<", swung hits "<<a.swungHits
     <<"; bar-to-bar changes "<<a.patternChanges<<". Symbolic observations, not groove-quality scores.";
    return s.str();
}
GeneratedArrangementAnalysis analyzeGeneratedArrangement(const GenerationPlan& p){
    validate(p);GeneratedArrangementAnalysis a;
    if(!p.arrangement)return a;
    unsigned roles=0,sources=0;int previous=0;
    const auto form=p.reasoning?reviewGeneratedReasoning(p).form:*p.arrangement;
    for(const auto& section:form){
        ++a.sections;roles|=1u<<roleIndex(section.role);
        for(auto cell:section.cells){
            ++a.bars;sources|=1u<<cell.sourceBar;
            if(previous&&previous!=cell.layers)++a.layerChanges;
            previous=cell.layers;
            for(std::size_t i=0;i<4;++i)if(cell.layers&(1<<i))++a.activeBars[i];
        }
    }
    a.distinctRoles=std::popcount(roles);a.distinctSources=std::popcount(sources);
    return a;
}
std::string generatedArrangementSummary(const GenerationPlan& p){
    const auto a=analyzeGeneratedArrangement(p);
    if(!p.arrangement)return "Arrangement: 4 mesures / bars.";
    std::ostringstream s;s<<"Arrangement: "<<a.bars<<" mesures / bars; ";
    for(std::size_t i=0;i<4;++i){
        if(i)s<<" / ";
        s<<roleNames[roleIndex((*p.arrangement)[i].role)]<<" ("<<i*4+1<<"-"<<i*4+4<<")";
    }
    s<<"\nMotifs distincts / sources: "<<a.distinctSources
     <<"; changements de couches / layer changes: "<<a.layerChanges
     <<"; mesures actives accords/basse/mélodie/batterie: ";
    for(std::size_t i=0;i<4;++i){if(i)s<<"/";s<<a.activeBars[i];}
    return s.str();
}
std::string generatedOrchestrationSummary(const GenerationPlan& p){
    validate(p);
    if(!p.orchestration)return "Orchestration: 4 pistes / tracks.";
    std::ostringstream s;s<<"Orchestration (GM): ";
    for(std::size_t i=0;i<6;++i){
        if(i)s<<" / ";
        s<<orchestralInstrument(pitchedTracks[i],p.orchestration->choices[i]).name;
    }
    s<<"\nCouches orchestrales par section / orchestral layers: ";
    for(std::size_t i=0;i<4;++i){
        if(i)s<<" / ";
        auto section=p.orchestration->sections[i];
        s<<roleNames[roleIndex((*p.arrangement)[i].role)]<<" ";
        if(!section.layers)s<<"-";
        if(section.layers&1)s<<"Strings ";
        if(section.layers&2)s<<"Winds ";
        if(section.layers&4)s<<"Brass ";
        s<<"["<<(section.registerMode==0?"low":section.registerMode==1?"mid":"high")<<"]";
    }
    return s.str();
}
namespace {
constexpr int sectionTicks=4*barTicks;
constexpr std::array<int,4> profileVel{0,-12,10,3},profileCC{90,70,108,88},profileMod{100,75,100,125};
int curveOffset(int curve,int step){
    if(curve==1)return -15+2*step;
    if(curve==2)return 15-2*step;
    if(curve==3)return -15+4*std::min(step,15-step);
    return 0;
}
void applyExpression(GeneratedMusic& music,const GeneratedExpression& plan){
    // Work from original onsets so simultaneous chord notes share a delay, and
    // length changes cannot cross the next original onset or the bar boundary.
    const auto original=music.notes;
    std::array<std::array<bool,4>,7> used{};
    for(std::size_t i=0;i<music.notes.size();++i){
        auto& n=music.notes[i];if(n.track==4)continue;
        const int section=static_cast<int>(n.start/sectionTicks);
        const auto e=plan.sections[section];const int profile=plan.profiles[paletteIndex(n.track)];
        used[n.track-1][section]=true;
        const int step=static_cast<int>((n.start%sectionTicks)/ppq);
        int jitter=e.humanization?((static_cast<int>(n.start/120)+n.track*3)%5-2)*e.humanization:0;
        n.velocity=std::clamp(n.velocity+profileVel[profile]+curveOffset(e.curve,step)/2+
                              (e.articulation==3?8:0)+jitter,1,127);
        const auto start=n.start,oldEnd=start+n.duration;
        std::int64_t next=(start/barTicks+1)*barTicks;
        for(const auto& other:original)if(other.track==n.track&&other.start>start&&other.start<next)next=other.start;
        // Bass and drums retain their original onsets (including kick-linked bass).
        const int delay=n.track==2?0:((static_cast<int>(start/120)+n.track)%3)*e.humanization*2;
        n.start=start+std::min<std::int64_t>(delay,n.duration-1);
        auto end=oldEnd;
        if(e.articulation==0&&next>=oldEnd&&next-oldEnd<=60)end=next;
        else if(e.articulation==1)end=start+n.duration/2;
        else if(e.articulation==3)end=start+n.duration*3/4;
        // Original polyphonic note lengths may meet a later different pitch;
        // do not extend or truncate tenuto notes at unrelated onsets.
        n.duration=std::max<std::int64_t>(1,end-n.start);
    }
    for(auto track:pitchedTracks){
        int profile=plan.profiles[paletteIndex(track)];
        for(int section=0;section<4;++section){
            if(!used[track-1][section])continue;
            const auto e=plan.sections[section];
            for(int step=0;step<16;++step){
                int offset=curveOffset(e.curve,step);
                int expression=std::clamp(profileCC[profile]+offset,0,127);
                int modulation=e.modulation==0?0:std::clamp((e.modulation*24+offset/2)*profileMod[profile]/100,0,127);
                auto tick=section*sectionTicks+step*ppq;
                music.controls.push_back({tick,track,midiChannels[track-1],ExpressionEventKind::controlChange,1,modulation});
                music.controls.push_back({tick,track,midiChannels[track-1],ExpressionEventKind::controlChange,11,expression});
            }
        }
    }
}
}
std::string generatedExpressionSummary(const GenerationPlan& p){
    validate(p);
    if(!p.expression)return "Expression: MIDI velocities only.";
    constexpr std::array<std::string_view,4> curves{"Flat","Crescendo","Decrescendo","Arch"};
    constexpr std::array<std::string_view,4> articulations{"Legato","Staccato","Tenuto","Marcato"};
    constexpr std::array<std::string_view,4> profiles{"Neutral","Soft","Strong","Expressive"};
    std::ostringstream s;s<<"Expression / Expression: ";
    for(std::size_t i=0;i<4;++i){
        if(i)s<<" / ";
        auto e=p.expression->sections[i];
        s<<roleNames[roleIndex((*p.arrangement)[i].role)]<<" "<<curves[e.curve]<<" "<<articulations[e.articulation]
         <<" CC1 "<<e.modulation<<" H"<<e.humanization;
    }
    s<<"\nProfils accords/basse/mélodie/cordes/bois/cuivres: ";
    for(std::size_t i=0;i<6;++i){if(i)s<<"/";s<<profiles[p.expression->profiles[i]];}
    s<<". CC1/CC11 par piste active.";
    return s.str();
}
std::string generatedStyleSummary(const GenerationPlan& p){
    validate(p);
    if(!p.style)return "Style: no explicit profile.";
    std::ostringstream s;s<<"Styles par section / section styles: ";
    for(std::size_t i=0;i<4;++i){
        if(i)s<<" / ";
        auto choice=(*p.style)[i];
        s<<roleNames[roleIndex((*p.arrangement)[i].role)]<<" "<<generatedStyleProfile(choice.genre).name
         <<" ("<<(choice.strength==0?"neutral":choice.strength==1?"subtle":"strong")<<")";
    }
    s<<". Model-selected profiles, not genre classification.";
    return s.str();
}
namespace {
void applyStyle(GeneratedMusic& music,const std::array<GeneratedStyleSection,4>& plan){
    for(auto& n:music.notes){
        auto choice=plan[static_cast<std::size_t>(n.start/sectionTicks)];
        if(!choice.strength)continue;
        const auto& style=generatedStyleProfile(choice.genre);
        auto slot=static_cast<std::size_t>(((n.start+60)/120)%16);
        int delta=style.accents[slot]+style.trackBias[n.track-1];
        if(n.track==4){
            int drum=n.pitch==36?0:n.pitch==38?1:n.pitch==42?2:3;
            delta+=style.drumBias[drum];
        }
        n.velocity=std::clamp(n.velocity+delta*choice.strength/2,1,127);
        if(n.track!=4){
            int gate=100-(100-style.gates[n.track-1])*choice.strength/2;
            n.duration=std::max<std::int64_t>(1,n.duration*gate/100);
        }
    }
}
}
GeneratedReasoningReview reviewGeneratedReasoning(const GenerationPlan& p){
    validate(p);if(!p.reasoning)reject();
    GeneratedReasoningReview result;result.form=*p.arrangement;
    // Render only the four source motifs to obtain exact note counts. This
    // terminates recursion because the source plan has no arrangement/reasoning.
    auto source=p;source.protocolVersion=4;source.arrangement.reset();source.orchestration.reset();
    source.expression.reset();source.style.reset();source.reasoning.reset();
    const auto notes=renderGeneration(source).notes;
    std::array<std::array<int,4>,4> counts{};
    for(auto n:notes)++counts[static_cast<std::size_t>(n.start/barTicks)][n.track-1];
    auto mask=[](GeneratedChord c){
        unsigned bits=0;const auto& shape=spec(c.quality);
        for(std::size_t i=0;i<shape.count;++i)bits|=1u<<((c.root+shape.intervals[i])%12);
        return bits;
    };
    auto continuity=[&](int from,int to){
        auto a=*p.bars[from].secondChord;
        const auto& b=p.bars[to];GeneratedChord next{b.root,b.quality,b.inversion};
        int diff=std::abs(a.root-next.root);diff=std::min(diff,12-diff);
        return 3*std::popcount(mask(a)&mask(next))-diff;
    };
    auto density=[&](ArrangementCell cell,std::size_t section){
        const auto& c=counts[cell.sourceBar];int result=0;
        for(int i=0;i<4;++i)if(cell.layers&(1<<i))result+=c[i];
        const int extras=p.orchestration->sections[section].layers;
        if(extras&1)result+=c[0];
        if(extras&2)result+=c[2];
        if(extras&4)result+=c[0];
        return result;
    };
    int preceding=-1;
    for(std::size_t i=0;i<4;++i){
        auto primary=result.form[i],alternative=primary;
        const auto& decision=(*p.reasoning)[i];
        for(std::size_t j=0;j<4;++j)alternative.cells[j].sourceBar=decision.alternative[j];
        auto score=[&](const GeneratedSection& section){
            std::array<int,4> d{},bars{};
            unsigned distinct=0;int connected=0;
            for(std::size_t j=0;j<4;++j){
                bars[j]=section.cells[j].sourceBar;distinct|=1u<<bars[j];d[j]=density(section.cells[j],i);
                int prior=j?bars[j-1]:preceding;if(prior>=0)connected+=continuity(prior,bars[j]);
            }
            int variation=0;for(int j=1;j<4;++j)variation+=std::abs(d[j]-d[j-1]);
            switch(decision.goal){
                case 0:return connected;
                case 1:return 3*(d[3]-d[0])+d[2]-d[1]-variation;
                case 2:return 4*std::popcount(distinct)+variation+((preceding>=0&&preceding!=bars[0])?6:0);
                case 3:{
                    const auto& last=p.bars[bars[3]];
                    const auto chord=*last.secondChord;
                    int points=chord.root==last.target->tonic?20:0;
                    bool mode=last.target->minor;
                    if(points&&(mode?(chord.quality==ChordQuality::minor||chord.quality==ChordQuality::minor7||chord.quality==ChordQuality::minor9):
                         (chord.quality==ChordQuality::major||chord.quality==ChordQuality::major7||chord.quality==ChordQuality::major9)))points+=6;
                    if(points&&last.root==(last.target->tonic+7)%12)points+=4;
                    return points+connected/4;
                }
                case 4:return 10*(4-std::popcount(distinct))+(bars[0]==bars[2]?4:0)+(bars[1]==bars[3]?4:0);
                case 5:return 3*(d[0]-d[3])+d[1]-d[2]-variation;
            }
            return 0;
        };
        auto& report=result.decisions[i];report.primaryScore=score(primary);report.alternativeScore=score(alternative);
        report.alternativeSelected=report.alternativeScore>report.primaryScore;
        if(report.alternativeSelected)result.form[i]=alternative;
        preceding=result.form[i].cells[3].sourceBar;
    }
    return result;
}
std::string generatedReasoningSummary(const GenerationPlan& p){
    validate(p);if(!p.reasoning)return "Reasoning: no explicit candidate review.";
    constexpr std::array<std::string_view,6> goals{"Cohesion","Build","Contrast","Tonic resolution","Motif repetition","Release"};
    auto r=reviewGeneratedReasoning(p);std::ostringstream s;
    s<<"Raisonnement / Reasoning (heuristic scores, not confidence): ";
    for(std::size_t i=0;i<4;++i){
        if(i)s<<" / ";
        auto d=r.decisions[i];s<<roleNames[roleIndex(r.form[i].role)]<<" "<<goals[(*p.reasoning)[i].goal]
         <<" "<<d.primaryScore<<":"<<d.alternativeScore<<" "<<(d.alternativeSelected?"alternative":"primary")<<" [";
        for(auto c:r.form[i].cells)s<<c.sourceBar+1;
        s<<"]";
    }
    return s.str();
}
GeneratedMusic renderGeneration(const GenerationPlan& p){
    validate(p);GeneratedMusic music;music.bpm=p.bpm;
    auto add=[&](int pitch,int velocity,int start,int length,int channel,int track,int program){
        music.notes.push_back({pitch,std::clamp(velocity,1,127),start,length,channel,track,program});
    };
    std::vector<int> previousVoicing;
    for(int i=0;i<4;++i){
        auto b=p.bars[static_cast<std::size_t>(i)];const int base=i*barTicks,v=b.velocity;
        GeneratedChord first{b.root,b.quality,b.inversion};
        auto emitChord=[&](GeneratedChord chord,int start,int length){
            auto notes=voicing(chord,previousVoicing);
            for(auto pitch:notes)add(pitch,v-8,start,length,1,1,0);
            previousVoicing=std::move(notes);
            if(p.protocolVersion>=4&&b.rhythm==3){
                std::vector<int> attacks{start};
                for(int beat=0;beat<4;++beat)for(int slot=0;slot<4;++slot){
                    if(!(b.drums->beats[beat].kick&(1<<slot)))continue;
                    const int tick=base+beat*ppq+slot*120+(slot%2?b.drums->swing*20:0);
                    if(tick>start&&tick<start+length)attacks.push_back(tick);
                }
                for(std::size_t j=0;j<attacks.size();++j){
                    int next=j+1<attacks.size()?attacks[j+1]:start+length;
                    add(36+bassClass(chord),v-5,attacks[j],next-attacks[j]-20,2,2,33);
                }
                return;
            }
            const int bassCount=b.rhythm==0?1:length/ppq;
            for(int beat=0;beat<bassCount;++beat)
                add(p.protocolVersion==1?36+chord.root:36+bassClass(chord),v-5,start+beat*ppq,bassCount==1?length:ppq-30,2,2,33);
        };
        // Preserve the original root position voicing in the legacy protocol.
        if(p.protocolVersion==1){
            auto shape=spec(first.quality);
            for(std::size_t j=0;j<shape.count;++j)add(48+first.root+shape.intervals[j],v-8,base,barTicks,1,1,0);
            const int bassCount=b.rhythm==0?1:4;
            for(int beat=0;beat<bassCount;++beat)add(36+b.root,v-5,base+beat*ppq,bassCount==1?barTicks:ppq-30,2,2,33);
        }else{
            emitChord(first,base,barTicks/2);emitChord(*b.secondChord,base+barTicks/2,barTicks/2);
        }
        if(p.protocolVersion>=3){
            for(std::size_t h=0;h<2;++h){
                int tick=base+static_cast<int>(h)*barTicks/2;
                for(auto e:b.melody[h]){
                    const int length=e.eighths*(ppq/2);
                    if(e.pitch>=0)add(e.pitch,v,tick,length,3,3,0);
                    tick+=length;
                }
            }
        }else{
            const int count=b.rhythm==0?2:b.rhythm==3?8:4;
            const int step=barTicks/count;
            for(int m=0;m<count;++m){
                int offset=b.rhythm==2?ppq/2:0;
                add(m%2==0?b.melody1:b.melody2,v,base+m*step+offset,b.rhythm==2?ppq/2-20:step-20,3,3,0);
            }
        }
        if(p.protocolVersion>=4){
            for(int beat=0;beat<4;++beat){
                auto d=b.drums->beats[beat];
                for(int slot=0;slot<4;++slot){
                    const int tick=base+beat*ppq+slot*120+(slot%2?b.drums->swing*20:0);
                    const int accent=d.dynamics==1?12:0;
                    if(d.kick&(1<<slot))add(36,v+accent,tick,60,10,4,-1);
                    if(d.snare&(1<<slot))add(38,d.dynamics==2?v-35:v-5+accent,tick,60,10,4,-1);
                    if(d.hat&(1<<slot))add(42,v-20+accent,tick,60,10,4,-1);
                    if(d.tom&(1<<slot))add(45,v-10+accent,tick,60,10,4,-1);
                }
            }
        }else for(int beat=0;beat<4;++beat){ // Legacy fixed accompaniment.

            if(beat%2==0||b.rhythm==3)add(36,v,base+beat*ppq,90,10,4,-1);
            if(beat%2==1)add(38,v-5,base+beat*ppq,90,10,4,-1);
            add(42,v-20,base+beat*ppq+ppq/2,80,10,4,-1);
        }
    }
    if(p.arrangement){
        const auto sources=std::move(music.notes);music.notes.clear();music.endTick=arrangedTicks;
        int targetBar=0;
        if(p.orchestration){
            std::array<int,7> programs{0,33,0,-1,48,73,61};
            for(std::size_t i=0;i<6;++i)programs[pitchedTracks[i]-1]=orchestralInstrument(pitchedTracks[i],p.orchestration->choices[i]).program;
            music.trackPrograms=programs;
        }
        const auto form=p.reasoning?reviewGeneratedReasoning(p).form:*p.arrangement;
        for(const auto& section:form){
            music.sections.push_back({section.role,targetBar*barTicks});
            for(auto cell:section.cells){
                const int start=cell.sourceBar*barTicks,end=start+barTicks;
                for(auto n:sources){
                    if(n.start<start||n.start>=end)continue;
                    n.start=n.start-start+targetBar*barTicks;
                    n.velocity=std::clamp(n.velocity+(section.energy-1)*12,1,127);
                    if(cell.layers&(1<<(n.track-1))){
                        auto main=n;
                        if(p.orchestration&&main.track!=4){
                            auto instrument=orchestralInstrument(main.track,p.orchestration->choices[paletteIndex(main.track)]);
                            main.pitch=inRegister(main.pitch,instrument);main.program=instrument.program;
                        }
                        music.notes.push_back(main);
                    }
                    if(p.orchestration){
                        auto o=p.orchestration->sections[targetBar/4];
                        auto layer=[&](int track,int velocityOffset,bool shortNote){
                            auto copy=n;
                            auto instrument=orchestralInstrument(track,p.orchestration->choices[paletteIndex(track)]);
                            copy.track=track;copy.channel=midiChannels[track-1];copy.program=instrument.program;
                            copy.pitch=inRegister(copy.pitch+(o.registerMode-1)*12,instrument);
                            copy.velocity=std::clamp(copy.velocity+velocityOffset,1,127);
                            if(shortNote)copy.duration=std::min<std::int64_t>(copy.duration,240);
                            music.notes.push_back(copy);
                        };
                        if(n.track==1&&(o.layers&1))layer(5,-12,false);
                        if(n.track==3&&(o.layers&2))layer(6,-8,false);
                        if(n.track==1&&(o.layers&4))layer(7,-4,true);
                    }
                }
                ++targetBar;
            }
        }
    }
    if(p.expression)applyExpression(music,*p.expression);
    if(p.style)applyStyle(music,*p.style);
    return music;
}
std::vector<std::uint8_t> encodeGeneratedMidi(const GeneratedMusic& music){
    const bool arranged=!music.sections.empty();
    const int duration=arranged?arrangedTicks:totalTicks;
    const bool orchestral=music.trackPrograms.has_value();
    const std::size_t trackCount=orchestral?7:4;
    std::array<int,7> programs{0,33,0,-1,48,73,61};
    if(orchestral){
        if(!arranged)reject();
        programs=*music.trackPrograms;
        if(programs[3]!=-1)reject();
        for(auto track:pitchedTracks){
            const auto& choices=palette[paletteIndex(track)];
            if(std::none_of(choices.begin(),choices.end(),[&](auto x){return x.program==programs[track-1];}))reject();
        }
    }
    if(music.ppq!=ppq||music.endTick!=duration||!contains(tempos,music.bpm)||music.notes.empty()||
       music.notes.size()>(orchestral?2016:arranged?1568:392))reject();
    if(arranged){
        if(music.sections.size()!=4)reject();
        for(std::size_t i=0;i<4;++i){
            (void)roleIndex(music.sections[i].role);
            if(music.sections[i].tick!=static_cast<std::int64_t>(i)*4*barTicks)reject();
        }
    }
    if(!music.controls.empty()&&(!orchestral||music.controls.size()>768))reject();
    struct Event{int tick,kind,pitch,velocity;}; // note off, CC, note on (in sorted order)
    std::array<std::vector<Event>,7> events;
    for(auto n:music.notes){
        if(n.track<1||static_cast<std::size_t>(n.track)>trackCount||n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||
           n.start<0||n.start>=duration||n.duration<=0||n.duration>duration-n.start)reject();
        auto i=static_cast<std::size_t>(n.track-1);
        if(n.channel!=midiChannels[i]||n.program!=programs[i])reject();
        if(orchestral&&n.track!=4){
            const auto& choices=palette[paletteIndex(n.track)];
            const auto instrument=std::find_if(choices.begin(),choices.end(),[&](auto x){return x.program==n.program;});
            if(instrument==choices.end()||n.pitch<instrument->low||n.pitch>instrument->high)reject();
        }
        events[i].push_back({static_cast<int>(n.start),2,n.pitch,n.velocity});
        events[i].push_back({static_cast<int>(n.start+n.duration),0,n.pitch,0});
    }
    for(auto c:music.controls){
        if(c.track<1||c.track>7||c.track==4||c.channel!=midiChannels[c.track-1]||
           c.kind!=ExpressionEventKind::controlChange||(c.number!=1&&c.number!=11)||
           c.value<0||c.value>127||c.tick<0||c.tick>=duration)reject();
        events[c.track-1].push_back({static_cast<int>(c.tick),1,c.number,c.value});
    }
    Bytes out,header;be(header,1,2);be(header,static_cast<unsigned>(trackCount+1),2);be(header,ppq,2);chunk(out,"MThd",header);
    Bytes conductor{0,0xff,0x51,3};be(conductor,60000000u/static_cast<unsigned>(music.bpm),3);
    conductor.insert(conductor.end(),{0,0xff,0x58,4,4,2,24,8});
    int markerTick=0;
    for(auto marker:music.sections){
        auto name=roleNames[roleIndex(marker.role)];
        vlq(conductor,static_cast<unsigned>(marker.tick-markerTick));markerTick=static_cast<int>(marker.tick);
        conductor.insert(conductor.end(),{0xff,0x06,static_cast<std::uint8_t>(name.size())});
        conductor.insert(conductor.end(),name.begin(),name.end());
    }
    eot(conductor,duration-markerTick);chunk(out,"MTrk",conductor);
    constexpr std::array<std::string_view,7> names{"Chords","Bass","Melody","Drums","Strings","Winds","Brass"};
    for(std::size_t i=0;i<trackCount;++i){
        auto& ev=events[i];if(ev.empty()&&!arranged)reject();
        std::sort(ev.begin(),ev.end(),[](auto a,auto b){return std::tuple{a.tick,a.kind,a.pitch,a.velocity}<std::tuple{b.tick,b.kind,b.pitch,b.velocity};});
        Bytes t{0,0xff,3,static_cast<std::uint8_t>(names[i].size())};
        t.insert(t.end(),names[i].begin(),names[i].end());
        if(programs[i]>=0)t.insert(t.end(),{0,static_cast<std::uint8_t>(0xc0+midiChannels[i]-1),static_cast<std::uint8_t>(programs[i])});
        std::array<bool,128> active{};int last=0;
        std::array<int,128> lastControl{};lastControl.fill(-1);
        for(auto e:ev){
            if(e.kind==1){
                if(lastControl[e.pitch]==e.tick)reject();
                lastControl[e.pitch]=e.tick;
            }else{
                if(active[e.pitch]==(e.kind==2))reject();
                active[e.pitch]=e.kind==2;
            }
            vlq(t,e.tick-last);last=e.tick;
            const int status=e.kind==1?0xb0:e.kind==2?0x90:0x80;
            t.insert(t.end(),{static_cast<std::uint8_t>(status+midiChannels[i]-1),static_cast<std::uint8_t>(e.pitch),static_cast<std::uint8_t>(e.velocity)});
        }
        eot(t,duration-last);chunk(out,"MTrk",t);
    }
    return out;
}

namespace {
[[noreturn]] void rejectMidi(){throw std::invalid_argument("Export MIDI final invalide.");}
class MidiReader {
    std::span<const std::uint8_t> remaining_;
public:
    explicit MidiReader(std::span<const std::uint8_t> bytes):remaining_(bytes){}
    bool empty() const{return remaining_.empty();}
    unsigned byte(){
        if(empty())rejectMidi();
        const auto v=remaining_.front();remaining_=remaining_.subspan(1);return v;
    }
    void expect(unsigned v){if(byte()!=v)rejectMidi();}
    void text(std::string_view s){for(unsigned char c:s)expect(c);}
    unsigned big(unsigned count){unsigned v=0;while(count--)v=(v<<8)|byte();return v;}
    unsigned delta(){
        unsigned v=0;
        for(int i=0;i<4;++i){
            const auto b=byte();
            if(i==0&&b==0x80)rejectMidi(); // no noncanonical leading zero
            v=(v<<7)|(b&127);
            if(!(b&128))return v;
        }
        rejectMidi();
    }
    MidiReader chunk(std::string_view label){
        text(label);const auto n=big(4);
        if(n>remaining_.size())rejectMidi();
        MidiReader r(remaining_.first(n));remaining_=remaining_.subspan(n);return r;
    }
    void meta(unsigned type,std::string_view payload){
        expect(0xff);expect(type);if(delta()!=payload.size())rejectMidi();text(payload);
    }
    void end(unsigned ticks){
        if(delta()!=ticks)rejectMidi();
        expect(0xff);expect(0x2f);expect(0);if(!empty())rejectMidi();
    }
};
}
void verifyFinalGenerationMidi(const GeneratedMusic& music,std::span<const std::uint8_t> midi){
    // NEXUS9 only: exact 16 bars, seven musical tracks plus conductor.
    if(midi.empty()||midi.size()>finalGenerationMaxMidiBytes||music.ppq!=ppq||
       music.endTick!=arrangedTicks||!contains(tempos,music.bpm)||!music.trackPrograms||
       music.sections.size()!=4||music.notes.empty()||music.notes.size()>2016||
       music.controls.size()>768)rejectMidi();
    using Event=std::tuple<unsigned,unsigned,unsigned,unsigned>; // tick, status class, pitch/CC, value
    std::array<std::vector<Event>,7> expected;
    for(const auto& n:music.notes){
        if(n.track<1||n.track>7||n.channel!=midiChannels[n.track-1]||
           n.program!=(*music.trackPrograms)[n.track-1]||n.pitch<0||n.pitch>127||
           n.velocity<1||n.velocity>127||n.start<0||n.start>=arrangedTicks||
           n.duration<=0||n.duration>arrangedTicks-n.start)rejectMidi();
        expected[n.track-1].emplace_back(n.start,2,n.pitch,n.velocity);
        expected[n.track-1].emplace_back(n.start+n.duration,0,n.pitch,0);
    }
    for(const auto& c:music.controls){
        if(c.track<1||c.track>7||c.track==4||c.channel!=midiChannels[c.track-1]||
           c.kind!=ExpressionEventKind::controlChange||(c.number!=1&&c.number!=11)||
           c.value<0||c.value>127||c.tick<0||c.tick>=arrangedTicks)rejectMidi();
        expected[c.track-1].emplace_back(c.tick,1,c.number,c.value);
    }
    MidiReader reader(midi);
    auto h=reader.chunk("MThd");
    if(h.big(2)!=1||h.big(2)!=8||h.big(2)!=ppq||!h.empty())rejectMidi();
    auto conductor=reader.chunk("MTrk");
    conductor.expect(0);conductor.expect(0xff);conductor.expect(0x51);conductor.expect(3);
    if(conductor.big(3)!=60000000u/static_cast<unsigned>(music.bpm))rejectMidi();
    for(unsigned b:{0,0xff,0x58,4,4,2,24,8})conductor.expect(b);
    unsigned last=0;
    for(std::size_t i=0;i<4;++i){
        const auto& m=music.sections[i];const unsigned tick=static_cast<unsigned>(i)*4*barTicks;
        if(m.tick!=tick||conductor.delta()!=tick-last)rejectMidi();
        conductor.meta(6,roleNames[roleIndex(m.role)]);last=tick;
    }
    conductor.end(arrangedTicks-last);
    constexpr std::array<std::string_view,7> names{"Chords","Bass","Melody","Drums","Strings","Winds","Brass"};
    for(std::size_t i=0;i<7;++i){
        auto t=reader.chunk("MTrk");t.expect(0);t.meta(3,names[i]);
        const int program=(*music.trackPrograms)[i];
        if(i==3){if(program!=-1)rejectMidi();}
        else{
            const auto& choices=palette[paletteIndex(static_cast<int>(i)+1)];
            if(std::none_of(choices.begin(),choices.end(),[&](auto x){return x.program==program;}))rejectMidi();
            t.expect(0);t.expect(0xc0+midiChannels[i]-1);t.expect(program);
        }
        auto& events=expected[i];std::sort(events.begin(),events.end());
        last=0;std::array<bool,128> active{};std::array<int,128> ccTicks{};ccTicks.fill(-1);
        for(auto [tick,kind,pitch,value]:events){
            if(t.delta()!=tick-last)rejectMidi();
            const unsigned status=kind==0?0x80:kind==1?0xb0:0x90;
            t.expect(status+midiChannels[i]-1);t.expect(pitch);t.expect(value);last=tick;
            if(kind==1){if(ccTicks[pitch]==static_cast<int>(tick))rejectMidi();ccTicks[pitch]=static_cast<int>(tick);}
            else{if(active[pitch]==(kind==2))rejectMidi();active[pitch]=kind==2;}
        }
        if(std::any_of(active.begin(),active.end(),[](bool v){return v;}))rejectMidi();
        t.end(arrangedTicks-last);
    }
    if(!reader.empty())rejectMidi();
}
FinalizedGeneration finalizeGeneration(std::string_view output){
    auto plan=parseGenerationPlan(output);
    if(plan.protocolVersion!=9||!plan.arrangement||!plan.orchestration||!plan.expression||!plan.style||!plan.reasoning)reject();
    auto music=renderGeneration(plan);
    auto midi=encodeGeneratedMidi(music);
    verifyFinalGenerationMidi(music,midi);
    return {std::move(plan),std::move(music),std::move(midi)};
}
}
