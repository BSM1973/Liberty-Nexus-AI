#include "nexus/MusicalIntelligence.h"
#include "nexus/AgentRegistry.h"
#include <algorithm>
#include <array>
#include <locale>
#include <sstream>
#include <stdexcept>
namespace nexus {
namespace {
constexpr std::array<std::string_view,12> names{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
constexpr unsigned rotate(unsigned mask,int root){return ((mask<<root)|(mask>>(12-root)))&4095u;}
constexpr unsigned major=(1u<<0)|(1u<<2)|(1u<<4)|(1u<<5)|(1u<<7)|(1u<<9)|(1u<<11);
constexpr unsigned minor=(1u<<0)|(1u<<2)|(1u<<3)|(1u<<5)|(1u<<7)|(1u<<8)|(1u<<10);
std::string chord(unsigned mask){
    for(int root=0;root<12;++root){
        for(auto [shape,suffix]:std::array<std::pair<unsigned,std::string_view>,4>{{
            {145u," major"},{137u," minor"},{73u," diminished"},{273u," augmented"}}}){
            if(mask==rotate(shape,root)){
                // An augmented triad has three equally valid roots.
                if(shape==273u)return "augmented triad (root ambiguous)";
                return std::string(names[root])+std::string(suffix);
            }
        }
    }
    return {};
}
std::string_view focus(std::string_view id){
    if(id=="nexus")return "Coordinate musical advice across relevant disciplines without claiming other agents ran.";
    auto a=AgentRegistry::find(id);
    if(!a)throw std::invalid_argument("Agent inconnu.");
    switch(a->domain){
    case Domain::composition:return "Prioritize melody, harmony, voice leading and motifs.";
    case Domain::arrangement:return "Prioritize sections, orchestration, contrast and transitions.";
    case Domain::orchestra:return "Prioritize instrumentation, register, playable ranges and voicing. Treat GM families as conditional, and do not infer real instrument limits or acoustic masking from MIDI alone.";
    case Domain::mixing:return "Prioritize balance, masking, dynamics and spatial clarity.";
    case Domain::mastering:return "Prioritize translation, dynamics and delivery constraints.";
    case Domain::sound:return "Prioritize synthesis, modulation and timbral design.";
    case Domain::vocal:return "Prioritize vocal phrasing, register and intelligibility.";
    case Domain::rhythm:return "Prioritize groove, subdivision, accent and playable drum patterns.";
    case Domain::bass:return "Prioritize bass movement, harmonic function and groove.";
    case Domain::guitar:return "Prioritize playable voicing, articulation and guitar technique.";
    case Domain::midi:return "Prioritize note timing, velocity, articulation and MIDI editing.";
    case Domain::spectral:return "Explain spectral techniques without inventing measurements.";
    case Domain::creative:return "Offer distinct musical alternatives and explain tradeoffs.";
    case Domain::production:return "Prioritize workflow, arrangement and production decisions.";
    case Domain::reference:return "Discuss reference criteria without claiming to have heard audio.";
    case Domain::education:return "Explain musical concepts with concrete examples.";
    }
    throw std::invalid_argument("Domaine inconnu.");
}
}
MusicalContext analyzeMusic(std::span<const MusicalNote> input,int ppq,std::span<const MeterSignature> meters,std::span<const ExpressionEvent> events,std::span<const TempoEvent> tempos){
    if(ppq<1||ppq>32767||input.size()>4096)throw std::invalid_argument("Contexte MIDI hors limites.");
    MusicalContext out;out.ppq=ppq;
    out.rhythm=analyzeRhythm(input,ppq,meters);
    out.arrangement=analyzeArrangement(input,ppq);
    out.orchestration=analyzeOrchestration(input,ppq);
    out.expression=analyzeExpression(input,ppq,events,out.rhythm.subdivision);
    std::vector<MusicalNote> notes;
    for(auto n:input){out.endTick=std::max(out.endTick,n.start+n.duration);if(n.channel!=10)notes.push_back(n);}
    out.notes=notes.size();
    if(notes.empty()){out.style=analyzeStyle(input,out,tempos);out.reasoning=reasonMusically(out);return out;}
    for(const auto& n:notes)if(n.pitch<0||n.pitch>127||n.velocity<1||n.velocity>127||
        n.start<0||n.start>10000000||n.duration<=0||n.duration>10000000-n.start)
        throw std::invalid_argument("Note MIDI invalide.");
    std::sort(notes.begin(),notes.end(),[](auto a,auto b){return a.start==b.start?a.pitch<b.pitch:a.start<b.start;});
    unsigned used=0;out.lowest=127;out.highest=0;out.monophonic=true;
    std::int64_t lastEnd=0;
    for(std::size_t i=0;i<notes.size();++i){
        const auto n=notes[i];
        ++out.pitchClasses[static_cast<std::size_t>(n.pitch%12)];used|=1u<<(n.pitch%12);
        out.lowest=std::min(out.lowest,n.pitch);out.highest=std::max(out.highest,n.pitch);
        if(i&&n.start<lastEnd)out.monophonic=false;
        lastEnd=std::max(lastEnd,n.start+n.duration);
        if(i){
            const auto delta=n.pitch-notes[i-1].pitch;
            if(delta>0)++out.ascending;else if(delta<0)++out.descending;else ++out.repeated;
        }
    }
    if(!out.monophonic)out.ascending=out.descending=out.repeated=0;
    // Exact onset groups only: conservative observed triads, not inferred progression.
    for(std::size_t i=0;i<notes.size();){
        auto tick=notes[i].start;unsigned mask=0;
        ++out.onsets;if(tick%ppq!=0)++out.offQuarterOnsets;
        do{mask|=1u<<(notes[i].pitch%12);++i;}while(i<notes.size()&&notes[i].start==tick);
        if(auto label=chord(mask);!label.empty()&&out.chords.size()<32)out.chords.push_back({tick,std::move(label)});
    }
    for(int root=0;root<12;++root){
        if((used&~rotate(major,root))==0)out.compatibleScales.push_back(std::string(names[root])+" major");
        if((used&~rotate(minor,root))==0)out.compatibleScales.push_back(std::string(names[root])+" natural minor");
    }
    out.harmony=analyzeHarmony(notes,ppq);
    out.melody=analyzeMelody(notes,ppq);
    out.style=analyzeStyle(input,out,tempos);
    out.reasoning=reasonMusically(out);
    return out;
}
namespace {
std::string summarize(const MusicalContext& c,unsigned preferredDomains){
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"MIDI note analysis (not audio): "<<c.notes<<" pitched notes";
    if(!c.notes)return s.str()+", excerpt end tick "+std::to_string(c.endTick)+" at "+std::to_string(c.ppq)+" PPQ."+rhythmicSummary(c.rhythm)+arrangementSummary(c.arrangement)+orchestrationSummary(c.orchestration)+expressionSummary(c.expression)+styleSummary(c.style)+reasoningSummary(c.reasoning,preferredDomains);
    s<<", "<<c.onsets<<" onset groups, "<<c.offQuarterOnsets<<" off quarter grid (not a syncopation estimate), pitch range MIDI "<<c.lowest<<"-"<<c.highest
     <<", excerpt end tick "<<c.endTick<<" at "<<c.ppq<<" PPQ.";
    if(c.monophonic)s<<" Monophonic intervals up/down/repeated: "<<c.ascending<<"/"<<c.descending<<"/"<<c.repeated<<".";
    else s<<" Polyphonic material; no melody isolated.";
    s<<" Compatible diatonic scales (not detected tonic):";
    if(c.compatibleScales.empty())s<<" none";
    for(auto& scale:c.compatibleScales)s<<" "<<scale<<";";
    s<<" Exact-onset triad observations:";
    if(c.chords.empty())s<<" none";
    for(std::size_t i=0;i<std::min<std::size_t>(8,c.chords.size());++i)s<<" "<<c.chords[i].tick<<":"<<c.chords[i].name<<";";
    if(c.chords.size()>8)s<<" (additional observations omitted)";
    s<<harmonicSummary(c.harmony)<<melodicSummary(c.melody)<<rhythmicSummary(c.rhythm)<<arrangementSummary(c.arrangement)<<orchestrationSummary(c.orchestration)<<expressionSummary(c.expression)<<styleSummary(c.style)<<reasoningSummary(c.reasoning,preferredDomains);
    return s.str();
}
std::string compactSummary(const MusicalContext& c,unsigned preferredDomains){
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<"Compact MIDI summary (details omitted; not audio): "<<c.rhythm.notes<<" notes, "<<c.notes
     <<" pitched, "<<c.rhythm.percussionNotes<<" percussion, PPQ "<<c.ppq<<", end tick "<<c.endTick<<".";
    s<<" Harmony: "<<c.harmony.chords.size()<<" retained chord observations";
    if(c.harmony.chordLimitReached)s<<" (truncated)";
    if(c.harmony.tonalEvidence&&!c.harmony.rankedKeys.empty()){
        const auto& key=c.harmony.rankedKeys.front();s<<"; key hypothesis "<<names[static_cast<std::size_t>(key.tonic)]<<(key.minor?" minor":" major");
    }else s<<"; tonic uncertain";
    if(!c.harmony.chords.empty()&&!c.harmony.chords.front().candidates.empty()){
        auto& chord=c.harmony.chords.front();s<<"; first chord candidate "<<chord.candidates.front();
        if(chord.candidates.size()>1)s<<" (alternatives omitted)";
    }
    s<<". Melody: "<<c.melody.notes<<(c.melody.upperLineEstimate?" upper-line estimate notes":" notes")<<", "<<c.melody.stepResolutions<<" resolution candidates.";
    s<<" Rhythm: grid subdivisions "<<c.rhythm.subdivision<<" (0 uncertain), "<<c.rhythm.repeatedWindows<<" repeating onset windows";
    if(c.rhythm.swingCandidate)s<<", swing candidate";
    s<<". Arrangement: "<<c.arrangement.laneCount<<" lanes, "<<c.arrangement.exactRepeatedWindows<<" exact repeats, "<<c.arrangement.transposedWindows<<" transposed patterns";
    if(c.arrangement.windowLimitReached)s<<" (window data truncated)";
    s<<". Orchestration: "<<c.orchestration.unisonPairs<<" cross-lane unisons, "<<c.orchestration.lowClosePairs<<" close low pairs; sounds unknown.";
    s<<" Expression: "<<c.expression.events<<" events, "<<c.expression.connected<<" connected geometry candidates.";
    s<<" Style: "<<(c.style.sufficientMaterial?"heuristic profiles":"insufficient material");
    if(c.style.candidates.empty())s<<"; none supported";
    else for(const auto& profile:c.style.candidates)s<<"; "<<profile.profile;
    if(c.style.minBpm&&c.style.maxBpm)s<<"; observed BPM "<<*c.style.minBpm<<"-"<<*c.style.maxBpm<<(c.style.tempoKnownThroughout?"":" (partial)");
    else s<<"; tempo unknown";
    s<<"."<<reasoningSummary(c.reasoning,preferredDomains,1);
    return s.str();
}

unsigned reasoningFocus(std::string_view id){
    if(id=="nexus")return 0;
    auto agent=AgentRegistry::find(id);
    if(!agent)return 0;
    switch(agent->domain){
    case Domain::composition:return harmonyDomain|melodyDomain;
    case Domain::arrangement:return arrangementDomain|styleDomain;
    case Domain::orchestra:return orchestrationDomain;
    case Domain::rhythm:return rhythmDomain|styleDomain;
    case Domain::midi:return expressionDomain|rhythmDomain;
    case Domain::bass:case Domain::guitar:return harmonyDomain|melodyDomain|rhythmDomain;
    case Domain::mixing:return orchestrationDomain;
    default:return 0;
    }
}
}
std::string musicalSummary(const MusicalContext& c){return summarize(c,0);}
std::string musicalPrompt(std::string_view request,std::string_view agent,const std::optional<MusicalContext>& context){
    if(request.empty()||request.size()>6000)throw std::invalid_argument("Instruction musicale vide ou trop longue.");
    std::string result(request);
    result+="\n\nMusical task guidance: ";result+=focus(agent);
    result+=" Reply in the requested language or the language of the request. Distinguish suggestions from observations. Do not invent audio measurements or claim to edit the DAW.";
    if(context){
        const auto domains=reasoningFocus(agent);
        auto detail=summarize(*context,domains);
        // Soft byte budget, not token estimation. Never truncate the original
        // request or split a UTF-8 string. GGUF still checks the exact token count.
        if(result.size()+1+detail.size()>4600)detail=compactSummary(*context,domains);
        result+="\n";result+=detail;
    }
    else result+=" No MIDI or audio analysis supplied.";
    if(result.size()>8192)throw std::invalid_argument("Contexte musical trop long.");
    return result;
}
}
