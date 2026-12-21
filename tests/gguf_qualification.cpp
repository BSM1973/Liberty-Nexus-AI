#include <algorithm>
#include "nexus/GgufModel.h"
#include "nexus/MusicalGeneration.h"
#include <chrono>
#include <iostream>
#include <filesystem>
#include <array>
#include <stdexcept>
#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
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
    std::cout<<"NEURAL_SCORE_GENERATION_START\n";
    const auto generationStart=Clock::now();
    auto gen=nexus::makeGgufGenerationModel(cancel,compute);
    gen->load(std::filesystem::u8path(argv[1]));
    auto score=gen->infer(nexus::generationPrompt("Original sixteen-bar C minor arrangement, 120 BPM, enriched chords, melodic rests, swung drums and tom fills. Contrast intro, verse, chorus and outro, choose strings, winds and brass layers and registers.","composer"),"composer");
    std::cout<<"NEURAL_SCORE_OUTPUT\n"<<score<<"\n";
    auto plan=nexus::parseGenerationPlan(score);
    if(plan.protocolVersion!=6||!plan.arrangement||!plan.orchestration)throw std::runtime_error("Neural arrangement protocol mismatch");
    auto source=plan;source.protocolVersion=4;source.arrangement.reset();source.orchestration.reset();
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
    auto formPlan=plan;formPlan.protocolVersion=5;formPlan.orchestration.reset();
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
    auto orchestra=nexus::renderGeneration(plan);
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
    std::cout<<"NEURAL_ORCHESTRATION_GENERATION_PASS; orchestral_notes="<<orchestra.notes.size()
        <<" extra_notes="<<extraNotes<<" midi_bytes="<<orchestralMidi.size()<<" tracks=7\n";
    std::cout<<"NEURAL_ARRANGEMENT_GENERATION_PASS; arranged_notes="<<arranged.notes.size()
        <<" arranged_midi_bytes="<<arrangedMidi.size()<<" sections=4 bars=16\n";
    std::cout<<"NEURAL_RHYTHMIC_GENERATION_PASS; NEURAL_MELODIC_GENERATION_PASS; NEURAL_HARMONIC_GENERATION_PASS; NEURAL_MIDI_GENERATION_PASS drum_hits="<<drumCount<<" notes="<<generated.notes.size()<<" midi_bytes="<<midiBytes.size()<<" bpm="<<plan.bpm<<" elapsed_s="<<seconds(generationStart)<<" peak_process_bytes="<<peakBytes()<<"\n";
 }
 std::cout<<"BENCHMARK_STAGE_PASS; HUMAN_AUDIO_QUALIFICATION_PENDING\n";return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
