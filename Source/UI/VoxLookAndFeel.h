#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace vox
{

enum class ThemeId : int
{
    ObsidianNeon = 0,
    ArcticWhite  = 1,
    BloodMetal   = 2
};

inline const juce::StringArray& getThemeNames()
{
    static const juce::StringArray names {
        "Dark: Obsidian Neon", "Light: Arctic White", "Dark: Blood Metal"
    };
    return names;
}

struct ThemeColors
{
    ThemeId id = ThemeId::ObsidianNeon;
    bool isLight = false;

    juce::Colour bgDeep       { 0xFF0A0D14 };
    juce::Colour bgPanel      { 0xFF121824 };
    juce::Colour bgPanelLight { 0xFF1A2233 };
    juce::Colour bgCanvas     { 0xFF0B0F18 };
    juce::Colour borderSubtle { 0xFF232D42 };
    juce::Colour borderBright { 0xFF364563 };

    juce::Colour knobTop      { 0xFF28334A };
    juce::Colour knobBottom   { 0xFF111623 };

    juce::Colour textPrimary  { 0xFFEDF2FA };
    juce::Colour textMuted    { 0xFF8B9AB6 };
    juce::Colour textDim      { 0xFF566580 };

    juce::Colour guideGold    { 0xFFFFB946 };
    juce::Colour dubCyan      { 0xFF22D3EE };
    juce::Colour pitchViolet  { 0xFFA78BFA };
    juce::Colour protectGreen { 0xFF10E8A4 };
    juce::Colour captureRed   { 0xFFFF5271 };
};

inline ThemeColors& currentTheme() noexcept
{
    static ThemeColors t;
    return t;
}

inline void applyThemeColors(ThemeId id) noexcept
{
    auto& t = currentTheme();
    t.id = id;

    if (id == ThemeId::ArcticWhite)
    {
        t.isLight      = true;
        t.bgDeep       = juce::Colour(0xFFE7ECF3);
        t.bgPanel      = juce::Colour(0xFFFFFFFF);
        t.bgPanelLight = juce::Colour(0xFFF1F5FA);
        t.bgCanvas     = juce::Colour(0xFFE3E9F3);
        t.borderSubtle = juce::Colour(0xFFCBD5E1);
        t.borderBright = juce::Colour(0xFF94A3B8);

        t.knobTop      = juce::Colour(0xFFFFFFFF);
        t.knobBottom   = juce::Colour(0xFFCBD5E1);

        t.textPrimary  = juce::Colour(0xFF0F172A);
        t.textMuted    = juce::Colour(0xFF475569);
        t.textDim      = juce::Colour(0xFF64748B);

        t.guideGold    = juce::Colour(0xFFD97706);
        t.dubCyan      = juce::Colour(0xFF0284C7);
        t.pitchViolet  = juce::Colour(0xFF7C3AED);
        t.protectGreen = juce::Colour(0xFF059669);
        t.captureRed   = juce::Colour(0xFFDC2626);
    }
    else if (id == ThemeId::BloodMetal)
    {
        t.isLight      = false;
        t.bgDeep       = juce::Colour(0xFF050507);
        t.bgPanel      = juce::Colour(0xFF0F0A0C);
        t.bgPanelLight = juce::Colour(0xFF191014);
        t.bgCanvas     = juce::Colour(0xFF080506);
        t.borderSubtle = juce::Colour(0xFF331118);
        t.borderBright = juce::Colour(0xFF6B1826);

        t.knobTop      = juce::Colour(0xFF26161B);
        t.knobBottom   = juce::Colour(0xFF0A0607);

        t.textPrimary  = juce::Colour(0xFFF9ECEE);
        t.textMuted    = juce::Colour(0xFFB38B92);
        t.textDim      = juce::Colour(0xFF734F56);

        t.guideGold    = juce::Colour(0xFFFF7A59);
        t.dubCyan      = juce::Colour(0xFFFF1E3C);
        t.pitchViolet  = juce::Colour(0xFFFB3C66);
        t.protectGreen = juce::Colour(0xFFE03150);
        t.captureRed   = juce::Colour(0xFFFF1434);
    }
    else
    {
        t.isLight      = false;
        t.bgDeep       = juce::Colour(0xFF0A0D14);
        t.bgPanel      = juce::Colour(0xFF121824);
        t.bgPanelLight = juce::Colour(0xFF1A2233);
        t.bgCanvas     = juce::Colour(0xFF0B0F18);
        t.borderSubtle = juce::Colour(0xFF232D42);
        t.borderBright = juce::Colour(0xFF364563);

        t.knobTop      = juce::Colour(0xFF28334A);
        t.knobBottom   = juce::Colour(0xFF111623);

        t.textPrimary  = juce::Colour(0xFFEDF2FA);
        t.textMuted    = juce::Colour(0xFF8B9AB6);
        t.textDim      = juce::Colour(0xFF566580);

        t.guideGold    = juce::Colour(0xFFFFB946);
        t.dubCyan      = juce::Colour(0xFF22D3EE);
        t.pitchViolet  = juce::Colour(0xFFA78BFA);
        t.protectGreen = juce::Colour(0xFF10E8A4);
        t.captureRed   = juce::Colour(0xFFFF5271);
    }
}

namespace Colors
{
    inline juce::Colour bgDeep()       noexcept { return currentTheme().bgDeep; }
    inline juce::Colour bgPanel()      noexcept { return currentTheme().bgPanel; }
    inline juce::Colour bgPanelLight() noexcept { return currentTheme().bgPanelLight; }
    inline juce::Colour bgCanvas()     noexcept { return currentTheme().bgCanvas; }
    inline juce::Colour borderSubtle() noexcept { return currentTheme().borderSubtle; }
    inline juce::Colour borderBright() noexcept { return currentTheme().borderBright; }

    inline juce::Colour textPrimary()  noexcept { return currentTheme().textPrimary; }
    inline juce::Colour textMuted()    noexcept { return currentTheme().textMuted; }
    inline juce::Colour textDim()      noexcept { return currentTheme().textDim; }

    inline juce::Colour guideGold()    noexcept { return currentTheme().guideGold; }
    inline juce::Colour dubCyan()      noexcept { return currentTheme().dubCyan; }
    inline juce::Colour pitchViolet()  noexcept { return currentTheme().pitchViolet; }
    inline juce::Colour protectGreen() noexcept { return currentTheme().protectGreen; }
    inline juce::Colour captureRed()   noexcept { return currentTheme().captureRed; }
}

class VoxLookAndFeel : public juce::LookAndFeel_V4
{
public:
    VoxLookAndFeel()
    {
        refreshThemeColours();
    }

    void refreshThemeColours()
    {
        const auto& t = currentTheme();
        setColour(juce::ResizableWindow::backgroundColourId, t.bgDeep);
        setColour(juce::ComboBox::backgroundColourId, t.bgPanelLight);
        setColour(juce::ComboBox::outlineColourId, t.borderBright);
        setColour(juce::ComboBox::textColourId, t.textPrimary);
        setColour(juce::ComboBox::arrowColourId, t.textMuted);
        setColour(juce::PopupMenu::backgroundColourId, t.bgPanel);
        setColour(juce::PopupMenu::textColourId, t.textPrimary);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, t.dubCyan.withAlpha(0.24f));
        setColour(juce::PopupMenu::highlightedTextColourId, t.textPrimary);
        setColour(juce::TextButton::buttonColourId, t.bgPanelLight);
        setColour(juce::TextButton::buttonOnColourId, t.dubCyan.withAlpha(0.28f));
        setColour(juce::TextButton::textColourOffId, t.textMuted);
        setColour(juce::TextButton::textColourOnId, t.textPrimary);
    }

    void drawRotarySlider(juce::Graphics& g, int x, int y, int width, int height,
                          float sliderPos, float startAngle, float endAngle,
                          juce::Slider& slider) override
    {
        const auto& t = currentTheme();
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
        g.setColour(t.borderSubtle.withAlpha(0.95f * alpha));
        g.strokePath(track, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float angle = startAngle + sliderPos * (endAngle - startAngle);
        if (sliderPos > 0.002f)
        {
            juce::Path valArc;
            valArc.addCentredArc(cx, cy, arcR, arcR, 0.0f, startAngle, angle, true);
            g.setColour(accent.withAlpha((t.isLight ? 0.18f : 0.24f) * alpha));
            g.strokePath(valArc, juce::PathStrokeType(6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(accent.withAlpha(alpha));
            g.strokePath(valArc, juce::PathStrokeType(2.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        const float knobR = r * 0.72f;
        juce::ColourGradient grad(t.knobTop, cx, cy - knobR,
                                  t.knobBottom, cx, cy + knobR, false);
        g.setGradientFill(grad);
        g.fillEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

        g.setColour((slider.isMouseOverOrDragging() ? accent.withAlpha(0.85f) : t.borderBright).withAlpha(alpha));
        g.drawEllipse(cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f, 1.15f);

        juce::Path ptr;
        ptr.addRoundedRectangle(-1.2f, -knobR + 3.0f, 2.4f, knobR * 0.56f, 1.1f);
        ptr.applyTransform(juce::AffineTransform::rotation(angle).translated(cx, cy));
        g.setColour((t.isLight ? accent.darker(0.15f) : accent.brighter(0.25f)).withAlpha(alpha));
        g.fillPath(ptr);
    }

    void drawButtonBackground(juce::Graphics& g, juce::Button& button,
                              const juce::Colour& bg, bool over, bool down) override
    {
        const auto& t = currentTheme();
        auto b = button.getLocalBounds().toFloat().reduced(0.5f);
        const float corner = juce::jmin(6.0f, b.getHeight() * 0.35f);
        auto c = down
            ? (t.isLight ? bg.darker(0.10f) : bg.brighter(0.15f))
            : (over ? (t.isLight ? bg.darker(0.05f) : bg.brighter(0.08f)) : bg);
        g.setColour(c);
        g.fillRoundedRectangle(b, corner);
        g.setColour(button.getToggleState()
                    ? button.findColour(juce::TextButton::textColourOnId).withAlpha(0.75f)
                    : t.borderBright);
        g.drawRoundedRectangle(b, corner, 1.0f);
    }

    void drawComboBox(juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box) override
    {
        const auto& t = currentTheme();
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
        g.setColour(t.textMuted);
        g.strokePath(p, juce::PathStrokeType(1.5f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
    }
};

} // namespace vox
