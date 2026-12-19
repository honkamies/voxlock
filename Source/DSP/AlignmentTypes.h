#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace vox
{

struct SyncPoint
{
    double guideTimeSec = 0.0;
    double dubTimeSec   = 0.0;
    bool   valid        = true; // False if crossed or demanding destructive stretch!
};

enum class ProtectMode : int
{
    Both       = 0, // Timing + Pitch protected (VocAlign 6 Pro default)
    TimingOnly = 1,
    PitchOnly  = 2
};

struct ProtectedRegion
{
    double startSec = 0.0;
    double endSec   = 0.0;
    ProtectMode mode = ProtectMode::Both;
};

struct FrameFeature
{
    static constexpr size_t numBands = 8;

    float logEnergy = -80.0f;                 // Overall frame RMS in dB
    float onsetFlux = 0.0f;                   // Half-wave spectral flux (consonants/transients)
    std::array<float, numBands> bandDb {};    // 8 log-spaced vocal bands (80 Hz .. 10 kHz)
    float pitchHz = 0.0f;                     // Estimated f0 in Hz (0 if unvoiced)
    float pitchMidi = 0.0f;                   // Continuous MIDI note (69.0 = A4 440Hz)
    float voicing = 0.0f;                     // 0..1 voicing confidence
};

struct AnalysisTrack
{
    double sampleRate = 48000.0;
    int hopSamples = 480;                     // 10 ms hop
    int totalSamples = 0;
    std::vector<FrameFeature> frames;

    double frameToSec(size_t idx) const noexcept
    {
        return (static_cast<double>(idx) * static_cast<double>(hopSamples)) / juce::jmax(1.0, sampleRate);
    }

    double durationSec() const noexcept
    {
        return static_cast<double>(totalSamples) / juce::jmax(1.0, sampleRate);
    }
};

struct AlignmentSettings
{
    bool  smartAlign         = true;   // SmartAlign phrase-island matching across gaps
    int   alignmentRule      = 1;      // 0=LowFlex, 1=Normal, 2=HighFlex, 3=MaxComp, 4=MaxExp
    float maxTimingDiffMs    = 10.0f;  // 0..150 ms deadband tolerance window
    float timingTightnessPct = 90.0f;  // 0..100%
    float maxShiftMs         = 220.0f; // 20..500 ms Sakoe-Chiba guardrail
    float warpSmoothMs       = 42.0f;  // 10..200 ms warp curve smoothing

    int   pitchMode          = 2;      // 0=Off, 1=Match All, 2=SmartPitch Unison Only, 3=SmartPitch Unison + Tune Harmonies
    float maxPitchDiffCents  = 15.0f;  // 0..100 ct deadband tolerance window
    float pitchTightnessPct  = 75.0f;  // 0..100%
    float maxPitchShiftSt    = 4.0f;   // 0.5..12 st
    float transposeSt        = 0.0f;   // -12..+12 st
    bool  formantPreserve    = true;
    float formantShiftSt     = 0.0f;   // -12..+12 st

    std::vector<SyncPoint> syncPoints;
    std::vector<ProtectedRegion> protectedRegions;
};

struct WarpMarker
{
    double guideSec = 0.0;
    double dubSec   = 0.0;
    float  strength = 0.0f;
};

struct AlignmentStats
{
    float avgAbsShiftMs   = 0.0f;
    float maxAbsShiftMs   = 0.0f;
    float avgPitchShiftCt = 0.0f;
    int   matchedPhrases  = 0;
    int   activeSyncPins  = 0;
    int   invalidSyncPins = 0;
    int   protectedCount  = 0;
    bool  valid           = false;
};

struct AlignmentResult
{
    juce::AudioBuffer<float> alignedAudio;
    double sampleRate = 48000.0;

    // Per-frame mapping: guideFrameIndex -> dubSamplePosition
    std::vector<double> warpDubSample;
    // Per-frame pitch shift applied (in semitones)
    std::vector<float> appliedPitchShiftSt;
    // Per-frame resulting aligned pitch in MIDI (for UI pitch contour display)
    std::vector<float> alignedPitchMidi;
    // Per-frame energy of aligned output in dB (for Energy Profile overlay view!)
    std::vector<float> alignedEnergyDb;
    // Visual correspondence markers for UI transient lines
    std::vector<WarpMarker> visualMarkers;
    // Validated sync points (carries valid=true/false for UI red-conflict feedback!)
    std::vector<SyncPoint> validatedSyncPoints;

    AlignmentStats stats;
};

inline float hzToMidi(float hz) noexcept
{
    if (hz <= 20.0f) return 0.0f;
    return 69.0f + 12.0f * std::log2(hz / 440.0f);
}

inline float midiToHz(float midi) noexcept
{
    if (midi <= 1.0f) return 0.0f;
    return 440.0f * std::pow(2.0f, (midi - 69.0f) / 12.0f);
}

// Pure multi-clip DAW timeline matching helpers (used by VoxLockAudioProcessor & unit-tested directly)
struct TimelineRegionSpan
{
    int64_t startSample = 0;
    int64_t lengthSamples = 0;
    bool hasRegion = false;
};

inline int findClipIndexForHostSample(const TimelineRegionSpan* spans, int count,
                                      int64_t hostSample, int64_t preRollToleranceSamples) noexcept
{
    // Pass 1: exact hit inside [start, start + length)
    for (int i = 0; i < count; ++i)
    {
        if (spans[i].hasRegion && spans[i].lengthSamples > 0
            && hostSample >= spans[i].startSample
            && hostSample < spans[i].startSample + spans[i].lengthSamples)
            return i;
    }
    // Pass 2: if stopped/scrubbing slightly before a clip (within preRollToleranceSamples), preview that upcoming clip!
    int bestUpcoming = -1;
    int64_t bestDist = preRollToleranceSamples + 1;
    for (int i = 0; i < count; ++i)
    {
        if (spans[i].hasRegion && spans[i].lengthSamples > 0 && hostSample < spans[i].startSample)
        {
            const int64_t dist = spans[i].startSample - hostSample;
            if (dist <= preRollToleranceSamples && dist < bestDist)
            {
                bestDist = dist;
                bestUpcoming = i;
            }
        }
    }
    return bestUpcoming;
}

inline int chooseSlotIndexForCapture(const TimelineRegionSpan* spans, int count,
                                     int currentActiveSlot, int64_t newStart, int64_t newLen,
                                     bool hasHostPos) noexcept
{
    if (!hasHostPos || newLen <= 0)
        return juce::jlimit(0, count - 1, currentActiveSlot);

    const int64_t newEnd = newStart + newLen;
    // 1. If this capture overlaps an existing clip by >= 40%, update that clip in-place!
    for (int i = 0; i < count; ++i)
    {
        if (!spans[i].hasRegion || spans[i].lengthSamples <= 0) continue;
        const int64_t sEnd = spans[i].startSample + spans[i].lengthSamples;
        const int64_t ovStart = juce::jmax(newStart, spans[i].startSample);
        const int64_t ovEnd   = juce::jmin(newEnd, sEnd);
        const int64_t ovLen   = ovEnd - ovStart;
        const int64_t minLen  = juce::jmin(newLen, spans[i].lengthSamples);
        if (ovLen > 0 && static_cast<double>(ovLen) >= 0.40 * static_cast<double>(minLen))
            return i;
    }
    // 2. If currently selected slot is empty, use it
    const int cur = juce::jlimit(0, count - 1, currentActiveSlot);
    if (!spans[cur].hasRegion && spans[cur].lengthSamples <= 0)
        return cur;
    // 3. Otherwise allocate the first unused clip slot so earlier clips are NEVER overwritten!
    for (int i = 0; i < count; ++i)
    {
        if (!spans[i].hasRegion && spans[i].lengthSamples <= 0)
            return i;
    }
    return cur;
}

} // namespace vox
