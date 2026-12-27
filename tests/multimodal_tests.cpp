#include "nexus/MultimodalIntelligence.h"
#include <cassert>
#include <cmath>
#include <stdexcept>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool rejected=false;try{f();}catch(const std::invalid_argument&){rejected=true;}assert(rejected);}
std::vector<std::uint8_t> clicks(bool active){
    constexpr unsigned rate=8000,frames=rate*6;
    std::vector<std::uint8_t> b;
    auto tag=[&](std::string_view t){b.insert(b.end(),t.begin(),t.end());};
    auto put=[&](unsigned v,unsigned n){while(n--){b.push_back(static_cast<std::uint8_t>(v));v>>=8;}};
    tag("RIFF");put(36+2*frames,4);tag("WAVEfmt ");put(16,4);put(1,2);put(1,2);put(rate,4);put(rate*2,4);put(2,2);put(16,2);tag("data");put(2*frames,4);
    for(unsigned i=0;i<frames;++i)put(active&&i%4000<80?16384:0,2);
    return b;
}
}
int main(){
    const auto wav=understandWav(clicks(true)),silence=understandWav(clicks(false));
    const std::array<MusicalNote,1> notes{{{60,90,0,960}}};
    const std::array<TempoEvent,1> tempos{{{0,500000}}};
    const auto midi=analyzeMusic(notes,480,{}, {},tempos),missingTempo=analyzeMusic(notes,480);
    const auto text=inspectMultimodal(nullptr,nullptr);
    assert(!text.audioPresent&&!text.midiPresent&&!text.comparison);
    assert(multimodalPrompt("Advice","mix",nullptr,nullptr,false)==musicalPrompt("Advice","mix"));
    assert(multimodalPrompt("Advice","mix",&midi,nullptr,false)==musicalPrompt("Advice","mix",midi));
    const auto audio=inspectMultimodal(nullptr,&wav);
    assert(audio.audioPresent&&!audio.midiPresent&&audio.comparison&&!audio.comparison->referencePresent);
    const auto fused=inspectMultimodal(&midi,&wav);
    assert(fused.audioPresent&&fused.midiPresent&&fused.midiReference->constantBpm==120);
    assert(fused.comparison->pulse==AudioContextAgreement::compatible);
    assert(inspectMultimodal(&missingTempo,&wav).comparison->pulse==AudioContextAgreement::undetermined);
    assert(inspectMultimodal(&midi,&silence).comparison->pulse==AudioContextAgreement::undetermined);
    const auto p=multimodalPrompt("Explain dynamics","mix",&midi,&wav,false);
    assert(p.find("Explain dynamics")!=std::string::npos&&p.find("Symbolic MIDI context")!=std::string::npos);
    assert(p.find("MIDI 120.00 BPM")!=std::string::npos&&p.find("identity and synchronization not established")!=std::string::npos);
    assert(p.find("No transcription")!=std::string::npos&&p.size()<=6000);
    assert(multimodalPrompt("Next question","mix",&midi,&wav,false).find("Next question")!=std::string::npos);
    assert(multimodalPrompt("Conseil","mix",nullptr,&wav,true).find("MIDI absent")!=std::string::npos);
    assert(multimodalSummary(&midi,nullptr,true).find("WAV : absent")!=std::string::npos);
    assert(multimodalSummary(nullptr,&wav,true).find("MIDI : absent")!=std::string::npos);
    // Fusion keeps competing candidate provenance instead of reporting only the best match.
    using State=FusionState;using Rel=FusionRelation;
    auto measured=wav;measured.rhythmic.pulses={{120,0,1,1,0}};
    measured.tempoBpm=120;measured.tempoConfidence=.9;
    auto f=fuseMultimodalContext(&midi,&measured);
    assert(f.tempo==State::compatible&&f.audioPulses.size()==1&&f.audioPulses[0].advanced&&f.audioPulses[0].legacy);
    measured.rhythmic.pulses.push_back({60,0,1,1,0});
    measured.rhythmic.pulses.push_back({90,0,1,1,0});
    f=fuseMultimodalContext(&midi,&measured);
    assert(f.tempo==State::ambiguous&&f.audioPulses.size()==3);
    assert(f.audioPulses[0].relation==Rel::direct&&f.audioPulses[1].relation==Rel::halfOrDouble&&f.audioPulses[2].relation==Rel::different);
    assert(contextFusionSummary(f,false).find("ambiguity retained")!=std::string::npos);
    assert(multimodalPrompt("Compare","mix",&midi,&measured,false).find("earlier best-match comparisons do not resolve ambiguity")!=std::string::npos);
    measured.rhythmic.pulses={{90,0,1,1,0}};measured.tempoBpm.reset();
    assert(fuseMultimodalContext(&midi,&measured).tempo==State::divergent);
    assert(fuseMultimodalContext(nullptr,&measured).tempo==State::audioOnly);
    assert(fuseMultimodalContext(&midi,&silence).tempo==State::midiOnly);
    assert(fuseMultimodalContext(&missingTempo,&silence).tempo==State::noEvidence);
    measured.rhythmic.pulses={{60,0,1,1,0}};
    assert(fuseMultimodalContext(&midi,&measured).tempo==State::ambiguous);
    measured.rhythmic.pulses.clear();measured.tempoBpm=120;measured.tempoConfidence=.79;
    assert(fuseMultimodalContext(&midi,&measured).tempo==State::midiOnly);
    auto symbolic=midi;symbolic.harmony.tonalEvidence=true;symbolic.harmony.rankedKeys={{0,false,.8}};
    measured.tonal.keyCandidate=AudioTonalCandidate{0,false,.8,.1};
    f=fuseMultimodalContext(&symbolic,&measured);
    assert(f.tonality==State::compatible&&f.keyRelation==Rel::direct);
    measured.tonal.keyCandidate=AudioTonalCandidate{9,true,.8,.1};
    f=fuseMultimodalContext(&symbolic,&measured);
    assert(f.tonality==State::ambiguous&&f.keyRelation==Rel::relativeKey);
    symbolic.harmony.rankedKeys={{9,true,.8}};measured.tonal.keyCandidate=AudioTonalCandidate{0,false,.8,.1};
    assert(fuseMultimodalContext(&symbolic,&measured).keyRelation==Rel::relativeKey);
    measured.tonal.keyCandidate=AudioTonalCandidate{9,false,.8,.1};
    assert(fuseMultimodalContext(&symbolic,&measured).keyRelation==Rel::parallelKey);
    measured.tonal.keyCandidate=AudioTonalCandidate{2,false,.8,.1};
    assert(fuseMultimodalContext(&symbolic,&measured).tonality==State::divergent);
    assert(fuseMultimodalContext(&symbolic,&silence).tonality==State::midiOnly);
    assert(fuseMultimodalContext(nullptr,&measured).tonality==State::audioOnly);
    f=fuseMultimodalContext(&symbolic,&measured);
    assert(f.recurringAudioGroups&&f.repeatedMidiWindows);
    assert(contextFusionSummary(f,true).find("non comparable")!=std::string::npos);
    // Reasoning ranks divergent and ambiguous evidence ahead of tentative agreement.
    using Action=MultimodalReasoningAction;using Domain=MultimodalReasoningDomain;
    ContextFusion plan;plan.tempo=State::compatible;plan.tonality=State::divergent;
    plan.recurringAudioGroups=2;plan.repeatedMidiWindows=2;
    auto r=reasonMultimodal(plan);
    assert(r.steps.size()==3&&r.steps[0].domain==Domain::key&&r.steps[0].action==Action::inspectDifference);
    assert(r.steps[1].domain==Domain::pulse&&r.steps[1].action==Action::retainTentative);
    assert(r.steps[2].domain==Domain::structure&&r.steps[2].action==Action::inspectSeparately);
    plan.tempo=State::ambiguous;plan.tonality=State::midiOnly;
    r=reasonMultimodal(plan);assert(r.steps.front().action==Action::auditionAlternatives&&r.steps[1].action==Action::useMidiCandidate);
    plan.tempo=State::audioOnly;plan.tonality=State::noEvidence;
    r=reasonMultimodal(plan);assert(r.steps[0].action==Action::useAudioCandidate&&r.steps[1].action==Action::obtainEvidence);
    const auto empty=reasonMultimodal(ContextFusion{});
    assert(empty.steps.size()==2&&empty.steps[0].action==Action::obtainEvidence&&empty.steps[1].action==Action::obtainEvidence);
    assert(multimodalReasoningSummary(r,true).find("sans aligner les sections")!=std::string::npos);
    assert(multimodalPrompt("Compare","mix",&midi,&wav,false).find("Verification plan (advice only)")!=std::string::npos);
    assert(multimodalSummary(&midi,&wav,true).find("Plan de vérification")!=std::string::npos);
    rejects([&]{multimodalPrompt("","mix",&midi,&wav);});
    rejects([&]{multimodalPrompt(std::string(1001,'x'),"mix",&midi,&wav);});
    auto bad=wav;bad.structure.segments.clear();rejects([&]{inspectMultimodal(&midi,&bad);});
    MusicalContext invalid;rejects([&]{inspectMultimodal(&invalid,&wav);});
}
