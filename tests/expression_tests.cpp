#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <cassert>
#include <stdexcept>
#include <vector>
using namespace nexus;
int main(){
    std::vector<MusicalNote> notes{{60,60,0,120},{62,72,240,240},{64,84,480,250},{65,84,720,120}};
    std::vector<ExpressionEvent> e{
        {0,0,1,ExpressionEventKind::controlChange,11,45},{100,0,1,ExpressionEventKind::controlChange,11,70},
        {0,0,1,ExpressionEventKind::controlChange,64,0},{80,0,1,ExpressionEventKind::controlChange,64,127},
        {200,0,1,ExpressionEventKind::controlChange,64,0},
        {20,0,1,ExpressionEventKind::pitchBend,0,8192},{30,0,1,ExpressionEventKind::pitchBend,0,10000},
        {32,0,1,ExpressionEventKind::channelPressure,0,22},{33,0,1,ExpressionEventKind::polyPressure,60,40}};
    auto x=analyzeExpression(notes,480,e,2);
    assert(x.shortDetached==1&&x.connected==1&&x.smallOverlap==1);
    assert(x.lanes[0].risingVelocityPhrases==1&&x.lanes[0].minVelocity==60&&x.lanes[0].maxVelocity==84);
    assert(x.controlEvents==5&&x.pitchBendEvents==2&&x.channelPressureEvents==1&&x.polyPressureEvents==1);
    assert(x.pedalDownTransitions==1&&x.pedalUpTransitions==1&&x.observedPedalHeldNoteOffs==1);
    auto cc=std::find_if(x.curves.begin(),x.curves.end(),[](auto c){return c.kind==ExpressionEventKind::controlChange&&c.number==11;});
    assert(cc!=x.curves.end()&&cc->minValue==45&&cc->maxValue==70&&cc->rises==1);
    std::vector<MusicalNote> uniform{{60,90,0,120},{62,90,240,120},{64,90,480,120},{65,90,720,120}};
    assert(analyzeExpression(uniform,480,{},2).lanes[0].uniformPerformanceHint);
    std::vector<MusicalNote> chords{{60,90,0,480},{64,90,0,480},{62,90,240,120}};
    assert(analyzeExpression(chords,480).ambiguousTransitions==1);
    std::vector<MusicalNote> drum{{36,90,0,120,10},{38,90,240,120,10}};
    assert(analyzeExpression(drum,480).shortDetached==0);
    std::vector<ExpressionEvent> reset{{0,0,1,ExpressionEventKind::controlChange,64,127},{60,0,1,ExpressionEventKind::controlChange,121,0}};
    assert(analyzeExpression(notes,480,reset).observedPedalHeldNoteOffs==0);
    std::vector<ExpressionEvent> afterReset{{0,0,1,ExpressionEventKind::controlChange,64,127},
        {60,0,1,ExpressionEventKind::controlChange,121,0},{80,0,1,ExpressionEventKind::controlChange,64,0}};
    assert(analyzeExpression(notes,480,afterReset).pedalUpTransitions==0);
    std::vector<ExpressionEvent> sameTick{{0,0,1,ExpressionEventKind::controlChange,64,127},{120,0,1,ExpressionEventKind::controlChange,64,0}};
    assert(analyzeExpression(notes,480,sameTick).observedPedalHeldNoteOffs==0);
    std::vector<ExpressionEvent> many;for(int i=0;i<140;++i)many.push_back({0,i,1,ExpressionEventKind::controlChange,1,60});
    auto bounded=analyzeExpression({},480,many);assert(bounded.totalCurves==140&&bounded.curves.size()==128&&bounded.curveExamplesTruncated);
    auto combined=analyzeMusic(notes,480,{},e);
    assert(musicalPrompt("Analyze expression","orchestrator",combined).find("CC/bend/channel-pressure/poly-pressure events 5/2/1/1")!=std::string::npos);
    e[0].value=128;bool rejected=false;try{analyzeExpression(notes,480,e);}catch(const std::invalid_argument&){rejected=true;}assert(rejected);
}
