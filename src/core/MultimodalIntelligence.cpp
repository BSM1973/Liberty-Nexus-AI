#include "nexus/MultimodalIntelligence.h"
#include <sstream>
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
    p+="\nAnswer the text request as advice only; label the modality supporting each observation. If evidence disagrees or is missing, abstain. No DAW edits, no transcription.";
    if(p.size()>6000)throw std::invalid_argument("Contexte multimodal trop long / Multimodal context too long");
    return p;
}
}
