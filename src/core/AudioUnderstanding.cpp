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
// Bounded high-resolution Welch-style estimate. Channel powers are added
// rather than summing waveforms, so antiphase signals retain their energy.
void detailedSpectrum(const Wave& w,SpectralDetail& d,const std::atomic_bool* c){
    constexpr std::array<double,31> centers{20,25,31.5,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500,16000,20000};
    d.centersHz=centers;
    std::array<double,32> edges{};
    for(unsigned k=1;k<31;++k)edges[k]=std::sqrt(centers[k-1]*centers[k]);
    edges[0]=centers[0]/std::pow(2.,1./6);edges[31]=centers[30]*std::pow(2.,1./6);
    unsigned n=2048;while(n<32768&&double(w.rate)/n>6.)n*=2;
    d.fftSize=n;d.resolutionHz=double(w.rate)/n;
    for(unsigned k=0;k<31;++k)d.covered[k]=edges[k+1]<=w.rate*.5&&
        std::ceil(edges[k]/d.resolutionHz)*d.resolutionHz<edges[k+1];
    const unsigned half=n/2;
    std::vector<std::complex<double>> bins(n);
    std::vector<double> hann(n),frame(half+1),total(half+1),hits(half+1);
    for(unsigned k=0;k<n;++k)hann[k]=.5-.5*std::cos(2*pi*k/(n-1));
    const auto last=w.frames>n?w.frames-n:0;
    const auto windows=std::min<std::size_t>(192,1+last/std::max(1u,n/2));
    for(std::size_t index=0;index<windows;++index){
        const auto start=windows>1?index*last/(windows-1):0;
        std::fill(frame.begin(),frame.end(),0.);
        for(unsigned ch=0;ch<w.channels;++ch){
            check(c);for(unsigned k=0;k<n;++k)bins[k]=start+k<w.frames?w.sample(start+k,ch)*hann[k]:0;
            for(unsigned k=1,j=0;k<n;++k){unsigned bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(k<j)std::swap(bins[k],bins[j]);}
            for(unsigned len=2;len<=n;len*=2){const auto step=std::polar(1.,-2*pi/len);for(unsigned i=0;i<n;i+=len){std::complex<double> x=1;for(unsigned j=0;j<len/2;++j){auto p=bins[i+j],q=bins[i+j+len/2]*x;bins[i+j]=p+q;bins[i+j+len/2]=p-q;x*=step;}}}
            for(unsigned k=1;k<=half;++k)frame[k]+=std::norm(bins[k])*(k==half?1.:2.);
        }
        const auto sum=std::accumulate(frame.begin(),frame.end(),0.);
        // Ignore numerical dust/silent windows for the persistence statistic.
        if(sum<double(n)*n*1e-14)continue;
        ++d.activeWindows;
        const auto max=*std::max_element(frame.begin(),frame.end());
        unsigned lastMarked=0;
        for(unsigned k=1;k<=half;++k){
            total[k]+=frame[k];
            if(k>1&&k<half&&frame[k]>=frame[k-1]&&frame[k]>frame[k+1]&&frame[k]>max*.001){
                // Count a frequency neighborhood at most once per window.
                for(unsigned j=std::max(k-1,lastMarked+1);j<=k+1;++j)hits[j]+=1;
                lastMarked=k+1;
            }
        }
    }
    const auto sum=std::accumulate(total.begin(),total.end(),0.);
    if(sum<=0)return;
    double accumulated=0,logSum=0,flatSum=0;unsigned flatCount=0;
    for(unsigned k=1;k<=half;++k){
        const auto hz=k*d.resolutionHz;const auto fraction=total[k]/sum;
        d.centroidHz+=hz*fraction;accumulated+=fraction;
        if(!d.rolloff85Hz&&accumulated>=.85)d.rolloff85Hz=hz;
        const auto it=std::upper_bound(edges.begin(),edges.end(),hz);
        if(it!=edges.end()&&it!=edges.begin()){
            const auto band=std::size_t(it-edges.begin()-1);
            d.energyFractions[band]+=fraction;
        }else d.outsideFraction+=fraction;
        if(hz>=20&&hz<=20000){flatSum+=fraction;logSum+=std::log(std::max(fraction,1e-30));++flatCount;}
    }
    if(flatCount&&flatSum>0)d.flatness=std::clamp(std::exp(logSum/flatCount)/(flatSum/flatCount),0.,1.);
    // A stable narrowband concentration is evidence of a candidate, not proof
    // of an unwanted resonance. Fundamentals and intentional tones also qualify.
    if(d.activeWindows<3||w.frames<n)return;
    std::vector<SpectralPeak> candidates;
    for(unsigned k=3;k+3<half;++k){
        check(c);
        const auto hz=k*d.resolutionHz;
        if(hz<30||hz>20000||total[k]<total[k-1]||total[k]<=total[k+1])continue;
        const auto persistence=hits[k]/d.activeWindows;
        if(persistence<.6)continue;
        double floor=0;unsigned neighbors=0;
        for(int j=-12;j<=12;++j){
            const auto idx=static_cast<int>(k)+j;
            if(std::abs(j)>=4&&idx>=1&&idx<static_cast<int>(half)){floor+=total[static_cast<std::size_t>(idx)];++neighbors;}
        }
        if(!neighbors)continue;
        floor/=neighbors;
        const auto prominence=10*std::log10(total[k]/std::max(floor,sum*1e-15));
        double fraction=0;for(int j=-2;j<=2;++j)fraction+=total[static_cast<std::size_t>(static_cast<int>(k)+j)]/sum;
        if(prominence<10||fraction<.005)continue;
        const auto l=std::log(std::max(total[k-1],sum*1e-30)),m=std::log(total[k]),r=std::log(std::max(total[k+1],sum*1e-30));
        const auto den=l-2*m+r;
        const auto offset=den<0?std::clamp(.5*(l-r)/den,-.5,.5):0.;
        candidates.push_back({(k+offset)*d.resolutionHz,prominence,persistence,fraction,prominence>=24?-3.:prominence>=16?-2.:-1.});
    }
    std::sort(candidates.begin(),candidates.end(),[](const auto& a,const auto& b){return a.energyFraction>b.energyFraction;});
    for(const auto& peak:candidates){
        if(d.peaks.size()>=6)break;
        if(std::none_of(d.peaks.begin(),d.peaks.end(),[&](const auto& p){return std::abs(p.hz-peak.hz)<4*d.resolutionHz;}))d.peaks.push_back(peak);
    }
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
    spectrum(w,a,c);detailedSpectrum(w,a.spectral,c);rhythm(env,hop,w.rate,a);check(c);return a;
}
AudioUnderstanding understandWavFile(const std::filesystem::path& path,const std::atomic_bool* c){
    check(c);std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)reject();
    const auto size=in.tellg();if(size<44||size>static_cast<std::streamoff>(audioUnderstandingMaxBytes))reject();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));in.seekg(0);
    for(std::size_t p=0;p<bytes.size();){check(c);const auto n=std::min<std::size_t>(65536,bytes.size()-p);if(!in.read(reinterpret_cast<char*>(bytes.data()+p),static_cast<std::streamsize>(n)))reject();p+=n;}
    if(in.peek()!=std::char_traits<char>::eof())reject();
    return understandWav(bytes,c);
}
std::string spectralUnderstandingSummary(const SpectralDetail& d,bool fr){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Spectre avancé":"Advanced spectrum")<<" (FFT "<<d.fftSize<<", "<<d.resolutionHz<<" Hz; "<<d.activeWindows<<(fr?" fenêtres actives":" active windows")<<")";
    if(!d.activeWindows){s<<"\n"<<(fr?"Aucune énergie spectrale exploitable.":"No usable spectral energy.");return s.str();}
    s<<"\nCentroid Hz="<<d.centroidHz<<"; Rolloff 85% Hz="<<d.rolloff85Hz<<"; Flatness="<<d.flatness<<"; Outside bands %="<<100*d.outsideFraction;
    s<<"\n"<<(fr?"31 bandes (Hz : % énergie, * couverture partielle/nulle)":"31 bands (Hz : % energy, * partial/no coverage)")<<":";
    for(unsigned k=0;k<31;++k){if(k%8==0)s<<"\n";s<<d.centersHz[k]<<":"<<100*d.energyFractions[k]<<(d.covered[k]?"":"*")<<" ";}
    s<<"\n"<<(fr?"Pics étroits persistants (candidats, pas défauts confirmés)":"Persistent narrow peaks (candidates, not confirmed defects)")<<":";
    if(d.peaks.empty())s<<" "<<(fr?"aucun détecté":"none detected");
    for(const auto& p:d.peaks)s<<"\n"<<p.hz<<" Hz, +"<<p.prominenceDb<<" dB local, "<<100*p.persistence<<"%, "<<100*p.energyFraction<<"% "
        <<(fr?"énergie; essai EQ seulement ":"energy; audition EQ only ")<<p.auditionCutDb<<" dB";
    s<<"\n"<<(fr?"Les notes et timbres voulus peuvent produire ces pics. Comparer à l’écoute avec/sans EQ; aucune correction automatique.":"Intentional notes and timbres can cause peaks. Compare by ear with/without EQ; no automatic correction.");
    return s.str();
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
    s<<"\n\n"<<spectralUnderstandingSummary(a.spectral,fr);
    return s.str();
}
std::string audioUnderstandingPrompt(const AudioUnderstanding& a,std::string_view goal,bool fr){
    if(goal.size()>1000||a.sampleRate<8000||a.channels<1||a.channels>2||a.frames==0)reject();
    return std::string(fr?"Réponds en français. ":"Answer in English. ")+"Interpret ONLY these measured file features. Distinguish facts from suggestions; no claims about key, instrument, genre or source identity, no invented tempo. Do not equate spectral peaks with defects; EQ values are optional audition suggestions only, never automatic corrections. No transcription or reproduction. Goal: "+std::string(goal)+"\n"+audioUnderstandingSummary(a,fr);
}
}
