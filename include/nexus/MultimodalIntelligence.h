#pragma once
#include "nexus/AudioUnderstanding.h"
#include "nexus/MusicalIntelligence.h"
namespace nexus {
// Evidence fusion only: no note transcription, raw audio embedding or source identity.
struct MultimodalEvidence {
    bool midiPresent=false,audioPresent=false;
    std::optional<AudioContextReference> midiReference;
    std::optional<AudioContextDetail> comparison;
};
MultimodalEvidence inspectMultimodal(const MusicalContext* midi,const AudioUnderstanding* audio);
std::string multimodalSummary(const MusicalContext* midi,const AudioUnderstanding* audio,bool french=true);
std::string multimodalPrompt(std::string_view request,std::string_view agent,
                             const MusicalContext* midi,const AudioUnderstanding* audio,bool french=true);
}
