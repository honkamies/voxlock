#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include <utility>

namespace vox
{

namespace ParamID
{
    // Timing & Guardrails
    inline constexpr const char* timingTightness  = "timing_tightness";   // 0..100%
    inline constexpr const char* maxShiftMs       = "max_shift_ms";       // 20..500 ms
    inline constexpr const char* warpSmoothMs     = "warp_smooth_ms";     // 10..200 ms
    inline constexpr const char* phraseFlex       = "phrase_flex";        // 0..100% (protects quiet tails/breaths)

    // Pitch & Formant
    inline constexpr const char* pitchMode        = "pitch_mode";         // 0=Off, 1=Unison Match, 2=Harmony Offset
    inline constexpr const char* pitchTightness   = "pitch_tightness";    // 0..100%
    inline constexpr const char* maxPitchShiftSt  = "max_pitch_shift";    // 0.5..12 st
    inline constexpr const char* transposeSt      = "transpose_st";       // -12..+12 st
    inline constexpr const char* formantPreserve  = "formant_preserve";   // bool
    inline constexpr const char* formantShiftSt   = "formant_shift_st";   // -12..+12 st

    // Output & Monitoring
    inline constexpr const char* alignMix         = "align_mix";          // 0..100% (raw dub -> aligned dub)
    inline constexpr const char* outputGainDb     = "output_gain_db";     // -24..+12 dB
    inline constexpr const char* guideMonitorDb   = "guide_monitor_db";   // -60..+6 dB
    inline constexpr const char* auditionMode     = "audition_mode";      // 0=Aligned, 1=Guide+Aligned, 2=Raw Dub, 3=Guide Only
}

inline const juce::StringArray& getPitchModeNames()
{
    static const juce::StringArray names { "Off (Timing Only)", "Unison Match", "Smart Harmony" };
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
    auto msStr  = [](float v, int) { return juce::String(v, 0) + " ms"; };
    auto stStr  = [](float v, int) { return (v > 0.05f ? "+" : "") + juce::String(v, 1) + " st"; };
    auto dbStr  = [](float v, int) { return (v > 0.05f ? "+" : "") + juce::String(v, 1) + " dB"; };

    // Timing & Guardrails
    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::timingTightness, 1 }, "Timing Tightness",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 85.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::maxShiftMs, 1 }, "Max Time Shift",
        juce::NormalisableRange<float>(20.0f, 500.0f, 5.0f, 0.55f), 220.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(msStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::warpSmoothMs, 1 }, "Warp Smoothness",
        juce::NormalisableRange<float>(10.0f, 200.0f, 1.0f, 0.55f), 45.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(msStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::phraseFlex, 1 }, "Phrase Flex",
        juce::NormalisableRange<float>(0.0f, 100.0f, 1.0f), 25.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctStr)));

    // Pitch & Formant
    params.push_back(std::make_unique<juce::AudioParameterChoice>(
        juce::ParameterID{ ParamID::pitchMode, 1 }, "Pitch Mode",
        getPitchModeNames(), 1)); // Unison Match default

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::pitchTightness, 1 }, "Pitch Match",
        juce::NormalisableRange<float>(0.0f, 100.0f, 0.5f), 65.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(pctStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::maxPitchShiftSt, 1 }, "Max Pitch Shift",
        juce::NormalisableRange<float>(0.5f, 12.0f, 0.1f, 0.6f), 4.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(stStr)));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::transposeSt, 1 }, "Harmony / Transpose",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(stStr)));

    params.push_back(std::make_unique<juce::AudioParameterBool>(
        juce::ParameterID{ ParamID::formantPreserve, 1 }, "Formant Preserve", true));

    params.push_back(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{ ParamID::formantShiftSt, 1 }, "Formant Shift",
        juce::NormalisableRange<float>(-12.0f, 12.0f, 0.1f), 0.0f,
        juce::AudioParameterFloatAttributes().withStringFromValueFunction(stStr)));

    // Output & Monitoring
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
            "Tight Vocal Double",
            {
                { ParamID::timingTightness, 88.0f }, { ParamID::maxShiftMs, 220.0f },
                { ParamID::warpSmoothMs, 42.0f }, { ParamID::phraseFlex, 22.0f },
                { ParamID::pitchMode, 1.0f }, { ParamID::pitchTightness, 70.0f },
                { ParamID::maxPitchShiftSt, 4.0f }, { ParamID::transposeSt, 0.0f },
                { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "Natural Loose Double (Anti-Phase)",
            {
                { ParamID::timingTightness, 65.0f }, { ParamID::maxShiftMs, 180.0f },
                { ParamID::warpSmoothMs, 70.0f }, { ParamID::phraseFlex, 40.0f },
                { ParamID::pitchMode, 1.0f }, { ParamID::pitchTightness, 35.0f },
                { ParamID::maxPitchShiftSt, 2.5f }, { ParamID::transposeSt, 0.0f },
                { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.8f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "Maximum Unison Lock (100%)",
            {
                { ParamID::timingTightness, 100.0f }, { ParamID::maxShiftMs, 300.0f },
                { ParamID::warpSmoothMs, 28.0f }, { ParamID::phraseFlex, 10.0f },
                { ParamID::pitchMode, 1.0f }, { ParamID::pitchTightness, 92.0f },
                { ParamID::maxPitchShiftSt, 6.0f }, { ParamID::transposeSt, 0.0f },
                { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "Harmony Stack (Timing Only)",
            {
                { ParamID::timingTightness, 82.0f }, { ParamID::maxShiftMs, 240.0f },
                { ParamID::warpSmoothMs, 50.0f }, { ParamID::phraseFlex, 30.0f },
                { ParamID::pitchMode, 0.0f }, { ParamID::pitchTightness, 0.0f },
                { ParamID::maxPitchShiftSt, 3.0f }, { ParamID::transposeSt, 0.0f },
                { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        },
        {
            "Smart High Octave Double",
            {
                { ParamID::timingTightness, 90.0f }, { ParamID::maxShiftMs, 220.0f },
                { ParamID::warpSmoothMs, 45.0f }, { ParamID::phraseFlex, 20.0f },
                { ParamID::pitchMode, 2.0f }, { ParamID::pitchTightness, 80.0f },
                { ParamID::maxPitchShiftSt, 12.0f }, { ParamID::transposeSt, 12.0f },
                { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, -1.5f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, -2.0f }
            }
        },
        {
            "ADR Dialogue Sync",
            {
                { ParamID::timingTightness, 94.0f }, { ParamID::maxShiftMs, 400.0f },
                { ParamID::warpSmoothMs, 35.0f }, { ParamID::phraseFlex, 15.0f },
                { ParamID::pitchMode, 0.0f }, { ParamID::pitchTightness, 0.0f },
                { ParamID::maxPitchShiftSt, 2.0f }, { ParamID::transposeSt, 0.0f },
                { ParamID::formantPreserve, 1.0f }, { ParamID::formantShiftSt, 0.0f },
                { ParamID::alignMix, 100.0f }, { ParamID::outputGainDb, 0.0f }
            }
        }
    };
    return presets;
}

} // namespace vox
