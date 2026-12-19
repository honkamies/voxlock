#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "VoxLookAndFeel.h"
#include <array>
#include <functional>

namespace vox
{

// In-Plugin Interactive DAW Quick-Start & Routing Guide Overlay:
// Renders directly inside the VoxLock plugin window (never hidden behind DAW windows!)
// with 4 tabs covering Sidechain routing per DAW, Zero-Sidechain VoxLock Link, and Shortcuts.
class HowToGuideOverlay : public juce::Component
{
public:
    HowToGuideOverlay()
    {
        const char* tabLabels[4] = {
            "1. QUICK START", "2. SIDECHAIN (BY DAW)", "3. VOXLOCK LINK (NO SC)", "4. TOOLS & TIPS"
        };
        for (int i = 0; i < 4; ++i)
        {
            auto& b = tabButtons[static_cast<size_t>(i)];
            b.setButtonText(tabLabels[i]);
            b.onClick = [this, i]() { setActiveTab(i); };
            addAndMakeVisible(b);
        }

        btnClose.setButtonText("CLOSE  [X]");
        btnClose.onClick = [this]() { setVisible(false); };
        addAndMakeVisible(btnClose);

        contentBox.setMultiLine(true, true);
        contentBox.setReadOnly(true);
        contentBox.setScrollbarsShown(true);
        contentBox.setCaretVisible(false);
        contentBox.setPopupMenuEnabled(true);
        addAndMakeVisible(contentBox);

        setActiveTab(0);
        refreshTheme();
    }

    void refreshTheme()
    {
        const bool isLight = currentTheme().isLight;
        contentBox.setColour(juce::TextEditor::backgroundColourId, Colors::bgCanvas());
        contentBox.setColour(juce::TextEditor::outlineColourId,    Colors::borderSubtle());
        contentBox.setColour(juce::TextEditor::textColourId,       Colors::textPrimary());
        contentBox.setFont(juce::FontOptions(13.0f));

        btnClose.setColour(juce::TextButton::buttonColourId,  Colors::captureRed().withAlpha(isLight ? 0.16f : 0.24f));
        btnClose.setColour(juce::TextButton::textColourOffId, isLight ? Colors::captureRed().darker(0.18f) : Colors::captureRed().brighter(0.25f));
        updateTabStyles();
        repaint();
    }

    void setActiveTab(int idx)
    {
        activeTab = juce::jlimit(0, 3, idx);
        updateTabStyles();
        contentBox.setText(getTabContent(activeTab), false);
        contentBox.moveCaretToTop(false);
        repaint();
    }

    void resized() override
    {
        auto card = getLocalBounds().reduced(56, 36);
        auto hdr = card.reduced(16, 12).removeFromTop(30);
        btnClose.setBounds(hdr.removeFromRight(98));

        auto tabsRow = card.reduced(16, 0).withTrimmedTop(50).removeFromTop(30);
        const int tw = tabsRow.getWidth() / 4;
        for (int i = 0; i < 4; ++i)
            tabButtons[static_cast<size_t>(i)].setBounds(tabsRow.removeFromLeft(tw).reduced(3, 1));

        auto body = card.reduced(16, 14).withTrimmedTop(86);
        contentBox.setBounds(body);
    }

