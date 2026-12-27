#include <cmath>
// Prevent the Windows SDK min/max macros from rewriting std::min/std::max.
#if defined(_WIN32) && !defined(NOMINMAX)
#define NOMINMAX
#endif
#include <algorithm>
#include "nexus/GgufModel.h"
#include "nexus/MusicalGeneration.h"
#include "nexus/AudioGeneration.h"
#include "nexus/AudioUnderstanding.h"
#include "nexus/MultimodalIntelligence.h"
#include "nexus/MultimodalMemory.h"
#include "nexus/MultimodalLearning.h"
#include "nexus/MultimodalPersonalization.h"
#include "nexus/MultimodalAdaptive.h"
#include "nexus/MultimodalDecision.h"
#include <chrono>
#include <iostream>
#include <filesystem>
#include <array>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#if defined(min) || defined(max)
#error "Windows min/max macros must be disabled for the GGUF qualification test."
#endif
#else
#include <sys/resource.h>
#endif
using Clock=std::chrono::steady_clock;
double seconds(Clock::time_point t){return std::chrono::duration<double>(Clock::now()-t).count();}
unsigned long long peakBytes(){
#ifdef _WIN32
 PROCESS_MEMORY_COUNTERS p{};p.cb=sizeof(p);
 return GetProcessMemoryInfo(GetCurrentProcess(),&p,sizeof(p))?p.PeakWorkingSetSize:0;
#else
 rusage r{};if(getrusage(RUSAGE_SELF,&r)!=0)return 0;
#ifdef __APPLE__
 return r.ru_maxrss;
#else
 return static_cast<unsigned long long>(r.ru_maxrss)*1024;
#endif
#endif
}
int main(int argc,char** argv){
 std::cout << std::unitbuf;
 if(argc!=3&&argc!=4)return 2;
 const std::string_view profile=argc==4?argv[3]:"full";
 const bool shortRun=profile!="full";
 const bool contextRun=profile!="ci-generation";
 const bool generationRun=profile!="ci-context";
 if(profile!="full"&&profile!="ci-short"&&profile!="ci-context"&&profile!="ci-generation")return 2;
 std::string mode=argv[2];if(mode!="cpu"&&mode!="auto")return 2;
 try{
 auto cancel=std::make_shared<std::atomic_bool>(false);
 const auto compute=mode=="cpu"?nexus::ComputeMode::cpu:nexus::ComputeMode::automatic;
 std::cout<<"profile="<<profile<<" mode="<<mode<<" gpu_supported="<<nexus::gpuOffloadAvailable()<<"\n";
 if(contextRun){
 size_t tokens=0;double first=0;Clock::time_point start;
 auto model=nexus::makeGgufModel(cancel,[&](std::string_view){if(++tokens==1)first=seconds(start);},compute,shortRun?16:256);
 std::cout<<"max_tokens="<<(shortRun?16:256)<<"\n";
 std::cout<<"LOAD_START\n";
 auto t=Clock::now();model->load(std::filesystem::u8path(argv[1]));
 std::cout<<"mode="<<mode<<" gpu_supported="<<nexus::gpuOffloadAvailable()<<" load_s="<<seconds(t)<<"\n";
 const std::array<std::pair<const char*,const char*>,4> prompts{{
 {"orchestrator","Suggest a playable orchestration for this MIDI context."},{"arranger","Suggest an eight bar rock arrangement."},{"mix","Explain bass and kick masking."},{"mentor","Explain MIDI velocity in French."}}};
 const std::array<nexus::MusicalNote,14> midi{{
    {64,90,0,480,1,0,40},{67,90,0,480},{71,90,0,480},{72,90,0,480},
    {48,80,480,600},{52,80,480,600},{55,80,480,600},
    {60,90,480,120},{62,90,600,120},{64,90,720,120},
    {36,100,0,60,10,1},{38,80,160,60,10,1},{42,70,320,60,10,1},
    {64,90,0,480,2,2,56}}};
 const std::array<nexus::MeterSignature,1> meters{{{0,4,4}}};
 const std::array<nexus::ExpressionEvent,5> expression{{
    {0,0,1,nexus::ExpressionEventKind::controlChange,11,45},
    {200,0,1,nexus::ExpressionEventKind::controlChange,11,90},
    {100,0,1,nexus::ExpressionEventKind::pitchBend,0,8192},
    {240,0,1,nexus::ExpressionEventKind::channelPressure,0,32},
    {360,0,1,nexus::ExpressionEventKind::polyPressure,64,50}}};
 const std::array<nexus::TempoEvent,1> tempos{{{0,500000}}};
 const auto music=nexus::analyzeMusic(midi,480,meters,expression,tempos);
 if(music.harmony.chords.empty()||music.harmony.chords[0].candidates.empty()||
    music.harmony.chords[0].candidates[0]!="Cmaj7/E")throw std::runtime_error("Harmonic context mismatch");
 if(music.melody.passingCandidates!=1||music.melody.stepResolutions!=1)
    throw std::runtime_error("Melodic context mismatch");
 if(music.rhythm.percussionNotes!=3||music.notes!=11||music.rhythm.subdivision!=12||
    music.rhythm.meters.size()!=1)throw std::runtime_error("Rhythmic context mismatch");
 if(music.arrangement.tracks!=3||music.arrangement.laneCount!=3||music.arrangement.percussionLanes!=1||
    music.arrangement.peakSimultaneousLanes!=3)throw std::runtime_error("Arrangement context mismatch");
 if(music.orchestration.pitchedLanes!=2||music.orchestration.alignedUnisons!=1||music.orchestration.knownProgramNotes!=2)
    throw std::runtime_error("Orchestration context mismatch");
 if(music.expression.controlEvents!=2||music.expression.pitchBendEvents!=1||
    music.expression.channelPressureEvents!=1||music.expression.polyPressureEvents!=1)
    throw std::runtime_error("Expression context mismatch");
 if(music.style.minBpm!=120.0||!music.style.tempoKnownThroughout||music.style.sufficientMaterial||!music.style.candidates.empty())
    throw std::runtime_error("Style context mismatch");
 std::vector<nexus::MusicalNote> dance;
 for(int beat=0;beat<12;++beat){
    dance.push_back({36,100,beat*480,120,10,1});
    dance.push_back({42,100,beat*480+240,120,10,1});
 }
 const auto styleMusic=nexus::analyzeMusic(dance,480,meters,{},tempos);
 if(styleMusic.style.candidates.size()!=1||styleMusic.style.candidates[0].profile!="dance-like")
    throw std::runtime_error("Style candidate mismatch");
 const auto hasReason=[](const auto& c,nexus::ReasoningKind kind){
    for(auto& f:c.reasoning.findings)if(f.kind==kind)return true;
    return false;
 };
 if(!hasReason(music,nexus::ReasoningKind::chordDoubling)||
    !hasReason(music,nexus::ReasoningKind::melodicResolution)||
    !hasReason(styleMusic,nexus::ReasoningKind::styleAndExpression))
    throw std::runtime_error("Reasoning evidence mismatch");
 std::string lockInstruction="Review the MIDI excerpt in detail. ";
 for(int i=0;i<18;++i)lockInstruction+="Separate MIDI facts from recommendations and explain limitations. ";
 const auto lockPrompt=nexus::musicalPrompt(lockInstruction,"mix",music);
 if(!lockPrompt.starts_with(lockInstruction)||lockPrompt.find("Compact MIDI summary")==std::string::npos||
    lockPrompt.find("Cross-domain MIDI reasoning")==std::string::npos)
    throw std::runtime_error("Final lock prompt mismatch");
 for(int round=0;round<3;++round)for(auto [agent,prompt]:prompts){
 std::cout<<"GENERATION_START round="<<round<<" agent="<<agent<<"\n";
 const bool contextual=round==0&&std::string_view(agent)=="orchestrator";
 const bool styleContextual=round==0&&std::string_view(agent)=="arranger";
 const bool lockContextual=round==0&&std::string_view(agent)=="mix";
 const auto request=lockContextual?lockPrompt:contextual?nexus::musicalPrompt(prompt,agent,music):
    styleContextual?nexus::musicalPrompt("Describe the observed style cues and their limitations.",agent,styleMusic):std::string(prompt);
 if(contextual&&request.find("Recognized chord with aligned cross-lane unison")==std::string::npos)
    throw std::runtime_error("Orchestration reasoning omitted from prompt");
 if(styleContextual&&request.find("Dance-like cues plus a uniform percussion lane")==std::string::npos)
    throw std::runtime_error("Style reasoning omitted from prompt");
 tokens=0;first=0;start=Clock::now();auto output=model->infer(request,agent);auto elapsed=seconds(start);
 if(output.empty()||!tokens)throw std::runtime_error("Empty inference");
 if(contextual)std::cout<<"MUSICAL_CONTEXT_GENERATION_PASS; HARMONIC_CONTEXT_GENERATION_PASS; MELODIC_CONTEXT_GENERATION_PASS; RHYTHMIC_CONTEXT_GENERATION_PASS; ARRANGEMENT_CONTEXT_GENERATION_PASS; ORCHESTRATION_CONTEXT_GENERATION_PASS; EXPRESSION_CONTEXT_GENERATION_PASS\n";
 if(styleContextual)std::cout<<"STYLE_CONTEXT_GENERATION_PASS; REASONING_CONTEXT_GENERATION_PASS\n";
 if(lockContextual)std::cout<<"MUSICAL_FINAL_LOCK_GENERATION_PASS\n";
 std::cout<<"round="<<round<<" agent="<<agent<<" tokens="<<tokens<<" first_s="<<first<<" elapsed_s="<<elapsed<<" tokens_per_s="<<tokens/elapsed<<" peak_process_bytes="<<peakBytes()<<"\n"<<output<<"\n";
 }
 cancel->store(true);bool rejected=false;try{model->infer("Test cancellation","composer");}catch(const std::exception&){rejected=true;}
 if(!rejected)throw std::runtime_error("Cancellation failed");
 model.reset();
 auto mid=std::make_shared<std::atomic_bool>(false);
 size_t midTokens=0;
 auto interruptible=nexus::makeGgufModel(mid,[&](std::string_view){++midTokens;mid->store(true);},compute,16);
 interruptible->load(std::filesystem::u8path(argv[1]));
 rejected=false;try{interruptible->infer("Suggest three chords in C major.","composer");}catch(const std::exception&){rejected=true;}
 if(!rejected||midTokens!=1)throw std::runtime_error("Mid-generation cancellation failed");
 mid->store(false);
 rejected=false;try{interruptible->load(std::filesystem::path{});}catch(const std::exception&){rejected=true;}
 if(!rejected)throw std::runtime_error("Invalid model reload accepted");
 rejected=false;try{interruptible->infer("Test stale model","composer");}catch(const std::exception&){rejected=true;}
 if(!rejected||midTokens!=1)throw std::runtime_error("Previous model retained after failed reload");
 std::cout<<"FAILED_RELOAD_PASS; MID_CANCEL_PASS; PRE_CANCEL_PASS; CONTEXT_STAGE_PASS\n";
 }
 if(generationRun){
    cancel->store(false);
    std::cout<<"NEURAL_SCORE_GENERATION_START\n"<<std::flush;
    const auto generationStart=Clock::now();
    auto gen=nexus::makeGgufGenerationModel(cancel,compute);
    gen->load(std::filesystem::u8path(argv[1]));
    auto score=gen->infer(nexus::generationPrompt("Original sixteen-bar C minor arrangement, 120 BPM, enriched chords, melodic rests, swung drums and tom fills. Contrast intro, verse, chorus and outro, choose strings, winds and brass layers and registers; vary expression, phrasing, dynamics and modulation; use original jazz-funk and cinematic style contrasts; compare alternate motif orders for each musical goal.","composer"),"composer");
    gen.reset();
    std::cout<<"NEURAL_SCORE_OUTPUT\n"<<score<<"\n";
    auto plan=nexus::parseGenerationPlan(score);
    if(plan.protocolVersion!=9||!plan.arrangement||!plan.orchestration||!plan.expression||!plan.style||!plan.reasoning)throw std::runtime_error("Neural arrangement protocol mismatch");
    auto source=plan;source.protocolVersion=4;source.arrangement.reset();source.orchestration.reset();source.expression.reset();source.style.reset();source.reasoning.reset();
    auto generated=nexus::renderGeneration(source);
    for(int tick=0;tick<7680;tick+=960){
        std::size_t count=0;
        for(auto n:generated.notes)if(n.track==1&&n.start==tick&&n.duration==960)++count;
        if(count<3||count>5)throw std::runtime_error("Neural harmonic segment mismatch");
    }
    const auto melody=nexus::analyzeGeneratedMelody(plan);
    std::size_t renderedMelody=0;std::int64_t lastMelodyEnd=0;
    for(auto n:generated.notes)if(n.track==3){
        if(n.start<lastMelodyEnd||n.duration<=0||n.pitch<48||n.pitch>95)throw std::runtime_error("Neural melodic event mismatch");
        lastMelodyEnd=n.start+n.duration;++renderedMelody;
    }
    if(melody.notes<8||melody.notes>32||renderedMelody!=melody.notes||
       melody.chordTones+melody.nonChordTones!=melody.notes)throw std::runtime_error("Neural melodic analysis mismatch");
    const auto rhythm=nexus::analyzeGeneratedRhythm(plan);
    std::size_t drumCount=0,expectedDrums=0;
    for(auto n:generated.notes)if(n.track==4)++drumCount;
    for(std::size_t bar=0;bar<4;++bar){
        const auto& b=plan.bars[bar];const auto& d=*b.drums;
        for(std::size_t beat=0;beat<4;++beat){
            auto code=d.beats[beat];
            const std::array<int,4> masks{code.kick,code.snare,code.hat,code.tom};
            const std::array<int,4> pitches{36,38,42,45};
            const int accent=code.dynamics==1?12:0;
            const std::array<int,4> velocities{b.velocity+accent,code.dynamics==2?b.velocity-35:b.velocity-5+accent,
                b.velocity-20+accent,b.velocity-10+accent};
            for(std::size_t lane=0;lane<4;++lane)for(int slot=0;slot<4;++slot){
                if(!(masks[lane]&(1<<slot)))continue;
                ++expectedDrums;
                const auto tick=static_cast<int>(bar)*1920+static_cast<int>(beat)*480+slot*120+(slot%2?d.swing*20:0);
                std::size_t hits=0;
                for(auto n:generated.notes)if(n.track==4&&n.channel==10&&n.pitch==pitches[lane]&&n.start==tick&&
                    n.duration==60&&n.velocity==velocities[lane])++hits;
                if(hits!=1)throw std::runtime_error("Neural drum event mapping mismatch");
                if(lane==0&&b.rhythm==3){
                    std::size_t bassHits=0;
                    for(auto n:generated.notes)if(n.track==2&&n.channel==2&&n.start==tick)++bassHits;
                    if(bassHits!=1)throw std::runtime_error("Neural kick/bass synchronization mismatch");
                }
            }
        }
    }
    if(drumCount!=expectedDrums||drumCount<4||drumCount>256||
       rhythm.kicks+rhythm.snares+rhythm.hats+rhythm.toms!=drumCount)
        throw std::runtime_error("Neural rhythmic analysis mismatch");
    auto midiBytes=nexus::encodeGeneratedMidi(generated);
    const std::array<nexus::MeterSignature,1> gm{{{0,4,4}}};
    const std::array<nexus::TempoEvent,1> gt{{{0,60000000/plan.bpm}}};
    auto context=nexus::analyzeMusic(generated.notes,generated.ppq,gm,{},gt);
    if(midiBytes.size()<100||context.arrangement.laneCount!=4||context.endTick!=7680)
        throw std::runtime_error("Neural MIDI generation mismatch");
    auto formPlan=plan;formPlan.protocolVersion=5;formPlan.orchestration.reset();formPlan.expression.reset();formPlan.style.reset();formPlan.reasoning.reset();
    auto arranged=nexus::renderGeneration(formPlan);
    auto form=nexus::analyzeGeneratedArrangement(plan);
    if(arranged.endTick!=30720||arranged.sections.size()!=4||form.bars!=16||form.sections!=4)
        throw std::runtime_error("Neural arrangement dimensions mismatch");
    std::size_t expectedNotes=0;int target=0;
    for(std::size_t i=0;i<4;++i){
        const auto& section=(*plan.arrangement)[i];
        if(arranged.sections[i].tick!=static_cast<int>(i)*7680||arranged.sections[i].role!=section.role)
            throw std::runtime_error("Neural arrangement marker mismatch");
        for(auto cell:section.cells){
            for(auto n:generated.notes){
                if(n.start/1920!=cell.sourceBar||!(cell.layers&(1<<(n.track-1))))continue;
                ++expectedNotes;
                const auto tick=n.start%1920+target*1920;
                const auto velocity=std::clamp(n.velocity+(section.energy-1)*12,1,127);
                std::size_t matches=0;
                for(auto e:arranged.notes)if(e.start==tick&&e.duration==n.duration&&e.velocity==velocity&&
                    e.track==n.track&&e.channel==n.channel&&e.pitch==n.pitch&&e.program==n.program)++matches;
                if(matches!=1)throw std::runtime_error("Neural arrangement note mapping mismatch");
            }
            ++target;
        }
    }
    auto arrangedMidi=nexus::encodeGeneratedMidi(arranged);
    if(arranged.notes.size()!=expectedNotes||arranged.notes.empty()||arrangedMidi.size()<100)
        throw std::runtime_error("Neural arrangement export mismatch");
    auto orchPlan=plan;orchPlan.protocolVersion=6;orchPlan.expression.reset();orchPlan.style.reset();orchPlan.reasoning.reset();
    auto orchestra=nexus::renderGeneration(orchPlan);
    if(!orchestra.trackPrograms||orchestra.endTick!=30720||orchestra.sections.size()!=4)
        throw std::runtime_error("Neural orchestration dimensions mismatch");
    constexpr std::array<int,7> channels{1,2,3,10,4,5,6};
    constexpr std::array<int,6> tracks{1,2,3,5,6,7};
    const auto& orchestration=*plan.orchestration;
    auto instrument=[&](int track){
        auto it=std::find(tracks.begin(),tracks.end(),track);
        return nexus::orchestralInstrument(track,orchestration.choices[static_cast<std::size_t>(it-tracks.begin())]);
    };
    for(auto track:tracks)if((*orchestra.trackPrograms)[track-1]!=instrument(track).program)
        throw std::runtime_error("Neural orchestration program mismatch");
    std::size_t expectedOrchestra=0,extraNotes=0;target=0;
    for(std::size_t i=0;i<4;++i){
        auto section=(*plan.arrangement)[i];auto o=orchestration.sections[i];
        for(auto cell:section.cells){
            for(auto n:generated.notes){
                if(n.start/1920!=cell.sourceBar)continue;
                auto expect=[&](int track,int shift,int velOffset,bool shortNote){
                    ++expectedOrchestra;if(track>4)++extraNotes;
                    int pitch=n.pitch+shift,program=n.program;
                    if(track!=4){
                        auto inst=instrument(track);program=inst.program;
                        while(pitch<inst.low)pitch+=12;
                        while(pitch>inst.high)pitch-=12;
                    }
                    int velocity=std::clamp(std::clamp(n.velocity+(section.energy-1)*12,1,127)+velOffset,1,127);
                    auto tick=n.start%1920+target*1920;
                    auto length=shortNote?std::min<std::int64_t>(n.duration,240):n.duration;
                    std::size_t matches=0;
                    for(auto e:orchestra.notes)if(e.track==track&&e.channel==channels[track-1]&&e.program==program&&
                        e.pitch==pitch&&e.start==tick&&e.duration==length&&e.velocity==velocity)++matches;
                    if(matches!=1)throw std::runtime_error("Neural orchestration event mismatch");
                };
                if(cell.layers&(1<<(n.track-1)))expect(n.track,0,0,false);
                int shift=(o.registerMode-1)*12;
                if(n.track==1&&(o.layers&1))expect(5,shift,-12,false);
                if(n.track==3&&(o.layers&2))expect(6,shift,-8,false);
                if(n.track==1&&(o.layers&4))expect(7,shift,-4,true);
            }
            ++target;
        }
    }
    auto orchestralMidi=nexus::encodeGeneratedMidi(orchestra);
    if(!extraNotes||expectedOrchestra!=orchestra.notes.size()||orchestralMidi.size()<100||
       orchestralMidi[10]!=0||orchestralMidi[11]!=8)
        throw std::runtime_error("Neural orchestration export mismatch");
    auto expressionPlan=plan;expressionPlan.protocolVersion=7;expressionPlan.style.reset();expressionPlan.reasoning.reset();
    auto expressive=nexus::renderGeneration(expressionPlan);
    if(expressive.notes.size()!=orchestra.notes.size()||expressive.trackPrograms!=orchestra.trackPrograms||
       expressive.endTick!=orchestra.endTick||expressive.controls.empty())
        throw std::runtime_error("Neural expression dimensions mismatch");
    std::array<std::array<bool,4>,7> used{};
    constexpr std::array<int,4> velOffsets{0,-12,10,3},ccBase{90,70,108,88},modScale{100,75,100,125};
    auto curve=[](int c,int step){return c==1?-15+2*step:c==2?15-2*step:c==3?-15+4*std::min(step,15-step):0;};
    const auto& expression=*plan.expression;
    for(std::size_t i=0;i<orchestra.notes.size();++i){
        auto n=orchestra.notes[i],e=expressive.notes[i];
        if(n.pitch!=e.pitch||n.track!=e.track||n.channel!=e.channel||n.program!=e.program)
            throw std::runtime_error("Neural expression changed pitch or instrumentation");
        if(n.track==4){
            if(n.start!=e.start||n.duration!=e.duration||n.velocity!=e.velocity)throw std::runtime_error("Drums changed by expression");
            continue;
        }
        int section=static_cast<int>(n.start/7680);
        used[n.track-1][section]=true;
        auto settings=expression.sections[section];
        auto index=static_cast<std::size_t>(std::find(tracks.begin(),tracks.end(),n.track)-tracks.begin());
        int profile=expression.profiles[index],step=static_cast<int>((n.start%7680)/480);
        int jitter=settings.humanization?((static_cast<int>(n.start/120)+n.track*3)%5-2)*settings.humanization:0;
        int expectedVelocity=std::clamp(n.velocity+velOffsets[profile]+curve(settings.curve,step)/2+
                                      (settings.articulation==3?8:0)+jitter,1,127);
        int delay=n.track==2?0:((static_cast<int>(n.start/120)+n.track)%3)*settings.humanization*2;
        auto expectedStart=n.start+std::min<std::int64_t>(delay,n.duration-1);
        auto end=n.start+n.duration,next=(n.start/1920+1)*1920;
        for(auto other:orchestra.notes)if(other.track==n.track&&other.start>n.start&&other.start<next)next=other.start;
        if(settings.articulation==0&&next>=end&&next-end<=60)end=next;
        else if(settings.articulation==1)end=n.start+n.duration/2;
        else if(settings.articulation==3)end=n.start+n.duration*3/4;
        if(e.start!=expectedStart||e.velocity!=expectedVelocity||e.duration!=std::max<std::int64_t>(1,end-expectedStart))
            throw std::runtime_error("Neural expression articulation or velocity mismatch");
    }
    std::size_t ccExpected=0;
    for(std::size_t i=0;i<tracks.size();++i){
        int track=tracks[i],profile=expression.profiles[i];
        for(int section=0;section<4;++section)if(used[track-1][section]){
            auto s=expression.sections[section];
            for(int step=0;step<16;++step){
                int off=curve(s.curve,step);
                int mod=s.modulation==0?0:std::clamp((s.modulation*24+off/2)*modScale[profile]/100,0,127);
                int exp=std::clamp(ccBase[profile]+off,0,127);
                for(auto [number,value]:{std::pair{1,mod},std::pair{11,exp}}){
                    ++ccExpected;
                    auto matches=std::count_if(expressive.controls.begin(),expressive.controls.end(),[&](auto c){
                        return c.track==track&&c.channel==channels[track-1]&&c.tick==section*7680+step*480&&
                            c.kind==nexus::ExpressionEventKind::controlChange&&c.number==number&&c.value==value;
                    });
                    if(matches!=1)throw std::runtime_error("Neural expression CC mapping mismatch");
                }
            }
        }
    }
    auto expressiveMidi=nexus::encodeGeneratedMidi(expressive);
    auto expressionAnalysis=nexus::analyzeExpression(expressive.notes,expressive.ppq,expressive.controls,4);
    if(ccExpected!=expressive.controls.size()||expressionAnalysis.controlEvents!=ccExpected||
       expressiveMidi.size()<=100)throw std::runtime_error("Neural expression export mismatch");
    auto stylePlan=plan;stylePlan.protocolVersion=8;stylePlan.reasoning.reset();
    auto styled=nexus::renderGeneration(stylePlan);
    if(styled.endTick!=expressive.endTick||styled.notes.size()!=expressive.notes.size()||
       styled.trackPrograms!=expressive.trackPrograms||styled.controls.size()!=expressive.controls.size())
        throw std::runtime_error("Neural style dimensions mismatch");
    std::size_t activeNotes=0;
    for(std::size_t i=0;i<styled.notes.size();++i){
        auto n=expressive.notes[i],e=styled.notes[i];
        if(n.pitch!=e.pitch||n.track!=e.track||n.channel!=e.channel||n.program!=e.program||n.start!=e.start)
            throw std::runtime_error("Neural style changed source identity");
        auto choice=(*plan.style)[static_cast<std::size_t>(n.start/7680)];
        const auto& profile=nexus::generatedStyleProfile(choice.genre);
        int delta=profile.accents[static_cast<std::size_t>(((n.start+60)/120)%16)]+profile.trackBias[n.track-1];
        if(n.track==4)delta+=profile.drumBias[n.pitch==36?0:n.pitch==38?1:n.pitch==42?2:3];
        int velocity=std::clamp(n.velocity+delta*choice.strength/2,1,127);
        int gate=n.track==4?100:100-(100-profile.gates[n.track-1])*choice.strength/2;
        if(e.velocity!=velocity||e.duration!=std::max<std::int64_t>(1,n.duration*gate/100))
            throw std::runtime_error("Neural style accent or gate mismatch");
        if(choice.strength)++activeNotes;
    }
    for(std::size_t i=0;i<styled.controls.size();++i){
        auto a=styled.controls[i],b=expressive.controls[i];
        if(a.tick!=b.tick||a.track!=b.track||a.channel!=b.channel||a.kind!=b.kind||a.number!=b.number||a.value!=b.value)
            throw std::runtime_error("Style changed expression controllers");
    }
    auto styledMidi=nexus::encodeGeneratedMidi(styled);
    if(!activeNotes||styledMidi.size()<100)throw std::runtime_error("Neural style export mismatch");
    auto review=nexus::reviewGeneratedReasoning(plan);
    auto selected=stylePlan;std::size_t changed=0;
    for(std::size_t i=0;i<4;++i){
        auto d=review.decisions[i];const auto& original=(*plan.arrangement)[i];
        if(d.alternativeSelected!=(d.alternativeScore>d.primaryScore)||
           review.form[i].role!=original.role||review.form[i].energy!=original.energy)
            throw std::runtime_error("Neural reasoning decision mismatch");
        if(d.alternativeSelected)++changed;
        for(std::size_t j=0;j<4;++j){
            int expected=d.alternativeSelected?(*plan.reasoning)[i].alternative[j]:original.cells[j].sourceBar;
            if(review.form[i].cells[j].sourceBar!=expected||review.form[i].cells[j].layers!=original.cells[j].layers)
                throw std::runtime_error("Neural reasoning changed unselected parameters");
            (*selected.arrangement)[i].cells[j].sourceBar=expected;
        }
    }
    auto reasoned=nexus::renderGeneration(plan);
    auto expectedMidi=nexus::encodeGeneratedMidi(nexus::renderGeneration(selected));
    auto reasonedMidi=nexus::encodeGeneratedMidi(reasoned);
    if(reasonedMidi!=expectedMidi||reasoned.endTick!=30720||reasonedMidi.size()<100)
        throw std::runtime_error("Neural reasoning rendered selection mismatch");
    auto finalized=nexus::finalizeGeneration(score);
    if(finalized.midi!=reasonedMidi||finalized.plan.protocolVersion!=9)
        throw std::runtime_error("Final neural generation lock mismatch");
    const auto audioStart=Clock::now();
    auto audio=nexus::renderNeuralAudio(finalized,cancel.get());
    if(audio.frames==0||audio.wav.size()!=44ull+audio.frames*4ull||audio.rms<=0)
        throw std::runtime_error("Neural score audio render mismatch");
    std::cout<<"NEURAL_AUDIO_RENDER_PASS; frames="<<audio.frames<<" sample_rate="<<nexus::audioGenerationSampleRate
        <<" wav_bytes="<<audio.wav.size()<<" peak="<<audio.peak<<" rms="<<audio.rms<<" render_s="<<seconds(audioStart)<<"\n";
    auto referenceAudio=nexus::renderNeuralAudio(finalized,cancel.get(),nexus::AudioSynthesisMode::reference);
    if(referenceAudio.frames!=audio.frames||referenceAudio.wav==audio.wav||audio.peak>.892)
        throw std::runtime_error("Advanced synthesis A/B gate failed");
    std::cout<<"NEURAL_ADVANCED_SYNTHESIS_PASS; sections=4 frames="<<audio.frames
        <<" reference_rms="<<referenceAudio.rms<<" advanced_rms="<<audio.rms<<" advanced_peak="<<audio.peak<<"\n";
    std::cout<<"NEURAL_TIMBRE_DESIGN_START\n"<<std::flush;
    const auto toneStart=Clock::now();
    auto tone=nexus::makeGgufToneModel(cancel,compute);
    tone->load(std::filesystem::u8path(argv[1]));
    const auto toneOutput=tone->infer(nexus::audioTonePrompt("Warm wide cinematic strings, controlled narrow bass, crisp funk drums; complementary original tones.",finalized.plan),"composer");
    tone.reset();
    auto design=nexus::parseAudioToneDesign(toneOutput);
    auto designedAudio=nexus::renderDesignedAudio(finalized,design,cancel.get());
    if(designedAudio.frames!=audio.frames||designedAudio.wav==audio.wav||designedAudio.peak>.892)
        throw std::runtime_error("Neural timbre design A/B gate failed");
    std::cout<<"NEURAL_TIMBRE_DESIGN_PASS; patches=7 frames="<<designedAudio.frames
        <<" rms="<<designedAudio.rms<<" peak="<<designedAudio.peak<<" elapsed_s="<<seconds(toneStart)
        <<"\n"<<toneOutput<<"\n";
    std::cout<<"NEURAL_INSTRUMENT_GENERATION_START\n"<<std::flush;
    const auto instrumentStart=Clock::now();
    auto instrumentModel=nexus::makeGgufInstrumentModel(cancel,compute);
    instrumentModel->load(std::filesystem::u8path(argv[1]));
    const auto instrumentOutput=instrumentModel->infer(nexus::instrumentPrompt("Original expressive instrument bodies; resonant strings, defined bass and crisp drums.",finalized.plan,design),"composer");
    instrumentModel.reset();
    auto instruments=nexus::parseInstrumentDesign(instrumentOutput);
    if(nexus::serializeInstrumentDesign(instruments)!=instrumentOutput)throw std::runtime_error("Instrument preset roundtrip failed");
    auto instrumentAudio=nexus::renderInstrumentAudio(finalized,design,instruments,cancel.get());
    if(instrumentAudio.frames!=designedAudio.frames||instrumentAudio.wav==designedAudio.wav||instrumentAudio.peak>.892)
        throw std::runtime_error("Neural instrument generation gate failed");
    std::cout<<"NEURAL_INSTRUMENT_GENERATION_PASS; instruments=7 frames="<<instrumentAudio.frames
        <<" rms="<<instrumentAudio.rms<<" peak="<<instrumentAudio.peak<<" elapsed_s="<<seconds(instrumentStart)
        <<"\n"<<instrumentOutput<<"\n";
    const auto stemStart=Clock::now();
    auto bank=nexus::renderMultitrackAudio(finalized,design,instruments,cancel.get());
    nexus::verifyGeneratedMultitrack(bank,cancel.get());
    if(bank.mix.frames!=instrumentAudio.frames)throw std::runtime_error("Neural stems duration mismatch");
    std::cout<<"NEURAL_MULTITRACK_STEMS_PASS; stems=7 active="<<std::count(bank.active.begin(),bank.active.end(),true)
        <<" frames="<<bank.mix.frames<<" shared_gain="<<bank.gain<<" peak="<<bank.mix.peak<<" elapsed_s="<<seconds(stemStart)<<"\n";
    std::cout<<"NEURAL_MIX_MASTER_START\n"<<std::flush;
    const auto mixStart=Clock::now();
    auto mixer=nexus::makeGgufMixModel(cancel,compute);
    mixer->load(std::filesystem::u8path(argv[1]));
    const auto mixOutput=mixer->infer(nexus::mixPrompt("Balanced clear musical mix, controlled peaks and natural dynamics.",bank),"composer");
    mixer.reset();
    const auto mixing=nexus::parseMixDesign(mixOutput);
    if(nexus::serializeMixDesign(mixing)!=mixOutput)throw std::runtime_error("MIX1 roundtrip failed");
    const auto oldFrames=bank.mix.frames;
    auto mastered=nexus::mixAndMasterMultitrack(bank,mixing,cancel.get());
    nexus::verifyGeneratedMultitrack(mastered,cancel.get());
    if(mastered.mix.frames!=oldFrames||!mastered.mastering)throw std::runtime_error("Mix/master gate failed");
    std::cout<<"NEURAL_MIX_MASTER_PASS; tracks=7 frames="<<mastered.mix.frames<<" rms="<<mastered.mix.rms
        <<" sample_peak="<<mastered.mix.peak<<" gain="<<mastered.gain<<" elapsed_s="<<seconds(mixStart)<<"\n"<<mixOutput<<"\n";
    mastered={};
    std::cout<<"NEURAL_SPATIAL_EFFECTS_START\n"<<std::flush;
    const auto spatialStart=Clock::now();
    auto spatialModel=nexus::makeGgufSpatialModel(cancel,compute);
    spatialModel->load(std::filesystem::u8path(argv[1]));
    const auto spatialOutput=spatialModel->infer(nexus::spatialPrompt("Natural room depth and complementary stereo space, rhythmic echoes sparingly.",finalized.plan.bpm,mixing,bank),"composer");
    spatialModel.reset();
    const auto spatial=nexus::parseSpatialDesign(spatialOutput);
    if(nexus::serializeSpatialDesign(spatial)!=spatialOutput)throw std::runtime_error("SPACE1 roundtrip failed");
    auto spatialized=nexus::mixAndMasterSpatialMultitrack(std::move(bank),mixing,spatial,finalized.plan.bpm,cancel.get());
    nexus::verifyGeneratedMultitrack(spatialized,cancel.get());
    if(spatialized.mix.frames!=oldFrames||!spatialized.spatial||spatialized.spatialBpm!=finalized.plan.bpm)throw std::runtime_error("Spatial gate failed");
    std::cout<<"NEURAL_SPATIAL_EFFECTS_PASS; tracks=7 frames="<<spatialized.mix.frames<<" rms="<<spatialized.mix.rms
        <<" sample_peak="<<spatialized.mix.peak<<" bpm="<<spatialized.spatialBpm<<" elapsed_s="<<seconds(spatialStart)<<"\n"<<spatialOutput<<"\n";
    std::cout<<"NEURAL_PROFESSIONAL_MASTER_START\n"<<std::flush;
    auto masterModel=nexus::makeGgufMasterModel(cancel,compute);
    masterModel->load(std::filesystem::u8path(argv[1]));
    const auto masterOutput=masterModel->infer(nexus::masterPrompt("Balanced final master, preserve transients and headroom.",spatialized,cancel.get()),"composer");
    masterModel.reset();
    const auto masterDesign=nexus::parseMasterDesign(masterOutput);
    if(nexus::serializeMasterDesign(masterDesign)!=masterOutput)throw std::runtime_error("MASTER1 roundtrip failed");
    auto professional=nexus::masterAnalyzedMultitrack(std::move(spatialized),masterDesign,cancel.get());
    nexus::verifyGeneratedMultitrack(professional,cancel.get());
    const auto measurements=nexus::analyzeAudio(professional.mix,cancel.get());
    if(!professional.professional||professional.mix.frames!=oldFrames||!std::isfinite(measurements.lufs))throw std::runtime_error("Professional master gate failed");
    std::cout<<"NEURAL_PROFESSIONAL_MASTER_PASS; frames="<<professional.mix.frames<<" "<<nexus::analysisSummary(measurements)<<"\n"<<masterOutput<<"\n";
    std::cout<<"NEURAL_AUDIO_QUALITY_START\n"<<std::flush;
    auto qualityModel=nexus::makeGgufQualityModel(cancel,compute);
    qualityModel->load(std::filesystem::u8path(argv[1]));
    const auto qualityOutput=qualityModel->infer(nexus::qualityPrompt("Preserve dynamics and reduce evidenced spectral competition.",professional,cancel.get()),"composer");
    qualityModel.reset();
    const auto qualityDesign=nexus::parseQualityDesign(qualityOutput);
    if(nexus::serializeQualityDesign(qualityDesign)!=qualityOutput)throw std::runtime_error("QUALITY1 roundtrip failed");
    auto corrected=nexus::correctAudioQuality(std::move(professional),qualityDesign,cancel.get());
    nexus::verifyGeneratedMultitrack(corrected,cancel.get());
    const auto correctedMeasurements=nexus::verifyFinalAudio(corrected,cancel.get());
    if(!corrected.quality||!corrected.professional||!corrected.spatial||corrected.mix.frames!=oldFrames||!std::isfinite(correctedMeasurements.lufs))throw std::runtime_error("Quality correction gate failed");
    std::cout<<"NEURAL_AUDIO_QUALITY_PASS; frames="<<corrected.mix.frames<<" "<<nexus::analysisSummary(correctedMeasurements)<<" min_limiter_gain="<<corrected.limiterMinGain<<" safety_gain="<<corrected.qualityGain<<"\n"<<qualityOutput<<"\n";
    std::cout<<"NEURAL_AUDIO_FINAL_LOCK_PASS; frames="<<corrected.mix.frames<<" stems=7 exact_pcm_sum=1 "<<nexus::analysisSummary(correctedMeasurements)<<"\n";
    const auto understood=nexus::understandWav(corrected.mix.wav,cancel.get());
    if(understood.frames!=corrected.mix.frames||understood.sampleRate!=48000||
        std::abs(understood.rms-corrected.mix.rms)>1e-10||understood.channels!=2)
        throw std::runtime_error("Audio understanding measurement mismatch");
    nexus::validateAudioUnderstanding(understood);
    const auto& spectral=understood.spectral;
    double bandTotal=spectral.outsideFraction;
    for(auto fraction:spectral.energyFractions){if(!std::isfinite(fraction)||fraction<0||fraction>1)throw std::runtime_error("Spectral band invalid");bandTotal+=fraction;}
    if(spectral.fftSize!=8192||spectral.activeWindows<3||std::abs(bandTotal-1)>1e-8||
       !std::isfinite(spectral.centroidHz)||spectral.centroidHz<=0||spectral.centroidHz>24000||
       spectral.rolloff85Hz<=0||spectral.rolloff85Hz>24000||spectral.peaks.size()>6)
        throw std::runtime_error("Advanced spectral measurement mismatch");
    const auto& dynamics=understood.dynamics;
    if(dynamics.windows!=understood.frames/240||dynamics.activeWindows==0||
       dynamics.activeWindows>dynamics.windows||dynamics.activeFraction<=0||dynamics.activeFraction>1||
       !std::isfinite(dynamics.rangeDb)||dynamics.rangeDb<0||dynamics.p10Dbfs>dynamics.p50Dbfs||dynamics.p50Dbfs>dynamics.p95Dbfs)
        throw std::runtime_error("Temporal dynamics measurement mismatch");
    if(dynamics.compression&&(dynamics.compression->ratio<1.5||dynamics.compression->ratio>2||
       dynamics.compression->thresholdDbfs<-60||dynamics.compression->thresholdDbfs>-3))
        throw std::runtime_error("Compression suggestion outside bounds");
    const auto& rhythmic=understood.rhythmic;
    if(!std::isfinite(rhythmic.eventsPerSecond)||rhythmic.eventsPerSecond<0||rhythmic.pulses.size()>3||
       !std::is_sorted(rhythmic.onsetSeconds.begin(),rhythmic.onsetSeconds.end())||
       std::any_of(rhythmic.onsetSeconds.begin(),rhythmic.onsetSeconds.end(),[&](double t){return !std::isfinite(t)||t<0||t>=double(understood.frames)/understood.sampleRate;}))
        throw std::runtime_error("Rhythmic measurement mismatch");
    for(const auto& p:rhythmic.pulses)
        if(!std::isfinite(p.bpm)||p.bpm<40||p.bpm>240||p.alignment<.8||p.alignment>1||p.occupancy<.55||p.occupancy>1||
           !std::isfinite(p.phaseSeconds)||p.phaseSeconds<0||p.phaseSeconds>=60./p.bpm+1e-10||
           !std::isfinite(p.medianErrorMs)||p.medianErrorMs<0)
            throw std::runtime_error("Rhythmic pulse candidate outside bounds");
    const auto& tonal=understood.tonal;
    double chromaTotal=0;
    for(double x:tonal.pitchClassEnergy){if(!std::isfinite(x)||x<0||x>1+1e-10)throw std::runtime_error("Pitch class outside bounds");chromaTotal+=x;}
    if(!tonal.sampledWindows||tonal.tonalWindows>tonal.sampledWindows||tonal.fundamentalWindows>tonal.sampledWindows||tonal.sampledWindows>192||
       std::abs(chromaTotal-(tonal.tonalWindows?1.:0.))>1e-8||
       tonal.stableFundamentalHz.has_value()!=tonal.stableFundamentalCents.has_value())
        throw std::runtime_error("Tonal measurement mismatch");
    if(tonal.stableFundamentalHz&&(!std::isfinite(*tonal.stableFundamentalHz)||*tonal.stableFundamentalHz<50||*tonal.stableFundamentalHz>1800||
       !std::isfinite(*tonal.stableFundamentalCents)||std::abs(*tonal.stableFundamentalCents)>50))
        throw std::runtime_error("Fundamental candidate outside bounds");
    if(tonal.keyCandidate&&(tonal.keyCandidate->pitchClass>=12||!std::isfinite(tonal.keyCandidate->score)||tonal.keyCandidate->score<.55||
       !std::isfinite(tonal.keyCandidate->margin)||tonal.keyCandidate->margin<.065))
        throw std::runtime_error("Tonal candidate outside bounds");
    const auto& timbre=understood.timbre;
    const auto unit=[](double x){return std::isfinite(x)&&x>=0&&x<=1+1e-10;};
    if(timbre.sampledWindows!=tonal.sampledWindows||timbre.melWindows>timbre.sampledWindows||
       timbre.fluxPairs>=std::max(1u,timbre.melWindows)||!unit(timbre.narrowEnergyFraction)||!unit(timbre.richHarmonicFraction)||
       !std::isfinite(timbre.meanCentroidHz)||timbre.meanCentroidHz<=0||timbre.meanCentroidHz>24000||
       !std::isfinite(timbre.meanBandwidthHz)||timbre.meanBandwidthHz<0||timbre.meanBandwidthHz>24000||
       (timbre.meanMelChange.has_value()!=(timbre.fluxPairs>0))||(timbre.meanMelChange&&!unit(*timbre.meanMelChange)))
        throw std::runtime_error("Timbre measurement mismatch");
    for(double x:timbre.meanMfcc)if(!std::isfinite(x))throw std::runtime_error("Invalid Mel cepstral coefficient");
    const auto& structure=understood.structure;
    if(structure.segments.empty()||structure.segments.size()>32||!structure.blockCount||structure.blockCount>160||
       !std::isfinite(structure.resolutionSeconds)||structure.resolutionSeconds<=0||structure.spectralWindows!=tonal.sampledWindows)
        throw std::runtime_error("Structure analysis bounds");
    std::uint64_t cursor=0;double structureEnergy=0;unsigned snapshots=0;
    for(const auto& part:structure.segments){
        if(part.startFrame!=cursor||part.endFrame<=cursor||part.endFrame>understood.frames||
           !std::isfinite(part.rms)||part.rms<0||!unit(part.activeFraction)||!unit(part.changeScore)||
           !part.similarityGroup||part.similarityGroup>structure.segments.size())
            throw std::runtime_error("Invalid acoustic segment");
        structureEnergy+=part.rms*part.rms*(part.endFrame-part.startFrame);snapshots+=part.spectralWindows;cursor=part.endFrame;
    }
    if(cursor!=understood.frames||snapshots!=structure.spectralWindows||
       std::abs(std::sqrt(structureEnergy/understood.frames)-understood.rms)>1e-10)
        throw std::runtime_error("Structure coverage or energy mismatch");
    // A one-second excerpt of the existing benchmark render, not a new composition.
    const auto excerptFrames=std::min<std::uint64_t>(48000,corrected.mix.frames);
    std::uint64_t firstActive=0;
    while(firstActive<corrected.mix.frames&&
          std::all_of(corrected.mix.wav.begin()+44+4*firstActive,corrected.mix.wav.begin()+48+4*firstActive,[](auto x){return x==0;}))++firstActive;
    const auto excerptStart=std::min(firstActive,corrected.mix.frames-excerptFrames);
    std::vector<std::uint8_t> excerpt(corrected.mix.wav.begin(),corrected.mix.wav.begin()+44);
    excerpt.insert(excerpt.end(),corrected.mix.wav.begin()+44+4*excerptStart,corrected.mix.wav.begin()+44+4*(excerptStart+excerptFrames));
    auto setU32=[&](unsigned pos,std::uint32_t value){for(unsigned k=0;k<4;++k)excerpt[pos+k]=static_cast<std::uint8_t>(value>>(8*k));};
    setU32(4,36+4*excerptFrames);setU32(40,4*excerptFrames);
    const auto separation=nexus::separateWav(excerpt,cancel.get());
    nexus::validateAudioSeparation(separation,cancel.get());
    if(separation.frames!=excerptFrames||separation.channels!=2||separation.sampleRate!=48000||
       !std::isfinite(separation.maxReconstructionError)||separation.maxReconstructionError>1e-6||separation.inputRms<=0)
        throw std::runtime_error("DSP separation reconstruction mismatch");
    for(unsigned k=0;k<3;++k)if(separation.wav[k].size()!=58+8*excerptFrames||!std::isfinite(separation.rms[k]))
        throw std::runtime_error("DSP separation stem mismatch");
    std::cout<<"NEURAL_AUDIO_UNDERSTANDING_START\n"<<std::flush;
    auto understandingModel=std::make_unique<nexus::LocalInference>(nexus::makeGgufModel(cancel,{},compute,32));
    understandingModel->load(std::filesystem::u8path(argv[1]));
    const auto reference=nexus::audioContextReference(context);
    const auto interpretedContext=nexus::interpretAudioContext(understood,reference);
    if(!interpretedContext.referencePresent||!interpretedContext.usableAudio||!reference.constantBpm||
       interpretedContext.activeSections+interpretedContext.quietSections!=structure.segments.size()||
       interpretedContext.recurringGroups>interpretedContext.activeSections/2)
        throw std::runtime_error("Audio context evidence mismatch");
    const auto fused=nexus::inspectMultimodal(&context,&understood);
    const auto fusedPrompt=nexus::multimodalPrompt("Explain measured audio evidence and independent MIDI context without inventing features.","mix",&context,&understood,false);
    if(!fused.midiPresent||!fused.audioPresent||!fused.comparison||!fused.midiReference||
       fusedPrompt.find("Symbolic MIDI context")==std::string::npos||fusedPrompt.find("identity and synchronization not established")==std::string::npos)
        throw std::runtime_error("Multimodal context mismatch");
    const auto fusion=nexus::fuseMultimodalContext(&context,&understood);
    if(!fusion.midiBpm||fusion.audioPulses.size()>4||!fusion.recurringAudioGroups||!fusion.repeatedMidiWindows||
       fusedPrompt.find("Advanced fusion (independent candidates)")==std::string::npos||
       fusedPrompt.find("Recurrence (not comparable)")==std::string::npos)
        throw std::runtime_error("Advanced fusion evidence mismatch");
    const auto reasoning=nexus::reasonMultimodal(fusion);
    if(reasoning.steps.size()!=3||
       fusedPrompt.find("Verification plan (advice only)")==std::string::npos||
       std::none_of(reasoning.steps.begin(),reasoning.steps.end(),[](const auto& step){
           return step.domain==nexus::MultimodalReasoningDomain::structure&&step.action==nexus::MultimodalReasoningAction::inspectSeparately;}))
        throw std::runtime_error("Multimodal reasoning plan mismatch");
    nexus::MultimodalMemory memory;
    memory.remember("Prior listening check","Keep MIDI and audio observations independent.");
    const auto recalled=memory.augment(fusedPrompt,false);
    if(recalled.recalled!=1||recalled.text.find("Prior listening check")==std::string::npos)
        throw std::runtime_error("Session memory prompt mismatch");
    nexus::MultimodalLearning learning;
    const nexus::LearningScope scope{1,true,true};
    learning.completed(learning.choose(scope,nexus::ResponseStyle::concise));
    if(!learning.feedback(true)||!learning.choose(scope).learned||learning.choose(scope).style!=nexus::ResponseStyle::concise)
        throw std::runtime_error("Preference learning mismatch");
    const auto learningPrompt=nexus::prepareLearningPrompt(fusedPrompt,learning.choose(scope).style,memory,false);
    const auto memoryReply=nexus::executeLearningPrompt(*understandingModel,"mix",learningPrompt);
    if(!memoryReply.styleApplied)throw std::runtime_error("Learned response preference not applied");
    const nexus::PersonalProfile profile{nexus::WorkflowFocus::production,nexus::ExperienceLevel::advanced};
    const auto restoredProfile=nexus::parsePersonalProfile(nexus::serializePersonalProfile(profile));
    if(restoredProfile!=profile)throw std::runtime_error("Personal profile roundtrip failed");
    const auto personalizationPrompt=nexus::preparePersonalizationPrompt(fusedPrompt,learning.choose(scope).style,*restoredProfile,memory,false);
    const auto personalizationReply=nexus::executePersonalizationPrompt(*understandingModel,"mix",personalizationPrompt);
    if(!personalizationReply.profileApplied||personalizationReply.text.empty())throw std::runtime_error("Personal profile not applied");
    const auto adaptivePlan=nexus::adaptMultimodal(&context,&understood);
    const auto adaptivePrompt=nexus::prepareAdaptivePrompt(fusedPrompt,adaptivePlan,learning.choose(scope).style,*restoredProfile,memory,false);
    const auto adaptiveReply=nexus::executeAdaptivePrompt(*understandingModel,"mix",adaptivePrompt);
    if(!adaptiveReply.guidanceApplied||adaptiveReply.text.empty()||(!adaptivePlan.allowHistory()&&adaptiveReply.recalled!=0))
        throw std::runtime_error("Adaptive evidence policy not applied");
    const auto decisionPlan=nexus::decideMultimodal("mix",&context,&understood);
    const auto decisionPrompt=nexus::prepareDecisionPrompt(fusedPrompt,decisionPlan,adaptivePlan,learning.choose(scope).style,*restoredProfile,memory,false);
    const auto decisionReply=nexus::executeDecisionPrompt(*understandingModel,"mix",decisionPrompt);
    if(decisionPlan.steps.size()!=3||!decisionReply.decisionApplied||decisionReply.adaptive.text.empty()||
       (!adaptivePlan.allowHistory()&&decisionReply.adaptive.recalled!=0))
        throw std::runtime_error("Decision plan not applied");
    const auto& interpretation=memoryReply.text;
    if(memoryReply.recalled!=1||!memory.remember("Current evidence",interpretation)||memory.size()!=2)
        throw std::runtime_error("Session memory inference mismatch");
    memory.clear();if(memory.size()!=0)throw std::runtime_error("Session memory clear failed");
    const auto separationInterpretation=understandingModel->execute(nexus::sourceSeparationPrompt(separation,false),"mix");
    if(separationInterpretation.empty())throw std::runtime_error("No separation interpretation");
    understandingModel.reset();
    if(interpretation.empty())throw std::runtime_error("Audio understanding model returned no interpretation");
    std::cout<<"NEURAL_AUDIO_UNDERSTANDING_PASS; frames="<<understood.frames<<" rms="<<understood.rms<<"\n"<<nexus::audioUnderstandingSummary(understood,false)<<"\n"<<interpretation<<"\n";
    std::cout<<"NEURAL_SPECTRAL_INTELLIGENCE_PASS; bands=31 fft="<<spectral.fftSize<<" spectral_sum="<<bandTotal<<" peaks="<<spectral.peaks.size()<<"\n";
    std::cout<<"NEURAL_TRANSIENT_DYNAMIC_PASS; windows="<<dynamics.windows<<" active="<<dynamics.activeWindows<<" range_db="<<dynamics.rangeDb<<" candidates="<<dynamics.onsetCandidates<<" complete_envelopes="<<dynamics.completeEvents<<"\n";
    std::cout<<"NEURAL_RHYTHMIC_AUDIO_INTELLIGENCE_PASS; onsets="<<rhythmic.onsetSeconds.size()<<" candidates="<<rhythmic.pulses.size()<<" density="<<rhythmic.eventsPerSecond<<"\n";
    std::cout<<"NEURAL_PITCH_TONAL_AUDIO_PASS; analyzed="<<tonal.sampledWindows<<" tonal="<<tonal.tonalWindows<<" fundamental="<<tonal.fundamentalWindows<<" chroma_sum="<<chromaTotal<<"\n";
    std::cout<<"NEURAL_TIMBRE_INSTRUMENT_AUDIO_PASS; analyzed="<<timbre.sampledWindows<<" mel="<<timbre.melWindows<<" narrow="<<timbre.narrowEnergyFraction<<" rich="<<timbre.richHarmonicFraction<<"\n";
    std::cout<<"NEURAL_SOURCE_SEPARATION_AUDIO_PASS; frames="<<separation.frames<<" reconstruction_error="<<separation.maxReconstructionError<<"\n"<<separationInterpretation<<"\n";
    std::cout<<"NEURAL_AUDIO_STRUCTURE_SEGMENTATION_PASS; segments="<<structure.segments.size()<<" covered_frames="<<cursor<<" resolution_s="<<structure.resolutionSeconds<<"\n";
    std::cout<<"NEURAL_AUDIO_CONTEXT_INTERPRETATION_PASS; active_sections="<<interpretedContext.activeSections<<" recurring_groups="<<interpretedContext.recurringGroups<<"\n"<<nexus::audioContextSummary(understood,reference,false)<<"\n";
    std::cout<<"NEURAL_AUDIO_UNDERSTANDING_FINAL_LOCK_PASS; evidence_validated=1 separation_validated=1 interpretation_unverified=1\n";
    std::cout<<"NEURAL_MULTIMODAL_INTELLIGENCE_PASS; modalities=text,midi,measured_audio interpretation_unverified=1\n";
    std::cout<<"NEURAL_MULTIMODAL_CONTEXT_FUSION_PASS; independent_candidates=1\n"<<nexus::contextFusionSummary(fusion,false)<<"\n";
    std::cout<<"NEURAL_MULTIMODAL_REASONING_PASS; advisory_steps="<<reasoning.steps.size()<<" interpretation_unverified=1\n"<<nexus::multimodalReasoningSummary(reasoning,false)<<"\n";
    std::cout<<"NEURAL_MULTIMODAL_MEMORY_PASS; recalled="<<memoryReply.recalled<<" cleared=1 interpretation_unverified=1\n";
    std::cout<<"NEURAL_MULTIMODAL_LEARNING_PASS; explicit_feedback=1 style_applied=1 interpretation_unverified=1\n";
    std::cout<<"NEURAL_MULTIMODAL_PERSONALIZATION_PASS; profile_roundtrip=1 profile_applied=1 interpretation_unverified=1\n";
    std::cout<<"NEURAL_MULTIMODAL_ADAPTIVE_PASS; guidance_applied=1 history_allowed="<<adaptivePlan.allowHistory()<<" recalled="<<adaptiveReply.recalled<<" interpretation_unverified=1\n";
    std::cout<<"NEURAL_MULTIMODAL_DECISION_PASS; proposed_steps="<<decisionPlan.steps.size()<<" plan_applied=1 human_review=1 interpretation_unverified=1\n";
    std::cout<<"NEURAL_GENERATION_FINAL_LOCK_PASS; midi_bytes="<<finalized.midi.size()<<" tracks=7 bars=16\n";
    std::cout<<"NEURAL_REASONING_GENERATION_PASS; reviewed_sections=4 alternatives_selected="<<changed
        <<" notes="<<reasoned.notes.size()<<" midi_bytes="<<reasonedMidi.size()<<"\n";
    std::cout<<"NEURAL_STYLE_GENERATION_PASS; styled_notes="<<activeNotes<<" midi_bytes="<<styledMidi.size()<<"\n";
    std::cout<<"NEURAL_EXPRESSION_GENERATION_PASS; notes="<<expressive.notes.size()
        <<" cc_events="<<ccExpected<<" midi_bytes="<<expressiveMidi.size()<<"\n";
    std::cout<<"NEURAL_ORCHESTRATION_GENERATION_PASS; orchestral_notes="<<orchestra.notes.size()
        <<" extra_notes="<<extraNotes<<" midi_bytes="<<orchestralMidi.size()<<" tracks=7\n";
    std::cout<<"NEURAL_ARRANGEMENT_GENERATION_PASS; arranged_notes="<<arranged.notes.size()
        <<" arranged_midi_bytes="<<arrangedMidi.size()<<" sections=4 bars=16\n";
    std::cout<<"NEURAL_RHYTHMIC_GENERATION_PASS; NEURAL_MELODIC_GENERATION_PASS; NEURAL_HARMONIC_GENERATION_PASS; NEURAL_MIDI_GENERATION_PASS drum_hits="<<drumCount<<" notes="<<generated.notes.size()<<" midi_bytes="<<midiBytes.size()<<" bpm="<<plan.bpm<<" elapsed_s="<<seconds(generationStart)<<" peak_process_bytes="<<peakBytes()<<"\n";
 }
 std::cout<<"BENCHMARK_STAGE_PASS; HUMAN_AUDIO_QUALIFICATION_PENDING\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}


