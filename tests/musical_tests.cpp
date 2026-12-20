#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
int main(){
    using namespace nexus;
    const std::vector<MusicalNote> triads{{67,90,480,240},{60,90,0,480},{64,90,0,480},{67,90,0,480},{71,80,480,240},{74,80,480,240}};
    auto ctx=analyzeMusic(triads,480);
    assert(ctx.notes==6&&ctx.onsets==2&&ctx.offQuarterOnsets==0&&!ctx.monophonic);
    assert(ctx.chords.size()==2&&ctx.chords[0].name=="C major"&&ctx.chords[1].name=="G major");
    assert(ctx.lowest==60&&ctx.highest==74&&ctx.endTick==720);
    assert(std::find(ctx.compatibleScales.begin(),ctx.compatibleScales.end(),"C major")!=ctx.compatibleScales.end());
    const std::vector<MusicalNote> melody{{60,90,0,120},{62,90,240,120},{62,90,480,120},{59,90,600,120}};
    auto mono=analyzeMusic(melody,480);
    assert(mono.monophonic&&mono.ascending==1&&mono.descending==1&&mono.repeated==1&&mono.offQuarterOnsets==2);
    assert(mono.chords.empty());
    assert(analyzeMusic({},480).notes==0);
    bool rejected=false;try{analyzeMusic(melody,0);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    rejected=false;try{const std::vector<MusicalNote> invalid{{128,90,0,20}};analyzeMusic(invalid,480);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
    auto prompt=musicalPrompt("Propose un arrangement","arranger",ctx);
    assert(prompt.find("Propose un arrangement")==0&&prompt.find("C major")!=std::string::npos);
    assert(musicalPrompt("Compose","nexus").find("No MIDI or audio analysis supplied")!=std::string::npos);
    rejected=false;try{musicalPrompt("Compose","unknown");}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
