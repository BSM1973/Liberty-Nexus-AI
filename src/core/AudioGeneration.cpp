#include "nexus/AudioGeneration.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <stdexcept>
#include <tuple>
#include <sstream>
#include <fstream>
#include <iomanip>
#include <locale>
#include <complex>
#include <numeric>
namespace nexus {
namespace {
constexpr unsigned sr=audioGenerationSampleRate;
constexpr double pi=3.14159265358979323846,headroom=0.891;
constexpr unsigned tableSize=2048;
[[noreturn]] void reject(){throw std::invalid_argument("Audio généré invalide ou hors limites.");}
void check(const std::atomic_bool* c){if(c&&c->load(std::memory_order_relaxed))throw std::runtime_error("Rendu audio annulé.");}
const auto& sineTable(){
    static const auto t=[]{
        std::array<float,tableSize+1> a{};
        for(unsigned i=0;i<tableSize;++i)a[i]=static_cast<float>(std::sin(2*pi*i/tableSize));
        a[tableSize]=a[0];return a;
    }();
    return t;
}
double wave(double phase){
    phase-=std::floor(phase);const double x=phase*tableSize;
    const auto i=static_cast<unsigned>(x);
    const auto& t=sineTable();return t[i]+(t[i+1]-t[i])*(x-i);
}
struct Voice {double second,third,fourth,attack,decay;};
Voice voice(int program){
    switch(program){
        case 0:return {.32,.16,.08,.008,1.3};
        case 4:return {.04,.42,.07,.012,1.8};
        case 24:return {.50,.22,.11,.004,.65};
        case 32:return {.26,.08,.04,.012,.8};
        case 33:return {.45,.09,.04,.006,1.1};
        case 34:return {.65,.18,.12,.004,.9};
        case 35:return {.17,.08,.03,.021,1.6};
        case 40:return {.35,.42,.22,.035,0};
        case 41:return {.42,.32,.16,.045,0};
        case 42:return {.36,.22,.12,.052,0};
        case 48:return {.25,.27,.12,.075,0};
        case 68:return {.35,.25,.16,.029,0};
        case 70:return {.46,.15,.07,.040,0};
        case 71:return {.05,.40,.04,.033,0};
        case 73:return {.08,.025,.01,.025,0};
        case 56:return {.60,.40,.24,.018,0};
        case 57:return {.52,.30,.15,.025,0};
        case 60:return {.29,.18,.07,.044,0};
        case 61:return {.47,.28,.16,.032,0};
        default:reject();
    }
}
unsigned frameAt(std::int64_t tick,int bpm){
    // Use the same integer microseconds/quarter as the verified SMF conductor.
    const auto micros=60000000u/static_cast<unsigned>(bpm);
    return static_cast<unsigned>((static_cast<std::uint64_t>(tick)*micros*sr+240000000ull)/480000000ull);
}
void le(std::vector<std::uint8_t>& out,unsigned v,unsigned n){while(n--){out.push_back(static_cast<std::uint8_t>(v));v>>=8;}}
void tag(std::vector<std::uint8_t>& out,std::string_view s){out.insert(out.end(),s.begin(),s.end());}
unsigned read(std::span<const std::uint8_t> b,unsigned i,unsigned n){
    if(i>b.size()||n>b.size()-i)reject();
    unsigned v=0;for(unsigned j=0;j<n;++j)v|=static_cast<unsigned>(b[i+j])<<(8*j);return v;
}
void tagAt(std::span<const std::uint8_t> b,unsigned i,std::string_view s){
    if(i>b.size()||s.size()>b.size()-i||!std::equal(s.begin(),s.end(),b.begin()+i))reject();
}
struct Control {unsigned frame;int number,value;};
struct Level {double peak=0,energy=0;};
void collect(Level& l,int sample){const double v=sample/32768.0;l.peak=std::max(l.peak,std::abs(v));l.energy+=v*v;}
}
namespace {
void verifyAudio(const GeneratedAudio& audio,const std::atomic_bool* c,bool allowSilent){
    check(c);const std::span<const std::uint8_t> b(audio.wav);
    if(audio.frames==0||audio.frames>audioGenerationMaxFrames||b.size()!=44ull+audio.frames*4ull)reject();
    tagAt(b,0,"RIFF");tagAt(b,8,"WAVEfmt ");tagAt(b,36,"data");
    if(read(b,4,4)!=b.size()-8||read(b,16,4)!=16||read(b,20,2)!=1||read(b,22,2)!=2||
       read(b,24,4)!=sr||read(b,28,4)!=sr*4||read(b,32,2)!=4||read(b,34,2)!=16||
       read(b,40,4)!=audio.frames*4)reject();
    Level l;
    for(unsigned i=44;i<b.size();i+=2){
        if(((i-44)&16383u)==0)check(c);
        const auto v=read(b,i,2);collect(l,v>=32768?static_cast<int>(v)-65536:static_cast<int>(v));
    }
    const auto rms=std::sqrt(l.energy/(audio.frames*2.0));
    if(!std::isfinite(audio.peak)||!std::isfinite(audio.rms)||(!allowSilent&&l.peak<0.0001)||l.peak>headroom+1.0/32768||
       std::abs(l.peak-audio.peak)>1e-10||std::abs(rms-audio.rms)>1e-10)reject();
}
int pcmSample(const GeneratedAudio& a,std::size_t sample){
    const auto offset=44+sample*2;const unsigned v=a.wav[offset]|(static_cast<unsigned>(a.wav[offset+1])<<8);
    return v>=32768?static_cast<int>(v)-65536:static_cast<int>(v);
}
void startWave(GeneratedAudio& out,unsigned frames){
    out.frames=frames;out.wav.reserve(44ull+frames*4ull);
    tag(out.wav,"RIFF");le(out.wav,36+frames*4,4);tag(out.wav,"WAVEfmt ");le(out.wav,16,4);
    le(out.wav,1,2);le(out.wav,2,2);le(out.wav,sr,4);le(out.wav,sr*4,4);le(out.wav,4,2);le(out.wav,16,2);
    tag(out.wav,"data");le(out.wav,frames*4,4);
}
constexpr std::array<double,4> rmsTargetsDb{-24,-20,-16,-12};
constexpr std::array<double,4> ceilingsDb{-6,-3,-2,-1};
double dbGain(double db){return std::pow(10.0,db/20.0);}
void validateMix(const MixDesign& design){
    const auto valid=[](int v){return v>=0&&v<=3;};
    if(!valid(design.target)||!valid(design.ceiling))reject();
    for(auto p:design.tracks)if(!valid(p.gain)||!valid(p.balance)||!valid(p.eq)||!valid(p.compression))reject();
}
void validateSpatial(const SpatialDesign& design,int bpm){
    const auto valid=[](int v){return v>=0&&v<=3;};
    if(bpm<60||bpm>160||!valid(design.room)||!valid(design.division))reject();
    for(auto p:design.tracks)if(!valid(p.reverb)||!valid(p.delay)||!valid(p.width)||!valid(p.depth))reject();
}
constexpr std::array<double,4> professionalLufs{-23,-18,-14,-12};
constexpr std::array<double,4> professionalPeaks{-3,-2,-1,-.5};
void validateMaster(const MasterDesign& p){
    if(p.loudness<0||p.loudness>3||p.truePeak<0||p.truePeak>3)reject();
}
constexpr std::array<double,4> qualityCeilings{-6,-4,-2,-1};
void validateQuality(const QualityDesign& p){
    const auto valid=[](int v){return v>=0&&v<=3;};
    if(!valid(p.ceiling)||!valid(p.release))reject();
    for(auto v:p.tracks)if(!valid(v.low)||!valid(v.mid)||!valid(v.high)||!valid(v.compression))reject();
}
void finishWave(GeneratedAudio& out,const Level& l){out.peak=l.peak;out.rms=std::sqrt(l.energy/(out.frames*2.0));}
constexpr std::array<std::string_view,7> stemNames{"01-Accords.wav","02-Basse.wav","03-Melodie.wav","04-Batterie.wav","05-Cordes.wav","06-Bois.wav","07-Cuivres.wav"};
}
namespace {
struct MeterBiquad {
    double b0,b1,b2,a1,a2,z1=0,z2=0;
    double step(double x){const auto y=b0*x+z1;z1=b1*x-a1*y+z2;z2=b2*x-a2*y;return y;}
};
double gatedLoudness(const GeneratedAudio& audio,const std::atomic_bool* c){
    // ITU-R BS.1770-5 Annex 1, 48 kHz stereo; complete 400 ms windows, 100 ms hop.
    std::array<MeterBiquad,2> shelf{{{1.53512485958697,-2.69169618940638,1.19839281085285,-1.69065929318241,.73248077421585},{1.53512485958697,-2.69169618940638,1.19839281085285,-1.69065929318241,.73248077421585}}};
    std::array<MeterBiquad,2> hp{{{1,-2,1,-1.99004745483398,.99007225036621},{1,-2,1,-1.99004745483398,.99007225036621}}};
    constexpr unsigned hop=4800,block=4*hop;
    std::array<double,4> segments{};std::vector<double> energies;double e=0;
    for(unsigned i=0;i<audio.frames;++i){
        if((i&4095u)==0)check(c);
        for(unsigned ch=0;ch<2;++ch){auto v=hp[ch].step(shelf[ch].step(pcmSample(audio,2ull*i+ch)/32768.0));e+=v*v;}
        if((i+1)%hop==0){segments[(i/hop)%4]=e;e=0;
            if(i+1>=block)energies.push_back(std::accumulate(segments.begin(),segments.end(),0.0)/block);}
    }
    const auto absolute=std::pow(10.,(-70+.691)/10);
    auto meanAbove=[&](double threshold){double sum=0;unsigned n=0;for(auto v:energies)if(v>threshold){sum+=v;++n;}return n?sum/n:0.;};
    const auto mean=meanAbove(absolute),gated=meanAbove(std::max(absolute,mean*.1));
    return gated>0?-.691+10*std::log10(gated):-std::numeric_limits<double>::infinity();
}
    // BS.1770-5 Annex 2 example 4-phase FIR; coefficients exactly in Q13.
constexpr double truePeakFilter[4][12]={
        {14,90,-161,272,-487,1125,7964,-838,390,-218,122,-68},
        {-239,240,-424,730,-1364,3810,6388,-1641,832,-477,271,-155},
        {-155,271,-477,832,-1641,6388,3810,-1364,730,-424,240,-239},
        {-68,122,-218,390,-838,7964,1125,-487,272,-161,90,14}};
double truePeak4x(const GeneratedAudio& audio,const std::atomic_bool* c){
    double peak=audio.peak;
    for(unsigned ch=0;ch<2;++ch){
        std::array<double,12> history{};
        for(unsigned i=0;i<audio.frames+11;++i){
            if((i&4095u)==0)check(c);
            for(unsigned k=11;k>0;--k)history[k]=history[k-1];
            history[0]=i<audio.frames?pcmSample(audio,2ull*i+ch)/32768.0:0;
            for(const auto& phase:truePeakFilter){double v=0;for(unsigned k=0;k<12;++k)v+=history[k]*phase[k];peak=std::max(peak,std::abs(v)/8192.0);}
        }
    }
    return peak;
}
std::array<double,6> spectralBands(const GeneratedAudio& audio,const std::atomic_bool* c){
    // Sampled Hann-window FFT; energy fractions, not a psychoacoustic masking model.
    constexpr unsigned n=2048,hop=8192;
    constexpr double edge[]{120,350,1000,3500,10000};
    std::array<double,6> bands{};std::array<std::complex<double>,n> data{};
    for(unsigned start=0;start<audio.frames;start+=hop)for(unsigned ch=0;ch<2;++ch){
        check(c);
        for(unsigned k=0;k<n;++k){const auto v=start+k<audio.frames?pcmSample(audio,2ull*(start+k)+ch)/32768.0:0;data[k]=v*(.5-.5*std::cos(2*pi*k/(n-1)));}
        for(unsigned i=1,j=0;i<n;++i){unsigned bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(data[i],data[j]);}
        for(unsigned len=2;len<=n;len*=2){const auto step=std::polar(1.,-2*pi/len);for(unsigned i=0;i<n;i+=len){std::complex<double> w=1;for(unsigned j=0;j<len/2;++j){auto a=data[i+j],b=data[i+j+len/2]*w;data[i+j]=a+b;data[i+j+len/2]=a-b;w*=step;}}}
        for(unsigned k=0;k<=n/2;++k){unsigned b=0;while(b<5&&double(k)*sr/n>=edge[b])++b;bands[b]+=std::norm(data[k]);}
    }
    const auto sum=std::accumulate(bands.begin(),bands.end(),0.0);if(sum>0)for(auto& v:bands)v/=sum;
    return bands;
}
}
AudioAnalysis analyzeAudio(const GeneratedAudio& audio,const std::atomic_bool* c){
    verifyAudio(audio,c,true);AudioAnalysis out;
    out.lufs=gatedLoudness(audio,c);out.truePeak=truePeak4x(audio,c);
    out.crestDb=audio.rms>0?20*std::log10(audio.peak/audio.rms):0;
    out.bands=spectralBands(audio,c);return out;
}
std::string analysisSummary(const AudioAnalysis& a){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<"LUFS-I=";if(std::isfinite(a.lufs))s<<a.lufs;else s<<"N/A";
    s<<"; True Peak (4x) dBTP=";if(a.truePeak>0)s<<20*std::log10(a.truePeak);else s<<"N/A";
    s<<"; Crest dB="<<a.crestDb<<"; Band energy %:";
    for(auto b:a.bands)s<<" "<<100*b;
    return s.str();
}
std::string_view masterGrammar() noexcept{return R"GRAM(root ::= "MASTER1\n" digit digit "\nEND"
digit ::= [0-3]
)GRAM";}
std::string serializeMasterDesign(const MasterDesign& p){validateMaster(p);return std::string("MASTER1\n")+char('0'+p.loudness)+char('0'+p.truePeak)+"\nEND";}
MasterDesign parseMasterDesign(std::string_view s){
    if(s.size()!=14||!s.starts_with("MASTER1\n")||!s.ends_with("\nEND"))reject();
    MasterDesign p{s[8]-'0',s[9]-'0'};if(serializeMasterDesign(p)!=s)reject();return p;
}
std::string masterPrompt(std::string_view request,const GeneratedMultitrack& bank,const std::atomic_bool* c){
    if(request.empty()||request.size()>1000)reject();
    verifyGeneratedMultitrack(bank,c);
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"Choose final loudness and true peak ceiling using measured audio. Output MASTER1, newline, two digits: integrated target (0=-23,1=-18,2=-14,3=-12 LUFS), true peak ceiling (0=-3,1=-2,2=-1,3=-0.5 dBTP), newline END. Peak and previous RMS guard take priority. Preserve dynamics. No prose. Goal: "<<request<<"\n"<<analysisSummary(analyzeAudio(bank.mix,c));
    s<<"\n"<<spectralOverlapSummary(bank,c);
    return s.str();
}
std::string spectralOverlapSummary(const GeneratedMultitrack& bank,const std::atomic_bool* c){
    // Validate each input before accessing PCM directly.
    std::ostringstream s;s.imbue(std::locale::classic());
    std::array<unsigned,6> overlap{};
    s<<"\nStem band energy fractions: 0-120,120-350,350-1000,1000-3500,3500-10000,10000-24000 Hz";
    for(unsigned k=0;k<7;++k)if(bank.active[k]){
        verifyAudio(bank.stems[k],c,true);auto bands=spectralBands(bank.stems[k],c);s<<"\n"<<stemNames[k]<<":";
        for(unsigned b=0;b<6;++b){s<<" "<<std::fixed<<std::setprecision(2)<<bands[b];if(bands[b]>=.2)++overlap[b];}
    }
    s<<"\nPotential shared-band overlaps (>=2 stems, each >=20% energy):";
    for(unsigned b=0;b<6;++b)if(overlap[b]>=2)s<<" "<<b+1;
    return s.str();
}
std::string_view qualityGrammar() noexcept{return R"GRAM(root ::= "QUALITY1\n" patch " " patch " " patch " " patch " " patch " " patch " " patch "\n" digit digit "\nEND"
patch ::= digit digit digit digit
digit ::= [0-3]
)GRAM";}
std::string serializeQualityDesign(const QualityDesign& p){
    validateQuality(p);std::string s="QUALITY1\n";
    for(unsigned k=0;k<7;++k){if(k)s+=' ';const auto v=p.tracks[k];for(int d:{v.low,v.mid,v.high,v.compression})s+=char('0'+d);}
    s+='\n';s+=char('0'+p.ceiling);s+=char('0'+p.release);return s+"\nEND";
}
QualityDesign parseQualityDesign(std::string_view s){
    if(s.size()!=50||!s.starts_with("QUALITY1\n")||!s.ends_with("\nEND"))reject();
    QualityDesign p;for(unsigned k=0;k<7;++k){const auto i=9+5*k;p.tracks[k]={s[i]-'0',s[i+1]-'0',s[i+2]-'0',s[i+3]-'0'};}
    p.ceiling=s[44]-'0';p.release=s[45]-'0';if(serializeQualityDesign(p)!=s)reject();return p;
}
std::string qualityPrompt(std::string_view request,const GeneratedMultitrack& bank,const std::atomic_bool* c){
    if(request.empty()||request.size()>1000||!bank.professional||bank.quality)reject();
    verifyGeneratedMultitrack(bank,c);
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"Output QUALITY1, newline, seven space-separated four-digit patches in stem order (chords,bass,melody,drums,strings,woodwinds,brass). First three digits are low/mid/high cuts at 250 and 3500 Hz (0=none,1=-1.5,2=-3,3=-4.5 dB); fourth is multiband compression strength 0=off,1=light,2=medium,3=strong. Newline two digits: limiter ceiling 0=-6,1=-4,2=-2,3=-1 dBTP; release 0=30,1=60,2=100,3=160 ms. Newline END. Prefer no correction without evidence. Only cut competing bands where needed; preserve transients. Prior ceilings always apply. Goal: "<<request<<"\n"<<analysisSummary(analyzeAudio(bank.mix,c))<<spectralOverlapSummary(bank,c);
    for(unsigned k=0;k<7;++k)if(bank.active[k])s<<"\n"<<stemNames[k]<<" RMS="<<bank.stems[k].rms<<" peak="<<bank.stems[k].peak;
    return s.str();
}
void verifyGeneratedAudio(const GeneratedAudio& audio,const std::atomic_bool* c){verifyAudio(audio,c,false);}
void verifyGeneratedMultitrack(const GeneratedMultitrack& bank,const std::atomic_bool* c){
    check(c);verifyGeneratedAudio(bank.mix,c);
    if(!std::isfinite(bank.gain)||bank.gain<=0||bank.gain>(bank.mastering?4:1))reject();
    const double truePeak=bank.professional?truePeak4x(bank.mix,c):0;
    if(bank.professional){
        validateMaster(*bank.professional);
        if(!bank.mastering||!std::isfinite(bank.professionalGain)||bank.professionalGain<=0||bank.professionalGain>2||
           truePeak>dbGain(professionalPeaks[bank.professional->truePeak])+1e-6)reject();
    }else if(bank.professionalGain!=1)reject();
    if(bank.quality){
        validateQuality(*bank.quality);
        if(!bank.professional||!std::isfinite(bank.qualityGain)||bank.qualityGain<=0||bank.qualityGain>1||
           !std::isfinite(bank.limiterMinGain)||bank.limiterMinGain<=0||bank.limiterMinGain>1||
           truePeak>dbGain(qualityCeilings[bank.quality->ceiling])+1e-6)reject();
    }else if(bank.qualityGain!=1||bank.limiterMinGain!=1)reject();
    if(bank.provenance){
        const auto& p=*bank.provenance;
        if(p.frames!=bank.mix.frames||p.bpm<60||p.bpm>160)reject();
        for(auto t:p.tone)for(int v:{t.color,t.filter,t.attack,t.width})if(v<0||v>3)reject();
        for(auto t:p.instruments)for(int v:{t.excitation,t.body,t.motion,t.release})if(v<0||v>3)reject();
    }
    if(bank.spatial){if(!bank.mastering)reject();validateSpatial(*bank.spatial,bank.spatialBpm);}
    else if(bank.spatialBpm!=0)reject();
    if(bank.mastering){
        validateMix(*bank.mastering);
        if(bank.mix.peak>dbGain(ceilingsDb[bank.mastering->ceiling])+1.0/32768||
           bank.mix.rms>dbGain(rmsTargetsDb[bank.mastering->target])+4.0/32768)reject();
    }
    for(std::size_t k=0;k<7;++k){
        const auto& stem=bank.stems[k];
        if(stem.frames!=bank.mix.frames)reject();
        verifyAudio(stem,c,true);
        if(bank.mastering&&stem.peak>dbGain(ceilingsDb[bank.mastering->ceiling])+1.0/32768)reject();
        if(bank.quality&&stem.peak>std::min(dbGain(qualityCeilings[bank.quality->ceiling]),dbGain(professionalPeaks[bank.professional->truePeak]))+1.0/32768)reject();
        if(bank.active[k]!=(stem.peak>0))reject();
    }
    const auto samples=static_cast<std::size_t>(bank.mix.frames)*2;
    for(std::size_t i=0;i<samples;++i){
        if((i&8191u)==0)check(c);
        int sum=0;for(const auto& stem:bank.stems)sum+=pcmSample(stem,i);
        if(sum!=pcmSample(bank.mix,i))reject();
    }
}
namespace {
void finishMultitrack(GeneratedMultitrack& bank,const std::array<std::vector<float>,7>& lanes,unsigned frames,const std::atomic_bool* c){
    const auto samples=static_cast<std::size_t>(frames)*2;
    double peak=0,mixPeak=0,energy=0;
    for(std::size_t i=0;i<samples;++i){
        if((i&8191u)==0)check(c);
        double total=0;
        for(const auto& lane:lanes)if(!lane.empty()){
            const double v=lane[i];if(!std::isfinite(v))reject();total+=v;peak=std::max(peak,std::abs(v));
        }
        mixPeak=std::max(mixPeak,std::abs(total));energy+=total*total;
    }
    if(mixPeak<.0001)reject();
    // Common gain and margin for the sum of seven rounding errors.
    const auto ceiling=bank.mastering?std::min(headroom,dbGain(ceilingsDb[bank.mastering->ceiling])):headroom;
    const auto desired=bank.mastering?std::min(4.0,dbGain(rmsTargetsDb[bank.mastering->target])/std::sqrt(energy/samples)):1.0;
    bank.gain=std::min(desired,(ceiling-8.0/32767)/std::max(peak,mixPeak));
    std::array<Level,7> levels{};Level master;
    startWave(bank.mix,frames);for(auto& stem:bank.stems)startWave(stem,frames);
    for(std::size_t i=0;i<samples;++i){
        if((i&8191u)==0)check(c);
        int sum=0;
        for(std::size_t k=0;k<7;++k){
            const int v=lanes[k].empty()?0:static_cast<int>(std::lround(lanes[k][i]*bank.gain*32767));
            sum+=v;collect(levels[k],v);le(bank.stems[k].wav,static_cast<std::uint16_t>(v),2);
        }
        if(sum<-32768||sum>32767)reject();
        collect(master,sum);le(bank.mix.wav,static_cast<std::uint16_t>(sum),2);
    }
    finishWave(bank.mix,master);
    for(std::size_t k=0;k<7;++k){finishWave(bank.stems[k],levels[k]);bank.active[k]=levels[k].peak>0;}
    verifyGeneratedMultitrack(bank,c);
}
}
std::string_view mixGrammar() noexcept{
    return R"GRAM(root ::= "MIX1\n" patch " " patch " " patch " " patch " " patch " " patch " " patch "\n" digit digit "\nEND"
patch ::= digit digit digit digit
digit ::= [0-3]
)GRAM";
}
std::string serializeMixDesign(const MixDesign& design){
    validateMix(design);std::string out="MIX1\n";
    for(std::size_t k=0;k<7;++k){
        if(k)out+=' ';
        auto p=design.tracks[k];for(int v:{p.gain,p.balance,p.eq,p.compression})out+=static_cast<char>('0'+v);
    }
    out+='\n';out+=static_cast<char>('0'+design.target);out+=static_cast<char>('0'+design.ceiling);
    return out+"\nEND";
}
MixDesign parseMixDesign(std::string_view output){
    if(output.size()!=46||!output.starts_with("MIX1\n")||!output.ends_with("\nEND"))reject();
    const auto digit=[&](std::size_t i){const auto v=output[i];if(v<'0'||v>'3')reject();return v-'0';};
    MixDesign out;
    for(std::size_t k=0;k<7;++k){
        const auto i=5+5*k;out.tracks[k]={digit(i),digit(i+1),digit(i+2),digit(i+3)};
        if(output[i+4]!=(k==6?'\n':' '))reject();
    }
    out.target=digit(40);out.ceiling=digit(41);
    if(serializeMixDesign(out)!=output)reject();
    return out;
}
std::string mixSummary(const MixDesign& design){
    validateMix(design);
    constexpr std::array<int,4> gains{-6,-3,0,3};
    constexpr std::array<std::string_view,4> balances{"Gauche/Left","Original","Droite/Right","Mono"};
    constexpr std::array<std::string_view,4> eqs{"Chaud/Warm","Neutre/Flat","Clair/Bright","Coupe bas/Low cut"};
    constexpr std::array<std::string_view,4> dynamics{"Off","Doux/Soft","Moyen/Medium","Ferme/Firm"};
    std::ostringstream s;s<<"Mix MIX1:";
    for(std::size_t k=0;k<7;++k){
        auto p=design.tracks[k];s<<"\n"<<stemNames[k]<<": "<<gains[p.gain]<<" dB, "<<balances[p.balance]<<", "<<eqs[p.eq]<<", "<<dynamics[p.compression];
    }
    s<<"\nCible RMS / Target RMS "<<rmsTargetsDb[design.target]<<" dBFS; plafond échantillon / sample ceiling "<<ceilingsDb[design.ceiling]<<" dBFS";
    return s.str();
}
std::string mixPrompt(std::string_view request,const GeneratedMultitrack& source){
    if(request.empty()||request.size()>1000)reject();
    // Source is validated by the render and mastering entry points. Measurements
    // are advisory only; all resulting controls are grammar- and range-checked.
    std::ostringstream p;p.imbue(std::locale::classic());
    p<<"Mix seven generated stereo tracks based on measured peak and RMS (linear full scale). Output MIX1, newline, seven four-digit patches separated by spaces in order chords,bass,lead,drums,strings,winds,brass. Digits 0-3: gain (-6,-3,0,+3 dB); balance (left,original,right,mono); EQ (warm,flat,bright,low cut); compression (off,soft,medium,firm). Next newline two digits: master RMS target (-24,-20,-16,-12 dBFS) and sample peak ceiling (-6,-3,-2,-1 dBFS). Finish newline END. The ceiling has priority over loudness. Preserve musical dynamics and avoid muddy overlap. No prose. Goal: "<<request;
    p<<std::setprecision(4)<<"\nMeasured master: peak="<<source.mix.peak<<" rms="<<source.mix.rms;
    for(std::size_t k=0;k<7;++k)p<<"\n"<<stemNames[k]<<" active="<<source.active[k]<<" peak="<<source.stems[k].peak<<" rms="<<source.stems[k].rms;
    return p.str();
}
std::string_view spatialGrammar() noexcept{
    return R"GRAM(root ::= "SPACE1\n" patch " " patch " " patch " " patch " " patch " " patch " " patch "\n" digit digit "\nEND"
patch ::= digit digit digit digit
digit ::= [0-3]
)GRAM";
}
std::string serializeSpatialDesign(const SpatialDesign& design){
    validateSpatial(design,120);std::string out="SPACE1\n";
    for(std::size_t k=0;k<7;++k){
        if(k)out+=' ';
        const auto p=design.tracks[k];for(int v:{p.reverb,p.delay,p.width,p.depth})out+=static_cast<char>('0'+v);
    }
    out+='\n';out+=static_cast<char>('0'+design.room);out+=static_cast<char>('0'+design.division);
    return out+"\nEND";
}
SpatialDesign parseSpatialDesign(std::string_view output){
    if(output.size()!=48||!output.starts_with("SPACE1\n")||!output.ends_with("\nEND"))reject();
    const auto digit=[&](std::size_t i){const auto v=output[i];if(v<'0'||v>'3')reject();return v-'0';};
    SpatialDesign out;
    for(std::size_t k=0;k<7;++k){
        const auto i=7+5*k;out.tracks[k]={digit(i),digit(i+1),digit(i+2),digit(i+3)};
        if(output[i+4]!=(k==6?'\n':' '))reject();
    }
    out.room=digit(42);out.division=digit(43);
    if(serializeSpatialDesign(out)!=output)reject();
    return out;
}
std::string spatialSummary(const SpatialDesign& design){
    validateSpatial(design,120);
    constexpr std::array<std::string_view,4> levels{"Off","Léger/Light","Moyen/Medium","Fort/Strong"};
    constexpr std::array<std::string_view,4> widths{"Étroit/Narrow","Original","Large/Wide","Très large/Extra wide"};
    constexpr std::array<std::string_view,4> depths{"Proche/Near","Avant/Front","Milieu/Mid","Fond/Back"};
    constexpr std::array<std::string_view,4> rooms{"Studio","Room","Hall","Large hall"};
    constexpr std::array<std::string_view,4> divisions{"1/16","1/8","1/8 pointée/dotted","1/4"};
    std::ostringstream s;s<<"SPACE1: "<<rooms[design.room]<<", "<<divisions[design.division];
    for(std::size_t k=0;k<7;++k){
        auto p=design.tracks[k];s<<"\n"<<stemNames[k]<<": Reverb "<<levels[p.reverb]<<", Delay "<<levels[p.delay]<<", "<<widths[p.width]<<", "<<depths[p.depth];
    }
    return s.str();
}
std::string spatialPrompt(std::string_view request,int bpm,const MixDesign& mix,const GeneratedMultitrack& source){
    if(request.empty()||request.size()>1000||bpm<60||bpm>160)reject();
    std::ostringstream p;p.imbue(std::locale::classic());
    p<<"Design complementary stereo effects for seven generated tracks. Output SPACE1, newline, seven four-digit patches separated by spaces in order chords,bass,lead,drums,strings,winds,brass. Digits 0-3: reverb send (off,light,medium,strong), ping-pong delay send (off,light,medium,strong), stereo width (narrow,original,wide,extra wide), depth (near,front,mid,back). Next newline two digits: room (studio,room,hall,large hall), tempo delay division (1/16,1/8,dotted 1/8,1/4). Finish newline END. Keep bass and drums focused and avoid excessive wet effects. No prose. Goal: "<<request<<"\nBPM="<<bpm<<"\n"<<serializeMixDesign(mix);
    p<<std::setprecision(4);for(std::size_t k=0;k<7;++k)p<<"\n"<<stemNames[k]<<" active="<<source.active[k]<<" peak="<<source.stems[k].peak<<" rms="<<source.stems[k].rms;
    return p.str();
}
namespace {
// Independent per-lane wet returns: no cross-instrument bleed, no dry latency.
// All rings are bounded and reused for one lane; feedback is strictly sub-unity.
struct SpatialRing {
    std::vector<float> data;
    std::size_t index=0;
    double damping=0;
    explicit SpatialRing(std::size_t frames):data(frames){}
    double read()const{return data[index];}
    void push(double value){data[index]=static_cast<float>(value);if(++index==data.size())index=0;}
    double comb(double x,double feedback){
        const auto delayed=read();damping+=.32*(delayed-damping);
        push(x+feedback*damping);return delayed;
    }
};
void processSpatial(std::vector<float>& lane,const SpatialPatch& patch,const SpatialDesign& design,int bpm,const std::atomic_bool* c){
    if(patch.reverb==0&&patch.delay==0&&patch.width==1&&patch.depth==0)return;
    constexpr std::array<double,4> send{0,.10,.20,.32},delaySend{0,.09,.18,.28};
    constexpr std::array<double,4> width{.5,1,1.35,1.65},distance{1,.92,.82,.70};
    constexpr std::array<double,4> depthCut{18000,8500,4700,2600};
    constexpr std::array<double,4> roomScale{.65,1,1.45,1.9},feedback{.36,.51,.65,.76};
    constexpr std::array<double,4> division{.25,.5,.75,1};
    const auto delayFrames=static_cast<std::size_t>(std::lround(sr*60.0/bpm*division[design.division]));
    SpatialRing echoL(patch.delay?delayFrames:1),echoR(patch.delay?delayFrames:1);
    auto roomFrames=[&](double ms){return static_cast<std::size_t>(std::lround(sr*.001*ms*roomScale[design.room]));};
    SpatialRing a(patch.reverb?roomFrames(29.7):1),b(patch.reverb?roomFrames(37.1):1),
                d(patch.reverb?roomFrames(31.3):1),e(patch.reverb?roomFrames(41.1):1);
    const auto alpha=1-std::exp(-2*pi*depthCut[patch.depth]/sr);
    double lowL=0,lowR=0;
    const auto frames=lane.size()/2;
    constexpr std::size_t fadeFrames=sr/20;
    for(std::size_t j=0;j<frames;++j){
        if((j&4095u)==0)check(c);
        auto l=static_cast<double>(lane[2*j]),r=static_cast<double>(lane[2*j+1]);
        if(patch.depth){lowL+=alpha*(l-lowL);lowR+=alpha*(r-lowR);l=distance[patch.depth]*lowL;r=distance[patch.depth]*lowR;}
        const auto mid=(l+r)*.5,side=(l-r)*.5*width[patch.width];l=mid+side;r=mid-side;
        double wetL=0,wetR=0;
        if(patch.delay){
            const auto dl=echoL.read(),dr=echoR.read();
            echoL.push(l+.32*dr);echoR.push(r+.32*dl);
            wetL+=delaySend[patch.delay]*dl;wetR+=delaySend[patch.delay]*dr;
        }
        if(patch.reverb){
            const auto f=feedback[design.room];
            wetL+=send[patch.reverb]*(a.comb(l+.15*r,f)+b.comb(r+.15*l,f))*.5;
            wetR+=send[patch.reverb]*(d.comb(r+.15*l,f)+e.comb(l+.15*r,f))*.5;
        }
        // Keep exact score duration. Fade just the wet return over the last 50 ms;
        // the original dry ending is preserved and all stems remain aligned.
        const auto tail=std::min(1.0,static_cast<double>(frames-1-j)/fadeFrames);
        lane[2*j]=static_cast<float>(l+wetL*tail);lane[2*j+1]=static_cast<float>(r+wetR*tail);
    }
}
}
namespace {
GeneratedMultitrack mixMaster(GeneratedMultitrack source,const MixDesign& design,const SpatialDesign* spatial,int bpm,const std::atomic_bool* c){
    check(c);validateMix(design);if(spatial)validateSpatial(*spatial,bpm);verifyGeneratedMultitrack(source,c);
    if(source.mastering)reject();
    const auto frames=source.mix.frames;source.mix={};
    std::array<std::vector<float>,7> lanes;
    constexpr std::array<double,4> gainDb{-6,-3,0,3};
    constexpr std::array<double,4> threshold{1.0,.15,.10,.06};
    constexpr std::array<double,4> ratio{1.0,1.5,2.0,3.0};
    const double attack=1-std::exp(-1.0/(.005*sr)),release=1-std::exp(-1.0/(.080*sr));
    for(std::size_t k=0;k<7;++k){
        check(c);auto& raw=source.stems[k];if(!source.active[k]){raw={};continue;}
        auto& lane=lanes[k];lane.resize(static_cast<std::size_t>(frames)*2);
        const auto p=design.tracks[k];const double gain=dbGain(gainDb[p.gain]);
        const double alpha=1-std::exp(-2*pi*(p.eq==3?90.0:700.0)/sr);
        double lowL=0,lowR=0,envelope=0;
        for(std::size_t i=0;i<lane.size();i+=2){
            if((i&8191u)==0)check(c);
            double l=pcmSample(raw,i)/32767.0,r=pcmSample(raw,i+1)/32767.0;
            lowL+=alpha*(l-lowL);lowR+=alpha*(r-lowR);
            const auto eq=[&](double v,double low){
                switch(p.eq){case 0:return low*1.12+(v-low)*.75;case 2:return low*.85+(v-low)*1.25;case 3:return v-low;default:return v;}
            };
            l=eq(l,lowL)*gain;r=eq(r,lowR)*gain;
            if(p.balance==0)r*=.55;else if(p.balance==2)l*=.55;else if(p.balance==3)l=r=(l+r)*.5;
            const auto level=std::max(std::abs(l),std::abs(r));
            envelope+=(level-envelope)*(level>envelope?attack:release);
            const auto reduction=envelope>threshold[p.compression]?std::pow(envelope/threshold[p.compression],1/ratio[p.compression]-1):1.0;
            lane[i]=static_cast<float>(l*reduction);lane[i+1]=static_cast<float>(r*reduction);
        }
        raw={};
        if(spatial)processSpatial(lane,spatial->tracks[k],*spatial,bpm,c);
    }
    GeneratedMultitrack result;result.mastering=design;result.provenance=source.provenance;
    if(spatial){result.spatial=*spatial;result.spatialBpm=bpm;}
    finishMultitrack(result,lanes,frames,c);return result;
}
}
GeneratedMultitrack mixAndMasterMultitrack(GeneratedMultitrack source,const MixDesign& design,const std::atomic_bool* c){
    return mixMaster(std::move(source),design,nullptr,0,c);
}
GeneratedMultitrack mixAndMasterSpatialMultitrack(GeneratedMultitrack source,const MixDesign& mix,const SpatialDesign& spatial,int bpm,const std::atomic_bool* c){
    return mixMaster(std::move(source),mix,&spatial,bpm,c);
}
std::array<AudioSynthesisProfile,4> audioSynthesisProfiles(const GenerationPlan& plan){
    if(plan.protocolVersion!=9||!plan.style||!plan.arrangement||!plan.expression||!plan.orchestration||!plan.reasoning)reject();
    // Original, intentionally bounded style presets in NEXUS9 genre order.
    constexpr std::array<AudioSynthesisProfile,8> styles{{
        {1.10,.90,1.00,1.08,1.10}, // pop
        {1.25,.78,.85,1.10,1.22}, // rock
        {1.22,.72,.72,1.02,1.18}, // funk
        {.85,1.10,1.20,.95,.90}, // jazz
        {.78,.85,.85,.85,1.24}, // hip-hop
        {1.28,.75,1.15,1.18,1.14}, // electronic
        {.92,1.42,1.55,1.25,.76}, // cinematic
        {1.12,.80,.85,1.12,1.20} // Latin
    }};
    std::array<AudioSynthesisProfile,4> out{};
    for(std::size_t i=0;i<4;++i){
        const auto choice=(*plan.style)[i];
        const auto energy=(*plan.arrangement)[i].energy;
        const auto articulation=plan.expression->sections[i].articulation;
        if(choice.genre<0||choice.genre>7||choice.strength<0||choice.strength>2||
           energy<0||energy>2||articulation<0||articulation>3)reject();
        const auto style=styles[choice.genre];const double blend=choice.strength*.5;
        auto mix=[blend](double value){return 1+(value-1)*blend;};
        out[i]={mix(style.brightness)*(1+.08*(energy-1)),mix(style.attackScale),
                mix(style.releaseScale),mix(style.width),mix(style.transient)*(1+.08*(energy-1))};
        constexpr std::array<double,4> attack{1.18,.75,1,.65},release{1.35,.65,1,.82};
        out[i].attackScale*=attack[articulation];out[i].releaseScale*=release[articulation];
    }
    return out;
}
namespace {
void validateTone(const AudioToneDesign& design){
    for(auto p:design)for(int v:{p.color,p.filter,p.attack,p.width})if(v<0||v>3)reject();
}
constexpr std::array<std::string_view,7> toneLanes{"Accords/Chords","Basse/Bass","Mélodie/Lead","Batterie/Drums","Cordes/Strings","Bois/Winds","Cuivres/Brass"};
}
std::string_view audioToneGrammar() noexcept{
    return R"GRAM(root ::= "TONE1\n" patch " " patch " " patch " " patch " " patch " " patch " " patch "\nEND"
patch ::= digit digit digit digit
digit ::= [0-3]
)GRAM";
}
AudioToneDesign parseAudioToneDesign(std::string_view output){
    // Exact 44 bytes; no prefixes, extras, ambiguous whitespace or defaults.
    if(output.size()!=44||!output.starts_with("TONE1\n")||!output.ends_with("\nEND"))reject();
    output.remove_prefix(6);
    AudioToneDesign design;
    for(std::size_t i=0;i<design.size();++i){
        auto digit=[&](std::size_t j){const char v=output[j];if(v<'0'||v>'3')reject();return v-'0';};
        design[i]={digit(0),digit(1),digit(2),digit(3)};
        if(i+1<design.size()){if(output[4]!=' ')reject();output.remove_prefix(5);}
    }
    return design;
}
std::string audioTonePrompt(std::string_view request,const GenerationPlan& plan){
    if(request.empty()||request.size()>1000||plan.protocolVersion!=9)reject();
    std::string p="Design original synthesized timbres for the existing verified arrangement, not new notes. Output TONE1, newline, seven four-digit patches separated by single spaces for chords, bass, lead, drums, strings, winds, brass, then newline END. Each digit 0-3: color (0 dark,1 balanced,2 bright,3 rich), lowpass (0 mellow,1 smooth,2 open,3 air), attack (0 soft,1 natural,2 punch,3 sharp), stereo width (0 narrow,1 normal,2 wide,3 spacious). Choose complementary patches responsive to the user's goal and instruments; bass should stay narrow, percussion attack appropriate to the style. No prose or extra whitespace. Goal: ";
    p+=request;p+="\n"+generatedOrchestrationSummary(plan)+"\n"+generatedStyleSummary(plan)+"\n"+generatedExpressionSummary(plan);
    return p;
}
std::string audioToneSummary(const AudioToneDesign& design){
    validateTone(design);
    constexpr std::array<std::string_view,4> color{"Sombre/Dark","Équilibré/Balanced","Brillant/Bright","Riche/Rich"};
    constexpr std::array<std::string_view,4> filter{"Doux/Mellow","Lissé/Smooth","Ouvert/Open","Air/Air"};
    constexpr std::array<std::string_view,4> attack{"Doux/Soft","Naturel/Natural","Percutant/Punch","Vif/Sharp"};
    constexpr std::array<std::string_view,4> width{"Étroit/Narrow","Normal/Normal","Large/Wide","Spatial/Spacious"};
    std::ostringstream s;s<<"Sound design TONE1:";
    for(std::size_t i=0;i<design.size();++i){auto p=design[i];s<<"\n"<<toneLanes[i]<<": "<<color[p.color]<<" / "<<filter[p.filter]<<" / "<<attack[p.attack]<<" / "<<width[p.width];}
    return s.str();
}
namespace {
void validateInstruments(const InstrumentDesign& design){
    for(auto p:design)for(int v:{p.excitation,p.body,p.motion,p.release})if(v<0||v>3)reject();
}
enum class InstrumentFamily {keys,plucked,bowed,wind,brass,drums};
struct BodyModel {InstrumentFamily family;double modalRatio,modalLevel,noise,decaySeconds;};
BodyModel bodyModel(int program,bool drum){
    if(drum)return {InstrumentFamily::drums,1.73,.18,.12,.19};
    switch(program){
        case 0:return {InstrumentFamily::keys,2.016,.26,.025,.32};
        case 4:return {InstrumentFamily::keys,3.027,.32,.015,.42};
        case 24:return {InstrumentFamily::plucked,2.006,.25,.10,.24};
        case 32:return {InstrumentFamily::plucked,2.002,.20,.08,.28};
        case 33:return {InstrumentFamily::plucked,3.004,.24,.055,.21};
        case 34:return {InstrumentFamily::plucked,3.008,.29,.12,.14};
        case 35:return {InstrumentFamily::plucked,2.001,.18,.035,.40};
        case 40:return {InstrumentFamily::bowed,3,.28,.05,.80};
        case 41:return {InstrumentFamily::bowed,2,.30,.055,.85};
        case 42:return {InstrumentFamily::bowed,2,.33,.06,.90};
        case 48:return {InstrumentFamily::bowed,3,.26,.035,1.10};
        case 68:return {InstrumentFamily::wind,3,.32,.11,.44};
        case 70:return {InstrumentFamily::wind,2,.26,.085,.55};
        case 71:return {InstrumentFamily::wind,3,.34,.075,.46};
        case 73:return {InstrumentFamily::wind,2,.15,.13,.60};
        case 56:return {InstrumentFamily::brass,4,.34,.055,.42};
        case 57:return {InstrumentFamily::brass,3,.33,.045,.50};
        case 60:return {InstrumentFamily::brass,2,.22,.035,.65};
        case 61:return {InstrumentFamily::brass,3,.30,.04,.55};
        default:reject();
    }
}
}
std::string_view instrumentGrammar() noexcept{
    return R"GRAM(root ::= "INST1\n" patch " " patch " " patch " " patch " " patch " " patch " " patch "\nEND"
patch ::= digit digit digit digit
digit ::= [0-3]
)GRAM";
}
InstrumentDesign parseInstrumentDesign(std::string_view output){
    if(output.size()!=44||!output.starts_with("INST1\n")||!output.ends_with("\nEND"))reject();
    output.remove_prefix(6);InstrumentDesign result;
    for(std::size_t i=0;i<result.size();++i){
        auto digit=[&](std::size_t j){const auto v=output[j];if(v<'0'||v>'3')reject();return v-'0';};
        result[i]={digit(0),digit(1),digit(2),digit(3)};
        if(i+1<result.size()){if(output[4]!=' ')reject();output.remove_prefix(5);}
    }
    return result;
}
std::string serializeInstrumentDesign(const InstrumentDesign& design){
    validateInstruments(design);std::string out="INST1\n";
    for(std::size_t i=0;i<design.size();++i){
        if(i)out+=' ';
        const auto p=design[i];
        for(auto v:{p.excitation,p.body,p.motion,p.release})out+=static_cast<char>('0'+v);
    }
    return out+"\nEND";
}
std::string instrumentPrompt(std::string_view request,const GenerationPlan& plan,const AudioToneDesign& tones){
    if(request.empty()||request.size()>1000||plan.protocolVersion!=9)reject();
    std::string p="Construct seven original procedural instruments for an existing arrangement. Keep notes, tempo and selected GM instruments unchanged. Output INST1, newline, seven four-digit patches separated by spaces (chords, bass, lead, drums, strings, winds, brass), newline END. Each digit 0-3: excitation (0 gentle,1 natural,2 energetic,3 textured), resonant body (0 dry,1 balanced,2 resonant,3 full), movement (0 stable,1 slow,2 expressive,3 animated), release (0 tight,1 natural,2 sustained,3 long). Select complementary values suited to each instrument family, musical style and tone design. No prose. Goal: ";
    p+=request;p+="\n"+generatedOrchestrationSummary(plan)+"\n"+generatedStyleSummary(plan)+"\n"+audioToneSummary(tones);
    return p;
}
std::string instrumentSummary(const InstrumentDesign& design){
    validateInstruments(design);
    constexpr std::array<std::string_view,4> excitation{"Doux/Gentle","Naturel/Natural","Énergique/Energetic","Texturé/Textured"};
    constexpr std::array<std::string_view,4> body{"Sec/Dry","Équilibré/Balanced","Résonant/Resonant","Plein/Full"};
    constexpr std::array<std::string_view,4> motion{"Stable/Stable","Lent/Slow","Expressif/Expressive","Animé/Animated"};
    constexpr std::array<std::string_view,4> release{"Court/Tight","Naturel/Natural","Soutenu/Sustained","Long/Long"};
    std::ostringstream s;s<<"Instruments INST1:";
    for(std::size_t i=0;i<design.size();++i){auto p=design[i];s<<"\n"<<toneLanes[i]<<": "<<excitation[p.excitation]<<" / "<<body[p.body]<<" / "<<motion[p.motion]<<" / "<<release[p.release];}
    return s.str();
}
namespace {
GeneratedAudio render(const FinalizedGeneration& score,const std::atomic_bool* c,AudioSynthesisMode mode,const AudioToneDesign* design,
                      const InstrumentDesign* instruments=nullptr,int soloLane=0,GeneratedMultitrack* bank=nullptr){
    check(c);
    if(design)validateTone(*design);
    if(instruments)validateInstruments(*instruments);
    if(soloLane<0||soloLane>7||(soloLane&&!instruments)||(bank&&(soloLane||!instruments)))reject();
    if(score.plan.protocolVersion!=9)reject();
    verifyFinalGenerationMidi(score.music,score.midi);
    const bool advanced=mode==AudioSynthesisMode::advanced;
    if(!advanced&&mode!=AudioSynthesisMode::reference)reject();
    // Bind synthesis conditioning to the same score that passed the final MIDI gate.
    std::array<AudioSynthesisProfile,4> profiles{};
    if(advanced){
        if(encodeGeneratedMidi(renderGeneration(score.plan))!=score.midi)reject();
        profiles=audioSynthesisProfiles(score.plan);
    }
    const auto& m=score.music;
    const auto frames=frameAt(m.endTick,m.bpm);
    if(frames==0||frames>audioGenerationMaxFrames)reject();
    std::array<std::vector<Control>,7> controls;
    for(auto e:m.controls)controls[e.track-1].push_back({frameAt(e.tick,m.bpm),e.number,e.value});
    for(auto& a:controls)std::sort(a.begin(),a.end(),[](auto x,auto y){return std::tie(x.frame,x.number)<std::tie(y.frame,y.number);});
    const auto sampleCount=static_cast<std::size_t>(frames)*2;
    std::vector<float> mix;
    std::array<std::vector<float>,7> lanes;
    if(bank){
        // Only active lanes consume float memory; empty lanes become aligned silence.
        for(const auto& n:m.notes)if(lanes[n.track-1].empty()){check(c);lanes[n.track-1].resize(sampleCount);}
    }else mix.resize(sampleCount);
    constexpr std::array<double,7> pans{-.34,0,.12,0,-.52,.46,.25};
    constexpr std::array<double,7> gains{.12,.23,.17,.23,.09,.10,.10};
    std::uint64_t work=0;
    for(const auto& n:m.notes){
        check(c);if(soloLane&&n.track!=soloLane)continue;
        const auto track=static_cast<unsigned>(n.track-1);
        const bool drum=n.track==4;
        const auto begin=frameAt(n.start,m.bpm);
        auto end=frameAt(n.start+n.duration,m.bpm);
        // Short synthesized percussion tails, bounded by the score end.
        if(drum)end=std::min(frames,std::max(end,begin+static_cast<unsigned>(n.pitch==42?sr/12:sr/5)));
        if(begin>=end||end>frames)reject();
        const auto len=end-begin;
        work+=len;if(work>96000000ull)reject();
        const auto timbre=drum?Voice{}:voice(n.program);
        auto profile=profiles[static_cast<std::size_t>(n.start/7680)];
        constexpr std::array<double,4> colorScale{.58,1,1.35,1.55},filterHz{900,3000,7500,15000};
        constexpr std::array<double,4> attackScale{1.7,1,.65,.38},widthScale{.25,1,1.5,1.9};
        const AudioTonePatch patch=design?(*design)[track]:AudioTonePatch{};
        if(design){profile.brightness*=colorScale[patch.color];profile.attackScale*=attackScale[patch.attack];profile.width*=widthScale[patch.width];}
        // Key tracking preserves high fundamentals even in dark patches; bounded
        // one-pole filter avoids instability and post-note ringing.
        double toneState=0;
        const double pan=advanced?std::clamp(pans[track]*profile.width+(drum?(design?(n.pitch%7-3)*.035*profile.width:0.0):(n.pitch%7-3)*.018*(design?widthScale[patch.width]:1.0)),-.8,.8):pans[track];
        const auto left=std::sqrt((1-pan)/2),right=std::sqrt((1+pan)/2);
        const auto gain=gains[track]*n.velocity/127.0;
        const double hz=440*std::pow(2.0,(n.pitch-69)/12.0);
        const auto toneCoefficient=1-std::exp(-2*pi*std::clamp(filterHz[patch.filter]+(drum?0.0:hz*.8),500.0,17000.0)/sr);
        const auto attack=std::max(1.0,(advanced?std::min((drum?.002:timbre.attack)*profile.attackScale*sr,len/2.0):(drum?.002:timbre.attack)*sr));
        constexpr std::array<double,4> releaseScale{.42,1.0,1.8,3.0};
        const auto instrument=instruments?(*instruments)[track]:InstrumentPatch{};
        const auto release=std::max(1.0,std::min((drum?.025:.035)*(advanced?profile.releaseScale:1.0)*(instruments?releaseScale[instrument.release]:1.0),len/(2.0*sr))*sr);
        const auto decay=timbre.decay>0?std::exp(-1.0/(timbre.decay*sr)):1.0;
        double phase=0,amplitude=1,noisePrev=0,noiseLow=0,bodyPhase=0,spreadPhase=0;
        double smoothExpression=127,smoothModulation=0;
        const double smooth=1-std::exp(-1.0/(.012*sr));
        const double brightness=profile.brightness*(.72+.48*n.velocity/127.0);
        const bool doubled=n.program==40||n.program==41||n.program==42||n.program==48;
        const double detune=1.003+profile.width*.001;
        const double spectralDecay=std::exp(-1.0/(.075*sr));
        double transient=1;
        const auto body=instruments?bodyModel(n.program,drum):BodyModel{};
        constexpr std::array<double,4> excitationLevel{.30,.65,1.05,1.45},bodyLevel{.15,.42,.68,.95};
        constexpr std::array<double,4> motionLevel{0,.025,.065,.115},motionRate{0,2.1,4.7,7.3};
        const double motionDepth=motionLevel[instrument.motion],movement=motionRate[instrument.motion];
        const double bodyHz=drum?(n.pitch==36?85:n.pitch==38?190:n.pitch==45?137:3200):hz*body.modalRatio;
        const double modalStep=std::min(bodyHz,sr*.4)/sr;
        const double bodyDecay=instruments?std::exp(-1.0/(body.decaySeconds*sr)):1.0;
        const double exciteDecay=std::exp(-1.0/(.027*sr));
        double modalPhase=0,modalEnvelope=1,exciteEnvelope=1,textureState=0;
        unsigned textureSeed=0x6d2b79f5u^static_cast<unsigned>(n.start*257+n.pitch*113+n.track);

        unsigned seed=0x9e3779b9u^static_cast<unsigned>(n.start*131+n.pitch*113+n.track);
        const auto& cc=controls[track];std::size_t k=0;
        int expression=127,modulation=0;
        for(unsigned i=0;i<len;++i){
            if((i&4095u)==0)check(c);
            const auto frame=begin+i;
            while(k<cc.size()&&cc[k].frame<=frame){
                if(cc[k].number==1)modulation=cc[k].value;else expression=cc[k].value;++k;
            }
            auto envelope=std::min({1.0,i/attack,(len-1-i)/release});
            if(advanced){
                // Initialize at the true note-on controller values; subsequent events
                // settle continuously over 12 ms instead of introducing a step.
                if(i==0){smoothExpression=expression;smoothModulation=modulation;}
                else{smoothExpression+=(expression-smoothExpression)*smooth;smoothModulation+=(modulation-smoothModulation)*smooth;}
                envelope=envelope*envelope*(3-2*envelope);
            }
            double sample=0;
            if(drum){
                seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;
                const double noise=static_cast<double>(seed)/2147483648.0-1;
                const double time=static_cast<double>(i)/sr;
                if(n.pitch==36){phase+=(48+100*std::exp(-time*38))/sr;sample=wave(phase)*std::exp(-time*22);}
                else if(n.pitch==38){phase+=175.0/sr;sample=(.74*noise+.26*wave(phase))*std::exp(-time*25);}
                else if(n.pitch==42){sample=(noise-noisePrev)*.65*std::exp(-time*65);}
                else if(n.pitch==45){phase+=(89+54*std::exp(-time*20))/sr;sample=(.85*wave(phase)+.15*noise)*std::exp(-time*18);}
                else reject();
                if(advanced){
                    // Filtered noise attacks and resonant body, not sampled drums.
                    noiseLow+=.17*(noise-noiseLow);
                    bodyPhase+=(n.pitch==36?71:n.pitch==38?205:n.pitch==45?116:4100)/static_cast<double>(sr);
                    const double body=wave(bodyPhase)*std::exp(-time*30);
                    if(n.pitch==36)sample=.88*sample+.10*body+.065*(noise-noiseLow)*std::exp(-time*210)*profile.transient;
                    else if(n.pitch==38)sample=.78*sample+.15*body+.12*(noise-noiseLow)*std::exp(-time*70)*profile.transient;
                    else if(n.pitch==42)sample=.77*sample+.15*(noise-noiseLow)*std::exp(-time*48)*profile.transient;
                    else sample=.84*sample+.13*body+.08*noiseLow*std::exp(-time*40)*profile.transient;
                }
                noisePrev=noise;
            }else{
                const auto vibrato=1+.0035*(advanced?smoothModulation:modulation)/127.0*wave(i*5.2/sr);
                phase+=hz*vibrato/sr;phase-=std::floor(phase);
                if(advanced){
                    const double color=brightness*(.80+.35*transient*profile.transient);
                    // The generated register is <=96, but guard each partial explicitly.
                    const auto partial=[&](int harmonic){return hz*vibrato*harmonic<sr*.45?wave(harmonic*phase):0.0;};
                    sample=partial(1)+color*(timbre.second*partial(2)+timbre.third*partial(3)+timbre.fourth*partial(4)
                        +.055*transient*profile.transient*partial(5)+.028*transient*partial(6));
                    if(doubled){
                        spreadPhase+=hz*vibrato*detune/sr;spreadPhase-=std::floor(spreadPhase);
                        sample=.82*sample+.18*wave(spreadPhase);
                    }
                    sample*=.5*amplitude*smoothExpression/127.0;
                    transient*=spectralDecay;
                }else sample=(wave(phase)+timbre.second*wave(2*phase)+timbre.third*wave(3*phase)+timbre.fourth*wave(4*phase))*.5*amplitude*expression/127.0;
                amplitude*=decay;
            }
            if(instruments){
                // Family-specific modal oscillator and texture excitation; no
                // feedback loop, allocations, or persistent state between notes.
                textureSeed^=textureSeed<<13;textureSeed^=textureSeed>>17;textureSeed^=textureSeed<<5;
                const double white=static_cast<double>(textureSeed)/2147483648.0-1;
                textureState+=.12*(white-textureState);
                const double motion=movement>0?wave(i*movement/sr):0;
                modalPhase+=modalStep*(1+.003*motionDepth*motion);modalPhase-=std::floor(modalPhase);
                const bool sustained=body.family==InstrumentFamily::bowed||body.family==InstrumentFamily::wind||body.family==InstrumentFamily::brass;
                const double sustain=sustained?.45+.55*modalEnvelope:modalEnvelope;
                const double texture=(white-textureState)*body.noise*excitationLevel[instrument.excitation]*
                    (sustained?.35+.65*exciteEnvelope:exciteEnvelope);
                const double dynamic=drum?1.0:smoothExpression/127.0;
                const double modal=wave(modalPhase)*body.modalLevel*bodyLevel[instrument.body]*sustain;
                const double strike=(body.family==InstrumentFamily::keys||body.family==InstrumentFamily::plucked||drum)?1.0:.5;
                sample=(sample*.88+dynamic*(modal+strike*texture))*(1+motionDepth*motion);
                modalEnvelope*=bodyDecay;exciteEnvelope*=exciteDecay;
            }
            if(design){
                if(drum)sample*=.8+.2*colorScale[patch.color];
                // Rich patches add controlled soft saturation, while other
                // patches preserve the original dynamic envelope.
                if(patch.color==3)sample=sample/(1+.18*std::abs(sample));
                toneState+=toneCoefficient*(sample-toneState);
                sample=toneState;
            }
            const auto v=sample*gain*envelope;
            auto& destination=bank?lanes[track]:mix;
            destination[2ull*frame]+=static_cast<float>(v*left);destination[2ull*frame+1]+=static_cast<float>(v*right);
        }
    }
    if(bank){finishMultitrack(*bank,lanes,frames,c);return {};}
    // Scan and attenuate only when necessary; no hard clipping.
    double peak=0;
    for(std::size_t i=0;i<mix.size();++i){if((i&8191u)==0)check(c);if(!std::isfinite(mix[i]))reject();peak=std::max(peak,std::abs(static_cast<double>(mix[i])));}
    if(peak<.0001)reject();
    const auto scale=std::min(1.0,headroom/peak);
    GeneratedAudio out;out.frames=frames;out.wav.reserve(44ull+frames*4ull);
    tag(out.wav,"RIFF");le(out.wav,36+frames*4,4);tag(out.wav,"WAVEfmt ");le(out.wav,16,4);
    le(out.wav,1,2);le(out.wav,2,2);le(out.wav,sr,4);le(out.wav,sr*4,4);le(out.wav,4,2);le(out.wav,16,2);
    tag(out.wav,"data");le(out.wav,frames*4,4);
    Level level;
    for(std::size_t i=0;i<mix.size();++i){
        if((i&8191u)==0)check(c);
        const int v=static_cast<int>(std::lround(mix[i]*scale*32767));
        collect(level,v);le(out.wav,static_cast<std::uint16_t>(v),2);
    }
    out.peak=level.peak;out.rms=std::sqrt(level.energy/(frames*2.0));
    verifyGeneratedAudio(out,c);return out;
}
}
GeneratedAudio renderNeuralAudio(const FinalizedGeneration& score,const std::atomic_bool* c,AudioSynthesisMode mode){
    return render(score,c,mode,nullptr);
}
GeneratedAudio renderDesignedAudio(const FinalizedGeneration& score,const AudioToneDesign& design,const std::atomic_bool* c){
    return render(score,c,AudioSynthesisMode::advanced,&design);
}
GeneratedAudio renderInstrumentAudio(const FinalizedGeneration& score,const AudioToneDesign& tone,const InstrumentDesign& instruments,
                                     const std::atomic_bool* c,int soloLane){
    return render(score,c,AudioSynthesisMode::advanced,&tone,&instruments,soloLane);
}
GeneratedMultitrack renderMultitrackAudio(const FinalizedGeneration& score,const AudioToneDesign& tone,const InstrumentDesign& instruments,const std::atomic_bool* c){
    GeneratedMultitrack out;
    (void)render(score,c,AudioSynthesisMode::advanced,&tone,&instruments,0,&out);
    out.provenance=AudioRenderProvenance{tone,instruments,out.mix.frames,score.music.bpm};
    return out;
}
GeneratedMultitrack masterAnalyzedMultitrack(GeneratedMultitrack source,const MasterDesign& design,const std::atomic_bool* c){
    check(c);validateMaster(design);verifyGeneratedMultitrack(source,c);
    if(!source.mastering||source.professional)reject();
    const auto a=analyzeAudio(source.mix,c);
    // Bounded shared gain only; preserve MIX1 RMS and sample ceilings.
    double peak=source.mix.peak;for(auto& stem:source.stems)peak=std::max(peak,stem.peak);
    const auto target=std::isfinite(a.lufs)?dbGain(professionalLufs[design.loudness]-a.lufs):1.;
    const auto cap=std::min(headroom,dbGain(ceilingsDb[source.mastering->ceiling]));
    const auto scale=std::min({2.,target,(cap-.001)/peak,(dbGain(rmsTargetsDb[source.mastering->target])-.001)/source.mix.rms,(dbGain(professionalPeaks[design.truePeak])-.001)/a.truePeak});
    GeneratedMultitrack out;out.gain=source.gain;out.mastering=source.mastering;out.spatial=source.spatial;out.spatialBpm=source.spatialBpm;out.provenance=source.provenance;
    out.professional=design;out.professionalGain=scale;
    const auto frames=source.mix.frames;source.mix={};
    startWave(out.mix,frames);for(auto& stem:out.stems)startWave(stem,frames);
    Level master;std::array<Level,7> levels{};
    for(std::size_t i=0;i<2ull*frames;++i){
        if((i&8191u)==0)check(c);
        int sum=0;
        for(unsigned k=0;k<7;++k){const auto v=static_cast<int>(std::lround(pcmSample(source.stems[k],i)*scale));sum+=v;collect(levels[k],v);le(out.stems[k].wav,static_cast<std::uint16_t>(v),2);}
        if(sum<-32768||sum>32767)reject();
        collect(master,sum);le(out.mix.wav,static_cast<std::uint16_t>(sum),2);
    }
    finishWave(out.mix,master);for(unsigned k=0;k<7;++k){finishWave(out.stems[k],levels[k]);out.active[k]=out.stems[k].peak>0;}
    verifyGeneratedMultitrack(out,c);return out;
}
namespace {
constexpr unsigned qualityBlock=240;
struct QualityScan {std::vector<double> blocks;double rms=0;};
QualityScan scanQuality(const std::array<std::vector<float>,7>& lanes,unsigned frames,const std::atomic_bool* c){
    QualityScan out;out.blocks.resize((frames+qualityBlock-1)/qualityBlock);
    std::array<std::array<double,12>,2> history{};double energy=0;
    for(unsigned i=0;i<frames+11;++i){
        if((i&4095u)==0)check(c);
        auto& peak=out.blocks[std::min<std::size_t>(i/qualityBlock,out.blocks.size()-1)];
        for(unsigned ch=0;ch<2;++ch){
            double sum=0;
            if(i<frames)for(const auto& lane:lanes)if(!lane.empty()){
                const auto x=lane[2ull*i+ch];sum+=x;peak=std::max(peak,std::abs(double(x)));
            }
            energy+=sum*sum;peak=std::max(peak,std::abs(sum));
            auto& h=history[ch];for(unsigned k=11;k>0;--k)h[k]=h[k-1];h[0]=sum;
            for(const auto& phase:truePeakFilter){double v=0;for(unsigned k=0;k<12;++k)v+=h[k]*phase[k];peak=std::max(peak,std::abs(v)/8192.);}
        }
    }
    out.rms=std::sqrt(energy/(2.*frames));return out;
}
}
GeneratedMultitrack correctAudioQuality(GeneratedMultitrack source,const QualityDesign& design,const std::atomic_bool* c){
    check(c);validateQuality(design);verifyGeneratedMultitrack(source,c);
    if(!source.professional||source.quality)reject();
    const auto frames=source.mix.frames;source.mix={};
    std::array<std::vector<float>,7> lanes;
    const auto alpha=[](double f){return 1.-std::exp(-2*pi*f/sr);};
    const double al=alpha(250),ah=alpha(3500),attack=std::exp(-1./(.005*sr)),release=std::exp(-1./(.08*sr));
    constexpr double thresholds[]{1.,.10,.065,.04},ratios[]{1.,1.5,2.,3.};
    for(unsigned k=0;k<7;++k){
        if(!source.active[k]){source.stems[k]={};continue;}
        auto& lane=lanes[k];lane.resize(2ull*frames);
        const auto p=design.tracks[k];
        const double gains[]{dbGain(-1.5*p.low),dbGain(-1.5*p.mid),dbGain(-1.5*p.high)};
        double low[2]{},high[2]{},envelope[3]{};
        for(unsigned i=0;i<frames;++i){
            if((i&4095u)==0)check(c);
            if(!p.low&&!p.mid&&!p.high&&!p.compression){for(unsigned ch=0;ch<2;++ch)lane[2ull*i+ch]=pcmSample(source.stems[k],2ull*i+ch)/32768.f;continue;}
            double bands[3][2]{};
            for(unsigned ch=0;ch<2;++ch){
                const double x=pcmSample(source.stems[k],2ull*i+ch)/32768.;
                low[ch]+=al*(x-low[ch]);high[ch]+=ah*(x-high[ch]);
                bands[0][ch]=low[ch];bands[1][ch]=high[ch]-low[ch];bands[2][ch]=x-high[ch];
            }
            for(unsigned b=0;b<3;++b){
                const auto level=std::max(std::abs(bands[b][0]),std::abs(bands[b][1]));
                const auto coeff=level>envelope[b]?attack:release;envelope[b]=coeff*envelope[b]+(1-coeff)*level;
                const auto comp=p.compression&&envelope[b]>thresholds[p.compression]?std::pow(thresholds[p.compression]/envelope[b],1-1/ratios[p.compression]):1.;
                for(unsigned ch=0;ch<2;++ch)lane[2ull*i+ch]+=static_cast<float>(bands[b][ch]*gains[b]*comp);
            }
        }
        source.stems[k]={};
    }
    const auto cap=std::min({headroom,dbGain(ceilingsDb[source.mastering->ceiling]),dbGain(professionalPeaks[source.professional->truePeak]),dbGain(qualityCeilings[design.ceiling])});
    const auto preview=scanQuality(lanes,frames,c);
    constexpr double releaseSec[]{.03,.06,.10,.16};
    const auto recovery=std::exp(-1./(releaseSec[design.release]*sr));
    double gain=1,minGain=1;
    for(unsigned i=0;i<frames;++i){
        if((i&4095u)==0)check(c);
        const auto b=i/qualityBlock;
        const auto peak=std::max(preview.blocks[b],preview.blocks[std::min<std::size_t>(b+1,preview.blocks.size()-1)]);
        const auto target=peak>cap-.003?(cap-.003)/peak:1.;
        gain=target<gain?target:target+(gain-target)*recovery;
        minGain=std::min(minGain,gain);
        for(auto& lane:lanes)if(!lane.empty())for(unsigned ch=0;ch<2;++ch)lane[2ull*i+ch]*=static_cast<float>(gain);
    }
    const auto measured=scanQuality(lanes,frames,c);
    const auto peak=*std::max_element(measured.blocks.begin(),measured.blocks.end());
    const auto scale=std::min({1.,(cap-.001)/std::max(peak,1e-12),(dbGain(rmsTargetsDb[source.mastering->target])-.001)/std::max(measured.rms,1e-12)});
    GeneratedMultitrack out;out.gain=source.gain;out.mastering=source.mastering;out.spatial=source.spatial;out.spatialBpm=source.spatialBpm;out.provenance=source.provenance;
    out.professional=source.professional;out.professionalGain=source.professionalGain;
    out.quality=design;out.qualityGain=scale;out.limiterMinGain=minGain;
    startWave(out.mix,frames);for(auto& stem:out.stems)startWave(stem,frames);
    Level master;std::array<Level,7> levels{};
    for(std::size_t i=0;i<2ull*frames;++i){
        if((i&8191u)==0)check(c);
        int sum=0;
        for(unsigned k=0;k<7;++k){
            const auto v=lanes[k].empty()?0:static_cast<int>(std::lround(lanes[k][i]*scale*32768.));
            if(v<-32768||v>32767)reject();
            sum+=v;collect(levels[k],v);le(out.stems[k].wav,static_cast<std::uint16_t>(v),2);
        }
        if(sum<-32768||sum>32767)reject();
        collect(master,sum);le(out.mix.wav,static_cast<std::uint16_t>(sum),2);
    }
    finishWave(out.mix,master);for(unsigned k=0;k<7;++k){finishWave(out.stems[k],levels[k]);out.active[k]=out.stems[k].peak>0;}
    verifyGeneratedMultitrack(out,c);return out;
}
AudioAnalysis verifyFinalAudio(const GeneratedMultitrack& bank,const std::atomic_bool* c){
    check(c);
    if(!bank.provenance||!bank.mastering||!bank.spatial||!bank.professional||!bank.quality||
       bank.provenance->bpm!=bank.spatialBpm)reject();
    verifyGeneratedMultitrack(bank,c);
    auto measured=analyzeAudio(bank.mix,c);
    if(!std::isfinite(measured.lufs)||!std::isfinite(measured.crestDb)||!std::isfinite(measured.truePeak))reject();
    check(c);return measured;
}
std::filesystem::path exportMultitrackAudio(const GeneratedMultitrack& bank,const std::filesystem::path& parent,const std::atomic_bool* c){
    // Intermediate exports remain available to engine callers; a production
    // QUALITY1 result with render provenance must pass the complete final gate.
    const auto final=bank.provenance&&bank.quality;
    if(final)(void)verifyFinalAudio(bank,c);else verifyGeneratedMultitrack(bank,c);
    if(!std::filesystem::is_directory(parent))reject();
    std::filesystem::path folder;
    for(unsigned n=1;n<=9999;++n){
        check(c);const auto candidate=parent/("Nexus-Stems-"+std::to_string(n));
        std::error_code ec;
        if(std::filesystem::create_directory(candidate,ec)){folder=candidate;break;}
        if(ec&&ec!=std::errc::file_exists)throw std::filesystem::filesystem_error("Création dossier stems",candidate,ec);
    }
    if(folder.empty())throw std::runtime_error("Dossier d’export indisponible.");
    std::vector<std::filesystem::path> created;
    try{
        auto write=[&](std::string_view name,std::span<const std::uint8_t> bytes){
            check(c);const auto path=folder/std::string(name);created.push_back(path);
            std::ofstream file(path,std::ios::binary|std::ios::trunc);
            for(std::size_t offset=0;offset<bytes.size();){
                check(c);const auto chunk=std::min<std::size_t>(65536,bytes.size()-offset);
                file.write(reinterpret_cast<const char*>(bytes.data()+offset),static_cast<std::streamsize>(chunk));
                if(!file)throw std::runtime_error("Écriture audio impossible.");
                offset+=chunk;
            }
            file.close();if(!file)throw std::runtime_error("Fermeture de fichier impossible.");
        };
        write("00-Mix.wav",bank.mix.wav);
        for(std::size_t k=0;k<7;++k)write(stemNames[k],bank.stems[k].wav);
        std::ostringstream manifest;manifest.imbue(std::locale::classic());
        manifest<<"LIBERTY NEXUS AI v0.5.9\nPCM16 stereo 48000 Hz\nframes="<<bank.mix.frames
                <<"\nshared_gain="<<std::setprecision(17)<<bank.gain<<"\n";
        for(std::size_t k=0;k<7;++k)manifest<<stemNames[k]<<" active="<<bank.active[k]<<"\n";
        if(bank.provenance){
            const auto& p=*bank.provenance;
            manifest<<"Render BPM="<<p.bpm<<"\nTONE1\n";
            for(unsigned k=0;k<7;++k){if(k)manifest<<" ";auto t=p.tone[k];manifest<<t.color<<t.filter<<t.attack<<t.width;}
            manifest<<"\nEND\n"<<serializeInstrumentDesign(p.instruments)<<"\n";
        }
        manifest<<"Final audio gate="<<(final?"PASS":"INTERMEDIATE")<<"\nHuman audio qualification=PENDING\n";
        if(bank.mastering)manifest<<serializeMixDesign(*bank.mastering)<<"\nMaster RMS dBFS="<<20*std::log10(bank.mix.rms)<<"\nMaster sample peak dBFS="<<20*std::log10(bank.mix.peak)<<"\n";
        if(bank.spatial)manifest<<serializeSpatialDesign(*bank.spatial)<<"\nSpatial BPM="<<bank.spatialBpm<<"\n";
        if(bank.professional)manifest<<serializeMasterDesign(*bank.professional)<<"\nProfessional shared gain="<<bank.professionalGain<<"\n"<<analysisSummary(analyzeAudio(bank.mix,c))<<"\n"<<spectralOverlapSummary(bank,c)<<"\n";
        if(bank.quality)manifest<<serializeQualityDesign(*bank.quality)<<"\nQuality safety gain="<<bank.qualityGain<<"\nLimiter minimum gain="<<bank.limiterMinGain<<"\n";
        manifest<<"Somme exacte PCM des 7 stems = 00-Mix.wav / Exact PCM sum.\n";
        const auto description=manifest.str();
        write("manifest.txt",std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(description.data()),description.size()));
        check(c);return folder;
    }catch(...){
        std::error_code ec;
        for(const auto& path:created)std::filesystem::remove(path,ec);
        std::filesystem::remove(folder,ec);
        throw;
    }
}
}


