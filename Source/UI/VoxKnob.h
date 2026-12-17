#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "VoxLookAndFeel.h"

namespace vox
{

class VoxKnob : public juce::Component
{
public:
    VoxKnob(juce::AudioProcessorValueTreeState& apvts,
            const juce::String& paramId,
            const juce::String& labelText,
            juce::Colour accentColour)
    {
        slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        slider.setColour(juce::Slider::rotarySliderFillColourId, accentColour);
        slider.setMouseDragSensitivity(135);
        slider.onValueChange = [this]() { refreshText(); };
        addAndMakeVisible(slider);

        nameLbl.setText(labelText, juce::dontSendNotification);
        nameLbl.setJustificationType(juce::Justification::centred);
        nameLbl.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        nameLbl.setColour(juce::Label::textColourId, Colors::textMuted);
        addAndMakeVisible(nameLbl);

        valLbl.setJustificationType(juce::Justification::centred);
        valLbl.setFont(juce::FontOptions(10.0f));
        valLbl.setColour(juce::Label::textColourId, Colors::textPrimary);
        addAndMakeVisible(valLbl);

        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, paramId, slider);
        if (auto* p = apvts.getParameter(paramId))
        {
            paramPtr = p;
            slider.setDoubleClickReturnValue(true, p->convertFrom0to1(p->getDefaultValue()));
        }
        refreshText();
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
            valLbl.setText(paramPtr->getText(norm, 16), juce::dontSendNotification);
        }
        else
        {
            valLbl.setText(juce::String(slider.getValue(), 1), juce::dontSendNotification);
        }
    }

    juce::Slider slider;
    juce::Label nameLbl, valLbl;
    juce::RangedAudioParameter* paramPtr = nullptr;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
};

} // namespace vox
