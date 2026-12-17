#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/VoxLookAndFeel.h"
#include "UI/VoxKnob.h"
#include "UI/WaveformAlignView.h"
#include <array>

class VoxLockAudioProcessorEditor : public juce::AudioProcessorEditor,
                                    private juce::Timer
{
public:
    explicit VoxLockAudioProcessorEditor(VoxLockAudioProcessor&);
    ~VoxLockAudioProcessorEditor() override;

    void paint(juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void updateToolButtonStyles();
    void updateSlotButtonStyles();

    VoxLockAudioProcessor& processor;
    vox::VoxLookAndFeel lookAndFeel;
    juce::TooltipWindow tooltipWindow { this, 500 };

    // Top Header Controls
    juce::TextButton btnCapture   { "CAPTURE" };
    juce::TextButton btnPlay      { "PLAY" };
    juce::TextButton btnStop      { "STOP" };
    juce::TextButton btnLoadGuide { "LOAD GUIDE" };
    juce::TextButton btnLoadDub   { "LOAD DUB" };
    juce::TextButton btnDemoVocal { "DEMO VOCAL" };
    juce::TextButton btnExportWav { "EXPORT WAV" };
    juce::ComboBox   presetBox;

    // Multi-Dub Stack Tabs + Interactive Edit Tools
    std::array<juce::TextButton, VoxLockAudioProcessor::numDubSlots> slotButtons;
    juce::TextButton btnToolPlayhead { "SCRUB" };
    juce::TextButton btnToolSyncPin  { "+ SYNC PIN" };
    juce::TextButton btnToolProtect  { "+ PROTECT" };
    juce::TextButton btnClearPins    { "CLEAR PINS" };
    juce::TextButton btnClearProtect { "CLEAR ZONES" };

    // Centerpiece Multi-Lane Alignment View
    vox::WaveformAlignView waveformView;

    // Bottom Control Deck: Card 1 (Timing & Guardrails)
    vox::VoxKnob kTightness, kMaxShift, kWarpSmooth, kPhraseFlex;

    // Card 2 (Pitch & Formant)
    juce::ComboBox pitchModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pitchModeAttach;
    juce::TextButton btnFormantPreserve { "FORMANT LOCK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> formantPresAttach;
    vox::VoxKnob kPitchTight, kMaxPitch, kTranspose, kFormantShift;

    // Card 3 (Output, Audition & Stats)
    juce::ComboBox auditionModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> auditionModeAttach;
    vox::VoxKnob kAlignMix, kOutGain, kGuideMon;

    // Card Rectangles for painting sleek dark frames
    juce::Rectangle<int> cardTimingRect, cardPitchRect, cardOutputRect, statusBarRect;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxLockAudioProcessorEditor)
};