    void paint(juce::Graphics& g) override
    {
        // Dim backdrop
        g.setColour(juce::Colours::black.withAlpha(currentTheme().isLight ? 0.45f : 0.72f));
        g.fillRect(getLocalBounds());

        auto card = getLocalBounds().reduced(56, 36).toFloat();
        g.setColour(Colors::bgPanel());
        g.fillRoundedRectangle(card, 12.0f);
        g.setColour(Colors::dubCyan().withAlpha(0.85f));
        g.fillRoundedRectangle(card.getX() + 14.0f, card.getY() + 1.0f, card.getWidth() - 28.0f, 3.0f, 1.5f);
        g.setColour(Colors::borderBright());
        g.drawRoundedRectangle(card.reduced(0.5f), 12.0f, 1.2f);

        auto hdr = card.reduced(16.0f, 12.0f).removeFromTop(30.0f);
        g.setFont(juce::FontOptions(15.5f, juce::Font::bold));
        g.setColour(Colors::textPrimary());
        g.drawText("VOXLOCK 2.2  -  IN-DAW CAPTURE & ROUTING GUIDE", hdr.withTrimmedRight(110.0f), juce::Justification::centredLeft);
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (!getLocalBounds().reduced(56, 36).contains(e.getPosition()))
            setVisible(false);
    }

private:
    void updateTabStyles()
    {
        const bool isLight = currentTheme().isLight;
        for (int i = 0; i < 4; ++i)
        {
            const bool on = (i == activeTab);
            auto& b = tabButtons[static_cast<size_t>(i)];
            b.setToggleState(on, juce::dontSendNotification);
            b.setColour(juce::TextButton::buttonColourId,  on ? Colors::dubCyan().withAlpha(isLight ? 0.18f : 0.26f) : Colors::bgPanelLight());
            b.setColour(juce::TextButton::textColourOffId, on ? (isLight ? Colors::dubCyan().darker(0.20f) : Colors::dubCyan().brighter(0.25f)) : Colors::textMuted());
        }
    }

