#include "nexus/MusicalGeneration.h"
#include <algorithm>
#include <cassert>
#include <map>
#include <stdexcept>
#include <tuple>
using namespace nexus;
namespace {
template<class F> void rejects(F f){bool bad=false;try{f();}catch(const std::invalid_argument&){bad=true;}assert(bad);}
const std::string source="NEXUS9\nSTYLE\n62 22 31 00\nGOALS\n4105\n120\n"
    "0 M 0 M 0 7 7 0 3 90 | 48:1 62:1 64:2 | 95:4 | 2 10501 04002 a0000 000f1\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 0 10500 01500 10500 01500\n"
    "0 M 0 M 0 0 M 0 0 90 | 60:4 | 64:4 | 1 00000 00000 00000 00011\n"
    "FORM\nI 0 11 21 3b 4f\nV 1 1f 2f 3f 4f\nC 2 4f 3f 2f 1f\nO 0 18 28 31 41\n"
    "ORCH\n213230\n10 31 72 00\nEXPR\n012301\n1021 2130 3232 0200\nALT\n1111 1234 4321 1234\nEND";
}
int main(){
    auto p=parseGenerationPlan(source);assert(p.protocolVersion==9&&p.reasoning);
    auto review=reviewGeneratedReasoning(p);
    // Primary 1234 has no repetition; alternate 1111 scores 30+4+4.
    assert(review.decisions[0].primaryScore==0&&review.decisions[0].alternativeScore==38&&review.decisions[0].alternativeSelected);
    assert(review.decisions[1].primaryScore==review.decisions[1].alternativeScore&&!review.decisions[1].alternativeSelected);
    for(auto cell:review.form[0].cells)assert(cell.sourceBar==0);
    auto summary=generatedReasoningSummary(p);assert(summary.find("Motif repetition")!=std::string::npos&&summary.find("alternative [1111]")!=std::string::npos);
    auto legacy=p;legacy.protocolVersion=8;legacy.reasoning.reset();
    auto expected=legacy;expected.arrangement=review.form;
    auto music=renderGeneration(p);
    assert(encodeGeneratedMidi(music)==encodeGeneratedMidi(renderGeneration(expected)));
    assert(encodeGeneratedMidi(music)!=encodeGeneratedMidi(renderGeneration(legacy)));
    assert(generatedArrangementSummary(p)==generatedArrangementSummary(expected));
    // All goals: identical candidates tie and preserve the original form.
    for(int goal=0;goal<=5;++goal){
        auto q=p;
        for(std::size_t i=0;i<4;++i){
            auto& g=(*q.reasoning)[i];g.goal=goal;
            for(std::size_t j=0;j<4;++j)g.alternative[j]=(*q.arrangement)[i].cells[j].sourceBar;
        }
        auto r=reviewGeneratedReasoning(q);
        for(auto d:r.decisions)assert(d.primaryScore==d.alternativeScore&&!d.alternativeSelected);
        assert(encodeGeneratedMidi(renderGeneration(q))==encodeGeneratedMidi(renderGeneration(legacy)));
    }
    // A repeated source is inferior to four distinct bars for contrast.
    auto contrast=p;(*contrast.reasoning)[0].goal=2;
    for(auto& c:(*contrast.arrangement)[0].cells){c.layers=15;c.sourceBar=0;}
    (*contrast.reasoning)[0].alternative={0,1,2,3};
    assert(reviewGeneratedReasoning(contrast).decisions[0].alternativeSelected);
    // Build/release metrics use actual note densities; a monotonic reversal
    // of two different drum densities must reverse the preferred candidate.
    auto density=p;density.orchestration->sections[0].layers=0;
    for(std::size_t i=0;i<4;++i){auto& c=(*density.arrangement)[0].cells[i];c.layers=8;c.sourceBar=i<2?3:0;}
    (*density.reasoning)[0].alternative={0,0,3,3};
    (*density.reasoning)[0].goal=1;
    auto build=reviewGeneratedReasoning(density);assert(!build.decisions[0].alternativeSelected&&build.decisions[0].primaryScore>build.decisions[0].alternativeScore);
    (*density.reasoning)[0].goal=5;
    assert(reviewGeneratedReasoning(density).decisions[0].alternativeSelected);
    // Cadence goal prefers a final chord matching the stated tonic and mode.
    auto cadence=p;
    (*cadence.reasoning)[0].goal=3;(*cadence.reasoning)[0].alternative={0,1,2,3};
    (*cadence.arrangement)[0].cells[3].sourceBar=0;
    assert(reviewGeneratedReasoning(cadence).decisions[0].alternativeSelected);
    auto bad=p;bad.reasoning.reset();rejects([&]{renderGeneration(bad);});
    bad=p;bad.protocolVersion=8;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.reasoning)[0].goal=6;rejects([&]{renderGeneration(bad);});
    bad=p;(*bad.reasoning)[0].alternative[0]=4;rejects([&]{renderGeneration(bad);});
    auto invalid=source;invalid.replace(invalid.find("4105"),4,"6105");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("1111 1234"),9,"5111 1234");rejects([&]{parseGenerationPlan(invalid);});
    invalid=source;invalid.replace(invalid.find("ALT"),3,"ALX");rejects([&]{parseGenerationPlan(invalid);});
    rejects([&]{parseGenerationPlan(source.substr(0,source.size()-1));});
    assert(generationGrammar().find("NEXUS9")!=std::string_view::npos);
}
