#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vox
{

namespace Colors
{
    inline const juce::Colour bgDeep       { 0xFF0A0D14 };
    inline const juce::Colour bgPanel      { 0xFF121824 };
    inline const juce::Colour bgPanelLight { 0xFF1A2233 };
    inline const juce::Colour bgCanvas     { 0xFF0B0F18 };
    inline const juce::Colour borderSubtle { 0xFF232D42 };
    inline const juce::Colour borderBright { 0xFF364563 };

    inline const juce::Colour textPrimary  { 0xFFEDF2FA };
    inline const juce::Colour textMuted    { 0xFF8B9AB6 };
    inline const juce::Colour textDim      { 0xFF566580 };

    inline const juce::Colour guideGold    { 0xFFFFB946 };
    inline const juce::Colour dubCyan      { 0xFF22D3EE };
    inline const juce::Colour pitchViolet  { 0xFFA78BFA };
    inline const juce::Colour protectGreen { 0xFF10E8A4 };
    inline const juce::Colour captureRed   { 0xFFFF5271 };
}

class VoxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, Colors::bgDeep);
        setColour(juce::ComboBox::backgroundColourId, Colors::bgPanelLight);
        setColour(juce::ComboBox::outlineColourId, Colors::borderBright);
        setColour(juce::ComboBox::textColourId, Colors::textPrimary);
        setColour(juce::PopupMenu::backgroundColourId, Colors::bgPanel);
        setColour(juce::PopupMenu::textColourId, Colors::textPrimary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Colors::dubCyan.withAlpha(0.24f));
        setColour(juce::PopupMenu::highlightedTextColourId, Colors::textPrimary);
        setColour(juce::TextButton::buttonColourId, Colors::bgPanelLight);
        setColour(juce::TextButton::buttonOnColourId, Colors::dubCyan.withAlpha(0.28f));
        setColour(juce::TextButton::textColourOffId, Colors::textMuted);
        setColour(juce::TextButton::textColourOnId, Colors::textPrimary);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider& slider) override
    {
        const auto bounds = juce::Rectangle<float>(static_cast<float>(x), static_cast<float>(y),
                                                   static_cast<float>(width), static_cast<float>(height)).reduced(3.5f);
        const float r = juce::jmin(bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float arcR = r - 2.0f;
        const auto accent = slider.findColour(juce::Slider::rotarySliderFillColourId);
        const float alpha = slider.isEnabled() ? 1.0f : 0.35f;

        juce::Path track;
        track.addCentredArc(cx, cy, arcR, arcR, 0.0f, startAngle, endAngle, true);
        g.setColour(Colors::borderSubtle.withAlpha(0.9f * alpha));
        g.strokePath(track, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        if (sliderPos > 0.002f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, startAngle, angle, true);
            g.setColour(accent.withAlpha(0.22f * alpha));
            g.strokePath(valArc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(accent.withAlpha(alpha));
            g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float knobR = r * 0.72f;
        juce::ColourGradient grad(juce::Colour(0xFF28334A), cx, cy - knobR,
                                  juce::Colour(0xFF111623), cx, cy + knobR, false);
        g.setGradientFill(grad);
        g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        g.setColour((slider.isMouseOverOrDragging() ? accent.withAlpha(0.8f) : Colors::borderBright).withAlpha(alpha));
        g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.1f);

        juce::Path ptr;
        ptr.addRoundedRectangle(-1.2f, -knobR + 3.0f, 2.4f, knobR * 0.56f, 1.1f);
        ptr.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour(accent.brighter(0.25f).withAlpha(alpha));
        g.fillPath(ptr);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& bg, bool over, bool down) override
    {
        auto b = button.getLocalBounds().toFloat().reduced(0.5f);
        const float corner = juce::jmin(6.0f, b.getHeight() * 0.35f);
        auto c = down ? bg.brighter(0.15f) : (over ? bg.brighter(0.08f) : bg);
        g.setColour(c);
        g.fillRoundedRectangle(b, corner);
        g.setColour(button.getToggleState()
                    ? button.findColour(juce::TextButton::textColourOnId).withAlpha(0.75f)
                    : Colors::borderBright);
        g.drawRoundedRectangle(b, corner, 1.0f);
    }

    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        auto b = juce::Rectangle<float>(0.5f, 0.5f, static_cast<float>(w) - 1.0f, static_cast<float>(h) - 1.0f);
        g.setColour(box.findColour(juce::ComboBox::backgroundColourId));
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(box.findColour(juce::ComboBox::outlineColourId));
        g.drawRoundedRectangle(b, 6.0f, 1.0f);

        const float cx = static_cast<float>(w) - 13.0f;
        const float cy = static_cast<float>(h) * 0.5f;
        juce::Path p;
        p.startNewSubPath(cx - 4.0f, cy - 2.0f);
        p.lineTo(cx, cy + 2.5f);
        p.lineTo(cx + 4.0f, cy - 2.0f);
        g.setColour(Colors::textMuted);
        g.strokePath(p, juce::PathStrokeType(1.5f));
    }
};

} // namespace vox
