#include "nexus/MusicalIntelligence.h"
#include <algorithm>
#include <cmath>
#include <sstream>
#include <utility>
namespace nexus {
ReasoningAnalysis reasonMusically(const MusicalContext& c){
    ReasoningAnalysis r;
    r.partialEvidence=c.harmony.chordLimitReached||c.arrangement.windowLimitReached||
        c.orchestration.overlapExamplesTruncated||c.expression.curveExamplesTruncated||
        c.melody.phraseCount>c.melody.phrases.size()||
        c.melody.exactRepeats+c.melody.transpositions+c.melody.contourVariations>c.melody.motifs.size();
    auto add=[&](ReasoningKind kind,unsigned domains,std::string observation,std::string suggestion,
                 std::optional<std::int64_t> tick={},std::optional<std::int64_t> related={}){
        r.findings.push_back({kind,domains,tick,related,std::move(observation),std::move(suggestion)});
    };
    if(c.notes&&c.melody.stepResolutions&&c.melody.nonChordTones&&
       std::any_of(c.harmony.chords.begin(),c.harmony.chords.end(),[](const auto& h){return !h.candidates.empty();})){
        add(ReasoningKind::melodicResolution,harmonyDomain|melodyDomain,
            std::to_string(c.melody.stepResolutions)+" step-resolution candidates in "+(c.melody.upperLineEstimate?"estimated upper line":"melodic line"),
            "Review resolutions against chord alternatives; do not auto-correct non-chord notes.");
    }
    // A chord and a doubling must share the exact onset and pitch class.
    for(const auto& overlap:c.orchestration.overlaps){
        if(!overlap.alignedAttacks||overlap.kind!=OrchestralOverlapKind::unison)continue;
        auto chord=std::find_if(c.harmony.chords.begin(),c.harmony.chords.end(),[&](const auto& h){
            return h.tick==overlap.start&&!h.candidates.empty()&&(h.pitchMask&(1u<<(overlap.firstPitch%12)));
        });
        if(chord==c.harmony.chords.end())continue;
        add(ReasoningKind::chordDoubling,harmonyDomain|orchestrationDomain,
            "Recognized chord with aligned cross-lane unison at MIDI pitch "+std::to_string(overlap.firstPitch),
            "Compare intentional doubling with separate voicing; instrument sounds unknown.",overlap.start);
        break;
    }
    // Compare overlapping low notes with a chord at their onset; this is not audio masking.
    for(const auto& overlap:c.orchestration.overlaps){
        if(overlap.kind!=OrchestralOverlapKind::lowCloseSpacing)continue;
        auto chord=std::find_if(c.harmony.chords.begin(),c.harmony.chords.end(),[&](const auto& h){
            return h.tick==overlap.start&&!h.candidates.empty()&&
              (h.pitchMask&(1u<<(overlap.firstPitch%12)))&&(h.pitchMask&(1u<<(overlap.secondPitch%12)));
        });
        if(chord==c.harmony.chords.end())continue;
        add(ReasoningKind::lowSpacing,harmonyDomain|orchestrationDomain,
            "Recognized chord with overlapping low pitches "+std::to_string(overlap.firstPitch)+"/"+std::to_string(overlap.secondPitch),
            "Audition wider spacing; MIDI cannot establish acoustic masking.",overlap.start);
        break;
    }
    // Equal patterns intentionally ignore velocity; compare the specific repeat pair,
    // not unrelated global velocity statistics.
    for(const auto& w:c.arrangement.windows){
        if(!w.complete||!w.exactRepeatOf||w.attacks<3)continue;
        auto first=std::find_if(c.arrangement.windows.begin(),c.arrangement.windows.end(),[&](const auto& a){return a.start==*w.exactRepeatOf;});
        if(first==c.arrangement.windows.end()||!first->complete||first->attacks<3||
           std::abs(first->meanVelocity-w.meanVelocity)<20)continue;
        add(ReasoningKind::repeatedVariation,arrangementDomain|expressionDomain,
            "Exact note-pattern repeat with mean MIDI velocity difference >=20",
            "Preserve or audition this dynamic contrast; loudness is not measured.",w.start,first->start);
        break;
    }
    if(c.rhythm.repeatedWindows&&c.arrangement.exactRepeatedWindows){
        add(ReasoningKind::repeatedGroove,rhythmDomain|arrangementDomain,
            "Recurring onset windows and exact arrangement patterns observed in excerpt",
            "Use repeats as a basis for optional variation; no section boundary inferred.");
    }
    if(c.style.sufficientMaterial&&std::any_of(c.style.candidates.begin(),c.style.candidates.end(),
            [](const auto& a){return a.profile=="dance-like";})){
        const auto lane=std::find_if(c.expression.lanes.begin(),c.expression.lanes.end(),[](const auto& l){
            return l.channel==10&&l.uniformPerformanceHint;
        });
        if(lane!=c.expression.lanes.end()){
            add(ReasoningKind::styleAndExpression,styleDomain|expressionDomain|rhythmDomain,
                "Dance-like cues plus a uniform percussion lane (track "+std::to_string(lane->track+1)+")",
                "Keep precise timing as a valid choice; test subtle variation only if wanted.");
        }
    }
    return r;
}
std::string reasoningSummary(const ReasoningAnalysis& r,unsigned preferredDomains,std::size_t maxFindings){
    std::ostringstream s;
    s<<" Cross-domain MIDI reasoning (advisory):";
    if(r.findings.empty())s<<" insufficient linked evidence.";
    std::vector<const ReasoningFinding*> ranked;
    for(const auto& f:r.findings)ranked.push_back(&f);
    // Stable ordering promotes the requested discipline without treating flags as confidence.
    std::stable_partition(ranked.begin(),ranked.end(),[&](const auto* f){return (f->domains&preferredDomains)!=0;});
    for(std::size_t i=0;i<std::min(maxFindings,ranked.size());++i){
        auto& f=*ranked[i];s<<" "<<f.observation;
        if(f.tick)s<<" at tick "<<*f.tick;
        if(f.relatedTick)s<<" vs "<<*f.relatedTick;
        s<<". Suggestion: "<<f.suggestion;
    }
    if(ranked.size()>maxFindings)s<<" Additional findings omitted.";
    if(r.partialEvidence)s<<" Some source analyses truncated.";
    return s.str();
}
}
