#include "nexus/AudioUnderstanding.h"
#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <cassert>
#include <bit>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <numeric>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
void put(std::vector<std::uint8_t>& b,unsigned v,unsigned n){while(n--){b.push_back(static_cast<std::uint8_t>(v));v>>=8;}}
void tag(std::vector<std::uint8_t>& b,std::string_view s){b.insert(b.end(),s.begin(),s.end());}
template<class F> std::vector<std::uint8_t> wav(unsigned rate,unsigned frames,unsigned channels,unsigned bits,unsigned format,F f){
    std::vector<std::uint8_t> b;const auto align=channels*bits/8,len=frames*align;
    tag(b,"RIFF");put(b,36+len+(len%2),4);tag(b,"WAVEfmt ");put(b,16,4);put(b,format,2);
    put(b,channels,2);put(b,rate,4);put(b,rate*align,4);put(b,align,2);put(b,bits,2);tag(b,"data");put(b,len,4);
    for(unsigned i=0;i<frames;++i)for(unsigned ch=0;ch<channels;++ch){
        const auto v=f(i,ch);
        const auto sample=format==3?std::bit_cast<std::uint32_t>(static_cast<float>(v)):
            static_cast<std::uint32_t>(static_cast<std::int64_t>(std::llround(v*std::ldexp(1.,bits-1))));
        put(b,sample,bits/8);
    }
    if(len%2)b.push_back(0);
    return b;
}
}
int main(){
    constexpr unsigned rate=48000;
    auto tone=wav(rate,rate,2,16,1,[](unsigned i,unsigned){return .5*std::sin(2*3.141592653589793*997*i/rate);});
    const auto a=understandWav(tone);
    assert(a.frames==rate&&a.sampleRate==rate&&a.channels==2&&a.bits==16);
    assert(std::abs(a.peak-.5)<.0001&&std::abs(a.rms-.5/std::sqrt(2.))<.0001);
    assert(std::abs(a.crestDb-3.0103)<.01&&a.stereoCorrelation>.999&&a.sideFraction<1e-10);
    assert(a.bands[2]+a.bands[3]>.95&&!a.tempoBpm&&a.clippedSamples==0);
    const auto& d=a.spectral;
    assert(d.fftSize==8192&&d.activeWindows>=3&&d.resolutionHz<6);
    assert(std::abs(d.centroidHz-997)<4&&std::abs(d.rolloff85Hz-997)<15&&d.flatness<.01);
    assert(d.energyFractions[17]>.99&&d.peaks.size()>=1&&std::abs(d.peaks[0].hz-997)<2);
    assert(d.peaks[0].persistence>.9&&d.peaks[0].auditionCutDb>=-3&&d.peaks[0].auditionCutDb<=-1);
    auto normalized=[](const SpectralDetail& s){return std::accumulate(s.energyFractions.begin(),s.energyFractions.end(),s.outsideFraction);};
    assert(std::abs(normalized(d)-1)<1e-10);
    auto hum=understandWav(wav(rate,rate*2,1,16,1,[](unsigned i,unsigned){return .2*std::sin(2*3.141592653589793*50*i/rate);}));
    assert(!hum.spectral.peaks.empty()&&std::abs(hum.spectral.peaks[0].hz-50)<2);
    std::uint32_t rng=12345;
    auto noise=understandWav(wav(rate,rate*3,1,16,1,[&](unsigned,unsigned){rng^=rng<<13;rng^=rng>>17;rng^=rng<<5;return .4*(double(rng)/4294967295.*2-1);}));
    assert(noise.spectral.flatness>.8&&noise.spectral.peaks.empty());
    auto lowRate=understandWav(wav(8000,16000,1,16,1,[](unsigned i,unsigned){return .2*std::sin(2*3.141592653589793*440*i/8000);}));
    assert(!lowRate.spectral.covered[30]&&lowRate.spectral.covered[12]&&std::abs(normalized(lowRate.spectral)-1)<1e-10);
    auto highRate=understandWav(wav(192000,192000,1,32,3,[](unsigned i,unsigned){return .2*std::sin(2*3.141592653589793*30000*i/192000);}));
    assert(highRate.spectral.fftSize==32768&&highRate.spectral.outsideFraction>.99&&highRate.spectral.peaks.empty());
    const auto& steady=a.dynamics;
    assert(steady.windows==200&&steady.activeWindows==200&&steady.activeFraction==1);
    assert(std::abs(steady.p50Dbfs+9.0309)<.1&&steady.rangeDb<.1);
    assert(!steady.compression&&!steady.attackMs&&!steady.releaseMs&&steady.onsetCandidates==0);
    // Isolated amplitude envelope on a nonmusical 1 kHz test signal:
    // 100 ms linear rise, 120 ms hold, 150 ms fall, observed silence on both sides.
    auto envelope=understandWav(wav(rate,rate,1,16,1,[](unsigned i,unsigned){
        const double t=double(i)/rate-.2;
        double gain=0;
        if(t>=0&&t<.1)gain=t/.1;
        else if(t>=.1&&t<.22)gain=1.;
        else if(t>=.22&&t<.37)gain=(.37-t)/.15;
        return .5*gain*std::sin(2*3.141592653589793*1000*i/rate);
    }));
    const auto& ev=envelope.dynamics;
    assert(ev.completeEvents==1&&ev.attackMs&&ev.releaseMs&&ev.sustainMs);
    assert(std::abs(*ev.attackMs-80)<12&&std::abs(*ev.releaseMs-120)<12&&std::abs(*ev.sustainMs-195)<15);
    assert(ev.onsetCandidates>=1&&ev.activeFraction>.3&&ev.activeFraction<.4);
    auto step=understandWav(wav(rate,rate*3,1,16,1,[](unsigned i,unsigned){
        const auto amp=i>=rate&&i<rate*2?.4:.05;
        return amp*std::sin(2*3.141592653589793*1000*i/rate);
    }));
    assert(step.dynamics.compression&&step.dynamics.compression->ratio==2);
    assert(step.dynamics.p95Dbfs-step.dynamics.p50Dbfs>17&&step.dynamics.rangeDb>17);
    assert(!step.dynamics.attackMs&&step.dynamics.completeEvents==0);
    assert(step.dynamics.compression->thresholdDbfs>=-60&&step.dynamics.compression->thresholdDbfs<=-3);
    auto tiny=understandWav(wav(rate,100,1,16,1,[](unsigned,unsigned){return .1;}));
    assert(tiny.dynamics.windows==0&&!tiny.dynamics.compression&&!tiny.dynamics.attackMs);
    auto opposite=wav(44100,44100,2,24,1,[](unsigned i,unsigned ch){return (ch?-1:1)*.25*std::sin(2*3.141592653589793*80*i/44100);});
    auto b=understandWav(opposite);assert(b.stereoCorrelation<-.999&&b.sideFraction>.999&&b.bands[0]>.9);
    assert(b.spectral.energyFractions[6]>.95&&std::abs(b.spectral.centroidHz-80)<3);
    auto silence=understandWav(wav(44100,44100,1,32,1,[](unsigned,unsigned){return 0.;}));
    assert(silence.peak==0&&silence.rms==0&&!silence.tempoBpm&&silence.transients.empty());
    assert(silence.spectral.activeWindows==0&&silence.spectral.peaks.empty());
    assert(silence.dynamics.activeWindows==0&&!silence.dynamics.attackMs&&!silence.dynamics.compression);
    auto clicks=wav(rate,rate*6,1,16,1,[](unsigned i,unsigned){return i%24000<480?.5:0.;});
    const auto pulse=understandWav(clicks);assert(pulse.tempoBpm&&std::abs(*pulse.tempoBpm-120)<.01&&pulse.tempoConfidence>.99);
    const auto& rhythm=pulse.rhythmic;
    assert(rhythm.onsetSeconds.size()==11&&rhythm.medianIntervalMs&&rhythm.intervalMadMs);
    assert(std::abs(*rhythm.medianIntervalMs-500)<.01&&*rhythm.intervalMadMs<.01);
    assert(!rhythm.pulses.empty()&&std::abs(rhythm.pulses.front().bpm-120)<.1);
    assert(rhythm.pulses.front().alignment>.99&&rhythm.pulses.front().occupancy>.99&&!rhythm.alternatingRatio);
    assert(a.rhythmic.onsetSeconds.empty()&&a.rhythmic.pulses.empty()&&silence.rhythmic.pulses.empty());
    // Repeated nonmusical measurement clicks with a missing pulse.
    auto missing=understandWav(wav(rate,rate*8,1,16,1,[](unsigned i,unsigned){
        return i/24000!=6&&i%24000<480?.5:0.;
    }));
    assert(!missing.rhythmic.pulses.empty()&&std::abs(missing.rhythmic.pulses.front().bpm-120)<.1);
    assert(missing.rhythmic.pulses.front().occupancy<1&&missing.rhythmic.pulses.front().occupancy>.85);
    // Alternating 300/200 ms gaps (ratio 3:2) are measured, not labelled swing.
    auto alternating=understandWav(wav(rate,rate*8,1,16,1,[](unsigned i,unsigned){
        const auto pos=i%24000;return (pos<480||(pos>=14400&&pos<14880))?.5:0.;
    }));
    assert(alternating.rhythmic.alternatingRatio&&std::abs(*alternating.rhythmic.alternatingRatio-1.5)<.05);
    assert(!rhythm.alternatingRatio);
    const std::array<double,10> irregularTimes{.11,.29,.88,1.14,1.93,2.1,2.76,3.55,3.78,4.71};
    auto irregular=understandWav(wav(rate,rate*5,1,16,1,[&](unsigned i,unsigned){
        const double t=double(i)/rate;
        return std::any_of(irregularTimes.begin(),irregularTimes.end(),[&](double at){return t>=at&&t<at+.01;})?.5:0.;
    }));
    assert(irregular.rhythmic.onsetSeconds.size()==irregularTimes.size()&&irregular.rhythmic.pulses.empty()&&!irregular.rhythmic.alternatingRatio);
    auto nonInteger=understandWav(wav(44100,44100*25,1,16,1,[](unsigned i,unsigned){
        return std::fmod(double(i)/44100,60./137)<.012?.5:0.;
    }));
    assert(!nonInteger.rhythmic.pulses.empty()&&std::abs(nonInteger.rhythmic.pulses.front().bpm-137)<.3);
    assert(nonInteger.rhythmic.pulses.front().medianErrorMs<6);
    assert(audioUnderstandingPrompt(pulse,"Mix",false).find("Pulse candidate 120.00 BPM")!=std::string::npos);
    assert(rhythmicUnderstandingSummary(irregular.rhythmic,false).find("Pulse undetermined")!=std::string::npos);
    std::cout<<rhythmicUnderstandingSummary(rhythm,false)<<"\n"<<rhythmicUnderstandingSummary(alternating.rhythmic,false)<<"\n";
    // Aggregate pitch analysis on isolated laboratory tones, not a transcription.
    auto tuned=understandWav(wav(rate,rate,1,16,1,[](unsigned i,unsigned){
        return .4*std::sin(2*3.141592653589793*445*i/rate);
    }));
    const auto& pitch=tuned.tonal;
    assert(pitch.tonalWindows>=3&&pitch.fundamentalWindows==pitch.sampledWindows);
    assert(pitch.stableFundamentalHz&&std::abs(*pitch.stableFundamentalHz-445)<.35);
    assert(pitch.stableFundamentalCents&&std::abs(*pitch.stableFundamentalCents-1200*std::log2(445./440))<1.5);
    assert(pitch.pitchClassEnergy[9]>.99&&!pitch.keyCandidate);
    assert(!noise.tonal.stableFundamentalHz&&!noise.tonal.keyCandidate&&!silence.tonal.keyCandidate);
    assert(silence.tonal.sampledWindows==0&&tiny.tonal.sampledWindows==0);
    auto harmonic=understandWav(wav(44100,44100*2,2,24,1,[](unsigned i,unsigned ch){
        const double t=2*3.141592653589793*110*i/44100;
        return (ch?-1:1)*(.18*std::sin(t)+.24*std::sin(2*t)+.12*std::sin(3*t));
    }));
    assert(harmonic.tonal.stableFundamentalHz&&std::abs(*harmonic.tonal.stableFundamentalHz-110)<.4);
    assert(!harmonic.tonal.keyCandidate);
    const auto toneForMidi=[](int note){return 440*std::pow(2.,(note-69)/12.);};
    auto triad=understandWav(wav(rate,rate,1,16,1,[&](unsigned i,unsigned){
        const double t=2*3.141592653589793*i/rate;
        return .2*(std::sin(t*toneForMidi(60))+std::sin(t*toneForMidi(64))+std::sin(t*toneForMidi(67)));
    }));
    assert(!triad.tonal.stableFundamentalHz&&!triad.tonal.keyCandidate);
    assert(triad.tonal.pitchClassEnergy[0]>.25&&triad.tonal.pitchClassEnergy[4]>.25&&triad.tonal.pitchClassEnergy[7]>.25);
    // Stationary multisine calibration of the pitch-class scoring profile.
    constexpr std::array<int,7> calibrationNotes{60,64,67,74,77,81,83};
    constexpr std::array<double,7> calibrationAmps{.22,.16,.18,.10,.10,.10,.10};
    auto calibration=understandWav(wav(rate,rate,1,16,1,[&](unsigned i,unsigned){
        double x=0;const double t=2*3.141592653589793*i/rate;
        for(unsigned j=0;j<calibrationNotes.size();++j)x+=calibrationAmps[j]*std::sin(t*toneForMidi(calibrationNotes[j]));
        return x;
    }));
    std::cout<<tonalUnderstandingSummary(pitch,false)<<"\n"<<tonalUnderstandingSummary(calibration.tonal,false)<<"\n";
    assert(calibration.tonal.keyCandidate&&calibration.tonal.keyCandidate->pitchClass==0&&!calibration.tonal.keyCandidate->minor);
    assert(std::abs(std::accumulate(calibration.tonal.pitchClassEnergy.begin(),calibration.tonal.pitchClassEnergy.end(),0.)-1)<1e-10);
    constexpr std::array<int,7> minorCalibration{57,60,64,71,74,77,79};
    auto minorProfile=understandWav(wav(rate,rate,1,16,1,[&](unsigned i,unsigned){
        double x=0;const double t=2*3.141592653589793*i/rate;
        for(unsigned j=0;j<minorCalibration.size();++j)x+=calibrationAmps[j]*std::sin(t*toneForMidi(minorCalibration[j]));
        return x;
    }));
    assert(minorProfile.tonal.keyCandidate&&minorProfile.tonal.keyCandidate->pitchClass==9&&minorProfile.tonal.keyCandidate->minor);
    auto between=understandWav(wav(rate,rate,1,16,1,[](unsigned i,unsigned){
        return .4*std::sin(2*3.141592653589793*452*i/rate);
    }));
    assert(between.tonal.stableFundamentalHz&&between.tonal.tonalWindows==0&&!between.tonal.keyCandidate);
    assert(audioUnderstandingPrompt(tuned,"Mix",false).find("Stable fundamental candidate")!=std::string::npos);
    assert(tonalUnderstandingSummary(triad.tonal,false).find("Key undetermined")!=std::string::npos);
    // Timbre tests use nonmusical laboratory tones and noise bursts.
    std::cout<<timbreUnderstandingSummary(harmonic.timbre,false)<<"\n"<<dynamicUnderstandingSummary(harmonic.dynamics,false)<<"\n"<<rhythmicUnderstandingSummary(harmonic.rhythmic,false)<<"\n";
    assert(harmonic.timbre.family==AudioInstrumentFamily::sustainedHarmonicLike);
    assert(harmonic.timbre.richHarmonicFraction>.9&&harmonic.timbre.narrowEnergyFraction>.9);
    assert(!a.timbre.family&&!noise.timbre.family&&!silence.timbre.family);
    assert(silence.timbre.sampledWindows==0&&silence.timbre.melWindows==0&&!silence.timbre.meanMelChange);
    assert(a.timbre.melWindows==a.timbre.sampledWindows&&a.timbre.meanMelChange&&*a.timbre.meanMelChange<.01);
    assert(a.timbre.meanBandwidthHz<20&&noise.timbre.meanBandwidthHz>1000);
    assert(lowRate.timbre.melUpperHz==4000&&!lowRate.timbre.family);
    auto testMfcc=[&](double amp){return understandWav(wav(rate,rate,1,32,3,[&](unsigned i,unsigned){
        return amp*std::sin(2*3.141592653589793*997*i/rate);
    }));};
    const auto mfcc1=testMfcc(.3),mfcc2=testMfcc(.1);
    for(unsigned k=0;k<12;++k)assert(std::abs(mfcc1.timbre.meanMfcc[k]-mfcc2.timbre.meanMfcc[k])<.001);
    std::uint32_t burstRng=13579;
    auto burst=understandWav(wav(rate,rate*4,1,16,1,[&](unsigned i,unsigned){
        burstRng^=burstRng<<13;burstRng^=burstRng>>17;burstRng^=burstRng<<5;
        const double t=double(i%24000)/rate;
        return t>=.1&&t<.16?.4*(double(burstRng)/4294967295.*2-1):0.;
    }));
    auto pluck=understandWav(wav(rate,rate*4,1,16,1,[](unsigned i,unsigned){
        const double t=double(i%24000)/rate-.05;
        const double phase=2*3.141592653589793*220*i/rate;
        double gain=0;
        if(t>=0&&t<.015)gain=t/.015;
        else if(t>=.015&&t<.06)gain=1;
        else if(t>=.06&&t<.21)gain=(.21-t)/.15;
        return gain*(.22*std::sin(phase)+.17*std::sin(2*phase)+.10*std::sin(3*phase));
    }));
    std::cout<<timbreUnderstandingSummary(harmonic.timbre,false)<<"\n"<<timbreUnderstandingSummary(burst.timbre,false)<<"\n"<<dynamicUnderstandingSummary(burst.dynamics,false)<<"\n"<<timbreUnderstandingSummary(pluck.timbre,false)<<"\n"<<dynamicUnderstandingSummary(pluck.dynamics,false)<<"\n";
    assert(burst.timbre.family==AudioInstrumentFamily::unpitchedPercussionLike);
    assert(pluck.timbre.family==AudioInstrumentFamily::pluckedOrStruckLike);
    assert(audioUnderstandingSummary(pluck,false).find("MFCC c1-c12")!=std::string::npos);
    assert(audioUnderstandingPrompt(pluck,"Mix",false).find("possible plucked/struck harmonic source")!=std::string::npos);
    assert(audioUnderstandingPrompt(pluck,"Mix",false).find("MFCC c1-c12")==std::string::npos);
    // Actual DSP decomposition: isolated nonmusical sinus and impulse.
    auto separated=separateWav(tone);
    assert(separated.frames==rate&&separated.channels==2&&separated.sampleRate==rate&&separated.fftSize==2048);
    assert(separated.rms[0]>.90*separated.inputRms&&separated.rms[1]<.15*separated.inputRms);
    assert(separated.maxReconstructionError<1e-7);
    auto impulse=wav(rate,rate,1,16,1,[](unsigned i,unsigned){return i==rate/2?.8:0.;});
    const auto impulsive=separateWav(impulse);
    assert(impulsive.rms[1]>.95*impulsive.inputRms&&impulsive.rms[0]<.05*impulsive.inputRms);
    auto mixture=wav(rate,rate,2,32,3,[](unsigned i,unsigned ch){
        return (ch?-1:1)*(.15*std::sin(2*3.141592653589793*997*i/rate)+(i==rate/2?.6:0.));
    });
    auto mixSeparation=separateWav(mixture);
    auto floatAt=[](const std::vector<std::uint8_t>& b,std::size_t offset){
        std::uint32_t x=0;for(unsigned k=0;k<4;++k)x|=std::uint32_t(b[offset+k])<<(8*k);
        return std::bit_cast<float>(x);
    };
    for(const auto& b:mixSeparation.wav)assert(b.size()==58+rate*8&&understandWav(b).frames==rate);
    for(std::size_t i=0;i<rate*2;++i){
        double sum=0;for(const auto& b:mixSeparation.wav)sum+=floatAt(b,58+4*i);
        assert(std::abs(sum-floatAt(mixture,44+4*i))<1e-7);
        if(i%2==0)for(const auto& b:mixSeparation.wav)assert(std::abs(floatAt(b,58+4*i)+floatAt(b,58+4*(i+1)))<1e-7);
    }
    const auto silentSeparation=separateWav(wav(8000,80,1,16,1,[](unsigned,unsigned){return 0.;}));
    assert(silentSeparation.maxReconstructionError==0&&silentSeparation.rms[0]==0&&silentSeparation.rms[1]==0&&silentSeparation.rms[2]==0);
    rejects([&]{separateWav(wav(8000,8000*31,1,16,1,[](unsigned,unsigned){return 0.;}));});
    std::atomic_bool canceledSeparation{true};bool separationStopped=false;
    try{separateWav(tone,&canceledSeparation);}catch(const std::runtime_error&){separationStopped=true;}
    assert(separationStopped);
    const auto sepParent=std::filesystem::temp_directory_path()/("nexus-separation-test-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    assert(std::filesystem::create_directory(sepParent));
    struct SepCleanup{std::filesystem::path p;~SepCleanup(){std::error_code e;std::filesystem::remove_all(p,e);}} sepCleanup{sepParent};
    const auto inputPath=sepParent/"input.wav";
    {std::ofstream f(inputPath,std::ios::binary);f.write(reinterpret_cast<const char*>(mixture.data()),mixture.size());assert(f.good());}
    assert(separateWavFile(inputPath).wav==mixSeparation.wav);
    const auto folder=exportSeparatedAudio(mixSeparation,sepParent);
    const auto folder2=exportSeparatedAudio(mixSeparation,sepParent);
    assert(folder!=folder2&&std::filesystem::is_regular_file(folder/"03-Residual.wav")&&std::filesystem::is_regular_file(folder/"manifest.txt"));
    std::ifstream originalFile(inputPath,std::ios::binary);const std::vector<std::uint8_t> untouched((std::istreambuf_iterator<char>(originalFile)),{});assert(untouched==mixture);
    assert(sourceSeparationPrompt(mixSeparation,false).find("not neural vocal/bass/drum")!=std::string::npos);
    std::cout<<sourceSeparationSummary(separated,false)<<"\n"<<sourceSeparationSummary(impulsive,false)<<"\n"<<sourceSeparationSummary(mixSeparation,false)<<"\n";
    // Structural fixtures use stationary laboratory signals, not songs.
    auto structureSignal=[&](bool quietMiddle,bool levelOnly){
        return understandWav(wav(rate,rate*9,2,16,1,[&](unsigned i,unsigned ch){
            const auto part=i/(rate*3);
            const auto hz=part==1&&!levelOnly?2400.:300.;
            const auto amp=part==1?(quietMiddle?0.:(levelOnly?.012:.3)):.3;
            return (ch?-1:1)*amp*std::sin(2*3.141592653589793*hz*i/rate);
        }));
    };
    const auto aba=structureSignal(false,false),quiet=structureSignal(true,false),levelChange=structureSignal(false,true);
    auto checkCoverage=[](const AudioUnderstanding& v){
        const auto& d=v.structure;
        assert(!d.segments.empty()&&d.segments.size()<=32&&d.blockCount>=1&&d.blockCount<=160&&d.spectralWindows<=192);
        std::uint64_t cursor=0;double sum=0;unsigned snapshots=0;
        for(const auto& part:d.segments){
            assert(part.startFrame==cursor&&part.endFrame>cursor&&part.endFrame<=v.frames);
            assert(std::isfinite(part.rms)&&part.rms>=0&&part.activeFraction>=0&&part.activeFraction<=1);
            assert(part.changeScore>=0&&part.changeScore<=1&&part.similarityGroup>=1&&part.similarityGroup<=d.segments.size());
            sum+=part.rms*part.rms*(part.endFrame-part.startFrame);
            snapshots+=part.spectralWindows;cursor=part.endFrame;
        }
        assert(cursor==v.frames&&snapshots==d.spectralWindows);
        assert(std::abs(std::sqrt(sum/v.frames)-v.rms)<1e-10);
    };
    for(const auto* v:std::array<const AudioUnderstanding*,7>{&aba,&quiet,&levelChange,&a,&silence,&tiny,&pulse})checkCoverage(*v);
    std::cout<<structureUnderstandingSummary(aba.structure,rate,false)<<"\n"<<structureUnderstandingSummary(quiet.structure,rate,false)<<"\n"<<structureUnderstandingSummary(levelChange.structure,rate,false)<<"\n";
    for(const auto* v:{&aba,&quiet,&levelChange}){
        const auto& seg=v->structure.segments;
        assert(seg.size()==3);
        assert(std::abs(double(seg[1].startFrame)/rate-3)<.8&&std::abs(double(seg[2].startFrame)/rate-6)<.8);
        assert(seg[0].similarityGroup==seg[2].similarityGroup&&seg[0].similarityGroup!=seg[1].similarityGroup);
    }
    assert(quiet.structure.segments[1].quietLike&&!quiet.structure.segments[0].quietLike);
    assert(a.structure.segments.size()==1&&silence.structure.segments.size()==1&&silence.structure.segments[0].quietLike);
    assert(pulse.structure.segments.size()==1);
    auto nonAligned=understandWav(wav(44100,44100*4+17,1,16,1,[](unsigned i,unsigned){return .2*std::sin(2*3.141592653589793*320*i/44100);}));
    checkCoverage(nonAligned);assert(nonAligned.structure.segments.size()==1);
    assert(audioUnderstandingPrompt(aba,"Mix",false).find("Acoustic structure")!=std::string::npos);
    assert(structureUnderstandingSummary(aba.structure,rate,false).find("not certified verse/chorus")!=std::string::npos);
    // Context is independent, abstains on missing evidence and excludes quiet recurrence.
    using Agreement=AudioContextAgreement;
    const auto contextABA=interpretAudioContext(aba);
    assert(contextABA.usableAudio&&!contextABA.referencePresent&&contextABA.activeSections==3&&contextABA.recurringGroups==1);
    assert(interpretAudioContext(quiet).quietSections==1);
    AudioContextReference ref;ref.constantBpm=120;ref.key=AudioTonalCandidate{0,false,.8,.1};
    assert(interpretAudioContext(pulse,ref).pulse==Agreement::compatible);
    assert(interpretAudioContext(silence,ref).pulse==Agreement::undetermined);
    assert(interpretAudioContext(silence,ref).key==Agreement::undetermined);
    assert(interpretAudioContext(a,ref).pulse==Agreement::undetermined);
    auto evidence=pulse;evidence.rhythmic.pulses.clear();evidence.tempoBpm=60;evidence.tempoConfidence=.9;
    evidence.tonal.keyCandidate=AudioTonalCandidate{0,false,.8,.1};
    assert(interpretAudioContext(evidence,ref).pulse==Agreement::subdivisionCompatible);
    assert(interpretAudioContext(evidence,ref).key==Agreement::compatible);
    evidence.tempoBpm=90;evidence.tonal.keyCandidate->minor=true;
    assert(interpretAudioContext(evidence,ref).pulse==Agreement::differentCandidates);
    assert(interpretAudioContext(evidence,ref).key==Agreement::differentCandidates);
    evidence.rhythmic.pulses.push_back({120,0,1,1,0});
    assert(interpretAudioContext(evidence,ref).pulse==Agreement::compatible);
    assert(interpretAudioContext(evidence).key==Agreement::undetermined);
    const std::array<MusicalNote,1> notes{{{60,90,0,960}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    const std::array<TempoEvent,2> variable{{{0,500000},{480,600000}}};
    assert(!audioContextReference(analyzeMusic(notes,480)).constantBpm);
    assert(audioContextReference(analyzeMusic(notes,480,{}, {},tempos)).constantBpm==120);
    assert(!audioContextReference(analyzeMusic(notes,480,{}, {},variable)).constantBpm);
    assert(!audioContextReference(analyzeMusic(notes,480)).key);
    assert(audioContextSummary(evidence,ref,false).find("identity and synchronization not established")!=std::string::npos);
    assert(audioContextSummary(silence,ref,true).find("indéterminé")!=std::string::npos);
    assert(audioContextPrompt(evidence,ref,"Explain",false).find("No transcription")!=std::string::npos);
    assert(audioContextPrompt(evidence,ref,"Explain",false).find("MIDI 120.00 BPM")!=std::string::npos);
    assert(audioContextPrompt(aba,{},"Mix",true).find("Aucune référence MIDI")!=std::string::npos);
    rejects([&]{audioContextPrompt(a,{},std::string(1001,'x'));});
    // Final software gate: fail closed on invalid aggregate results or fabricated stem metadata.
    for(const auto* v:std::array<const AudioUnderstanding*,7>{&a,&silence,&tiny,&pulse,&aba,&highRate,&lowRate})validateAudioUnderstanding(*v);
    auto invalidEvidence=a;invalidEvidence.structure.segments[0].endFrame--;
    rejects([&]{validateAudioUnderstanding(invalidEvidence);});
    invalidEvidence=a;invalidEvidence.tonal.keyCandidate=AudioTonalCandidate{12,false,.8,.1};
    rejects([&]{validateAudioUnderstanding(invalidEvidence);});
    invalidEvidence=a;invalidEvidence.spectral.energyFractions[0]=std::numeric_limits<double>::quiet_NaN();
    rejects([&]{validateAudioUnderstanding(invalidEvidence);});
    invalidEvidence=a;invalidEvidence.rms=a.peak+1;
    rejects([&]{validateAudioUnderstanding(invalidEvidence);});
    validateAudioSeparation(mixSeparation);validateAudioSeparation(silentSeparation);
    auto badStorage=mixSeparation;badStorage.rms[0]+=1;
    rejects([&]{validateAudioSeparation(badStorage);});
    badStorage=mixSeparation;badStorage.inputRms+=1;
    rejects([&]{exportSeparatedAudio(badStorage,sepParent);});
    badStorage=mixSeparation;badStorage.wav[0][58]=0;badStorage.wav[0][59]=0;
    badStorage.wav[0][60]=0xc0;badStorage.wav[0][61]=0x7f; // float NaN
    rejects([&]{exportSeparatedAudio(badStorage,sepParent);});
    assert(!std::filesystem::exists(sepParent/"Nexus-Separation-3"));
    bool exportCancelled=false;
    try{exportSeparatedAudio(mixSeparation,sepParent,&canceledSeparation);}catch(const std::runtime_error&){exportCancelled=true;}
    assert(exportCancelled&&!std::filesystem::exists(sepParent/"Nexus-Separation-3"));
    rejects([&]{understandWavFile(sepParent);});
    rejects([&]{separateWavFile(sepParent);});
    auto clipped=understandWav(wav(rate,1024,1,32,3,[](unsigned,unsigned){return 1.25;}));
    assert(clipped.clippedSamples==1024&&clipped.peak==1.25);
    for(auto invalid:{std::numeric_limits<double>::quiet_NaN(),std::numeric_limits<double>::infinity(),17.}){
        auto bad=wav(rate,1024,1,32,3,[&](unsigned,unsigned){return invalid;});
        rejects([&]{understandWav(bad);});
    }
    auto bad=tone;bad[4]^=1;rejects([&]{understandWav(bad);});
    bad=tone;bad[22]=3;rejects([&]{understandWav(bad);});
    bad=tone;bad[40]^=1;rejects([&]{understandWav(bad);});
    bad=tone;bad.pop_back();rejects([&]{understandWav(bad);});
    // Unknown odd-length RIFF chunks with mandatory padding.
    auto padded=tone;const std::vector<std::uint8_t> chunk{'J','U','N','K',1,0,0,0,42,0};
    padded.insert(padded.begin()+36,chunk.begin(),chunk.end());
    auto size=unsigned(padded.size()-8);for(unsigned i=0;i<4;++i)padded[4+i]=static_cast<std::uint8_t>(size>>(8*i));
    assert(understandWav(padded).rms==a.rms);
    const auto path=std::filesystem::temp_directory_path()/("nexus-understanding-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count())+".wav");
    struct Cleanup{std::filesystem::path p;~Cleanup(){std::error_code e;std::filesystem::remove(p,e);}} cleanup{path};
    {std::ofstream f(path,std::ios::binary);f.write(reinterpret_cast<const char*>(tone.data()),tone.size());assert(f.good());}
    assert(understandWavFile(path).rms==a.rms);
    std::ifstream in(path,std::ios::binary);const std::vector<std::uint8_t> actual((std::istreambuf_iterator<char>(in)),{});assert(actual==tone);
    std::atomic_bool cancel{true};bool stopped=false;try{understandWavFile(path,&cancel);}catch(const std::runtime_error&){stopped=true;}assert(stopped);
    assert(audioUnderstandingPrompt(a,"Mix",true).find("Réponds en français")!=std::string::npos);
    assert(audioUnderstandingPrompt(pulse,"Mix",false).find("120.00")!=std::string::npos);
    rejects([&]{audioUnderstandingPrompt(a,std::string(1001,'x'));});
    assert(audioUnderstandingPrompt(a,"Mix",false).find("Persistent narrow peaks")!=std::string::npos);
    assert(audioUnderstandingPrompt(a,"Mix",false).find("no automatic correction")!=std::string::npos);
    assert(audioUnderstandingPrompt(a,"Mix",false).find("Temporal dynamics")!=std::string::npos);
    assert(audioUnderstandingPrompt(step,"Mix",false).find("Compression audition only")!=std::string::npos);
    std::cout<<dynamicUnderstandingSummary(ev,false)<<"\n"<<dynamicUnderstandingSummary(step.dynamics,false)<<"\n";
    std::cout<<audioUnderstandingSummary(a,false)<<"\n"<<audioUnderstandingSummary(pulse,false)<<"\n";
}
