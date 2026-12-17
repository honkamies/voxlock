#pragma once

#include "AlignmentTypes.h"
#include "FeatureAnalyzer.h"
#include "WarpPathSolver.h"
#include "VocalWarper.h"

namespace vox
{

// Top-level Vocal Alignment Engine:
// Runs Step 1 (Spectral + YIN Pitch Analysis), Step 2 (Constrained DTW + Guardrails),
// and Step 3 (WSOLA Time-Warp + Pitch Match + Cepstral Formant Control).
class AlignmentEngine
{
public:
    static AlignmentResult align(const juce::AudioBuffer<float>& guideAudio,
                                 const juce::AudioBuffer<float>& dubAudio,
                                 double sampleRate,
                                 const AlignmentSettings& settings,
                                 const AnalysisTrack* precomputedGuide = nullptr,
                                 const AnalysisTrack* precomputedDub   = nullptr)
    {
        AlignmentResult result;
        result.sampleRate = sampleRate;

        if (guideAudio.getNumSamples() <= 0 || dubAudio.getNumSamples() <= 0)
            return result;

        AnalysisTrack localGuide, localDub;
        const AnalysisTrack& guideTrack = (precomputedGuide != nullptr && !precomputedGuide->frames.empty())
            ? *precomputedGuide
            : (localGuide = FeatureAnalyzer::analyze(guideAudio, sampleRate));

        const AnalysisTrack& dubTrack = (precomputedDub != nullptr && !precomputedDub->frames.empty())
            ? *precomputedDub
            : (localDub = FeatureAnalyzer::analyze(dubAudio, sampleRate));

        auto solved = WarpPathSolver::solve(guideTrack, dubTrack, settings);
        auto pitchPlan = VocalWarper::computePitchPlan(guideTrack, dubTrack, solved.warpDubSample, settings);

        result.alignedAudio = VocalWarper::renderAligned(
            dubAudio,
            sampleRate,
            guideAudio.getNumSamples(),
            guideTrack.hopSamples,
            solved.warpDubSample,
            pitchPlan.shiftSt,
            settings.formantPreserve,
            settings.formantShiftSt
        );

        result.warpDubSample       = std::move(solved.warpDubSample);
        result.appliedPitchShiftSt = std::move(pitchPlan.shiftSt);
        result.alignedPitchMidi    = std::move(pitchPlan.alignedMidi);
        result.visualMarkers       = std::move(solved.markers);

        result.stats.avgAbsShiftMs   = solved.avgAbsShiftMs;
        result.stats.maxAbsShiftMs   = solved.maxAbsShiftMs;
        result.stats.avgPitchShiftCt = pitchPlan.avgAbsPitchShiftCents;
        result.stats.activeSyncPins  = static_cast<int>(settings.syncPoints.size());
        result.stats.protectedCount  = static_cast<int>(settings.protectedRegions.size());
        result.stats.valid           = true;

        return result;
    }
};

} // namespace vox
