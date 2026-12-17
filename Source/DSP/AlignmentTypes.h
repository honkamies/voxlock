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
};

struct ProtectedRegion
{
    double startSec = 0.0;
    double endSec   = 0.0;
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
    float timingTightnessPct = 85.0f;  // 0..100%
    float maxShiftMs         = 220.0f; // 20..500 ms Sakoe-Chiba guardrail
    float warpSmoothMs       = 45.0f;  // 10..200 ms warp curve smoothing
    float phraseFlexPct      = 25.0f;  // 0..100% ease quiet regions toward natural timing

    int   pitchMode          = 1;      // 0=Off, 1=Unison Match, 2=Smart Harmony
    float pitchTightnessPct  = 65.0f;  // 0..100%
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
    int   activeSyncPins  = 0;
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
    // Visual correspondence markers for UI transient lines
    std::vector<WarpMarker> visualMarkers;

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

} // namespace vox
