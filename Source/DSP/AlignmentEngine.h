#pragma once

#include "AlignmentTypes.h"
#include "FeatureAnalyzer.h"
#include "WarpPathSolver.h"
#include "VocalWarper.h"

namespace vox
{

// Top-level Vocal Alignment Engine (VoxLock 2.0):
// 1. Spectral Energy, Onset & YIN Pitch Analysis
// 2. SmartAlign / Constrained DTW + Alignment Rules + Max Timing Diff Deadband + Sync Validation
// 3. WSOLA Time-Warp + SmartPitch (Unison / Auto-Tune Harmonies) + Cepstral Formant Control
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

        // Compute fast per-frame energy profile of aligned output for Energy Display view!
        const int hop = juce::jmax(1, guideTrack.hopSamples);
        const size_t nFrames = guideTrack.frames.size();
        result.alignedEnergyDb.resize(nFrames, -80.0f);
        const int outN = result.alignedAudio.getNumSamples();
        const int chs  = result.alignedAudio.getNumChannels();
        for (size_t f = 0; f < nFrames; ++f)
        {
            const int i0 = juce::jlimit(0, juce::jmax(0, outN - 1), static_cast<int>(f) * hop);
            const int i1 = juce::jmin(outN, i0 + hop);
            double sumSq = 0.0;
            int cnt = 0;
            for (int ch = 0; ch < chs; ++ch)
            {
                const float* ptr = result.alignedAudio.getReadPointer(ch);
                for (int i = i0; i < i1; ++i)
                {
                    sumSq += static_cast<double>(ptr[i]) * static_cast<double>(ptr[i]);
                    ++cnt;
                }
            }
            const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(juce::jmax(1, cnt))));
            result.alignedEnergyDb[f] = (rms > 1.0e-5f) ? juce::jmax(-80.0f, 20.0f * std::log10(rms)) : -80.0f;
        }

        result.warpDubSample       = std::move(solved.warpDubSample);
        result.appliedPitchShiftSt = std::move(pitchPlan.shiftSt);
        result.alignedPitchMidi    = std::move(pitchPlan.alignedMidi);
        result.visualMarkers       = std::move(solved.markers);
        result.validatedSyncPoints = std::move(solved.validatedSyncPoints);

        result.stats.avgAbsShiftMs   = solved.avgAbsShiftMs;
        result.stats.maxAbsShiftMs   = solved.maxAbsShiftMs;
        result.stats.avgPitchShiftCt = pitchPlan.avgAbsPitchShiftCents;
        result.stats.matchedPhrases  = solved.matchedPhrases;
        result.stats.activeSyncPins  = solved.validSyncCount;
        result.stats.invalidSyncPins = solved.invalidSyncCount;
        result.stats.protectedCount  = static_cast<int>(settings.protectedRegions.size());
        result.stats.valid           = true;

        return result;
    }
};

} // namespace vox
