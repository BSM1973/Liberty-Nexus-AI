#include "nexus/AudioUnderstanding.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <fstream>
#include <iomanip>
#include <locale>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace nexus {
namespace {
constexpr double pi=3.14159265358979323846;
[[noreturn]] void reject(){throw std::invalid_argument("WAV invalide ou non pris en charge / Invalid or unsupported WAV.");}
void check(const std::atomic_bool* c){if(c&&c->load(std::memory_order_relaxed))throw std::runtime_error("Analyse audio annulée / Audio analysis cancelled.");}
unsigned le(std::span<const std::uint8_t> b,std::size_t pos,unsigned n){
    if(pos>b.size()||n>b.size()-pos)reject();
    unsigned v=0;for(unsigned i=0;i<n;++i)v|=unsigned(b[pos+i])<<(8*i);return v;
}
bool tag(std::span<const std::uint8_t> b,std::size_t pos,std::string_view s){
    return pos<=b.size()&&s.size()<=b.size()-pos&&std::equal(s.begin(),s.end(),b.begin()+pos);
}
struct Wave {
    std::span<const std::uint8_t> pcm;
    unsigned format=0,channels=0,rate=0,bits=0,align=0;
    std::size_t frames=0;
    double sample(std::size_t frame,unsigned channel) const{
        const auto n=bits/8;
        const auto u=le(pcm,frame*align+channel*n,n);
        if(format==3){const auto f=std::bit_cast<float>(std::uint32_t(u));if(!std::isfinite(f)||std::abs(f)>16.f)reject();return f;}
        const auto sign=std::uint64_t{1}<<(bits-1);
        const auto value=static_cast<std::int64_t>(u)-(u&sign?static_cast<std::int64_t>(sign*2):0);
        return double(value)/double(sign);
    }
};
Wave parse(std::span<const std::uint8_t> b,const std::atomic_bool* c){
    check(c);
    if(b.size()<44||b.size()>audioUnderstandingMaxBytes||!tag(b,0,"RIFF")||!tag(b,8,"WAVE")||le(b,4,4)!=b.size()-8)reject();
    Wave w;bool fmt=false,data=false;unsigned chunks=0;
    for(std::size_t pos=12;pos<b.size();){
        check(c);if(++chunks>4096||b.size()-pos<8)reject();
        const auto len=std::size_t(le(b,pos+4,4)),start=pos+8;
        if(len>b.size()-start||len%2>b.size()-start-len)reject();
        if(tag(b,pos,"fmt ")){
            if(fmt||len<16)reject();
            fmt=true;w.format=le(b,start,2);w.channels=le(b,start+2,2);w.rate=le(b,start+4,4);
            w.align=le(b,start+12,2);w.bits=le(b,start+14,2);
            if((w.channels!=1&&w.channels!=2)||w.rate<8000||w.rate>192000||
                !((w.format==1&&(w.bits==16||w.bits==24||w.bits==32))||(w.format==3&&w.bits==32))||
                w.align!=w.channels*(w.bits/8)||le(b,start+8,4)!=w.rate*w.align)reject();
        }else if(tag(b,pos,"data")){
            if(data||!fmt)reject();
            data=true;w.pcm=b.subspan(start,len);
        }
        pos=start+len+len%2;
    }
    if(!fmt||!data||w.pcm.empty()||w.pcm.size()%w.align)reject();
    w.frames=w.pcm.size()/w.align;
    if(w.frames>std::uint64_t(w.rate)*audioUnderstandingMaxSeconds)reject();
    return w;
}
void spectrum(const Wave& w,AudioUnderstanding& a,const std::atomic_bool* c){
    constexpr unsigned n=4096;
    constexpr double edges[]{120,350,1000,3500,10000};
    std::array<std::complex<double>,n> bins{};
    std::array<double,n> hann{};
    for(unsigned k=0;k<n;++k)hann[k]=.5-.5*std::cos(2*pi*k/(n-1));
    const auto hop=std::max<std::size_t>(n,w.rate/10);
    for(std::size_t start=0;start<w.frames;start+=hop)for(unsigned ch=0;ch<w.channels;++ch){
        check(c);for(unsigned k=0;k<n;++k)bins[k]=start+k<w.frames?w.sample(start+k,ch)*hann[k]:0;
        for(unsigned i=1,j=0;i<n;++i){unsigned bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(i<j)std::swap(bins[i],bins[j]);}
        for(unsigned len=2;len<=n;len*=2){const auto step=std::polar(1.,-2*pi/len);for(unsigned i=0;i<n;i+=len){std::complex<double> x=1;for(unsigned j=0;j<len/2;++j){auto p=bins[i+j],q=bins[i+j+len/2]*x;bins[i+j]=p+q;bins[i+j+len/2]=p-q;x*=step;}}}
        for(unsigned k=0;k<=n/2;++k){unsigned band=0;while(band<5&&double(k)*w.rate/n>=edges[band])++band;a.bands[band]+=std::norm(bins[k]);}
    }
    const auto sum=std::accumulate(a.bands.begin(),a.bands.end(),0.);
    if(sum>0)for(auto& b:a.bands)b/=sum;
}
void rhythm(const std::vector<double>& env,unsigned hop,unsigned rate,AudioUnderstanding& a){
    if(env.size()<3||a.peak<1e-5)return;
    const auto max=*std::max_element(env.begin(),env.end());
    const auto seconds=double(hop)/rate;
    const auto refractory=std::max<std::size_t>(1,std::size_t(.08/seconds));std::size_t last=0;
    for(std::size_t i=1;i<env.size();++i){
        const auto rise=env[i]-env[i-1];
        if(rise>std::max(.015*max,1e-5)&&env[i]>1.8*env[i-1]&&(a.transients.empty()||i-last>=refractory)){
            a.transients.push_back(i*seconds);last=i;
        }
    }
    if(a.transients.size()<5)return;
    std::vector<double> intervals;
    for(std::size_t i=1;i<a.transients.size();++i)intervals.push_back(a.transients[i]-a.transients[i-1]);
    std::sort(intervals.begin(),intervals.end());
    const auto median=intervals[intervals.size()/2];
    if(median<.3||median>1.)return;
    const auto consistent=std::count_if(intervals.begin(),intervals.end(),[&](double v){return std::abs(v-median)<=std::max(.025,.08*median);});
    a.tempoConfidence=double(consistent)/intervals.size();
    if(a.tempoConfidence>=.8)a.tempoBpm=60./median;
}
}
AudioUnderstanding understandWav(std::span<const std::uint8_t> bytes,const std::atomic_bool* c){
    const auto w=parse(bytes,c);AudioUnderstanding a;a.sampleRate=w.rate;a.channels=w.channels;a.bits=w.bits;a.frames=w.frames;
    double energy=0,dc=0,ll=0,rr=0,lr=0,side=0,block=0;
    const unsigned hop=std::max(1u,w.rate/100);std::vector<double> env;env.reserve(w.frames/hop+1);
    for(std::size_t i=0;i<w.frames;++i){
        if((i&4095u)==0)check(c);
        const double l=w.sample(i,0),r=w.channels==2?w.sample(i,1):l;
        for(unsigned ch=0;ch<w.channels;++ch){const auto v=ch?r:l;const auto abs=std::abs(v);a.peak=std::max(a.peak,abs);dc+=v;energy+=v*v;block+=v*v;if(abs>=1.-1./32768)++a.clippedSamples;}
        ll+=l*l;rr+=r*r;lr+=l*r;side+=(l-r)*(l-r);
        if((i+1)%hop==0){env.push_back(std::sqrt(block/(hop*w.channels)));block=0;}
    }
    const double count=double(w.frames)*w.channels;
    a.rms=std::sqrt(energy/count);a.dc=dc/count;
    if(a.rms>0)a.crestDb=20*std::log10(a.peak/a.rms);
    if(ll>0&&rr>0)a.stereoCorrelation=std::clamp(lr/std::sqrt(ll*rr),-1.,1.);
    if(ll+rr>0)a.sideFraction=std::clamp(side/(2*(ll+rr)),0.,1.);
    spectrum(w,a,c);rhythm(env,hop,w.rate,a);check(c);return a;
}
AudioUnderstanding understandWavFile(const std::filesystem::path& path,const std::atomic_bool* c){
    check(c);std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)reject();
    const auto size=in.tellg();if(size<44||size>static_cast<std::streamoff>(audioUnderstandingMaxBytes))reject();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));in.seekg(0);
    for(std::size_t p=0;p<bytes.size();){check(c);const auto n=std::min<std::size_t>(65536,bytes.size()-p);if(!in.read(reinterpret_cast<char*>(bytes.data()+p),static_cast<std::streamsize>(n)))reject();p+=n;}
    if(in.peek()!=std::char_traits<char>::eof())reject();
    return understandWav(bytes,c);
}
std::string audioUnderstandingSummary(const AudioUnderstanding& a,bool fr){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Analyse audio mesurée":"Measured audio analysis")<<"\n"<<a.sampleRate<<" Hz / "<<a.bits<<" bit / "<<a.channels<<(fr?" canal(aux) / ":" channel(s) / ")<<double(a.frames)/std::max(1u,a.sampleRate)<<" s";
    auto db=[&](double v){if(v>0)s<<20*std::log10(v);else s<<"N/A (silence)";};
    s<<"\nPeak dBFS=";db(a.peak);s<<"; RMS dBFS=";db(a.rms);s<<"; Crest dB="<<a.crestDb<<"; DC="<<a.dc;
    s<<"\n"<<(fr?"Échantillons proches de la saturation":"Near-full-scale samples")<<"="<<a.clippedSamples;
    s<<"\n"<<(fr?"Corrélation":"Correlation")<<"="<<a.stereoCorrelation<<"; Side fraction="<<a.sideFraction;
    s<<"\n"<<(fr?"Énergie spectrale %":"Spectral energy %")<<" (0-120/120-350/350-1000/1000-3500/3500-10000/>10000 Hz):";for(auto b:a.bands)s<<" "<<100*b;
    s<<"\n"<<(fr?"Transitoires candidats":"Onset candidates")<<"="<<a.transients.size()<<"; BPM ";
    if(a.tempoBpm)s<<*a.tempoBpm<<" ("<<(fr?"régularité":"regularity")<<" "<<100*a.tempoConfidence<<"%)";else s<<(fr?"indéterminé":"undetermined");
    s<<"\n"<<(fr?"Tempo heuristique, ambiguïtés de subdivision possibles. Aucun genre, instrument ou tonalité certifié.":"Heuristic tempo, subdivision ambiguity possible. No certified genre, instrument or key.");
    return s.str();
}
std::string audioUnderstandingPrompt(const AudioUnderstanding& a,std::string_view goal,bool fr){
    if(goal.size()>1000||a.sampleRate<8000||a.channels<1||a.channels>2||a.frames==0)reject();
    return std::string(fr?"Réponds en français. ":"Answer in English. ")+"Interpret ONLY these measured file features. Distinguish facts from suggestions; no claims about key, instrument, genre or source identity, no invented tempo. No transcription or reproduction. Goal: "+std::string(goal)+"\n"+audioUnderstandingSummary(a,fr);
}
}
