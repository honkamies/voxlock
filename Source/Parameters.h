#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <utility>

namespace vox
{

namespace ParamID
{
    // Timing & VocAlign 6 Pro Guardrails
    inline constexpr const char* smartAlign        = "smart_align";        // bool: phrase-island matching across gaps
    inline constexpr const char* alignmentRule     = "alignment_rule";     // 0=LowFlex, 1=Normal, 2=HighFlex, 3=MaxComp, 4=MaxExp
    inline constexpr const char* maxTimingDiffMs   = "max_timing_diff_ms"; // 0..150 ms deadband (0 = Tight!)
    inline constexpr const char* timingTightness   = "timing_tightness";   // 0..100%
    inline constexpr const char* maxShiftMs        = "max_shift_ms";       // 20..500 ms search band
    inline constexpr const char* warpSmoothMs      = "warp_smooth_ms";     // 10..200 ms

    // SmartPitch & Formant
    inline constexpr const char* pitchMode         = "pitch_mode";         // 0=Off, 1=Match All, 2=SmartPitch Unison Only, 3=SmartPitch Unison + Tune Harmonies
    inline constexpr const char* maxPitchDiffCents = "max_pitch_diff_ct";  // 0..100 cents deadband
    inline constexpr const char* pitchTightness    = "pitch_tightness";    // 0..100%
    inline constexpr const char* maxPitchShiftSt   = "max_pitch_shift";    // 0.5..12 st
    inline constexpr const char* transposeSt       = "transpose_st";       // -12..+12 st
    inline constexpr const char* formantPreserve   = "formant_preserve";   // bool
    inline constexpr const char* formantShiftSt    = "formant_shift_st";   // -12..+12 st

    // Output, Monitoring & Process Group
    inline constexpr const char* groupLink         = "group_link";         // bool: Process Group (align all Dub 1-4 together!)
    inline constexpr const char* alignMix          = "align_mix";          // 0..100%
    inline constexpr const char* outputGainDb      = "output_gain_db";     // -24..+12 dB
    inline constexpr const char* guideMonitorDb    = "guide_monitor_db";   // -60..+6 dB
    inline constexpr const char* auditionMode      = "audition_mode";      // 0=Aligned, 1=Guide+Aligned, 2=Raw Dub, 3=Guide Only
}

inline const juce::StringArray& getAlignmentRuleNames()
{
    static const juce::StringArray names {
        "Low Flexibility", "Normal Flexibility", "High Flexibility", "Max Compression", "Max Expansion"
    };
    return names;
}

inline const juce::StringArray& getPitchModeNames()
{
    static const juce::StringArray names {
        "Off (Timing Only)",
        "Match All to Guide",
        "SmartPitch: Unison Only",
        "SmartPitch: Unison + Tune Harm."
    };
    return names;
}

inline const juce::StringArray& getAuditionModeNames()
{
    static const juce::StringArray names { "Aligned Dub", "Guide + Aligned", "Raw Dub", "Guide Only" };
    return names;
}

inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
{
    std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

    auto pctStr = [](float v, int) { return juce::String(v, 0) + " %"; };
    auto msStr  = [](float v, int) { return (v < 0.5f) ? juce::String("0 ms (Tight)") : (juce::String(v, 0) + " ms"); };
    auto ctStr  = [](float v, int) { return (v < 0.5f) ? juce::String("0 ct (Tight)") : (juce::String(v, 0) + " ct"); };
    auto stStr  = [](float v, int) { return (v > 0.05f ? "+" : "") + juce::String(v, 1) + " st"; };
    auto dbStr  = [](float v, int) { return (v > 0.05f ? "+" : "") + juce::String(v, 1) + " dB"; };

    // Timing & VocAlign 6 Pro Guardrails
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ ParamID::smartAlign, 1 }, "SmartAlign", true));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamID::alignmentRule, 1 }, "Alignment Rule",
        getAlignmentRuleNames(), 1)); // Normal Flexibility

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::maxTimingDiffMs, 1 }, "Max Timing Diff",
        juce::NormalisableRange<float>(0.0f, 150.0f, 1.0f, 0.55f), 10.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(msStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::timingTightness, 1 }, "Timing Tightness",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 90.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::maxShiftMs, 1 }, "Max Time Shift",
        juce::NormalisableRange<float>(20.0f, 500.0f, 5.0f, 0.55f), 220.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(msStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::warpSmoothMs, 1 }, "Warp Smoothness",
        juce::NormalisableRange<float>(10.0f, 200.0f, 1.0f, 0.55f), 42.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(msStr)));

    // SmartPitch & Formant
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamID::pitchMode, 1 }, "SmartPitch Mode",
        getPitchModeNames(), 2)); // SmartPitch: Unison Only default!

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::maxPitchDiffCents, 1 }, "Max Pitch Diff",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f, 0.65f), 15.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(ctStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::pitchTightness, 1 }, "Pitch Strength",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 75.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::maxPitchShiftSt, 1 }, "Max Pitch Shift",
        juce::NormalisableRange<float>(0.5f, 12.0f, 0.1f, 0.6f), 4.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(stStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::transposeSt, 1 }, "Transpose",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(stStr)));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ ParamID::formantPreserve, 1 }, "Formant Lock", true));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::formantShiftSt, 1 }, "Formant Shift",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(stStr)));

    // Output, Monitoring & Group Link
    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ ParamID::groupLink, 1 }, "Process Group Link", true));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::alignMix, 1 }, "Align Mix",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 100.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::outputGainDb, 1 }, "Output Gain",
        juce::NormalisableRange<float>(-24.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(dbStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::guideMonitorDb, 1 }, "Guide Monitor",
        juce::NormalisableRange<float>(-60.0f, 6.0f, 0.5f), -3.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(dbStr)));

    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamID::auditionMode, 1 }, "Audition Mode",
        getAuditionModeNames(), 0));

    return { params.begin(), params.end() };
}

