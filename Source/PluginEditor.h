#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/VoxLookAndFeel.h"
#include "UI/VoxKnob.h"
#include "UI/WaveformAlignView.h"
#include "UI/UpdateChecker.h"
#include "UI/HowToGuideDialog.h"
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
    void updateViewModeStyles();
    void refreshClipSelector(bool forceRebuild = false);
    void applyThemeSelection(int themeIndex);
    void refreshUpdatePill();

    VoxLockAudioProcessor& processor;
    vox::VoxLookAndFeel lookAndFeel;
    vox::UpdateChecker updateChecker { "2.2.0" };
    vox::UpdateChecker::Status lastUpdateStatus { vox::UpdateChecker::Status::Idle };
    juce::TooltipWindow tooltipWindow { this, 500 };

    // Top Header Controls
    juce::TextButton btnUpdate    { "v2.2.0" };
    juce::TextButton btnPlay      { "PLAY" };
    juce::TextButton btnStop      { "STOP" };
    juce::TextButton btnUndo      { "UNDO" };
    juce::TextButton btnRedo      { "REDO" };
    juce::TextButton btnLoadGuide { "GUIDE" };
    juce::TextButton btnLoadDub   { "DUB" };
    juce::TextButton btnDemoVocal { "DEMO" };
    juce::TextButton btnExportWav { "EXPORT" };
    juce::ComboBox   presetBox;
    juce::ComboBox   themeBox;

    // DAW Capture & Cross-Track Link Strip
    juce::ComboBox   linkRoleBox;
    juce::TextButton btnCapture   { "CAPTURE" };
    vox::DragToDawButton dragToDawBtn;
    juce::TextButton btnHowTo     { "? HOW TO USE" };

    // Multi-Clip Timeline Selector, Auto-Follow DAW, Zoom Controls, Display Modes & Edit Tools
    juce::TextButton btnClipPrev   { "<" };
    juce::ComboBox   clipBox;
    juce::TextButton btnClipNext   { ">" };
    juce::TextButton btnFollowDaw  { "FOLLOW DAW" };
    juce::TextButton btnGroupLink  { "GROUP LINK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> groupLinkAttach;

    juce::TextButton btnZoomOut    { "-" };
    juce::TextButton btnZoomFit    { "1.0x" };
    juce::TextButton btnZoomIn     { "+" };
    juce::TextButton btnVZoomOut   { "V-" };
    juce::TextButton btnVZoomIn    { "V+" };

    juce::TextButton btnViewWave   { "WAVEFORM" };
    juce::TextButton btnViewEnergy { "ENERGY" };
    juce::TextButton btnViewPitch  { "PITCH" };

    juce::TextButton btnToolPlayhead { "SCRUB" };
    juce::TextButton btnToolSyncPin  { "+ PIN" };
    juce::TextButton btnToolProtect  { "+ PROTECT" };
    juce::TextButton btnClearPins    { "CLR PINS" };
    juce::TextButton btnClearProtect { "CLR ZONES" };

    // Centerpiece Multi-Lane Alignment View
    vox::WaveformAlignView waveformView;

    // Bottom Control Deck: Card 1 (Timing & SmartAlign)
    juce::TextButton btnSmartAlign { "SMART ALIGN" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> smartAlignAttach;
    juce::ComboBox alignRuleBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> alignRuleAttach;
    vox::VoxKnob kMaxTimingDiff, kTightness, kMaxShift, kWarpSmooth;

    // Card 2 (SmartPitch & Formant)
    juce::ComboBox pitchModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> pitchModeAttach;
    juce::TextButton btnFormantPreserve { "FORMANT LOCK" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> formantPresAttach;
    vox::VoxKnob kMaxPitchDiff, kPitchTight, kTranspose, kFormantShift;

    // Card 3 (Output, Audition & Stats)
    juce::ComboBox auditionModeBox;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> auditionModeAttach;
    vox::VoxKnob kAlignMix, kOutGain, kGuideMon;

    // In-Plugin Interactive DAW Guide Overlay
    vox::HowToGuideOverlay howToOverlay;

    juce::Rectangle<int> dawBarRect, signalLedRect, cardTimingRect, cardPitchRect, cardOutputRect, statusBarRect;
    uint32_t lastClipListRev = 0;

    std::unique_ptr<juce::FileChooser> fileChooser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxLockAudioProcessorEditor)
};
