#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "VoxLookAndFeel.h"
#include <functional>

namespace vox
{

class VoxKnob : public juce::Component
{
public:
    VoxKnob(juce::AudioProcessorValueTreeState& apvts,
            const juce::String& paramId,
            const juce::String& labelText,
            std::function<juce::Colour()> accentGetterFn)
        : accentGetter(std::move(accentGetterFn))
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setMouseDragSensitivity(135);
        slider.onValueChange = [this]() { refreshText(); };
        addAndMakeVisible(slider);

        nameLbl.setText(labelText, juce::dontSendNotification);
        nameLbl.setJustificationType(juce::Justification::centred);
        nameLbl.setFont(juce::FontOptions(9.8f, juce::Font::bold));
        addAndMakeVisible(nameLbl);

        valLbl.setJustificationType(juce::Justification::centred);
        valLbl.setFont(juce::FontOptions(9.8f));
        addAndMakeVisible(valLbl);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        if (auto* p = apvts.getParameter(paramId))
        {
            paramPtr = p;
            slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
        }

        refreshTheme();
        refreshText();
    }

    void refreshTheme()
    {
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentGetter());
        nameLbl.setColour(juce::Label::textColourId, Colors::textMuted());
        valLbl.setColour(juce::Label::textColourId, Colors::textPrimary());
        repaint();
    }

    void resized() override
    {
        auto b = getLocalBounds();
        nameLbl.setBounds(b.removeFromTop(13));
        valLbl.setBounds(b.removeFromBottom(13));
        slider.setBounds(b);
    }

private:
    void refreshText()
    {
        if (paramPtr != nullptr)
        {
            const float norm = paramPtr->convertTo0to1(static_cast<float>(slider.getValue()));
            valLbl.setText(paramPtr->getText(norm, 18), juce::dontSendNotification);
        }
        else
        {
            valLbl.setText(juce::String(slider.getValue(), 1), juce::dontSendNotification);
        }
    }

    std::function<juce::Colour()> accentGetter;
    juce::Slider slider;
    juce::Label nameLbl, valLbl;
    juce::RangedAudioParameter* paramPtr = nullptr;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace vox