struct VoxPreset
{
    juce::String name;
    std::vector<std::pair<const char*, float>> values;
};

inline const std::vector<VoxPreset>& getFactoryPresets()
{
    static const std::vector<VoxPreset> presets = {
        {
            "Tight Vocal Double (SmartAlign)",
            {
                { ParamID::smartAlign, 1.0f }, { ParamID::alignmentRule, 1.0f },
                { ParamID::maxTimingDiffMs, 8.0f }, { ParamID::timingTightness, 92.0f },
                { ParamID::maxShiftMs, 220.0f }, { ParamID::warpSmoothMs, 40.0f },
                { ParamID::pitchMode, 2.0f }, { ParamID::maxPitchDiffCents, 15.0f },
                { ParamID::pitchTightness, 75.0f }, { ParamID::maxPitchShiftSt, 4.0f },
                { ParamID::transposeSt, 0.0f }, { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "Natural Loose Double (Anti-Phase)",
            {
                { ParamID::smartAlign, 1.0f }, { ParamID::alignmentRule, 0.0f },
                { ParamID::maxTimingDiffMs, 28.0f }, { ParamID::timingTightness, 75.0f },
                { ParamID::maxShiftMs, 180.0f }, { ParamID::warpSmoothMs, 65.0f },
                { ParamID::pitchMode, 2.0f }, { ParamID::maxPitchDiffCents, 25.0f },
                { ParamID::pitchTightness, 45.0f }, { ParamID::maxPitchShiftSt, 2.5f },
                { ParamID::transposeSt, 0.0f }, { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.8f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "SmartPitch Harmony Stack (Auto-Tune Harm.)",
            {
                { ParamID::smartAlign, 1.0f }, { ParamID::alignmentRule, 1.0f },
                { ParamID::maxTimingDiffMs, 12.0f }, { ParamID::timingTightness, 88.0f },
                { ParamID::maxShiftMs, 240.0f }, { ParamID::warpSmoothMs, 45.0f },
                { ParamID::pitchMode, 3.0f }, { ParamID::maxPitchDiffCents, 12.0f },
                { ParamID::pitchTightness, 82.0f }, { ParamID::maxPitchShiftSt, 4.0f },
                { ParamID::transposeSt, 0.0f }, { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "Maximum Unison Lock (0 ms / 0 ct)",
            {
                { ParamID::smartAlign, 1.0f }, { ParamID::alignmentRule, 2.0f },
                { ParamID::maxTimingDiffMs, 0.0f }, { ParamID::timingTightness, 100.0f },
                { ParamID::maxShiftMs, 300.0f }, { ParamID::warpSmoothMs, 26.0f },
                { ParamID::pitchMode, 1.0f }, { ParamID::maxPitchDiffCents, 0.0f },
                { ParamID::pitchTightness, 95.0f }, { ParamID::maxPitchShiftSt, 6.0f },
                { ParamID::transposeSt, 0.0f }, { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "ADR Dialogue Sync (Timing Only)",
            {
                { ParamID::smartAlign, 1.0f }, { ParamID::alignmentRule, 2.0f },
                { ParamID::maxTimingDiffMs, 5.0f }, { ParamID::timingTightness, 96.0f },
                { ParamID::maxShiftMs, 420.0f }, { ParamID::warpSmoothMs, 32.0f },
                { ParamID::pitchMode, 0.0f }, { ParamID::maxPitchDiffCents, 20.0f },
                { ParamID::pitchTightness, 0.0f }, { ParamID::maxPitchShiftSt, 2.0f },
                { ParamID::transposeSt, 0.0f }, { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "High Octave Formant Double",
            {
                { ParamID::smartAlign, 1.0f }, { ParamID::alignmentRule, 1.0f },
                { ParamID::maxTimingDiffMs, 10.0f }, { ParamID::timingTightness, 90.0f },
                { ParamID::maxShiftMs, 220.0f }, { ParamID::warpSmoothMs, 44.0f },
                { ParamID::pitchMode, 1.0f }, { ParamID::maxPitchDiffCents, 10.0f },
                { ParamID::pitchTightness, 85.0f }, { ParamID::maxPitchShiftSt, 12.0f },
                { ParamID::transposeSt, 12.0f }, { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, -1.5f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, -2.0f }
            }
        }
    };
    return presets;
}

} // namespace vox
