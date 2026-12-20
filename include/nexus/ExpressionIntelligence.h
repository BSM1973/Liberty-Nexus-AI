#pragma once
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <vector>
namespace nexus {
struct MusicalNote;
enum class ExpressionEventKind { controlChange, pitchBend, channelPressure, polyPressure };
struct ExpressionEvent {
    std::int64_t tick=0;
    int track=0,channel=1;
    ExpressionEventKind kind=ExpressionEventKind::controlChange;
    int number=0,value=0; // CC number or poly-pressure pitch; bend uses 0..16383
};
struct ExpressionCurve {
    int track=0,channel=1;
    ExpressionEventKind kind=ExpressionEventKind::controlChange;
    int number=0,minValue=0,maxValue=0;
    std::size_t events=0,rises=0,falls=0;
};
struct ExpressiveLane {
    int track=0,channel=1;
    std::size_t notes=0,shortDetached=0,connected=0,smallOverlap=0,ambiguousTransitions=0;
    int minVelocity=0,maxVelocity=0;
    double meanVelocity=0,velocityDeviation=0,meanAbsoluteGridOffset=0;
    std::size_t risingVelocityPhrases=0,fallingVelocityPhrases=0;
    bool gridMeasured=false,uniformPerformanceHint=false;
};
struct ExpressionAnalysis {
    std::size_t notes=0,events=0,totalCurves=0,controlEvents=0,pitchBendEvents=0,channelPressureEvents=0,polyPressureEvents=0;
    std::size_t pedalDownTransitions=0,pedalUpTransitions=0,observedPedalHeldNoteOffs=0;
    std::size_t shortDetached=0,connected=0,smallOverlap=0,ambiguousTransitions=0;
    bool curveExamplesTruncated=false;
    std::vector<ExpressiveLane> lanes;
    std::vector<ExpressionCurve> curves;
};
ExpressionAnalysis analyzeExpression(std::span<const MusicalNote> notes,int ppq,
                                    std::span<const ExpressionEvent> events={},int gridDivisions=0);
std::string expressionSummary(const ExpressionAnalysis&);
}
