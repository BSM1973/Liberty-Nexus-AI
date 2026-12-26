#include "nexus/MultimodalIntelligence.h"
#include <sstream>
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <stdexcept>
namespace nexus {
MultimodalEvidence inspectMultimodal(const MusicalContext* midi,const AudioUnderstanding* audio){
    MultimodalEvidence e;e.midiPresent=midi!=nullptr;e.audioPresent=audio!=nullptr;
    if(midi){
        if(midi->ppq<=0||midi->rhythm.notes==0||midi->rhythm.notes>4096)
            throw std::invalid_argument("Invalid MIDI context");
        e.midiReference=audioContextReference(*midi);
    }
    if(audio){
        validateAudioUnderstanding(*audio);
        e.comparison=interpretAudioContext(*audio,e.midiReference);
    }
    return e;
}
namespace {
FusionState availability(bool audio,bool midi){
    if(audio&&midi)return FusionState::compatible; // caller evaluates actual relation
    if(audio)return FusionState::audioOnly;
    if(midi)return FusionState::midiOnly;
    return FusionState::noEvidence;
}
ContextFusion fuse(const MusicalContext* midi,const AudioUnderstanding* audio,const MultimodalEvidence& e){
    ContextFusion f;
    if(e.midiReference){f.midiBpm=e.midiReference->constantBpm;f.midiKey=e.midiReference->key;}
    if(midi)f.repeatedMidiWindows=midi->arrangement.exactRepeatedWindows;
    if(e.comparison&&audio){
        if(!audio->structure.segments.empty())f.recurringAudioGroups=e.comparison->recurringGroups;
        if(e.comparison->usableAudio){
            f.audioKey=audio->tonal.keyCandidate;
            auto add=[&](double bpm,bool advanced){
                if(!std::isfinite(bpm)||bpm<=0)return;
                // Exact duplicate estimates share provenance; nearby estimates stay distinct.
                auto same=std::find_if(f.audioPulses.begin(),f.audioPulses.end(),[&](const auto& p){return std::abs(p.bpm-bpm)<=1e-6;});
                if(same!=f.audioPulses.end()){same->advanced|=advanced;same->legacy|=!advanced;return;}
                f.audioPulses.push_back({bpm,advanced,!advanced,FusionRelation::notCompared});
            };
            for(const auto& p:audio->rhythmic.pulses)add(p.bpm,true);
            if(audio->tempoBpm&&audio->tempoConfidence>=.8)add(*audio->tempoBpm,false);
        }
    }
    f.tempo=availability(!f.audioPulses.empty(),f.midiBpm.has_value());
    if(f.tempo==FusionState::compatible){
        unsigned direct=0,subdivision=0;
        for(auto& p:f.audioPulses){
            const auto ratio=p.bpm/ *f.midiBpm;
            if(std::abs(ratio-1)<=.05){p.relation=FusionRelation::direct;++direct;}
            else if(std::abs(ratio-.5)<=.025||std::abs(ratio-2)<=.1){p.relation=FusionRelation::halfOrDouble;++subdivision;}
            else p.relation=FusionRelation::different;
        }
        f.tempo=direct==f.audioPulses.size()?FusionState::compatible:
            direct||subdivision?FusionState::ambiguous:FusionState::divergent;
    }
    f.tonality=availability(f.audioKey.has_value(),f.midiKey.has_value());
    if(f.tonality==FusionState::compatible){
        const auto& a=*f.audioKey;const auto& m=*f.midiKey;
        if(a.pitchClass==m.pitchClass&&a.minor==m.minor)f.keyRelation=FusionRelation::direct;
        else if(a.pitchClass==m.pitchClass){f.keyRelation=FusionRelation::parallelKey;f.tonality=FusionState::ambiguous;}
        else if(a.minor!=m.minor&&(a.minor?(m.pitchClass+9)%12==a.pitchClass:(a.pitchClass+9)%12==m.pitchClass)){
            f.keyRelation=FusionRelation::relativeKey;f.tonality=FusionState::ambiguous;
        }else{f.keyRelation=FusionRelation::different;f.tonality=FusionState::divergent;}
    }
    return f;
}
const char* stateLabel(FusionState s,bool fr){
    switch(s){
    case FusionState::audioOnly:return fr?"audio seul":"audio only";
    case FusionState::midiOnly:return fr?"MIDI seul":"MIDI only";
    case FusionState::compatible:return fr?"candidats concordants":"compatible candidates";
    case FusionState::ambiguous:return fr?"ambiguïté conservée":"ambiguity retained";
    case FusionState::divergent:return fr?"candidats divergents":"divergent candidates";
    default:return fr?"aucune preuve":"no evidence";
    }
}
const char* relationLabel(FusionRelation r,bool fr){
    switch(r){
    case FusionRelation::direct:return fr?"direct":"direct";
    case FusionRelation::halfOrDouble:return fr?"moitié/double":"half/double";
    case FusionRelation::relativeKey:return fr?"relative":"relative";
    case FusionRelation::parallelKey:return fr?"parallèle (mode différent)":"parallel (different mode)";
    case FusionRelation::different:return fr?"différent":"different";
    default:return fr?"non comparé":"not compared";
    }
}
}
ContextFusion fuseMultimodalContext(const MusicalContext* midi,const AudioUnderstanding* audio){
    return fuse(midi,audio,inspectMultimodal(midi,audio));
}
std::string contextFusionSummary(const ContextFusion& f,bool fr){
    std::ostringstream s;s.imbue(std::locale::classic());s<<std::fixed<<std::setprecision(2);
    s<<(fr?"Fusion avancée (candidats indépendants)":"Advanced fusion (independent candidates)")<<"\n"
     <<(fr?"Tempo : ":"Tempo: ")<<stateLabel(f.tempo,fr);
    if(f.midiBpm)s<<"; MIDI "<<*f.midiBpm<<" BPM";
    for(const auto& p:f.audioPulses)s<<"; WAV "<<p.bpm<<" ["<<(p.advanced?(p.legacy?"grid+legacy":"grid"):"legacy")<<", "<<relationLabel(p.relation,fr)<<"]";
    s<<"\n"<<(fr?"Tonalité : ":"Key: ")<<stateLabel(f.tonality,fr);
    auto printKey=[&](const AudioTonalCandidate& k){
        constexpr std::array<const char*,12> en{"C","C#","D","D#","E","F","F#","G","G#","A","A#","B"};
        constexpr std::array<const char*,12> fn{"Do","Do#","Ré","Ré#","Mi","Fa","Fa#","Sol","Sol#","La","La#","Si"};
        if(k.pitchClass<12)s<<(fr?fn:en)[k.pitchClass]<<(k.minor?(fr?" min":" min"):(fr?" maj":" maj"));
    };
    if(f.audioKey){s<<"; WAV ";printKey(*f.audioKey);}
    if(f.midiKey){s<<"; MIDI ";printKey(*f.midiKey);}
    if(f.keyRelation!=FusionRelation::notCompared)s<<" ["<<relationLabel(f.keyRelation,fr)<<"]";
    if(f.recurringAudioGroups||f.repeatedMidiWindows){
        s<<"\n"<<(fr?"Répétition (non comparable) : ":"Recurrence (not comparable): ");
        if(f.recurringAudioGroups)s<<"WAV "<<*f.recurringAudioGroups<<(fr?" groupes acoustiques":" acoustic groups");
        if(f.recurringAudioGroups&&f.repeatedMidiWindows)s<<"; ";
        if(f.repeatedMidiWindows)s<<"MIDI "<<*f.repeatedMidiWindows<<(fr?" fenêtres symboliques":" symbolic windows");
    }
    s<<"\n"<<(fr?"Pas de vote global, d'identité ou de synchronisation déduite.":"No global vote, identity or inferred alignment.");
    return s.str();
}
namespace {
std::string midiAggregates(const MusicalContext& m,bool fr){
    std::ostringstream s;s.imbue(std::locale::classic());
    s<<(fr?"Contexte MIDI symbolique (indépendant du WAV) : ":"Symbolic MIDI context (independent of WAV): ")
     <<m.rhythm.notes<<(fr?" notes; ":" notes; ")<<m.rhythm.percussionNotes<<(fr?" percussions; ":" percussion notes; ")
     <<m.rhythm.onsets<<(fr?" attaques; ":" onsets; ")<<m.arrangement.laneCount<<(fr?" pistes/canaux; ":" lanes; ")
     <<m.rhythm.subdivision<<(fr?" subdivisions par noire (0 = indéterminé); ":" subdivisions per quarter (0 = undetermined); ")
     <<m.arrangement.exactRepeatedWindows<<(fr?" fenêtres symboliques répétées.":" repeated symbolic windows.");
    return s.str();
}
}
std::string multimodalSummary(const MusicalContext* midi,const AudioUnderstanding* audio,bool fr){
    const auto e=inspectMultimodal(midi,audio);
    std::string s=fr?"Contexte multimodal local":"Local multimodal context";
    s+=e.midiPresent?(fr?"\nMIDI : fourni":"\nMIDI: supplied"):(fr?"\nMIDI : absent":"\nMIDI: absent");
    s+=e.audioPresent?(fr?"\nWAV : fourni":"\nWAV: supplied"):(fr?"\nWAV : absent":"\nWAV: absent");
    if(midi)s+="\n"+midiAggregates(*midi,fr);
    if(audio)s+="\n"+audioContextSummary(*audio,e.midiReference,fr);
    if(audio||midi)s+="\n"+contextFusionSummary(fuse(midi,audio,e),fr);
    return s;
}
std::string multimodalPrompt(std::string_view request,std::string_view agent,const MusicalContext* midi,const AudioUnderstanding* audio,bool fr){
    const auto e=inspectMultimodal(midi,audio);
    if(request.empty())throw std::invalid_argument("Instruction multimodale vide / Empty multimodal request");
    if(!audio){
        // Keep the established text/MIDI prompt behavior and its agent-specific guidance.
        return musicalPrompt(request,agent,midi?std::optional<MusicalContext>(*midi):std::nullopt);
    }
    if(request.size()>1000)throw std::invalid_argument("Instruction WAV : 1000 octets maximum / WAV request: 1000 bytes maximum");
    std::string p=audioContextPrompt(*audio,e.midiReference,request,fr);
    p+="\n\n"+std::string(fr?"Contexte multimodal local":"Local multimodal context");
    if(midi)p+="\n"+midiAggregates(*midi,fr);
    else p+=fr?"\nMIDI absent.":"\nMIDI absent.";
    p+="\n"+contextFusionSummary(fuse(midi,audio,e),fr);
    p+="\nAdvanced fusion preserves alternatives; earlier best-match comparisons do not resolve ambiguity. Advice only; cite each modality, abstain on missing or conflicting evidence. No DAW edits, no transcription.";
    if(p.size()>6000)throw std::invalid_argument("Contexte multimodal trop long / Multimodal context too long");
    return p;
}
}
