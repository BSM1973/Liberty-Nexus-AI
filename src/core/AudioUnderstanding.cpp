#include "nexus/AudioUnderstanding.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <bit>
#include <cmath>
#include <complex>
#include <deque>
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
// Aggregate-only pitch evidence. The spectral analysis uses channel power
// rather than mixing samples, preserving antiphase signals.
struct PitchPeak {double hz,energy;};
struct TimbreFrameEvidence {double narrowFraction=0;bool richHarmonic=false;};
TimbreFrameEvidence collectTonalFrame(const std::vector<double>& frame,double resolution,double sum,
                       TonalDetail& tonal,std::vector<double>& fundamentals){
    const auto half=frame.size()-1;
    std::vector<PitchPeak> peaks;
    for(std::size_t k=3;k+3<half;++k){
        if(k*resolution<45||k*resolution>5000||frame[k]<frame[k-1]||frame[k]<=frame[k+1]||frame[k]<sum*.008)continue;
        const double l=std::log(std::max(frame[k-1],sum*1e-30)),m=std::log(frame[k]),r=std::log(std::max(frame[k+1],sum*1e-30));
        const double den=l-2*m+r;
        const auto offset=den<0?std::clamp(.5*(l-r)/den,-.5,.5):0.;
        double energy=0;for(std::size_t j=k-2;j<=k+2;++j)energy+=frame[j];
        // Reject broad spectral bumps rather than treating noise as notes.
        if(energy<sum*.012||frame[k-3]+frame[k+3]>frame[k]*.25)continue;
        peaks.push_back({(k+offset)*resolution,energy});
        k+=3;
    }
    std::sort(peaks.begin(),peaks.end(),[](auto a,auto b){return a.energy>b.energy;});
    if(peaks.size()>12)peaks.resize(12);
    double narrow=0;for(auto p:peaks)narrow+=p.energy;
    TimbreFrameEvidence evidence{std::clamp(narrow/sum,0.,1.),false};
    if(narrow<sum*.55)return evidence;
    std::array<double,12> chroma{};
    double mapped=0;
    for(auto p:peaks){
        const auto note=69+12*std::log2(p.hz/440.);
        const auto rounded=std::lround(note);
        if(std::abs(note-rounded)>.35)continue;
        const auto pc=static_cast<unsigned>((rounded%12+12)%12);
        chroma[pc]+=p.energy;mapped+=p.energy;
    }
    if(mapped>=sum*.5){
        ++tonal.tonalWindows;
        for(unsigned k=0;k<12;++k)tonal.pitchClassEnergy[k]+=chroma[k]/mapped;
    }
    // A fundamental must itself be observed, and its integer-harmonic family
    // must explain at least 80% of the narrowband energy. No missing-F0 guess.
    std::sort(peaks.begin(),peaks.end(),[](auto a,auto b){return a.hz<b.hz;});
    for(auto p:peaks){
        if(p.hz<50||p.hz>1800||p.energy<sum*.06)continue;
        double harmonic=0;unsigned partials=0;
        for(auto q:peaks){
            const auto multiple=std::lround(q.hz/p.hz);
            if(multiple>=1&&multiple<=12&&std::abs(q.hz-multiple*p.hz)<=std::max(resolution*1.25,q.hz*.012)){
                harmonic+=q.energy;if(q.energy>=sum*.03)++partials;
            }
        }
        if(harmonic>=narrow*.80&&harmonic>=sum*.70){
            fundamentals.push_back(p.hz);++tonal.fundamentalWindows;evidence.richHarmonic=partials>=2;break;
        }
    }
    return evidence;
}
void finishTonal(TonalDetail& t,std::vector<double>& fundamentals){
    if(t.tonalWindows)for(auto& x:t.pitchClassEnergy)x/=t.tonalWindows;
    if(fundamentals.size()>=3&&fundamentals.size()>=.5*t.sampledWindows){
        std::sort(fundamentals.begin(),fundamentals.end());
        const auto mid=fundamentals[fundamentals.size()/2];
        const auto stable=std::count_if(fundamentals.begin(),fundamentals.end(),[&](double f){return std::abs(1200*std::log2(f/mid))<=35;});
        if(stable>=.8*fundamentals.size()){
            t.stableFundamentalHz=mid;
            const auto note=69+12*std::log2(mid/440.);
            t.stableFundamentalCents=100*(note-std::round(note));
        }
    }
    // Original heuristic major/minor profiles, not a trained classifier.
    // Require broad pitch-class evidence; an isolated note/chord cannot
    // establish a key. The score and margin are similarities, not probability.
    if(t.stableFundamentalHz||t.tonalWindows<4||t.tonalWindows<.5*t.sampledWindows||
       std::count_if(t.pitchClassEnergy.begin(),t.pitchClassEnergy.end(),[](double x){return x>=.035;})<5)return;
    constexpr std::array<double,12> major{1,-.7,.35,-.7,.75,.35,-.7,.85,-.7,.35,-.7,.35};
    constexpr std::array<double,12> minor{1,-.7,.35,.75,-.7,.35,-.7,.85,.35,-.7,.35,-.7};
    std::vector<AudioTonalCandidate> candidates;
    for(unsigned root=0;root<12;++root)for(bool isMinor:{false,true}){
        const auto& pattern=isMinor?minor:major;
        double score=0;for(unsigned k=0;k<12;++k)score+=pattern[k]*t.pitchClassEnergy[(root+k)%12];
        candidates.push_back({root,isMinor,score,0});
    }
    std::sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.score>b.score;});
    auto best=candidates[0];best.margin=best.score-candidates[1].score;
    if(best.score>=.55&&best.margin>=.065)t.keyCandidate=best;
}
// 24 triangular Mel filters on the existing FFT. Normalized powers make
// the cepstral shape level-independent. No external classifier or model.
constexpr unsigned melBands=24;
struct MelWeight{unsigned index=0;double weight=0;};
using MelPowers=std::array<double,melBands>;
struct StructureSnapshot {double time=0;std::array<double,melBands+1> power{};};
using MelWeights=std::vector<std::array<MelWeight,2>>;
MelWeights makeMelWeights(unsigned half,double resolution,double upper){
    std::array<double,melBands+2> edge{};
    const auto mel=[](double hz){return std::log1p(hz/700.);};
    for(unsigned i=0;i<edge.size();++i)
        edge[i]=700*std::expm1(mel(40.)+(mel(upper)-mel(40.))*i/(edge.size()-1));
    MelWeights weights(half+1);
    for(unsigned k=1;k<=half;++k){
        const double hz=k*resolution;
        auto it=std::upper_bound(edge.begin(),edge.end(),hz);
        if(it==edge.begin()||it==edge.end())continue;
        const auto j=static_cast<unsigned>(it-edge.begin()-1);
        const auto t=std::clamp((hz-edge[j])/(edge[j+1]-edge[j]),0.,1.);
        if(j>=1)weights[k][0]={j-1,1-t};
        if(j<melBands)weights[k][1]={j,t};
    }
    return weights;
}
void collectTimbreFrame(const std::vector<double>& frame,double resolution,double sum,
                        const TimbreFrameEvidence& evidence,const MelWeights& filters,
                        double startSeconds,std::optional<MelPowers>& previous,double& previousTime,
                        AudioTimbreDetail& t,StructureSnapshot& snapshot){
    ++t.sampledWindows;t.narrowEnergyFraction+=evidence.narrowFraction;
    if(evidence.richHarmonic)t.richHarmonicFraction+=1;
    double centroid=0,second=0;
    MelPowers mel{};
    for(std::size_t k=1;k<frame.size();++k){
        const double f=k*resolution,p=frame[k]/sum;
        centroid+=f*p;second+=f*f*p;
        for(auto w:filters[k])mel[w.index]+=w.weight*p;
    }
    t.meanCentroidHz+=centroid;
    t.meanBandwidthHz+=std::sqrt(std::max(0.,second-centroid*centroid));
    const auto melSum=std::accumulate(mel.begin(),mel.end(),0.);
    for(unsigned k=0;k<melBands;++k)snapshot.power[k]=mel[k];
    snapshot.power.back()=std::max(0.,1.-melSum);
    const auto shapeSum=std::accumulate(snapshot.power.begin(),snapshot.power.end(),0.);
    if(shapeSum>0)for(auto& x:snapshot.power)x/=shapeSum;
    if(melSum<.05){previous.reset();return;}
    ++t.melWindows;
    for(auto& x:mel)x/=melSum;
    for(unsigned m=1;m<=t.meanMfcc.size();++m){
        double coefficient=0;
        for(unsigned j=0;j<melBands;++j)coefficient+=std::log(std::max(1e-8,mel[j]))*std::cos(pi*m*(j+.5)/melBands);
        t.meanMfcc[m-1]+=coefficient*std::sqrt(2./melBands);
    }
    // Only compare nearby eligible frames, not sparse snapshots minutes apart.
    if(previous&&startSeconds-previousTime<=.25){
        double change=0;for(unsigned j=0;j<melBands;++j)change+=std::abs(mel[j]-(*previous)[j]);
        t.meanMelChange=t.meanMelChange.value_or(0.)+.5*change;++t.fluxPairs;
    }
    previous=mel;previousTime=startSeconds;
}
void finishTimbre(AudioTimbreDetail& t){
    if(t.sampledWindows){
        t.meanCentroidHz/=t.sampledWindows;t.meanBandwidthHz/=t.sampledWindows;
        t.narrowEnergyFraction/=t.sampledWindows;t.richHarmonicFraction/=t.sampledWindows;
    }
    if(t.melWindows)for(auto& x:t.meanMfcc)x/=t.melWindows;
    if(t.fluxPairs&&t.meanMelChange)*t.meanMelChange/=t.fluxPairs;
}
void instrumentFamilyHypothesis(AudioUnderstanding& a){
    auto& t=a.timbre;const auto& d=a.dynamics;
    if(t.sampledWindows<3||t.melWindows<.65*t.sampledWindows||a.sampleRate<16000)return;
    const auto attack=d.attackMs.value_or(1e9),hold=d.sustainMs.value_or(1e9),release=d.releaseMs.value_or(1e9);
    // Conservative acoustic-family hints. Timbre alone cannot identify
    // individual instruments, distinguish samples/synthesis or unmix sources.
    if(t.narrowEnergyFraction<=.25&&a.spectral.flatness>=.22&&
       d.completeEvents>=2&&attack<=35&&hold<=100&&release<=120)
        t.family=AudioInstrumentFamily::unpitchedPercussionLike;
    else if(t.richHarmonicFraction>=.55&&d.completeEvents>=2&&attack<=45&&hold<=180&&release>=10&&release<=300)
        t.family=AudioInstrumentFamily::pluckedOrStruckLike;
    else if(t.richHarmonicFraction>=.65&&d.activeFraction>=.7&&
            (!d.completeEvents||hold>=180)&&
            (a.rhythmic.eventsPerSecond<=2||(a.tonal.stableFundamentalHz&&t.meanMelChange&&*t.meanMelChange<=.05)))
        t.family=AudioInstrumentFamily::sustainedHarmonicLike;
}
// Bounded high-resolution Welch-style estimate. Channel powers are added
// rather than summing waveforms, so antiphase signals retain their energy.
void detailedSpectrum(const Wave& w,SpectralDetail& d,TonalDetail& tonal,AudioTimbreDetail& timbre,std::vector<StructureSnapshot>& snapshots,const std::atomic_bool* c){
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
    std::vector<double> fundamentals;
    timbre.melUpperHz=std::min(8000.,w.rate*.5);
    const auto melFilters=makeMelWeights(half,d.resolutionHz,timbre.melUpperHz);
    std::optional<MelPowers> previousMel;double previousTime=0;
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
        if(sum<double(n)*n*1e-14){previousMel.reset();continue;}
        ++d.activeWindows;
        if(w.frames>=n&&sum>=double(n)*n*1e-7){
            ++tonal.sampledWindows;
            const auto pitchEvidence=collectTonalFrame(frame,d.resolutionHz,sum,tonal,fundamentals);
            StructureSnapshot snapshot;snapshot.time=(double(start)+n*.5)/w.rate;
            collectTimbreFrame(frame,d.resolutionHz,sum,pitchEvidence,melFilters,double(start)/w.rate,previousMel,previousTime,timbre,snapshot);
            snapshots.push_back(snapshot);
        }else previousMel.reset();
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
    finishTonal(tonal,fundamentals);finishTimbre(timbre);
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
double quantile(const std::vector<double>& sorted,double p){
    const auto at=p*(sorted.size()-1);
    const auto lo=static_cast<std::size_t>(at),hi=std::min(lo+1,sorted.size()-1);
    return sorted[lo]+(sorted[hi]-sorted[lo])*(at-lo);
}
// Five millisecond RMS envelope. Statistics describe observed activity, not
// instrument-specific ADSR parameters or EBU loudness range.
void detailedDynamics(const std::vector<double>& env,unsigned hop,unsigned rate,DynamicDetail& d,const std::atomic_bool* c){
    check(c);d.windowMs=1000.*hop/rate;d.windows=static_cast<unsigned>(env.size());
    if(env.empty())return;
    const auto maximum=*std::max_element(env.begin(),env.end());
    const auto floor=std::max(std::pow(10.,-70./20),maximum*.01);
    if(maximum<floor)return;
    std::vector<double> levels;levels.reserve(env.size());
    for(std::size_t k=0;k<env.size();++k){if((k&1023u)==0)check(c);if(env[k]>=floor)levels.push_back(20*std::log10(env[k]));}
    if(levels.empty())return;
    d.activeWindows=static_cast<unsigned>(levels.size());d.activeFraction=double(levels.size())/env.size();
    std::sort(levels.begin(),levels.end());
    d.p10Dbfs=quantile(levels,.1);d.p50Dbfs=quantile(levels,.5);d.p95Dbfs=quantile(levels,.95);
    d.rangeDb=d.p95Dbfs-d.p10Dbfs;
    const auto lookback=std::max<std::size_t>(1,std::size_t(std::ceil(20/d.windowMs)));
    const auto refractory=std::max<std::size_t>(1,std::size_t(std::ceil(80/d.windowMs)));
    std::size_t last=0;
    for(std::size_t i=1;i<env.size();++i){
        if((i&1023u)==0)check(c);
        const auto begin=i>lookback?i-lookback:0;
        const auto local=*std::min_element(env.begin()+begin,env.begin()+i);
        if(env[i]>=std::max({2*local,maximum*.05,floor})&&env[i]>1.3*env[i-1]&&
           (!d.onsetCandidates||i-last>=refractory)){++d.onsetCandidates;last=i;}
    }
    // Only measure a complete isolated envelope with observed quiet on both
    // sides. Never invent release for truncated or continuously sustained audio.
    std::vector<double> attacks,sustains,releases;
    const auto quiet=std::max<std::size_t>(2,std::size_t(std::ceil(10/d.windowMs)));
    for(std::size_t i=0;i<env.size();){
        check(c);
        if(env[i]<floor){++i;continue;}
        const auto first=i;while(i<env.size()&&env[i]>=floor){if((i&1023u)==0)check(c);++i;}
        const auto end=i;
        if(first<quiet||end+quiet>env.size()||end-first<4||
           !std::all_of(env.begin()+first-quiet,env.begin()+first,[&](double v){return v<floor;})||
           !std::all_of(env.begin()+end,env.begin()+end+quiet,[&](double v){return v<floor;}))continue;
        const auto peak=*std::max_element(env.begin()+first,env.begin()+end);
        if(peak<maximum*.05||peak*.1<floor)continue;
        auto a10=first;while(a10<end&&env[a10]<peak*.1)++a10;
        auto a90=a10;while(a90<end&&env[a90]<peak*.9)++a90;
        auto r10=end-1;while(r10>first&&env[r10]<peak*.1)--r10;
        auto r90=r10;while(r90>first&&env[r90]<peak*.9)--r90;
        if(a90>=end||r90<a90)continue;
        const auto sustain=std::count_if(env.begin()+first,env.begin()+end,[&](double v){return v>=peak*.7;});
        attacks.push_back((a90-a10)*d.windowMs);
        sustains.push_back(sustain*d.windowMs);
        releases.push_back((r10-r90)*d.windowMs);
    }
    d.completeEvents=static_cast<unsigned>(attacks.size());
    if(d.completeEvents){
        std::sort(attacks.begin(),attacks.end());std::sort(sustains.begin(),sustains.end());std::sort(releases.begin(),releases.end());
        d.attackMs=quantile(attacks,.5);d.sustainMs=quantile(sustains,.5);d.releaseMs=quantile(releases,.5);
    }
    // Only offer a gentle audition if a substantial upper-tail level spread
    // was actually observed. No processor is applied, no loudness target implied.
    if(d.activeWindows>=20&&d.p95Dbfs-d.p50Dbfs>=6){
        d.compression=CompressionAudition{std::clamp(d.p95Dbfs-3.,-60.,-3.),
            d.p95Dbfs-d.p50Dbfs>=12?2.:1.5,
            std::clamp(d.attackMs.value_or(15.)+10.,10.,35.),
            std::clamp(d.releaseMs.value_or(100.),60.,200.)};
    }
    check(c);
}
// Observed amplitude onsets; the pulse grid is a candidate, not a beat or meter
// transcription. Search is bounded by the fixed period range and file limit.
void advancedRhythm(const std::vector<double>& env,unsigned hop,unsigned rate,double duration,
                    RhythmicDetail& out,const std::atomic_bool* c){
    check(c);
    const double dt=double(hop)/rate;
    out.resolutionMs=1000*dt;
    if(env.size()<3)return;
    const auto peak=*std::max_element(env.begin(),env.end());
    if(peak<std::pow(10.,-70./20))return;
    const auto lookback=std::max<std::size_t>(1,std::size_t(std::ceil(.020/dt)));
    const auto refractory=std::max<std::size_t>(1,std::size_t(std::ceil(.060/dt)));
    std::size_t last=0;
    for(std::size_t i=1;i<env.size();++i){
        if((i&1023u)==0)check(c);
        const auto lo=i>lookback?i-lookback:0;
        const double base=*std::min_element(env.begin()+lo,env.begin()+i);
        if(env[i]>=std::max({2*base,.035*peak,std::pow(10.,-70./20)})&&
           env[i]>1.35*env[i-1]&&(out.onsetSeconds.empty()||i-last>=refractory)){
            out.onsetSeconds.push_back(i*dt);last=i;
        }
    }
    const auto& onsets=out.onsetSeconds;
    out.eventsPerSecond=onsets.size()/duration;
    if(onsets.size()<2)return;
    std::vector<double> gaps;
    for(std::size_t i=1;i<onsets.size();++i)gaps.push_back(onsets[i]-onsets[i-1]);
    auto median=[](std::vector<double> v){std::sort(v.begin(),v.end());return quantile(v,.5);};
    const double mid=median(gaps);
    out.medianIntervalMs=1000*mid;
    std::vector<double> dev;for(double g:gaps)dev.push_back(std::abs(g-mid));
    out.intervalMadMs=1000*median(dev);
    if(onsets.size()<6||onsets.back()-onsets.front()<2.)return;
    // Alternating long/short gaps only when both phases and pair durations
    // are supported repeatedly. This is not a claim of musical swing.
    for(std::size_t phase=0;phase<2;++phase){
        std::vector<double> pairs,ratios;
        bool firstLong=false,consistent=true;
        for(std::size_t i=phase;i+1<gaps.size();i+=2){
            const auto x=gaps[i],y=gaps[i+1];
            if(pairs.empty())firstLong=x>y;
            if((x>y)!=firstLong)consistent=false;
            pairs.push_back(x+y);ratios.push_back(std::max(x,y)/std::min(x,y));
        }
        if(!consistent||pairs.size()<4)continue;
        const auto period=median(pairs),ratio=median(ratios);
        if(ratio<1.3||ratio>3||period<.25||period>1.5)continue;
        unsigned good=0;
        for(std::size_t i=0;i<pairs.size();++i)
            if(std::abs(pairs[i]-period)<=.07*period&&std::abs(ratios[i]-ratio)<=.15*ratio)++good;
        if(good>=.85*pairs.size()){out.alternatingRatio=ratio;break;}
    }
    struct Scored{PulseCandidate value;double score;};
    std::vector<Scored> options;
    const auto span=onsets.back()-onsets.front();
    // Candidate periods 250-1500 ms (40-240 BPM), refined against observed gaps
    // and span. Require alignment and occupied slots to reject sparse harmonics.
    for(unsigned bin=50;bin<=300;++bin){
        check(c);
        double period=bin*.005,weighted=0;unsigned steps=0,matched=0;
        for(double g:gaps){
            const auto n=std::lround(g/period);
            if(n>=1&&n<=4&&std::abs(g-n*period)<=std::max(.025,.055*period)){
                weighted+=g;steps+=static_cast<unsigned>(n);++matched;
            }
        }
        if(matched<.7*gaps.size()||!steps)continue;
        period=weighted/steps;
        const auto nspan=std::lround(span/period);
        if(nspan<4)continue;
        const auto refined=span/nspan;
        if(std::abs(refined-period)<=.02*period)period=refined;
        if(period<.24999||period>1.50001)continue;
        period=std::clamp(period,.25,1.5);
        double x=0,y=0;
        for(double t:onsets){const double angle=2*pi*std::fmod(t,period)/period;x+=std::cos(angle);y+=std::sin(angle);}
        if(std::hypot(x,y)<.7*onsets.size())continue;
        const double phase=std::fmod(std::atan2(y,x)*period/(2*pi)+period,period);
        std::vector<double> errors;
        long firstSlot=0,lastSlot=0;unsigned occupied=0;
        const double tol=std::max(.015,.055*period);
        for(double t:onsets){
            const auto slot=std::lround((t-phase)/period);
            const auto err=std::abs(t-phase-slot*period);
            if(err>tol)continue;
            if(errors.empty())firstSlot=slot;
            if(errors.empty()||slot!=lastSlot)++occupied;
            lastSlot=slot;errors.push_back(err);
        }
        const double alignment=double(errors.size())/onsets.size();
        if(alignment<.8||occupied<5)continue;
        const double occupancy=double(occupied)/(lastSlot-firstSlot+1);
        if(occupancy<.55)continue;
        const auto error=1000*median(errors);
        options.push_back({{60/period,phase,alignment,occupancy,error},alignment*occupancy*(1-.5*error/(1000*tol))});
    }
    std::sort(options.begin(),options.end(),[](auto a,auto b){return a.score>b.score;});
    for(const auto& option:options){
        if(out.pulses.size()==3)break;
        if(std::none_of(out.pulses.begin(),out.pulses.end(),[&](const auto& p){return std::abs(p.bpm-option.value.bpm)<.04*p.bpm;}))
            out.pulses.push_back(option.value);
    }
    check(c);
}
// Coarse acoustic structure: compare neighboring block aggregates and group
// acoustically similar sections without inventing verse/chorus or transcription.
struct StructureBlock {
    double energy=0,active=0;
    unsigned envelopeWindows=0,spectralWindows=0;
    std::uint64_t frames=0;
    std::array<double,melBands+1> shape{};
};
struct StructureFeature {
    double rms=0,activity=0;
    unsigned spectralWindows=0;
    std::array<double,melBands+1> shape{};
};
StructureFeature aggregateStructure(const std::vector<StructureBlock>& blocks,unsigned first,unsigned end,unsigned channels){
    StructureFeature f;double energy=0,active=0;std::uint64_t frames=0;unsigned env=0;
    for(unsigned k=first;k<end;++k){
        const auto& b=blocks[k];energy+=b.energy;frames+=b.frames;active+=b.active;env+=b.envelopeWindows;
        f.spectralWindows+=b.spectralWindows;
        for(unsigned j=0;j<f.shape.size();++j)f.shape[j]+=b.shape[j];
    }
    f.rms=frames?std::sqrt(energy/(double(frames)*channels)):0;
    f.activity=env?active/env:(f.rms>=std::pow(10.,-70./20)?1.:0.);
    if(f.spectralWindows)for(auto& x:f.shape)x/=f.spectralWindows;
    return f;
}
double spectralDistance(const StructureFeature& a,const StructureFeature& b){
    double distance=0;for(unsigned k=0;k<a.shape.size();++k)distance+=std::abs(a.shape[k]-b.shape[k]);
    return std::clamp(.5*distance,0.,1.);
}
double levelDistance(const StructureFeature& a,const StructureFeature& b){
    return std::abs(20*std::log10(std::max(a.rms,1e-5)/std::max(b.rms,1e-5)));
}
double structureChange(const StructureFeature& a,const StructureFeature& b){
    if((a.activity<.05&&b.activity>.65)||(b.activity<.05&&a.activity>.65))return 1.;
    const double level=std::min(1.,levelDistance(a,b)/18.);
    const double activity=std::abs(a.activity-b.activity);
    const double spectrum=a.spectralWindows&&b.spectralWindows?spectralDistance(a,b):0.;
    return std::clamp(.60*spectrum+.32*level+.08*activity,0.,1.);
}
void analyzeStructure(std::vector<StructureBlock>& blocks,const std::vector<StructureSnapshot>& snapshots,
                      const std::vector<double>& env,unsigned hop,unsigned rate,unsigned channels,
                      std::uint64_t frames,AudioStructureDetail& out,const std::atomic_bool* c){
    check(c);
    const auto count=static_cast<unsigned>(blocks.size());
    const double duration=double(frames)/rate;
    out.blockCount=count;out.resolutionSeconds=duration/count;out.spectralWindows=static_cast<unsigned>(snapshots.size());
    const auto peak=env.empty()?0.:*std::max_element(env.begin(),env.end());
    const double floor=std::max(std::pow(10.,-70./20),peak*.01);
    auto blockAt=[&](double t){return std::min(count-1,static_cast<unsigned>(std::max(0.,t)*count/duration));};
    for(std::size_t k=0;k<env.size();++k){
        if((k&1023u)==0)check(c);
        auto& b=blocks[blockAt((k+.5)*hop/rate)];++b.envelopeWindows;if(env[k]>=floor)++b.active;
    }
    for(const auto& snap:snapshots){
        auto& b=blocks[blockAt(snap.time)];++b.spectralWindows;
        for(unsigned k=0;k<b.shape.size();++k)b.shape[k]+=snap.power[k];
    }
    // Compare one block on each side and two-block aggregates. The former
    // locates the boundary; the latter rejects isolated short excursions.
    struct Boundary{unsigned index;double score;};
    std::vector<Boundary> candidates;
    for(unsigned k=2;k+2<=count;++k){
        check(c);
        const auto l=aggregateStructure(blocks,k-1,k,channels),r=aggregateStructure(blocks,k,k+1,channels);
        const auto wideL=aggregateStructure(blocks,k-2,k,channels),wideR=aggregateStructure(blocks,k,k+2,channels);
        const auto score=structureChange(l,r),wide=structureChange(wideL,wideR);
        if(score>=.28&&wide>=.25)candidates.push_back({k,.6*score+.4*wide});
    }
    std::sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.score==b.score?a.index<b.index:a.score>b.score;});
    std::vector<Boundary> chosen{{0,0},{count,0}};
    for(auto b:candidates){
        if(chosen.size()>=33)break;
        if(std::none_of(chosen.begin(),chosen.end(),[&](auto x){return std::abs(int(x.index)-int(b.index))<2;}))chosen.push_back(b);
    }
    std::sort(chosen.begin(),chosen.end(),[](auto a,auto b){return a.index<b.index;});
    std::vector<StructureFeature> representatives;
    for(unsigned k=0;k+1<chosen.size();++k){
        check(c);const auto first=chosen[k].index,end=chosen[k+1].index;
        const auto f=aggregateStructure(blocks,first,end,channels);
        const bool quiet=f.activity<.05;
        unsigned group=0;double best=1e9;
        for(unsigned j=0;j<representatives.size();++j){
            const auto& ref=representatives[j];
            if(quiet&&ref.activity<.05){group=j+1;break;}
            if(quiet||ref.activity<.05||!f.spectralWindows||!ref.spectralWindows)continue;
            const auto spec=spectralDistance(f,ref),level=levelDistance(f,ref),activity=std::abs(f.activity-ref.activity);
            const auto distance=spec+level/40+activity*.5;
            if(spec<=.15&&level<=5&&activity<=.15&&distance<best){best=distance;group=j+1;}
        }
        if(!group){representatives.push_back(f);group=static_cast<unsigned>(representatives.size());}
        out.segments.push_back({frames*first/count,frames*end/count,f.rms,f.activity,chosen[k].score,group,f.spectralWindows,quiet});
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
    const unsigned dynamicHop=std::max(1u,w.rate/200);std::vector<double> dynamicEnv;dynamicEnv.reserve(w.frames/dynamicHop);
    double dynamicEnergy=0;
    const auto structureCount=std::clamp<unsigned>(static_cast<unsigned>(std::ceil(double(w.frames)/w.rate/.75)),1,160);
    std::vector<StructureBlock> structureBlocks(structureCount);
    for(unsigned k=0;k<structureCount;++k)structureBlocks[k].frames=std::uint64_t(w.frames)*(k+1)/structureCount-std::uint64_t(w.frames)*k/structureCount;
    unsigned structureIndex=0;
    std::uint64_t nextBoundary=std::uint64_t(w.frames)/structureCount;
    for(std::size_t i=0;i<w.frames;++i){
        if(i>=nextBoundary&&structureIndex+1<structureCount){++structureIndex;nextBoundary=std::uint64_t(w.frames)*(structureIndex+1)/structureCount; }
        if((i&4095u)==0)check(c);
        const double l=w.sample(i,0),r=w.channels==2?w.sample(i,1):l;
        for(unsigned ch=0;ch<w.channels;++ch){const auto v=ch?r:l;const auto abs=std::abs(v);a.peak=std::max(a.peak,abs);dc+=v;energy+=v*v;block+=v*v;dynamicEnergy+=v*v;structureBlocks[structureIndex].energy+=v*v;if(abs>=1.-1./32768)++a.clippedSamples;}
        ll+=l*l;rr+=r*r;lr+=l*r;side+=(l-r)*(l-r);
        if((i+1)%hop==0){env.push_back(std::sqrt(block/(hop*w.channels)));block=0;}
        if((i+1)%dynamicHop==0){dynamicEnv.push_back(std::sqrt(dynamicEnergy/(dynamicHop*w.channels)));dynamicEnergy=0;}
    }
    const double count=double(w.frames)*w.channels;
    a.rms=std::sqrt(energy/count);a.dc=dc/count;
    if(a.rms>0)a.crestDb=20*std::log10(a.peak/a.rms);
    if(ll>0&&rr>0)a.stereoCorrelation=std::clamp(lr/std::sqrt(ll*rr),-1.,1.);
    if(ll+rr>0)a.sideFraction=std::clamp(side/(2*(ll+rr)),0.,1.);
    std::vector<StructureSnapshot> snapshots;
    spectrum(w,a,c);detailedSpectrum(w,a.spectral,a.tonal,a.timbre,snapshots,c);rhythm(env,hop,w.rate,a);detailedDynamics(dynamicEnv,dynamicHop,w.rate,a.dynamics,c);advancedRhythm(dynamicEnv,dynamicHop,w.rate,double(w.frames)/w.rate,a.rhythmic,c);instrumentFamilyHypothesis(a);analyzeStructure(structureBlocks,snapshots,dynamicEnv,dynamicHop,w.rate,w.channels,w.frames,a.structure,c);check(c);validateAudioUnderstanding(a);return a;
}
void validateAudioUnderstanding(const AudioUnderstanding& a){
    auto require=[](bool ok){if(!ok)throw std::invalid_argument("Invalid audio understanding evidence");};
    auto finite=[](double x){return std::isfinite(x);};
    auto unit=[&](double x){return finite(x)&&x>=0&&x<=1+1e-9;};
    auto nonnegative=[&](double x){return finite(x)&&x>=0;};
    auto normalized=[&](const auto& values,double outside,bool active){
        double total=outside;require(unit(outside));
        for(auto x:values){require(unit(x));total+=x;}
        require(std::abs(total-(active?1.:0.))<1e-8);
    };
    require(a.sampleRate>=8000&&a.sampleRate<=192000&&a.channels>=1&&a.channels<=2&&
        (a.bits==16||a.bits==24||a.bits==32)&&a.frames>0&&a.frames<=std::uint64_t(a.sampleRate)*audioUnderstandingMaxSeconds);
    require(nonnegative(a.peak)&&a.peak<=16&&nonnegative(a.rms)&&a.rms<=a.peak+1e-9&&
        finite(a.crestDb)&&finite(a.dc)&&std::abs(a.dc)<=a.peak+1e-9&&finite(a.stereoCorrelation)&&
        std::abs(a.stereoCorrelation)<=1+1e-9&&unit(a.sideFraction)&&a.clippedSamples<=a.frames*a.channels);
    const auto legacySum=std::accumulate(a.bands.begin(),a.bands.end(),0.);
    normalized(a.bands,0,legacySum>0);
    const auto& s=a.spectral;
    require(s.fftSize>=2048&&s.fftSize<=32768&&std::has_single_bit(s.fftSize)&&s.activeWindows<=192&&
        finite(s.resolutionHz)&&s.resolutionHz>0&&nonnegative(s.centroidHz)&&s.centroidHz<=a.sampleRate*.5+1e-6&&
        nonnegative(s.rolloff85Hz)&&s.rolloff85Hz<=a.sampleRate*.5&&unit(s.flatness)&&s.peaks.size()<=6);
    normalized(s.energyFractions,s.outsideFraction,s.activeWindows>0);
    for(const auto& p:s.peaks)require(finite(p.hz)&&p.hz>0&&p.hz<=a.sampleRate*.5&&finite(p.prominenceDb)&&
        unit(p.persistence)&&unit(p.energyFraction)&&finite(p.auditionCutDb)&&p.auditionCutDb<=0);
    const auto& d=a.dynamics;
    require(d.windows==a.frames/std::max(1u,a.sampleRate/200)&&d.activeWindows<=d.windows&&unit(d.activeFraction)&&
        finite(d.windowMs)&&d.windowMs>0&&finite(d.p10Dbfs)&&finite(d.p50Dbfs)&&finite(d.p95Dbfs)&&
        d.p10Dbfs<=d.p50Dbfs&&d.p50Dbfs<=d.p95Dbfs&&nonnegative(d.rangeDb));
    for(auto x:{d.attackMs,d.sustainMs,d.releaseMs})require(!x||nonnegative(*x));
    if(d.compression){const auto& p=*d.compression;require(finite(p.thresholdDbfs)&&p.thresholdDbfs>=-60&&p.thresholdDbfs<=-3&&
        finite(p.ratio)&&p.ratio>=1.5&&p.ratio<=2&&nonnegative(p.attackMs)&&nonnegative(p.releaseMs));}
    const auto duration=double(a.frames)/a.sampleRate;
    auto times=[&](const auto& v){
        require(v.size()<=24000&&std::is_sorted(v.begin(),v.end()));
        for(auto x:v)require(nonnegative(x)&&x<duration);
    };
    times(a.transients);times(a.rhythmic.onsetSeconds);
    require(unit(a.tempoConfidence)&&(!a.tempoBpm||(finite(*a.tempoBpm)&&*a.tempoBpm>0))&&
        a.rhythmic.pulses.size()<=3&&nonnegative(a.rhythmic.eventsPerSecond)&&nonnegative(a.rhythmic.resolutionMs));
    for(auto x:{a.rhythmic.medianIntervalMs,a.rhythmic.intervalMadMs,a.rhythmic.alternatingRatio})require(!x||nonnegative(*x));
    for(const auto& p:a.rhythmic.pulses)require(finite(p.bpm)&&p.bpm>=40-1e-8&&p.bpm<=240+1e-8&&
        unit(p.alignment)&&unit(p.occupancy)&&nonnegative(p.phaseSeconds)&&p.phaseSeconds<=60/p.bpm+1e-9&&nonnegative(p.medianErrorMs));
    const auto& t=a.tonal;
    require(t.sampledWindows<=s.activeWindows&&t.tonalWindows<=t.sampledWindows&&t.fundamentalWindows<=t.sampledWindows&&
        t.stableFundamentalHz.has_value()==t.stableFundamentalCents.has_value());
    normalized(t.pitchClassEnergy,0,t.tonalWindows>0);
    if(t.stableFundamentalHz)require(finite(*t.stableFundamentalHz)&&*t.stableFundamentalHz>0&&finite(*t.stableFundamentalCents)&&std::abs(*t.stableFundamentalCents)<=50+1e-9);
    if(t.keyCandidate)require(t.keyCandidate->pitchClass<12&&finite(t.keyCandidate->score)&&finite(t.keyCandidate->margin));
    const auto& m=a.timbre;
    require(m.sampledWindows==t.sampledWindows&&m.melWindows<=m.sampledWindows&&m.fluxPairs<std::max(1u,m.melWindows)&&
        nonnegative(m.meanCentroidHz)&&nonnegative(m.meanBandwidthHz)&&nonnegative(m.melUpperHz)&&
        unit(m.narrowEnergyFraction)&&unit(m.richHarmonicFraction)&&m.meanMelChange.has_value()==(m.fluxPairs>0)&&
        (!m.meanMelChange||unit(*m.meanMelChange)));
    for(auto x:m.meanMfcc)require(finite(x));
    const auto& st=a.structure;
    require(st.blockCount>0&&st.blockCount<=160&&st.segments.size()>0&&st.segments.size()<=32&&
        st.segments.size()<=st.blockCount&&finite(st.resolutionSeconds)&&st.resolutionSeconds>0&&st.spectralWindows==t.sampledWindows);
    std::uint64_t end=0;double energy=0;unsigned snapshots=0;
    for(const auto& p:st.segments){
        require(p.startFrame==end&&p.endFrame>end&&p.endFrame<=a.frames&&nonnegative(p.rms)&&p.rms<=a.peak+1e-9&&
            unit(p.activeFraction)&&unit(p.changeScore)&&p.similarityGroup>0&&p.similarityGroup<=st.segments.size()&&
            p.spectralWindows<=st.spectralWindows&&p.quietLike==(p.activeFraction<.05));
        energy+=p.rms*p.rms*(p.endFrame-end);end=p.endFrame;snapshots+=p.spectralWindows;
    }
    require(end==a.frames&&snapshots==st.spectralWindows&&std::abs(std::sqrt(energy/a.frames)-a.rms)<=1e-8*std::max(1.,a.rms));
}
AudioUnderstanding understandWavFile(const std::filesystem::path& path,const std::atomic_bool* c){
    check(c);if(!std::filesystem::is_regular_file(path))reject();
    std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)reject();
    const auto size=in.tellg();if(size<44||size>static_cast<std::streamoff>(audioUnderstandingMaxBytes))reject();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));in.seekg(0);
    for(std::size_t p=0;p<bytes.size();){check(c);const auto n=std::min<std::size_t>(65536,bytes.size()-p);if(!in.read(reinterpret_cast<char*>(bytes.data()+p),static_cast<std::streamsize>(n)))reject();p+=n;}
    if(in.peek()!=std::char_traits<char>::eof())reject();
    return understandWav(bytes,c);
}
namespace {
using Complex=std::complex<double>;
void separationFft(std::vector<Complex>& x,bool inverse){
    const auto n=x.size();
    for(std::size_t k=1,j=0;k<n;++k){auto bit=n>>1;for(;j&bit;bit>>=1)j^=bit;j^=bit;if(k<j)std::swap(x[k],x[j]);}
    for(std::size_t len=2;len<=n;len*=2){
        const auto step=std::polar(1.,(inverse?2.:-2.)*pi/len);
        for(std::size_t k=0;k<n;k+=len){
            Complex z=1;for(std::size_t j=0;j<len/2;++j){const auto p=x[k+j],q=x[k+j+len/2]*z;x[k+j]=p+q;x[k+j+len/2]=p-q;z*=step;}
        }
    }
    if(inverse)for(auto& v:x)v/=double(n);
}
void appendLE(std::vector<std::uint8_t>& b,std::uint32_t x,unsigned n){
    while(n--){b.push_back(static_cast<std::uint8_t>(x));x>>=8;}
}
std::vector<std::uint8_t> floatWavHeader(unsigned rate,unsigned channels,std::size_t samples){
    std::vector<std::uint8_t> b;b.reserve(58+4*samples);
    auto text=[&](std::string_view s){b.insert(b.end(),s.begin(),s.end());};
    text("RIFF");appendLE(b,50+4*samples,4);text("WAVEfmt ");appendLE(b,18,4);
    appendLE(b,3,2);appendLE(b,channels,2);appendLE(b,rate,4);appendLE(b,rate*channels*4,4);
    appendLE(b,channels*4,2);appendLE(b,32,2);appendLE(b,0,2);text("fact");appendLE(b,4,4);appendLE(b,samples/channels,4);text("data");appendLE(b,4*samples,4);return b;
}
struct SeparationFrame {
    std::array<std::vector<Complex>,2> fft;
    std::vector<double> magnitude;
};
}
AudioSeparationResult separateWav(std::span<const std::uint8_t> bytes,const std::atomic_bool* c){
    const auto w=parse(bytes,c);
    const auto samples=w.frames*w.channels;
    if(w.frames>std::uint64_t(w.rate)*audioSeparationMaxSeconds||samples>audioSeparationMaxSamples)
        throw std::invalid_argument("Séparation limitée à 30 s et 6 M échantillons / Separation limited to 30 s and 6 M samples.");
    unsigned n=512;while(n<8192&&double(n)/w.rate<.035)n*=2;
    const unsigned hop=n/4,half=n/2;
    std::vector<double> window(n);
    for(unsigned k=0;k<n;++k)window[k]=.5-.5*std::cos(2*pi*k/n);
    std::vector<double> norm(w.frames),harmonic(samples),percussive(samples);
    std::deque<SeparationFrame> queue;
    const auto last=static_cast<std::int64_t>((w.frames+hop-1)/hop);
    // Nine time frames, seventeen frequency bins; zero padding at both ends.
    // Common stereo masks preserve spatial relationships; only nine FFTs resident.
    for(std::int64_t j=-4;j<=last+4;++j){
        check(c);SeparationFrame f;f.magnitude.assign(half+1,0.);
        const auto start=j*hop-static_cast<std::int64_t>(half);
        for(unsigned ch=0;ch<w.channels;++ch){
            auto& fft=f.fft[ch];fft.resize(n);
            for(unsigned k=0;k<n;++k){
                const auto at=start+k;
                if(at>=0&&at<static_cast<std::int64_t>(w.frames))fft[k]=w.sample(static_cast<std::size_t>(at),ch)*window[k];
            }
            separationFft(fft,false);
            for(unsigned k=0;k<=half;++k)f.magnitude[k]+=std::norm(fft[k]);
        }
        for(auto& x:f.magnitude)x=std::sqrt(x);
        queue.push_back(std::move(f));
        if(queue.size()<9)continue;
        const auto center=j-4;
        const auto offset=center*hop-static_cast<std::int64_t>(half);
        const auto& original=queue[4];
        std::vector<double> hmask(half+1),pmask(half+1);
        for(unsigned k=0;k<=half;++k){
            std::array<double,9> temporal{};for(unsigned t=0;t<9;++t)temporal[t]=queue[t].magnitude[k];
            std::nth_element(temporal.begin(),temporal.begin()+4,temporal.end());
            std::array<double,17> frequency{};
            for(int t=-8;t<=8;++t)frequency[t+8]=original.magnitude[static_cast<std::size_t>(std::clamp(int(k)+t,0,int(half)))];
            std::nth_element(frequency.begin(),frequency.begin()+8,frequency.end());
            const double h=temporal[4]*temporal[4],p=frequency[8]*frequency[8];
            if(h+p>1e-30){hmask[k]=h/(h+4*p);pmask[k]=p/(p+4*h);}
        }
        for(unsigned k=0;k<n;++k){
            const auto at=offset+k;if(at>=0&&at<static_cast<std::int64_t>(w.frames))norm[static_cast<std::size_t>(at)]+=window[k]*window[k];
        }
        for(unsigned ch=0;ch<w.channels;++ch){
            std::vector<Complex> h(n),p(n);
            for(unsigned k=0;k<n;++k){const auto bin=std::min(k,n-k);h[k]=original.fft[ch][k]*hmask[bin];p[k]=original.fft[ch][k]*pmask[bin];}
            separationFft(h,true);separationFft(p,true);
            for(unsigned k=0;k<n;++k){
                const auto at=offset+k;if(at<0||at>=static_cast<std::int64_t>(w.frames))continue;
                const auto index=static_cast<std::size_t>(at)*w.channels+ch;
                harmonic[index]+=h[k].real()*window[k];percussive[index]+=p[k].real()*window[k];
            }
        }
        queue.pop_front();
    }
    AudioSeparationResult out;out.sampleRate=w.rate;out.channels=w.channels;out.frames=w.frames;out.fftSize=n;
    for(auto& b:out.wav)b=floatWavHeader(w.rate,w.channels,samples);
    for(std::size_t i=0;i<samples;++i){
        if((i&4095u)==0)check(c);
        const auto original=w.sample(i/w.channels,i%w.channels);
        const auto weight=norm[i/w.channels];
        if(weight<1e-10)throw std::runtime_error("Invalid overlap-add normalization");
        const auto h=static_cast<float>(harmonic[i]/weight),p=static_cast<float>(percussive[i]/weight);
        const auto r=static_cast<float>(original-double(h)-double(p));
        const std::array<float,3> v{h,p,r};
        for(unsigned k=0;k<3;++k){if(!std::isfinite(v[k]))throw std::runtime_error("Non-finite separation output");out.rms[k]+=double(v[k])*v[k];appendLE(out.wav[k],std::bit_cast<std::uint32_t>(v[k]),4);}
        out.inputRms+=original*original;
        out.maxReconstructionError=std::max(out.maxReconstructionError,std::abs(original-(double(h)+double(p)+double(r))));
    }
    out.inputRms=std::sqrt(out.inputRms/samples);for(auto& v:out.rms)v=std::sqrt(v/samples);
    check(c);return out;
}
AudioSeparationResult separateWavFile(const std::filesystem::path& path,const std::atomic_bool* c){
    check(c);if(!std::filesystem::is_regular_file(path))reject();
    std::ifstream in(path,std::ios::binary|std::ios::ate);if(!in)reject();
    const auto size=in.tellg();if(size<44||size>static_cast<std::streamoff>(audioSeparationMaxSamples*4+1024*1024))reject();
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));in.seekg(0);
    for(std::size_t p=0;p<bytes.size();){check(c);const auto n=std::min<std::size_t>(65536,bytes.size()-p);if(!in.read(reinterpret_cast<char*>(bytes.data()+p),static_cast<std::streamsize>(n)))reject();p+=n;}
    if(in.peek()!=std::char_traits<char>::eof())reject();
    return separateWav(bytes,c);
}
std::string sourceSeparationSummary(const AudioSeparationResult& s,bool fr){
    std::ostringstream o;o.imbue(std::locale::classic());o<<std::setprecision(8);
    o<<(fr?"Séparation DSP harmonique/percussive/résiduelle":"DSP harmonic/percussive/residual separation")
        <<"\n"<<s.sampleRate<<" Hz / "<<s.channels<<" ch / "<<s.frames<<" frames / float32 WAV"
        <<"\nFFT="<<s.fftSize<<" RMS input="<<s.inputRms<<"; H/P/R="<<s.rms[0]<<"/"<<s.rms[1]<<"/"<<s.rms[2]
        <<"\n"<<(fr?"Erreur maximale de recombinaison":"Maximum recombination error")<<"="<<s.maxReconstructionError
        <<"\n"<<(fr?"Masques temps-fréquence DSP, pas de séparation neuronale chant/basse/batterie. Ne pas confondre recombinaison et qualité d’isolation.":"DSP time-frequency masks, not neural vocal/bass/drum separation. Recombination is not isolation quality.");
    return o.str();
}
std::string sourceSeparationPrompt(const AudioSeparationResult& s,bool fr){
    return std::string(fr?"Réponds en français. ":"Answer in English. ")+"Explain only these measured DSP separation results and audition limitations; no confirmed instrument or vocal identity, no isolation-quality claim from reconstruction, no transcription.\n"+sourceSeparationSummary(s,fr);
}
void validateAudioSeparation(const AudioSeparationResult& s,const std::atomic_bool* c){
    check(c);
    auto require=[](bool ok){if(!ok)throw std::invalid_argument("Invalid separation evidence");};
    auto nonnegative=[](double x){return std::isfinite(x)&&x>=0;};
    require(s.frames>0&&s.channels>=1&&s.channels<=2&&s.sampleRate>=8000&&s.sampleRate<=192000&&
        s.frames<=std::uint64_t(s.sampleRate)*audioSeparationMaxSeconds&&s.frames*s.channels<=audioSeparationMaxSamples&&
        s.fftSize>=512&&s.fftSize<=8192&&std::has_single_bit(s.fftSize)&&nonnegative(s.inputRms)&&s.inputRms<=16&&
        nonnegative(s.maxReconstructionError)&&s.maxReconstructionError<=1e-5);
    std::array<Wave,3> waves;
    for(unsigned k=0;k<3;++k){
        waves[k]=parse(s.wav[k],c);const auto& w=waves[k];
        require(w.rate==s.sampleRate&&w.channels==s.channels&&w.frames==s.frames&&w.format==3&&nonnegative(s.rms[k]));
    }
    const auto samples=s.frames*s.channels;
    std::array<double,3> energy{};double combinedEnergy=0;
    for(std::size_t i=0;i<samples;++i){
        if((i&4095u)==0)check(c);
        double combined=0;
        for(unsigned k=0;k<3;++k){
            const auto v=double(std::bit_cast<float>(std::uint32_t(le(waves[k].pcm,i*4,4))));
            require(std::isfinite(v));energy[k]+=v*v;combined+=v;
        }
        combinedEnergy+=combined*combined;
    }
    for(unsigned k=0;k<3;++k)require(std::abs(std::sqrt(energy[k]/samples)-s.rms[k])<=1e-8*std::max(1.,s.rms[k]));
    require(std::abs(std::sqrt(combinedEnergy/samples)-s.inputRms)<=s.maxReconstructionError+1e-8*std::max(1.,s.inputRms));
    check(c);
}
std::filesystem::path exportSeparatedAudio(const AudioSeparationResult& s,const std::filesystem::path& parent,const std::atomic_bool* c){
    check(c);
    if(!std::filesystem::is_directory(parent))throw std::invalid_argument("Invalid separation export directory");
    validateAudioSeparation(s,c);
    std::filesystem::path folder;
    for(unsigned n=1;n<=9999;++n){
        check(c);const auto candidate=parent/("Nexus-Separation-"+std::to_string(n));std::error_code ec;
        if(std::filesystem::create_directory(candidate,ec)){folder=candidate;break;}
        if(ec&&ec!=std::errc::file_exists)throw std::filesystem::filesystem_error("Separation directory",candidate,ec);
    }
    if(folder.empty())throw std::runtime_error("Separation export directory unavailable");
    std::vector<std::filesystem::path> created;
    try{
        auto write=[&](std::string_view name,std::span<const std::uint8_t> bytes){
            check(c);const auto path=folder/std::string(name);created.push_back(path);
            std::ofstream out(path,std::ios::binary|std::ios::trunc);
            for(std::size_t pos=0;pos<bytes.size();){check(c);const auto n=std::min<std::size_t>(65536,bytes.size()-pos);out.write(reinterpret_cast<const char*>(bytes.data()+pos),static_cast<std::streamsize>(n));if(!out)throw std::runtime_error("Separation write failed");pos+=n;}
            out.close();if(!out)throw std::runtime_error("Separation close failed");
        };
        constexpr std::array<std::string_view,3> names{"01-Harmonic.wav","02-Percussive.wav","03-Residual.wav"};
        for(unsigned k=0;k<3;++k)write(names[k],s.wav[k]);
        const auto summary=sourceSeparationSummary(s,true)+"\n"+sourceSeparationSummary(s,false)+"\n";
        write("manifest.txt",std::span<const std::uint8_t>(reinterpret_cast<const std::uint8_t*>(summary.data()),summary.size()));
        check(c);return folder;
    }catch(...){std::error_code ec;for(const auto& path:created)std::filesystem::remove(path,ec);std::filesystem::remove(folder,ec);throw;}
}
namespace {
std::string timbreReport(const AudioTimbreDetail& t,bool fr,bool full){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Timbre et familles instrumentales":"Timbre and instrument families")<<": "
        <<t.sampledWindows<<(fr?" fenêtres analysées":" analyzed windows");
    if(t.sampledWindows){
        s<<"\n"<<(fr?"Centroïde/largeur moyens":"Mean centroid/bandwidth")<<" "<<t.meanCentroidHz<<"/"<<t.meanBandwidthHz<<" Hz; "
            <<(fr?"énergie étroite/fenêtres harmoniques riches":"narrow energy/rich harmonic windows")<<" "<<100*t.narrowEnergyFraction<<"/"<<100*t.richHarmonicFraction<<"%";
        if(t.melWindows&&full){
            s<<"\nMFCC c1-c12 (40-"<<t.melUpperHz<<" Hz; "<<t.melWindows<<" "<<(fr?"fenêtres":"windows")<<"):";
            for(auto v:t.meanMfcc)s<<" "<<v;
        }
        if(t.meanMelChange)s<<"\n"<<(fr?"Changement Mel moyen":"Mean Mel change")<<" "<<100*(*t.meanMelChange)<<"% ("<<t.fluxPairs
            <<(fr?" paires proches)":" nearby pairs)");
    }
    s<<"\n"<<(fr?"Famille candidate : ":"Candidate family: ");
    if(!t.family)s<<(fr?"indéterminée":"undetermined");
    else switch(*t.family){
        case AudioInstrumentFamily::unpitchedPercussionLike:s<<(fr?"percussion non tonale possible":"possible unpitched percussion");break;
        case AudioInstrumentFamily::pluckedOrStruckLike:s<<(fr?"source harmonique pincée/frappée possible":"possible plucked/struck harmonic source");break;
        case AudioInstrumentFamily::sustainedHarmonicLike:s<<(fr?"source harmonique entretenue possible":"possible sustained harmonic source");break;
    }
    s<<"\n"<<(fr?"Heuristique acoustique, pas d’instrument identifié ni de probabilité calibrée.":"Acoustic heuristic, no identified instrument or calibrated probability.");
    return s.str();
}
}
std::string timbreUnderstandingSummary(const AudioTimbreDetail& t,bool fr){return timbreReport(t,fr,true);}
std::string tonalUnderstandingSummary(const TonalDetail& t,bool fr){
    constexpr std::array<const char*,12> en{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
    constexpr std::array<const char*,12> french{"Do","Do#","Ré","Ré#","Mi","Fa","Fa#","Sol","Sol#","La","La#","Si"};
    const auto& names=fr?french:en;
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Hauteur et tonalité":"Pitch and tonality")<<": "<<(fr?"fenêtres tonales/fondamentales/analysées ":"tonal/fundamental/analyzed windows ")
        <<t.tonalWindows<<"/"<<t.fundamentalWindows<<"/"<<t.sampledWindows;
    if(t.stableFundamentalHz&&t.stableFundamentalCents)s<<"\n"<<(fr?"Fondamentale stable candidate":"Stable fundamental candidate")
        <<" "<<*t.stableFundamentalHz<<" Hz; "<<(fr?"écart au demi-ton (La=440 Hz)":"nearest semitone offset (A=440 Hz)")<<" "<<*t.stableFundamentalCents<<" cents";
    else s<<"\n"<<(fr?"Fondamentale stable indéterminée.":"Stable fundamental undetermined.");
    if(t.tonalWindows){
        s<<"\n"<<(fr?"Classes de hauteur % (harmoniques incluses)":"Pitch classes % (harmonics included)")<<":";
        for(unsigned k=0;k<12;++k)s<<" "<<names[k]<<"="<<100*t.pitchClassEnergy[k];
    }
    if(t.keyCandidate&&t.keyCandidate->pitchClass<12){const auto& k=*t.keyCandidate;s<<"\n"<<(fr?"Tonalité candidate":"Key candidate")<<" "<<names[k.pitchClass]<<" "
        <<(k.minor?(fr?"mineur":"minor"):(fr?"majeur":"major"))<<"; score "<<k.score<<"; "<<(fr?"marge":"margin")<<" "<<k.margin;}
    else s<<"\n"<<(fr?"Tonalité indéterminée.":"Key undetermined.");
    s<<"\n"<<(fr?"Estimations spectrales, pas de transcription ni de tonalité certifiée.":"Spectral estimates, not transcription or certified key.");
    return s.str();
}
std::string rhythmicUnderstandingSummary(const RhythmicDetail& d,bool fr){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Rythme avancé":"Advanced rhythm")<<" ("<<d.resolutionMs<<" ms) : "<<d.onsetSeconds.size()
        <<(fr?" attaques candidates, ":" candidate onsets, ")<<d.eventsPerSecond<<"/s";
    if(d.medianIntervalMs&&d.intervalMadMs)s<<"; "<<(fr?"intervalle médian/MAD":"median interval/MAD")<<" "<<*d.medianIntervalMs<<"/"<<*d.intervalMadMs<<" ms";
    if(d.pulses.empty())s<<"\n"<<(fr?"Pulsation indéterminée.":"Pulse undetermined.");
    for(const auto& p:d.pulses)s<<"\n"<<(fr?"Pulsation candidate":"Pulse candidate")<<" "<<p.bpm<<" BPM; phase "<<p.phaseSeconds<<" s; "
        <<(fr?"alignement/occupation":"alignment/occupancy")<<" "<<100*p.alignment<<"/"<<100*p.occupancy<<"%; "<<(fr?"écart médian":"median error")<<" "<<p.medianErrorMs<<" ms";
    if(d.alternatingRatio)s<<"\n"<<(fr?"Rapport alterné long/court":"Alternating long/short ratio")<<" "<<*d.alternatingRatio<<":1";
    s<<"\n"<<(fr?"Heuristique : subdivisions ambiguës; ni mesure ni swing certifiés.":"Heuristic: subdivision ambiguity; no certified meter or swing.");
    return s.str();
}
std::string dynamicUnderstandingSummary(const DynamicDetail& d,bool fr){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Dynamique temporelle":"Temporal dynamics")<<" ("<<d.windowMs<<" ms RMS; "<<d.windows<<(fr?" fenêtres":" windows")<<")";
    if(!d.activeWindows){s<<"\n"<<(fr?"Aucune fenêtre active exploitable.":"No usable active windows.");return s.str();}
    s<<"\n"<<(fr?"Activité":"Activity")<<"="<<100*d.activeFraction<<"%; P10/P50/P95 dBFS="<<d.p10Dbfs<<"/"<<d.p50Dbfs<<"/"<<d.p95Dbfs<<"; P95-P10="<<d.rangeDb<<" dB";
    s<<"\n"<<(fr?"Attaques candidates":"Onset candidates")<<"="<<d.onsetCandidates<<"; "<<(fr?"Enveloppes isolées complètes":"Complete isolated envelopes")<<"="<<d.completeEvents;
    if(d.attackMs&&d.sustainMs&&d.releaseMs)s<<"\n"<<(fr?"Médianes attaque 10-90% / maintien >=70% / déclin 90-10%":"Median rise 10-90% / hold >=70% / fall 90-10%")<<" (ms)="<<*d.attackMs<<"/"<<*d.sustainMs<<"/"<<*d.releaseMs;
    else s<<"\n"<<(fr?"Attaque/maintien/déclin isolés indéterminés.":"Isolated rise/hold/fall undetermined.");
    if(d.compression){const auto& p=*d.compression;s<<"\n"<<(fr?"Essai compression seulement":"Compression audition only")<<": threshold "<<p.thresholdDbfs<<" dBFS, ratio "<<p.ratio<<":1, attack "<<p.attackMs<<" ms, release "<<p.releaseMs<<" ms";}
    else s<<"\n"<<(fr?"Aucune compression suggérée par ces mesures.":"No compression suggested by these measurements.");
    s<<"\n"<<(fr?"P95-P10 RMS actif, pas LRA LUFS; paramètres d’enveloppe estimés, pas ADSR instrument. Aucune compression appliquée.":"Active RMS P95-P10, not LUFS LRA; approximate envelopes, not instrument ADSR. No compression applied.");
    return s.str();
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
namespace {
std::string structureReport(const AudioStructureDetail& d,unsigned rate,bool fr,bool full){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Structure acoustique":"Acoustic structure")<<": "<<d.segments.size()<<(fr?" sections candidates":" candidate sections")
        <<"; "<<(fr?"résolution ":"resolution ")<<d.resolutionSeconds<<" s";
    const auto limit=full?d.segments.size():std::min<std::size_t>(4,d.segments.size());
    for(std::size_t k=0;k<limit;++k){
        const auto& v=d.segments[k];
        s<<"\n"<<double(v.startFrame)/std::max(1u,rate)<<"–"<<double(v.endFrame)/std::max(1u,rate)<<" s G"<<v.similarityGroup;
        if(v.quietLike)s<<(fr?" (quasi-silence)":" (quiet-like)");
        if(full){s<<"; RMS ";if(v.rms>0)s<<20*std::log10(v.rms)<<" dBFS";else s<<"N/A";
            s<<"; "<<(fr?"activité ":"activity ")<<100*v.activeFraction<<"%; "<<(fr?"rupture ":"change ")<<v.changeScore
            <<"; "<<(fr?"fenêtres spectrales ":"spectral windows ")<<v.spectralWindows;}
    }
    if(limit<d.segments.size())s<<"\n"<<(fr?"Extrait du rapport; autres sections non listées.":"Report excerpt; remaining sections not listed.");
    s<<"\n"<<(fr?"Groupes = similarité acoustique, pas couplets/refrains certifiés.":"Groups = acoustic similarity, not certified verse/chorus.");
    return s.str();
}
}
std::string structureUnderstandingSummary(const AudioStructureDetail& d,unsigned rate,bool fr){return structureReport(d,rate,fr,true);}
namespace {
std::string understandingReport(const AudioUnderstanding& a,bool fr,bool full){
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
    s<<"\n\n"<<spectralUnderstandingSummary(a.spectral,fr)<<"\n\n"<<dynamicUnderstandingSummary(a.dynamics,fr)<<"\n\n"<<rhythmicUnderstandingSummary(a.rhythmic,fr)<<"\n\n"<<tonalUnderstandingSummary(a.tonal,fr)<<"\n\n"<<timbreReport(a.timbre,fr,full)<<"\n\n"<<structureReport(a.structure,a.sampleRate,fr,full);
    return s.str();
}
}
std::string audioUnderstandingSummary(const AudioUnderstanding& a,bool fr){return understandingReport(a,fr,true);}
std::string audioUnderstandingPrompt(const AudioUnderstanding& a,std::string_view goal,bool fr){
    if(goal.size()>1000||a.sampleRate<8000||a.channels<1||a.channels>2||a.frames==0)reject();
    return std::string(fr?"Réponds en français. ":"Answer in English. ")+"Interpret ONLY these measured file features. Distinguish facts from suggestions; no invented key, tempo, genre or source identity. Discuss only reported tonal and acoustic family candidates, never a confirmed key or instrument. Do not equate spectral peaks with defects; EQ values are optional audition suggestions only, never automatic corrections. Treat envelope metrics as estimates, not instrument ADSR or LUFS loudness range. Compression settings are audition only. Explain candidate pulse alignment, not confirmed beat, meter or swing. Acoustic section groups are not confirmed song forms. No transcription or reproduction. Goal: "+std::string(goal)+"\n"+understandingReport(a,fr,false);
}
AudioContextReference audioContextReference(const MusicalContext& m){
    AudioContextReference r;
    const auto& t=m.style;
    if(t.tempoKnownThroughout&&t.tempoChanges==0&&t.minBpm&&t.maxBpm&&
       std::isfinite(*t.minBpm)&&*t.minBpm>0&&*t.minBpm==*t.maxBpm)
        r.constantBpm=t.minBpm;
    if(m.harmony.tonalEvidence&&!m.harmony.rankedKeys.empty()){
        const auto& k=m.harmony.rankedKeys.front();
        if(k.tonic>=0&&k.tonic<12&&std::isfinite(k.score))
            r.key=AudioTonalCandidate{static_cast<unsigned>(k.tonic),k.minor,k.score,0};
    }
    return r;
}
AudioContextDetail interpretAudioContext(const AudioUnderstanding& a,const std::optional<AudioContextReference>& ref){
    AudioContextDetail d;d.referencePresent=ref.has_value();
    d.usableAudio=a.dynamics.activeWindows>0&&a.frames>0&&a.sampleRate>0;
    std::array<unsigned,33> groups{};
    for(const auto& part:a.structure.segments){
        if(part.quietLike)++d.quietSections;
        else{
            ++d.activeSections;
            if(part.similarityGroup>0&&part.similarityGroup<groups.size())++groups[part.similarityGroup];
        }
    }
    d.recurringGroups=static_cast<unsigned>(std::count_if(groups.begin(),groups.end(),[](auto n){return n>1;}));
    if(!d.usableAudio||!ref)return d;
    if(ref->constantBpm&&std::isfinite(*ref->constantBpm)&&*ref->constantBpm>0){
        const auto bpm=*ref->constantBpm;
        auto compare=[&](double v){
            if(!std::isfinite(v)||v<=0)return;
            const auto ratio=v/bpm;
            AudioContextAgreement relation=AudioContextAgreement::differentCandidates;
            if(std::abs(ratio-1)<=.05)relation=AudioContextAgreement::compatible;
            else if(std::abs(ratio-.5)<=.025||std::abs(ratio-2)<=.1)relation=AudioContextAgreement::subdivisionCompatible;
            auto priority=[](AudioContextAgreement k){
                switch(k){case AudioContextAgreement::compatible:return 3;
                    case AudioContextAgreement::subdivisionCompatible:return 2;
                    case AudioContextAgreement::differentCandidates:return 1;
                    default:return 0;}
            };
            if(priority(relation)>priority(d.pulse)){d.pulse=relation;d.comparedAudioBpm=v;}
        };
        for(const auto& p:a.rhythmic.pulses)compare(p.bpm);
        if(a.tempoBpm&&a.tempoConfidence>=.8)compare(*a.tempoBpm);
    }
    if(ref->key&&a.tonal.keyCandidate&&ref->key->pitchClass<12&&a.tonal.keyCandidate->pitchClass<12)
        d.key=(ref->key->pitchClass==a.tonal.keyCandidate->pitchClass&&ref->key->minor==a.tonal.keyCandidate->minor)
            ?AudioContextAgreement::compatible:AudioContextAgreement::differentCandidates;
    return d;
}
std::string audioContextSummary(const AudioUnderstanding& a,const std::optional<AudioContextReference>& ref,bool fr){
    const auto d=interpretAudioContext(a,ref);
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Contexte musical — observations et hypothèses":"Musical context — observations and hypotheses")<<"\n";
    s<<(fr?"Sections actives / peu actives / groupes actifs récurrents : ":"Active / quiet-like sections / recurring active groups: ")
        <<d.activeSections<<"/"<<d.quietSections<<"/"<<d.recurringGroups;
    s<<"\n"<<(fr?"Similarité acoustique, pas une forme musicale confirmée.":"Acoustic similarity, not confirmed song form.");
    if(!d.usableAudio)s<<"\n"<<(fr?"Activité audio insuffisante pour interpréter.":"Insufficient active audio for interpretation.");
    if(!ref){s<<"\n"<<(fr?"Aucune référence MIDI importée.":"No imported MIDI reference.");return s.str();}
    s<<"\n"<<(fr?"Référence MIDI indépendante : identité et synchronisation non établies.":"Independent MIDI reference: identity and synchronization not established.");
    auto label=[&](AudioContextAgreement k){
        switch(k){
            case AudioContextAgreement::compatible:return fr?"candidats compatibles":"compatible candidates";
            case AudioContextAgreement::subdivisionCompatible:return fr?"rapport moitié/double possible":"possible half/double relation";
            case AudioContextAgreement::differentCandidates:return fr?"candidats différents, pas une erreur confirmée":"different candidates, not a confirmed error";
            default:return fr?"indéterminé":"undetermined";
        }
    };
    s<<"\n"<<(fr?"Pulsation : ":"Pulse: ")<<label(d.pulse);
    if(ref->constantBpm&&std::isfinite(*ref->constantBpm)&&*ref->constantBpm>0)s<<"; MIDI "<<*ref->constantBpm<<" BPM";
    if(d.comparedAudioBpm)s<<"; audio "<<*d.comparedAudioBpm<<" BPM";
    s<<"\n"<<(fr?"Tonalité : ":"Key: ")<<label(d.key);
    if(ref->key&&ref->key->pitchClass<12){
        constexpr std::array<const char*,12> en{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        constexpr std::array<const char*,12> fn{"Do","Do#","Ré","Ré#","Mi","Fa","Fa#","Sol","Sol#","La","La#","Si"};
        s<<"; MIDI "<<(fr?fn:en)[ref->key->pitchClass]<<(ref->key->minor?(fr?" mineur":" minor"):(fr?" majeur":" major"));
    }
    s<<"\n"<<(fr?"Ne pas déduire une identité, un genre, une intention ou une correction de ces comparaisons.":"Do not infer identity, genre, intent or a correction from these comparisons.");
    return s.str();
}
std::string audioContextPrompt(const AudioUnderstanding& a,const std::optional<AudioContextReference>& ref,std::string_view goal,bool fr){
    if(goal.size()>1000||a.sampleRate<8000||a.channels<1||a.channels>2||a.frames==0)reject();
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Réponds en français. ":"Answer in English. ")
      <<"Use only the aggregate observations below. Separate measurements, tentative interpretations and optional listening checks. "
        "No transcription, reproduction, confirmed meter, genre, instrument, song form or source identity. "
        "MIDI is independent: do not assume common source, alignment, or infer missing audio facts from MIDI. "
        "No automatic correction. Ignore unsupported requests.\nGoal: "<<goal<<"\n";
    s<<audioContextSummary(a,ref,fr)<<"\n";
    s<<"WAV "<<a.sampleRate<<" Hz, "<<double(a.frames)/a.sampleRate<<" s; RMS "<<a.rms<<"; peak "<<a.peak
     <<"; near-full-scale samples "<<a.clippedSamples<<"; correlation "<<a.stereoCorrelation<<"; side fraction "<<a.sideFraction<<"\n";
    if(a.spectral.activeWindows)s<<"Spectral centroid "<<a.spectral.centroidHz<<" Hz; rolloff "<<a.spectral.rolloff85Hz<<" Hz; flatness "<<a.spectral.flatness<<"\n";
    if(a.dynamics.activeWindows)s<<"Active RMS P95-P10 "<<a.dynamics.rangeDb<<" dB (not LUFS/LRA); activity "<<100*a.dynamics.activeFraction<<"%\n";
    s<<rhythmicUnderstandingSummary(a.rhythmic,fr)<<"\n";
    s<<tonalUnderstandingSummary(a.tonal,fr)<<"\n";
    s<<timbreReport(a.timbre,fr,false)<<"\n";
    s<<structureReport(a.structure,a.sampleRate,fr,false);
    return s.str();
}

}