    static juce::String getTabContent(int tab)
    {
        if (tab == 0)
        {
            return
                "NO EXTERNAL FILE UPLOADING NEEDED!\n"
                "VoxLock reads tracks DIRECTLY inside your DAW in TWO effortless ways:\n\n"
                "====================================================================\n"
                "OPTION A: SIDECHAIN MODE  (Best for 1 Lead + 1 Dub track)\n"
                "====================================================================\n"
                "  1. Put VoxLock on your DUB track (keep Mode = 'Mode: Sidechain (2-Track)').\n"
                "  2. Route your LEAD vocal track into VoxLock's 'Guide Sidechain' input.\n"
                "     (Check the live green DUB + SC signal LEDs right next to CAPTURE!)\n"
                "  3. Click CAPTURE in VoxLock -> press PLAY in your DAW -> press STOP.\n"
                "  4. VoxLock AUTO-STOPS when your DAW stops and aligns BOTH tracks instantly!\n"
                "  5. Play your DAW normally - the aligned Dub stays locked to your DAW timeline.\n\n"
                "====================================================================\n"
                "OPTION B: VOXLOCK LINK MODE  (ZERO Sidechain routing! Best for stacks!)\n"
                "====================================================================\n"
                "  1. Put VoxLock on your LEAD vocal track -> set Mode = 'Mode: Link GUIDE Send'.\n"
                "     (Your Lead vocal passes straight through untouched!)\n"
                "  2. Put VoxLock on your DUB / HARMONY track(s) -> set Mode = 'Mode: Link DUB Align'.\n"
                "  3. Click CAPTURE on ANY one of them -> ALL linked VoxLock instances arm together!\n"
                "  4. Press PLAY in your DAW across the section -> press STOP.\n"
                "  5. Lead broadcasts Guide automatically; every Dub aligns itself on the DAW timeline!\n\n"
                "TIP: Want to commit the aligned vocal back onto a DAW audio track?\n"
                "     Grab the 'DRAG WAV -> DAW' button and drop it straight onto a DAW track!";
        }
        if (tab == 1)
        {
            return
                "SIDECHAIN ROUTING BY DAW  (Mode: Sidechain (2-Track))\n"
                "Watch the 'DUB' and 'SC' LEDs in VoxLock turn GREEN when both tracks arrive!\n\n"
                "--- FL STUDIO ---\n"
                "  1. Put VoxLock on your DUB Mixer Insert.\n"
                "  2. Select your LEAD Mixer Insert -> right-click the bottom routing arrow on\n"
                "     the DUB insert -> choose 'Sidechain to this track'.\n"
                "  3. Open VoxLock -> click the top-left Gear Icon -> VST Wrapper Settings ->\n"
                "     Processing tab -> set 'Guide Sidechain' (input 2) to your Lead track number.\n"
                "  4. Click CAPTURE in VoxLock -> press Play -> Stop in FL Studio.\n\n"
                "--- ABLETON LIVE ---\n"
                "  1. Put VoxLock on your DUB audio track.\n"
                "  2. In VoxLock's device title bar (in the bottom rack), open the 'Sidechain'\n"
                "     dropdown -> choose your LEAD vocal track (Pre FX or Post FX).\n"
                "  3. Click CAPTURE -> press Spacebar (Play) -> Spacebar (Stop).\n\n"
                "--- LOGIC PRO (AU / Apple Silicon) ---\n"
                "  1. Insert VoxLock (AU) on your DUB audio track.\n"
                "  2. Look at the TOP-RIGHT of Logic Pro's grey plugin window title bar\n"
                "     (above VoxLock's UI): click 'Side Chain: None' -> Audio -> pick your LEAD track!\n"
                "     (If upgrading from v2.0: Logic Pro -> Settings -> Plug-In Manager -> Reset & Rescan VoxLock.)\n"
                "  3. Click CAPTURE -> press Spacebar (Play) -> Spacebar (Stop).\n\n"
                "--- REAPER ---\n"
                "  1. Put VoxLock on your DUB track.\n"
                "  2. Drag the 'ROUTE' button from your LEAD track directly onto the VoxLock plugin\n"
                "     window! Reaper automatically routes Lead -> Channels 3/4 (Guide Sidechain).\n"
                "  3. Click CAPTURE -> press Spacebar (Play) -> Spacebar (Stop).\n\n"
                "--- CUBASE / NUENDO ---\n"
                "  1. Insert VoxLock on your DUB track.\n"
                "  2. Click the 'Activate Side-Chain' icon at the top of the plugin header ->\n"
                "     click 'Set Up Side-Chain Routing' -> Add Source -> pick your LEAD track.\n"
                "  3. Click CAPTURE -> press Play -> Stop.\n\n"
                "--- STUDIO ONE ---\n"
                "  1. Insert VoxLock on your DUB track.\n"
                "  2. Click 'Sidechain' at the top of the plugin header -> check your LEAD track.\n"
                "  3. Click CAPTURE -> press Play -> Stop.";
        }
        if (tab == 2)
        {
            return
                "VOXLOCK LINK MODE  -  ZERO SIDECHAIN WIRING REQUIRED!\n\n"
                "Don't want to mess with DAW sidechain menus, OR aligning a 4-track vocal stack?\n"
                "Use VoxLock's built-in Cross-Track Link Hub:\n\n"
                "  STEP 1: Put VoxLock on your LEAD VOCAL track.\n"
                "          Change the top-left Mode dropdown to:  'Mode: Link GUIDE Send'\n"
                "          (Your Lead Vocal passes through cleanly with 0 dB / zero alteration.)\n\n"
                "  STEP 2: Put VoxLock on your DUB 1, DUB 2, HARMONY L, HARMONY R tracks.\n"
                "          Change their Mode dropdown to:        'Mode: Link DUB Align'\n\n"
                "  STEP 3: Click CAPTURE on ANY ONE of those VoxLock plugins.\n"
                "          All linked VoxLock instances in your DAW arm automatically together!\n\n"
                "  STEP 4: Press PLAY in your DAW across the chorus/verse, then press STOP.\n"
                "          - The Guide Send instance automatically broadcasts the Lead Vocal.\n"
                "          - Every Dub Align instance pulls the Guide with sample-accurate DAW\n"
                "            timeline synchronization and aligns itself automatically!\n\n"
                "  STEP 5: Hit PLAY in your DAW to hear the whole vocal stack locked tight!\n"
                "          (You can also drag 'DRAG WAV -> DAW' straight onto a DAW track to\n"
                "          print/commit the aligned vocal without bouncing.)";
        }
        return
            "STUDIO TIPS, GUARDRAILS & SHORTCUTS\n\n"
            "1. PREVENT ROBOTIC PHASING ON UNISON DOUBLES:\n"
            "   - Keep MAX DIFF around 8-20 ms and TIGHTNESS at 80-92% for tight yet wide doubles.\n"
            "   - Set MAX DIFF to 0 ms and TIGHTNESS to 100% only when you want laser-locked transients.\n\n"
            "2. SMARTPITCH FOR HARMONY STACKS:\n"
            "   - 'SmartPitch: Unison Only' locks notes within +/-1.85 semitones of the Guide while\n"
            "     leaving 3rds, 5ths, and octaves completely untouched.\n"
            "   - 'SmartPitch: Unison + Tune Harm.' locks unison notes to the Guide AND gently snaps\n"
            "     harmony notes to the nearest semitone!\n\n"
            "3. MULTI-CLIP DAW TIMELINE FOLLOW (UP TO 12 CLIPS PER SONG):\n"
            "   - Capture Verse 1, Chorus 1, Verse 2, etc. Each new DAW section is saved in its own\n"
            "     CLIP slot with its exact DAW timestamp (e.g. CLIP 1 [0:15-0:34], CLIP 2 [0:48-1:08]).\n"
            "   - With FOLLOW DAW enabled (green), clicking or scrubbing back in your DAW timeline\n"
            "     to any earlier captured clip automatically switches VoxLock to THAT clip's waveform\n"
            "     and moves the gold playhead cursor right to your DAW position!\n"
            "   - Re-capturing the same section updates that clip in place instead of duplicating it.\n\n"
            "4. WAVEFORM ZOOM & PAN CONTROLS:\n"
            "   - Toolbar buttons: '-' (Zoom Out), 'FIT / 2.4x' (Reset), '+' (Zoom In), 'V-' / 'V+' (Vertical Gain).\n"
            "   - Mouse Wheel: Zoom horizontally anchored under your cursor.\n"
            "   - Shift + Wheel (or horizontal trackpad swipe) / Bottom Overview Scrollbar: Pan left & right.\n"
            "   - Ctrl/Cmd + Wheel: Zoom waveform height vertically. Double-click: Reset zoom to FIT.\n\n"
            "5. INTERACTIVE GUARDRAIL TOOLS & VISUAL MODES:\n"
            "   - + PIN (or Alt + Drag from Guide to Dub): Force-lock a stubborn transient.\n"
            "     Right-click near a pin to delete it. Red dashed 'X' = conflicting pin.\n"
            "   - + PROTECT (or Shift + Drag): Protect vibrato, riffs, or breaths.\n"
            "     Right-click inside any Protected Zone to switch Timing+Pitch / Timing Only / Pitch Only!\n"
            "   - WAVEFORM / ENERGY / PITCH: Switch between Guide outline overlay, dB Energy, or Pitch grid.";
    }

    int activeTab = 0;
    std::array<juce::TextButton, 4> tabButtons;
    juce::TextButton btnClose;
    juce::TextEditor contentBox;
};

// Draggable pill button that exports the aligned vocal to a temp 24-bit WAV and drags it straight onto any DAW track!
class DragToDawButton : public juce::Component,
                        public juce::SettableTooltipClient
{
public:
    explicit DragToDawButton(std::function<juce::File()> exportFn)
        : exportCallback(std::move(exportFn))
    {
        setMouseCursor(juce::MouseCursor::DraggingHandCursor);
        setTooltip("Click & drag directly onto a DAW audio track to drop the aligned 24-bit WAV!");
    }

    void paint(juce::Graphics& g) override
    {
        const bool isLight = currentTheme().isLight;
        auto b = getLocalBounds().toFloat().reduced(0.5f);
        const auto accent = Colors::dubCyan();
        g.setColour(accent.withAlpha(hovering ? (isLight ? 0.24f : 0.34f) : (isLight ? 0.14f : 0.20f)));
        g.fillRoundedRectangle(b, 6.0f);
        g.setColour(accent.withAlpha(0.80f));
        g.drawRoundedRectangle(b, 6.0f, 1.0f);

        g.setFont(juce::FontOptions(10.0f, juce::Font::bold));
        g.setColour(isLight ? accent.darker(0.25f) : accent.brighter(0.25f));
        g.drawText("DRAG WAV -> DAW", b, juce::Justification::centred);
    }

    void mouseEnter(const juce::MouseEvent&) override { hovering = true; repaint(); }
    void mouseExit(const juce::MouseEvent&) override  { hovering = false; repaint(); }

    void mouseDown(const juce::MouseEvent&) override { dragStarted = false; }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (dragStarted || e.getDistanceFromDragStart() < 5)
            return;
        dragStarted = true;
        if (exportCallback)
        {
            const auto wav = exportCallback();
            if (wav.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles({ wav.getFullPathName() }, false, this);
        }
    }

private:
    std::function<juce::File()> exportCallback;
    bool hovering = false;
    bool dragStarted = false;
};

} // namespace vox
