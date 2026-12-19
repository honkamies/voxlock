#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "VoxLookAndFeel.h"
#include <vector>
#include <cmath>
#include <algorithm>

namespace vox
{

// Interactive VocAlign 6 Pro-inspired Vocal Alignment Visualizer:
// - DisplayMode::Waveform: Guide Lane + Dub Lane (Ghost Raw + Glow Aligned + Guide Gold Overlay Outline!) + Pitch Lane
// - DisplayMode::Energy:   VocAlign-style Energy Profile overlay (Guide Gold vs Raw Dub Gray vs Aligned Cyan) + Pitch Lane
// - DisplayMode::Pitch:    Expanded full-focus SmartPitch Contour view (Guide Gold vs Raw Dub Gray vs Aligned Violet)
// - Validated Sync Points: Red dashed warning + X badge if a pin conflicts or requests destructive stretch
// - Protected Regions:     Right-click any zone to switch Timing+Pitch / Timing Only / Pitch Only / Delete!
class WaveformAlignView : public juce::Component,
                          public juce::FileDragAndDropTarget
{
public:
    enum class EditTool    { Playhead = 0, SyncPin = 1, ProtectZone = 2 };
    enum class DisplayMode { Waveform = 0, Energy = 1, Pitch = 2 };

    explicit WaveformAlignView(VoxLockAudioProcessor& p) : processor(p) {}

    void setEditTool(EditTool t) { editTool = t; repaint(); }
    EditTool getEditTool() const noexcept { return editTool; }

    void setDisplayMode(DisplayMode m)
    {
        displayMode = m;
        resized();
        repaint();
    }
    DisplayMode getDisplayMode() const noexcept { return displayMode; }

    // Horizontal & Vertical Waveform Zoom Controls (also controllable via buttons, Wheel, Trackpad swipe, Ctrl+Wheel!)
    void zoomHorizontalBy(double factor)
    {
        if (totalDurationSec <= 0.1) return;
        const double span = juce::jmax(0.05, viewEndSec - viewStartSec);
        const double playSec = processor.getActivePlayheadSec();
        const double anchorSec = (playSec >= viewStartSec && playSec <= viewEndSec)
            ? playSec : (viewStartSec + span * 0.5);
        const double anchorNorm = (anchorSec - viewStartSec) / span;
        const double newSpan = juce::jlimit(0.12, totalDurationSec, span * factor);

        viewStartSec = juce::jlimit(0.0, juce::jmax(0.0, totalDurationSec - newSpan), anchorSec - anchorNorm * newSpan);
        viewEndSec   = juce::jmin(totalDurationSec, viewStartSec + newSpan);
        repaint();
    }

    void zoomVerticalBy(float factor)
    {
        verticalZoom = juce::jlimit(0.5f, 6.0f, verticalZoom * factor);
        repaint();
    }

    void zoomReset()
    {
        viewStartSec = 0.0;
        viewEndSec   = juce::jmax(0.01, totalDurationSec);
        verticalZoom = 1.0f;
        repaint();
    }

    double getHorizontalZoomFactor() const noexcept
    {
        const double span = juce::jmax(0.01, viewEndSec - viewStartSec);
        return (totalDurationSec > 0.05) ? juce::jmax(1.0, totalDurationSec / span) : 1.0;
    }

    float getVerticalZoomFactor() const noexcept { return verticalZoom; }

    void refreshIfNeeded()
    {
        const uint32_t rev = processor.getVisualRevision();
        if (rev != cachedRevision)
        {
            rebuildCachedVisuals();
            cachedRevision = rev;
        }
        repaint();
    }

    // Drag and Drop Audio Files onto Guide (top) or Dub (bottom)
    bool isInterestedInFileDrag(const juce::StringArray& files) override
    {
        for (const auto& f : files)
        {
            if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aif")
                || f.endsWithIgnoreCase(".aiff") || f.endsWithIgnoreCase(".flac"))
                return true;
        }
        return false;
    }

    void fileDragEnter(const juce::StringArray&, int, int y) override
    {
        dragHoverActive = true;
        dragHoverGuide = (y < guideRect.getBottom());
        repaint();
    }

    void fileDragMove(const juce::StringArray&, int, int y) override
    {
        dragHoverGuide = (y < guideRect.getBottom());
        repaint();
    }

    void fileDragExit(const juce::StringArray&) override
    {
        dragHoverActive = false;
        repaint();
    }

    void filesDropped(const juce::StringArray& files, int, int y) override
    {
        dragHoverActive = false;
        if (files.isEmpty()) return;
        juce::File file(files[0]);
        if (y < guideRect.getBottom())
            processor.loadGuideFromFile(file);
        else
            processor.loadDubFromFile(file);
        repaint();
    }

    void resized() override
    {
        auto b = getLocalBounds().reduced(8, 6);
        rulerRect = b.removeFromTop(18);
        b.removeFromTop(4);
        scrollBarRect = b.removeFromBottom(13);
        b.removeFromBottom(4);
        contentRect = b;

        const int gap = 6;
        if (displayMode == DisplayMode::Energy)
        {
            const int availH = b.getHeight() - gap;
            const int hEnergy = static_cast<int>(availH * 0.68f);
            energyRect = b.removeFromTop(hEnergy);
            b.removeFromTop(gap);
            pitchRect = b;
            guideRect = energyRect;
            dubRect   = energyRect;
        }
        else if (displayMode == DisplayMode::Pitch)
        {
            const int availH = b.getHeight() - gap;
            const int hGuide = static_cast<int>(availH * 0.24f);
            guideRect = b.removeFromTop(hGuide);
            b.removeFromTop(gap);
            pitchRect = b;
            dubRect   = pitchRect;
            energyRect = {};
        }
        else // Waveform (Default 3-Lane View)
        {
            const int availH = b.getHeight() - gap * 2;
            const int hGuide = static_cast<int>(availH * 0.33f);
            const int hDub   = static_cast<int>(availH * 0.43f);

            guideRect = b.removeFromTop(hGuide);
            b.removeFromTop(gap);
            dubRect   = b.removeFromTop(hDub);
            b.removeFromTop(gap);
            pitchRect = b;
            energyRect = {};
        }
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour(Colors::bgPanel());
        g.fillRoundedRectangle(bounds, 10.0f);
        g.setColour(Colors::borderBright().withAlpha(0.75f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.1f);

        paintRuler(g, rulerRect.toFloat());

        if (displayMode == DisplayMode::Energy)
        {
            paintLaneBackground(g, energyRect.toFloat(),
                "ENERGY PROFILE OVERLAY (Gold: Guide  |  Gray: Raw Dub  |  Cyan: Aligned Energy)", Colors::dubCyan());
            paintLaneBackground(g, pitchRect.toFloat(),
                "SMARTPITCH CONTOUR (Gold: Guide  |  Violet: Aligned Pitch)", Colors::pitchViolet());
        }
        else if (displayMode == DisplayMode::Pitch)
        {
            paintLaneBackground(g, guideRect.toFloat(),
                "GUIDE REFERENCE WAVEFORM (Gold)", Colors::guideGold());
            paintLaneBackground(g, pitchRect.toFloat(),
                "SMARTPITCH FOCUS VIEW (Gold: Guide  |  Gray: Raw Dub  |  Violet: Aligned Pitch)", Colors::pitchViolet());
        }
        else
        {
            paintLaneBackground(g, guideRect.toFloat(),
                "GUIDE VOCAL (Reference)", Colors::guideGold());
            paintLaneBackground(g, dubRect.toFloat(),
                "DUB VOCAL (Ghost: Raw  |  Glow: Aligned  |  Gold Outline: Guide Overlay)", Colors::dubCyan());
            paintLaneBackground(g, pitchRect.toFloat(),
                "SMARTPITCH CONTOUR (Gold: Guide  |  Violet: Aligned Pitch)", Colors::pitchViolet());
        }

        if (totalDurationSec <= 0.01)
        {
            g.setFont(juce::FontOptions(13.0f, juce::Font::bold));
            g.setColour(Colors::textMuted());
            g.drawText("Drop WAV files onto GUIDE or DUB, click 'DEMO', or arm 'CAPTURE' with DAW Sidechain",
                       contentRect.toFloat(), juce::Justification::centred);
            return;
        }

        // Protected Regions shaded vertically across active lanes
        for (const auto& reg : cachedProtected)
            paintProtectedBand(g, reg.startSec, reg.endSec, reg.mode, false);

        if (draggingProtect)
            paintProtectedBand(g, dragStartSec, dragCurrentSec, ProtectMode::Both, true);

        if (displayMode == DisplayMode::Energy)
        {
            paintEnergyOverlay(g, energyRect.toFloat());
            paintPitchLane(g, pitchRect.toFloat());
        }
        else if (displayMode == DisplayMode::Pitch)
        {
            paintWaveformPeaks(g, guideRect.toFloat(), guidePeaks, Colors::guideGold(), 0.28f, 0.90f);
            paintPitchLane(g, pitchRect.toFloat());
        }
        else
        {
            paintWaveformPeaks(g, guideRect.toFloat(), guidePeaks, Colors::guideGold(), 0.30f, 0.92f);
            paintWaveformPeaks(g, dubRect.toFloat(),   rawDubPeaks, Colors::textMuted(), 0.13f, 0.30f);
            paintWaveformPeaks(g, dubRect.toFloat(),   alignedPeaks, Colors::dubCyan(), 0.26f, 0.95f);

            // VocAlign-style Guide Overlay Outline superimposed on Dub lane for instant lock check!
            paintWaveformOutlineOnly(g, dubRect.toFloat(), guidePeaks, Colors::guideGold().withAlpha(0.58f));

            paintWarpConnectors(g);
            paintPitchLane(g, pitchRect.toFloat());
        }

        // Validated User Sync Pins
        paintSyncPins(g);

        if (draggingPin)
        {
            const auto rTop = (displayMode == DisplayMode::Energy) ? energyRect.toFloat() : guideRect.toFloat();
            const auto rBot = (displayMode == DisplayMode::Energy) ? energyRect.toFloat() : dubRect.toFloat();
            const float x1 = secToX(dragStartSec, rTop);
            const float x2 = secToX(dragCurrentSec, rBot);
            g.setColour(Colors::captureRed());
            g.drawLine(x1, rTop.getCentreY(), x2, rBot.getCentreY(), 2.0f);
            g.fillEllipse(x1 - 5.0f, rTop.getCentreY() - 5.0f, 10.0f, 10.0f);
            g.fillEllipse(x2 - 5.0f, rBot.getCentreY() - 5.0f, 10.0f, 10.0f);
        }

        // Live Playhead Cursor (synchronized 1:1 with DAW timeline playback/scrubbing, Capture, and Plugin Audition!)
        const double playSec  = processor.getActivePlayheadSec();
        const bool isMoving   = processor.isAnyTransportPlaying();
        const bool isCap      = processor.isCapturing();
        const bool isDawSync  = processor.isDawTimelineSynced();

        // Auto-follow playhead smoothly when zoomed in during playback
        if (isMoving && totalDurationSec > 0.1 && playSec >= 0.0 && playSec <= totalDurationSec)
        {
            const double span = viewEndSec - viewStartSec;
            if (span < totalDurationSec - 0.05)
            {
                if (playSec > viewEndSec - span * 0.08 || playSec < viewStartSec)
                {
                    viewStartSec = juce::jlimit(0.0, juce::jmax(0.0, totalDurationSec - span), playSec - span * 0.15);
                    viewEndSec   = juce::jmin(totalDurationSec, viewStartSec + span);
                }
            }
        }

        if (playSec >= viewStartSec && playSec <= viewEndSec)
        {
            const float px = secToX(playSec, rulerRect.toFloat());
            const juce::Colour cursorCol = isCap ? Colors::captureRed()
                                         : (isDawSync && processor.isHostPlaying() ? Colors::dubCyan()
                                         : Colors::textPrimary());

            if (isMoving)
            {
                g.setColour(cursorCol.withAlpha(0.24f));
                g.drawLine(px, static_cast<float>(rulerRect.getY()), px, static_cast<float>(contentRect.getBottom()), 4.5f);
            }
            g.setColour(cursorCol.withAlpha(isMoving ? 0.98f : 0.65f));
            g.drawLine(px, static_cast<float>(rulerRect.getY()), px, static_cast<float>(contentRect.getBottom()), 1.75f);

            // Crisp playhead triangle handle on top ruler
            juce::Path cap;
            const float ry = static_cast<float>(rulerRect.getY()) + 1.0f;
            cap.addTriangle(px - 5.5f, ry, px + 5.5f, ry, px, ry + 8.5f);
            g.fillPath(cap);
        }

        // Interactive Horizontal Overview & Pan Scrollbar at bottom
        paintPanScrollBar(g, scrollBarRect.toFloat());

        // Drag-and-drop highlight overlay
        if (dragHoverActive)
        {
            auto target = (dragHoverGuide ? guideRect : dubRect).toFloat();
            auto col = dragHoverGuide ? Colors::guideGold() : Colors::dubCyan();
            g.setColour(col.withAlpha(0.18f));
            g.fillRoundedRectangle(target, 6.0f);
            g.setColour(col);
            g.drawRoundedRectangle(target.reduced(1.0f), 6.0f, 2.0f);
            g.setFont(juce::FontOptions(14.0f, juce::Font::bold));
            g.drawText(dragHoverGuide ? "DROP TO LOAD GUIDE VOCAL" : "DROP TO LOAD ACTIVE DUB SLOT",
                       target, juce::Justification::centred);
        }
    }

    void mouseDown(const juce::MouseEvent& e) override
    {
        if (totalDurationSec <= 0.01) return;

        // Check if user clicked/dragged the bottom Horizontal Pan Scrollbar!
        if (scrollBarRect.toFloat().expanded(0.0f, 3.0f).contains(e.position))
        {
            draggingScrollBar = true;
            panViewToScrollbarX(e.position.x);
            return;
        }

        const double clickSec = xToSec(e.position.x, rulerRect.toFloat());

        if (e.mods.isRightButtonDown())
        {
            // Check if user right-clicked inside a Protected Region -> show VocAlign-style mode menu!
            const int hitRegion = findProtectedRegionAt(clickSec);
            if (hitRegion >= 0)
            {
                const auto curMode = cachedProtected[static_cast<size_t>(hitRegion)].mode;
                juce::PopupMenu menu;
                menu.addItem(1, "Protect Timing + Pitch (Both)", true, curMode == ProtectMode::Both);
                menu.addItem(2, "Protect Timing Only",           true, curMode == ProtectMode::TimingOnly);
                menu.addItem(3, "Protect Pitch Only",            true, curMode == ProtectMode::PitchOnly);
                menu.addSeparator();
                menu.addItem(4, "Delete Protected Area");

                menu.showMenuAsync(juce::PopupMenu::Options(), [this, hitRegion](int res)
                {
                    if (res == 1) processor.setProtectedRegionMode(hitRegion, ProtectMode::Both);
                    else if (res == 2) processor.setProtectedRegionMode(hitRegion, ProtectMode::TimingOnly);
                    else if (res == 3) processor.setProtectedRegionMode(hitRegion, ProtectMode::PitchOnly);
                    else if (res == 4) processor.removeProtectedRegion(hitRegion);
                });
                return;
            }

            // Otherwise remove nearest Sync Pin
            processor.removeNearestSyncPoint(clickSec);
            return;
        }

        if (editTool == EditTool::SyncPin || e.mods.isAltDown())
        {
            draggingPin = true;
            dragStartSec = clickSec;
            dragCurrentSec = clickSec;
            repaint();
            return;
        }

        if (editTool == EditTool::ProtectZone || e.mods.isShiftDown())
        {
            draggingProtect = true;
            dragStartSec = clickSec;
            dragCurrentSec = clickSec;
            repaint();
            return;
        }

        processor.setAuditionPositionSec(clickSec);
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (totalDurationSec <= 0.01) return;

        if (draggingScrollBar)
        {
            panViewToScrollbarX(e.position.x);
            return;
        }

        const double curSec = xToSec(e.position.x, rulerRect.toFloat());

        if (draggingPin || draggingProtect)
        {
            dragCurrentSec = curSec;
            repaint();
        }
        else
        {
            processor.setAuditionPositionSec(curSec);
            repaint();
        }
    }

    void mouseUp(const juce::MouseEvent&) override
    {
        if (draggingScrollBar)
        {
            draggingScrollBar = false;
            return;
        }
        if (draggingPin)
        {
            draggingPin = false;
            processor.addSyncPoint(dragStartSec, dragCurrentSec);
            repaint();
        }
        else if (draggingProtect)
        {
            draggingProtect = false;
            processor.addProtectedRegion(dragStartSec, dragCurrentSec, ProtectMode::Both);
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (totalDurationSec <= 0.1) return;

        // Ctrl/Cmd + Wheel = Vertical waveform amplitude zoom!
        if (e.mods.isCommandDown() || e.mods.isCtrlDown())
        {
            zoomVerticalBy(wheel.deltaY > 0.0f ? 1.18f : (1.0f / 1.18f));
            return;
        }

        const double span = viewEndSec - viewStartSec;

        // Horizontal two-finger trackpad swipe OR Shift + Wheel = Smooth horizontal pan!
        if (std::abs(wheel.deltaX) > 0.001f || e.mods.isShiftDown())
        {
            const double delta = (std::abs(wheel.deltaX) > 0.001f) ? -wheel.deltaX : -wheel.deltaY;
            const double shiftSec = delta * span * 0.45;
            viewStartSec = juce::jlimit(0.0, juce::jmax(0.0, totalDurationSec - span), viewStartSec + shiftSec);
            viewEndSec   = juce::jmin(totalDurationSec, viewStartSec + span);
            repaint();
            return;
        }

        // Default Wheel = Smooth horizontal zoom anchored under mouse cursor!
        const double anchorSec = xToSec(e.position.x, rulerRect.toFloat());
        const double anchorNorm = (anchorSec - viewStartSec) / juce::jmax(1e-4, span);
        const double zoomFactor = std::pow(0.84, wheel.deltaY * 3.0);
        const double newSpan = juce::jlimit(0.12, totalDurationSec, span * zoomFactor);

        viewStartSec = juce::jlimit(0.0, juce::jmax(0.0, totalDurationSec - newSpan), anchorSec - anchorNorm * newSpan);
        viewEndSec   = juce::jmin(totalDurationSec, viewStartSec + newSpan);
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        zoomReset();
    }

private:
    static constexpr int numPeakBuckets = 2400;

    void panViewToScrollbarX(float mouseX)
    {
        const auto sr = scrollBarRect.toFloat();
        if (sr.getWidth() < 4.0f || totalDurationSec <= 0.05) return;
        const double span = juce::jlimit(0.05, totalDurationSec, viewEndSec - viewStartSec);
        const double norm = juce::jlimit(0.0, 1.0, static_cast<double>(mouseX - sr.getX()) / static_cast<double>(sr.getWidth()));
        const double centerSec = norm * totalDurationSec;
        viewStartSec = juce::jlimit(0.0, juce::jmax(0.0, totalDurationSec - span), centerSec - span * 0.5);
        viewEndSec   = juce::jmin(totalDurationSec, viewStartSec + span);
        repaint();
    }

    void paintPanScrollBar(juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (r.isEmpty()) return;
        g.setColour(Colors::bgCanvas());
        g.fillRoundedRectangle(r, 4.0f);
        g.setColour(Colors::borderSubtle());
        g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 0.8f);

        if (totalDurationSec <= 0.05) return;

        const double n0 = juce::jlimit(0.0, 1.0, viewStartSec / totalDurationSec);
        const double n1 = juce::jlimit(n0, 1.0, viewEndSec / totalDurationSec);
        const float tx = r.getX() + static_cast<float>(n0) * r.getWidth();
        const float tw = juce::jmax(18.0f, static_cast<float>(n1 - n0) * r.getWidth());
        auto thumb = juce::Rectangle<float>(juce::jmin(tx, r.getRight() - tw), r.getY() + 1.5f, tw, r.getHeight() - 3.0f);

        const bool zoomed = (n1 - n0) < 0.995;
        g.setColour(zoomed ? Colors::dubCyan().withAlpha(0.45f) : Colors::borderBright().withAlpha(0.45f));
        g.fillRoundedRectangle(thumb, 3.0f);
        g.setColour(zoomed ? Colors::dubCyan().withAlpha(0.90f) : Colors::borderBright());
        g.drawRoundedRectangle(thumb, 3.0f, 0.9f);

        // Playhead indicator tick on overview bar
        const double playSec = processor.getActivePlayheadSec();
        if (playSec >= 0.0 && playSec <= totalDurationSec)
        {
            const float px = r.getX() + static_cast<float>(playSec / totalDurationSec) * r.getWidth();
            g.setColour(Colors::guideGold());
            g.drawVerticalLine(static_cast<int>(px), r.getY() + 1.0f, r.getBottom() - 1.0f);
        }
    }

    int findProtectedRegionAt(double sec) const noexcept
    {
        for (int i = 0; i < static_cast<int>(cachedProtected.size()); ++i)
        {
            const auto& r = cachedProtected[static_cast<size_t>(i)];
            if (sec >= r.startSec && sec <= r.endSec)
                return i;
        }
        return -1;
    }

    float secToX(double sec, juce::Rectangle<float> r) const noexcept
    {
        const double span = juce::jmax(0.01, viewEndSec - viewStartSec);
        const double norm = (sec - viewStartSec) / span;
        return r.getX() + static_cast<float>(norm) * r.getWidth();
    }

    double xToSec(float x, juce::Rectangle<float> r) const noexcept
    {
        const double norm = juce::jlimit(0.0, 1.0, static_cast<double>(x - r.getX()) / juce::jmax(1.0, static_cast<double>(r.getWidth())));
        return viewStartSec + norm * (viewEndSec - viewStartSec);
    }

    static void buildPeaks(const juce::AudioBuffer<float>& buf, std::vector<float>& outPeaks)
    {
        outPeaks.assign(numPeakBuckets, 0.0f);
        const int N = buf.getNumSamples();
        const int chs = buf.getNumChannels();
        if (N <= 0 || chs <= 0) return;

        for (int b = 0; b < numPeakBuckets; ++b)
        {
            const int i0 = static_cast<int>((static_cast<int64_t>(b) * N) / numPeakBuckets);
            const int i1 = juce::jmax(i0 + 1, static_cast<int>((static_cast<int64_t>(b + 1) * N) / numPeakBuckets));
            float pk = 0.0f;
            for (int ch = 0; ch < chs; ++ch)
                pk = juce::jmax(pk, buf.getMagnitude(ch, i0, juce::jmin(N - i0, i1 - i0)));
            outPeaks[static_cast<size_t>(b)] = pk;
        }
    }

    void rebuildCachedVisuals()
    {
        const juce::ScopedLock sl(processor.getDataLock());
        const double sr = juce::jmax(8000.0, processor.getCurrentSampleRate());
        const int activeSlotIdx = processor.getActiveDubSlot();
        const auto& gBuf = processor.getGuideBufferLocked();
        const auto& gAn  = processor.getGuideAnalysisLocked();
        const auto& slot = processor.getDubSlotLocked(activeSlotIdx);

        const int maxSamples = juce::jmax(gBuf.getNumSamples(), slot.rawDub.getNumSamples());
        const double newDur = static_cast<double>(maxSamples) / sr;
        if (activeSlotIdx != cachedSlotIndex || std::abs(newDur - totalDurationSec) > 0.05 || viewEndSec <= 0.01)
        {
            cachedSlotIndex = activeSlotIdx;
            totalDurationSec = newDur;
            viewStartSec = 0.0;
            viewEndSec = juce::jmax(0.01, totalDurationSec);
        }

        buildPeaks(gBuf, guidePeaks);
        buildPeaks(slot.rawDub, rawDubPeaks);
        if (slot.result)
            buildPeaks(slot.result->alignedAudio, alignedPeaks);
        else
            alignedPeaks.clear();

        cachedGuidePitch.clear();
        cachedGuideEnergy.clear();
        cachedGuidePitch.reserve(gAn.frames.size());
        cachedGuideEnergy.reserve(gAn.frames.size());
        for (const auto& f : gAn.frames)
        {
            cachedGuidePitch.push_back(f.voicing > 0.30f ? f.pitchMidi : 0.0f);
            cachedGuideEnergy.push_back(f.logEnergy);
        }

        cachedDubPitch.clear();
        cachedDubEnergy.clear();
        cachedDubPitch.reserve(slot.dubAnalysis.frames.size());
        cachedDubEnergy.reserve(slot.dubAnalysis.frames.size());
        for (const auto& f : slot.dubAnalysis.frames)
        {
            cachedDubPitch.push_back(f.voicing > 0.30f ? f.pitchMidi : 0.0f);
            cachedDubEnergy.push_back(f.logEnergy);
        }

        cachedAlignedPitch.clear();
        cachedAlignedEnergy.clear();
        cachedMarkers.clear();
        cachedSyncPins = slot.syncPoints;
        if (slot.result)
        {
            cachedAlignedPitch  = slot.result->alignedPitchMidi;
            cachedAlignedEnergy = slot.result->alignedEnergyDb;
            cachedMarkers       = slot.result->visualMarkers;
            if (!slot.result->validatedSyncPoints.empty())
                cachedSyncPins = slot.result->validatedSyncPoints;
        }

        cachedProtected = slot.protectedRegions;
        cachedHopSec    = static_cast<double>(juce::jmax(1, gAn.hopSamples)) / sr;
    }

    void paintRuler(juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour(Colors::bgCanvas());
        g.fillRoundedRectangle(r, 4.0f);
        if (totalDurationSec <= 0.01) return;

        const double span = viewEndSec - viewStartSec;
        const double step = (span > 12.0) ? 2.0 : ((span > 4.0) ? 0.5 : 0.2);
        const double firstTick = std::ceil(viewStartSec / step) * step;
        const bool dawSynced = processor.isDawTimelineSynced();
        const double originSec = dawSynced ? processor.getCaptureRegionOriginSec() : 0.0;

        auto fmtTime = [](double sec) -> juce::String
        {
            if (sec < 60.0) return juce::String(sec, 1) + "s";
            const int mins = static_cast<int>(sec) / 60;
            const double rem = sec - mins * 60.0;
            return juce::String(mins) + ":" + (rem < 10.0 ? "0" : "") + juce::String(rem, 1);
        };

        g.setFont(juce::FontOptions(9.0f));
        for (double t = firstTick; t <= viewEndSec + 1e-4; t += step)
        {
            const float x = secToX(t, r);
            if (dawSynced && x > r.getRight() - 82.0f) continue;
            g.setColour(Colors::borderBright());
            g.drawVerticalLine(static_cast<int>(x), r.getBottom() - 6.0f, r.getBottom());
            g.setColour(Colors::textMuted());
            g.drawText(fmtTime(originSec + t),
                       juce::Rectangle<float>(x + 3.0f, r.getY(), 48.0f, r.getHeight()),
                       juce::Justification::centredLeft);
        }

        if (dawSynced)
        {
            auto badge = r.removeFromRight(76.0f).reduced(3.0f, 2.0f);
            g.setColour(Colors::protectGreen().withAlpha(0.18f));
            g.fillRoundedRectangle(badge, 4.0f);
            g.setColour(Colors::protectGreen().withAlpha(0.85f));
            g.drawRoundedRectangle(badge, 4.0f, 0.8f);
            g.setFont(juce::FontOptions(8.2f, juce::Font::bold));
            g.drawText("DAW SYNC", badge, juce::Justification::centred);
        }
    }

    void paintLaneBackground(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour col)
    {
        if (r.isEmpty()) return;
        g.setColour(Colors::bgCanvas());
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(Colors::borderSubtle());
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
        g.drawHorizontalLine(static_cast<int>(r.getCentreY()), r.getX() + 1.0f, r.getRight() - 1.0f);

        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.setColour(col.withAlpha(0.90f));
        g.drawText(title, r.reduced(8.0f, 3.0f).withHeight(13.0f), juce::Justification::centredLeft);
    }

    void paintWaveformPeaks(juce::Graphics& g, juce::Rectangle<float> r,
                            const std::vector<float>& peaks, juce::Colour col,
                            float fillAlpha, float strokeAlpha)
    {
        if (peaks.empty() || totalDurationSec <= 0.01 || r.isEmpty()) return;

        g.saveState();
        g.reduceClipRegion(r.toNearestInt().reduced(1));

        const float midY = r.getCentreY();
        const float halfH = r.getHeight() * 0.43f;

        juce::Path topPath, fillPath;
        const int drawSteps = juce::jmin(static_cast<int>(r.getWidth()), 720);
        if (drawSteps < 2) { g.restoreState(); return; }

        fillPath.startNewSubPath(r.getX(), midY);
        for (int s = 0; s < drawSteps; ++s)
        {
            const float normX = static_cast<float>(s) / static_cast<float>(drawSteps - 1);
            const double sec = viewStartSec + normX * (viewEndSec - viewStartSec);
            const int idx = juce::jlimit(0, static_cast<int>(peaks.size()) - 1,
                                         static_cast<int>((sec / totalDurationSec) * static_cast<double>(peaks.size())));
            const float amp = juce::jlimit(0.0f, 1.0f, peaks[static_cast<size_t>(idx)] * verticalZoom);
            const float x = r.getX() + normX * r.getWidth();
            const float yTop = midY - amp * halfH;

            if (s == 0) topPath.startNewSubPath(x, yTop);
            else        topPath.lineTo(x, yTop);
            fillPath.lineTo(x, yTop);
        }
        for (int s = drawSteps - 1; s >= 0; --s)
        {
            const float normX = static_cast<float>(s) / static_cast<float>(drawSteps - 1);
            const double sec = viewStartSec + normX * (viewEndSec - viewStartSec);
            const int idx = juce::jlimit(0, static_cast<int>(peaks.size()) - 1,
                                         static_cast<int>((sec / totalDurationSec) * static_cast<double>(peaks.size())));
            const float amp = juce::jlimit(0.0f, 1.0f, peaks[static_cast<size_t>(idx)] * verticalZoom);
            const float x = r.getX() + normX * r.getWidth();
            fillPath.lineTo(x, midY + amp * halfH);
        }
        fillPath.closeSubPath();

        g.setColour(col.withAlpha(fillAlpha));
        g.fillPath(fillPath);
        g.setColour(col.withAlpha(strokeAlpha));
        g.strokePath(topPath, juce::PathStrokeType(1.25f));

        g.restoreState();
    }

    void paintWaveformOutlineOnly(juce::Graphics& g, juce::Rectangle<float> r,
                                  const std::vector<float>& peaks, juce::Colour col)
    {
        if (peaks.empty() || totalDurationSec <= 0.01 || r.isEmpty()) return;

        g.saveState();
        g.reduceClipRegion(r.toNearestInt().reduced(1));

        const float midY = r.getCentreY();
        const float halfH = r.getHeight() * 0.43f;
        const int drawSteps = juce::jmin(static_cast<int>(r.getWidth()), 600);
        if (drawSteps < 2) { g.restoreState(); return; }

        juce::Path topPath, botPath;
        for (int s = 0; s < drawSteps; ++s)
        {
            const float normX = static_cast<float>(s) / static_cast<float>(drawSteps - 1);
            const double sec = viewStartSec + normX * (viewEndSec - viewStartSec);
            const int idx = juce::jlimit(0, static_cast<int>(peaks.size()) - 1,
                                         static_cast<int>((sec / totalDurationSec) * static_cast<double>(peaks.size())));
            const float amp = juce::jlimit(0.0f, 1.0f, peaks[static_cast<size_t>(idx)] * verticalZoom);
            const float x = r.getX() + normX * r.getWidth();
            const float yt = midY - amp * halfH;
            const float yb = midY + amp * halfH;
            if (s == 0) { topPath.startNewSubPath(x, yt); botPath.startNewSubPath(x, yb); }
            else        { topPath.lineTo(x, yt);          botPath.lineTo(x, yb); }
        }
        g.setColour(col);
        g.strokePath(topPath, juce::PathStrokeType(1.1f));
        g.strokePath(botPath, juce::PathStrokeType(0.85f));
        g.restoreState();
    }

    void paintEnergyOverlay(juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (r.isEmpty() || cachedGuideEnergy.empty()) return;

        g.saveState();
        g.reduceClipRegion(r.toNearestInt().reduced(1));

        // dB grid lines (-48, -30, -12 dB)
        const float minDb = -60.0f;
        const float maxDb = 0.0f;
        auto dbToY = [&](float db) -> float
        {
            const float norm = juce::jlimit(0.0f, 1.0f, (db - minDb) / (maxDb - minDb));
            return r.getBottom() - 8.0f - norm * (r.getHeight() - 26.0f);
        };

        g.setFont(juce::FontOptions(8.5f));
        for (float db : { -48.0f, -30.0f, -12.0f })
        {
            const float y = dbToY(db);
            g.setColour(Colors::borderSubtle().withAlpha(0.6f));
            g.drawHorizontalLine(static_cast<int>(y), r.getX() + 2.0f, r.getRight() - 2.0f);
            g.setColour(Colors::textDim());
            g.drawText(juce::String(static_cast<int>(db)) + " dB",
                       juce::Rectangle<float>(r.getRight() - 40.0f, y - 6.0f, 36.0f, 12.0f),
                       juce::Justification::centredRight);
        }

        auto drawEnergyCurve = [&](const std::vector<float>& curve, juce::Colour col, float fillA, float thick)
        {
            if (curve.size() < 2) return;
            juce::Path linePath, fillPath;
            bool started = false;
            float firstX = r.getX(), lastX = r.getX();

            for (size_t i = 0; i < curve.size(); ++i)
            {
                const double sec = static_cast<double>(i) * cachedHopSec;
                if (sec < viewStartSec - 0.04 || sec > viewEndSec + 0.04) continue;
                const float x = secToX(sec, r);
                const float y = dbToY(curve[i]);
                if (!started)
                {
                    linePath.startNewSubPath(x, y);
                    fillPath.startNewSubPath(x, r.getBottom() - 6.0f);
                    fillPath.lineTo(x, y);
                    firstX = x;
                    started = true;
                }
                else
                {
                    linePath.lineTo(x, y);
                    fillPath.lineTo(x, y);
                }
                lastX = x;
            }
            if (!started) return;

            if (fillA > 0.001f)
            {
                fillPath.lineTo(lastX, r.getBottom() - 6.0f);
                fillPath.lineTo(firstX, r.getBottom() - 6.0f);
                fillPath.closeSubPath();
                g.setColour(col.withAlpha(fillA));
                g.fillPath(fillPath);
            }
            g.setColour(col);
            g.strokePath(linePath, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        drawEnergyCurve(cachedDubEnergy,     Colors::textMuted().withAlpha(0.45f), 0.06f, 1.4f);
        drawEnergyCurve(cachedGuideEnergy,   Colors::guideGold().withAlpha(0.92f), 0.14f, 2.0f);
        drawEnergyCurve(cachedAlignedEnergy, Colors::dubCyan().withAlpha(0.95f),   0.14f, 2.2f);

        g.restoreState();
    }

    void paintWarpConnectors(juce::Graphics& g)
    {
        if (cachedMarkers.empty() || guideRect.isEmpty() || dubRect.isEmpty()) return;
        const auto gR = guideRect.toFloat();
        const auto dR = dubRect.toFloat();

        for (const auto& m : cachedMarkers)
        {
            if (m.guideSec < viewStartSec || m.guideSec > viewEndSec) continue;
            const float xg = secToX(m.guideSec, gR);
            const float xd = secToX(m.dubSec, dR);

            g.setColour(Colors::guideGold().withAlpha(0.35f * m.strength));
            g.drawLine(xg, gR.getBottom() - 2.0f, xd, dR.getY() + 14.0f, 1.1f);
            g.setColour(Colors::guideGold().withAlpha(0.75f));
            g.fillEllipse(xg - 2.2f, gR.getBottom() - 4.2f, 4.4f, 4.4f);
        }
    }

    void paintPitchLane(juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (cachedGuidePitch.empty() || r.isEmpty()) return;

        g.saveState();
        g.reduceClipRegion(r.toNearestInt().reduced(1));

        float minM = 48.0f, maxM = 74.0f;
        float lo = 120.0f, hi = 20.0f;
        for (float m : cachedGuidePitch)
            if (m > 25.0f) { lo = juce::jmin(lo, m); hi = juce::jmax(hi, m); }
        for (float m : cachedDubPitch)
            if (m > 25.0f) { lo = juce::jmin(lo, m); hi = juce::jmax(hi, m); }
        for (float m : cachedAlignedPitch)
            if (m > 25.0f) { lo = juce::jmin(lo, m); hi = juce::jmax(hi, m); }
        if (hi > lo)
        {
            minM = lo - 3.5f;
            maxM = hi + 3.5f;
        }

        // Subtle semitone horizontal guide lines in Pitch Focus mode
        if (displayMode == DisplayMode::Pitch)
        {
            const int m0 = static_cast<int>(std::ceil(minM));
            const int m1 = static_cast<int>(std::floor(maxM));
            g.setFont(juce::FontOptions(8.5f));
            for (int m = m0; m <= m1; ++m)
            {
                const float normY = juce::jlimit(0.0f, 1.0f, (static_cast<float>(m) - minM) / juce::jmax(4.0f, maxM - minM));
                const float y = r.getBottom() - 6.0f - normY * (r.getHeight() - 22.0f);
                g.setColour(Colors::borderSubtle().withAlpha((m % 12 == 0) ? 0.65f : 0.25f));
                g.drawHorizontalLine(static_cast<int>(y), r.getX() + 2.0f, r.getRight() - 2.0f);
                if (m % 2 == 0)
                {
                    g.setColour(Colors::textDim());
                    g.drawText(juce::MidiMessage::getMidiNoteName(m, true, true, 4),
                               juce::Rectangle<float>(r.getRight() - 34.0f, y - 6.0f, 30.0f, 12.0f),
                               juce::Justification::centredRight);
                }
            }
        }

        auto drawContour = [&](const std::vector<float>& midiCurve, juce::Colour col, float thick)
        {
            juce::Path path;
            bool inSeg = false;
            float prevM = 0.0f;
            for (size_t i = 0; i < midiCurve.size(); ++i)
            {
                const float m = midiCurve[i];
                const double sec = static_cast<double>(i) * cachedHopSec;
                if (m <= 25.0f || sec < viewStartSec - 0.05 || sec > viewEndSec + 0.05)
                {
                    inSeg = false;
                    continue;
                }
                const float x = secToX(sec, r);
                const float normY = juce::jlimit(0.0f, 1.0f, (m - minM) / juce::jmax(4.0f, maxM - minM));
                const float y = r.getBottom() - 6.0f - normY * (r.getHeight() - 22.0f);

                if (!inSeg || std::abs(m - prevM) > 5.0f)
                {
                    path.startNewSubPath(x, y);
                    inSeg = true;
                }
                else
                {
                    path.lineTo(x, y);
                }
                prevM = m;
            }
            g.setColour(col);
            g.strokePath(path, juce::PathStrokeType(thick, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        };

        drawContour(cachedDubPitch,     Colors::textMuted().withAlpha(0.42f), 1.4f);
        drawContour(cachedGuidePitch,   Colors::guideGold().withAlpha(0.90f), 2.0f);
        drawContour(cachedAlignedPitch, Colors::pitchViolet().withAlpha(0.96f), 2.2f);

        g.restoreState();
    }

    void paintProtectedBand(juce::Graphics& g, double s0, double s1, ProtectMode mode, bool isPreview)
    {
        const double lo = juce::jmin(s0, s1);
        const double hi = juce::jmax(s0, s1);
        const auto refR = contentRect.toFloat();
        const float x0 = secToX(lo, refR);
        const float x1 = secToX(hi, refR);
        if (x1 < refR.getX() || x0 > refR.getRight()) return;

        const float rx = juce::jmax(refR.getX(), x0);
        const float rw = juce::jmax(4.0f, juce::jmin(refR.getRight(), x1) - rx);
        auto band = juce::Rectangle<float>(rx, refR.getY(), rw, refR.getHeight());

        juce::Colour col = Colors::protectGreen();
        juce::String lbl = "PROTECT BOTH";
        if (mode == ProtectMode::TimingOnly)      { col = Colors::dubCyan();     lbl = "PROTECT TIME"; }
        else if (mode == ProtectMode::PitchOnly)  { col = Colors::pitchViolet(); lbl = "PROTECT PITCH"; }

        g.setColour(col.withAlpha(isPreview ? 0.22f : 0.12f));
        g.fillRect(band);
        g.setColour(col.withAlpha(0.75f));
        g.drawRect(band, 1.1f);
        g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
        g.drawText(lbl, band.withHeight(14.0f), juce::Justification::centred);
    }

    void paintSyncPins(juce::Graphics& g)
    {
        const auto gR = (displayMode == DisplayMode::Energy) ? energyRect.toFloat() : guideRect.toFloat();
        const auto dR = (displayMode == DisplayMode::Energy) ? energyRect.toFloat() : dubRect.toFloat();

        for (const auto& pin : cachedSyncPins)
        {
            const float x1 = secToX(pin.guideTimeSec, gR);
            const float x2 = secToX(pin.dubTimeSec, dR);

            if (pin.valid)
            {
                const auto col = Colors::guideGold();
                g.setColour(col.withAlpha(0.92f));
                g.drawLine(x1, gR.getY(), x1, gR.getBottom(), 1.4f);
                if (displayMode == DisplayMode::Waveform)
                {
                    g.drawLine(x1, gR.getBottom(), x2, dR.getY(), 1.9f);
                    g.drawLine(x2, dR.getY(), x2, dR.getBottom(), 1.4f);
                }
                g.fillEllipse(x1 - 4.5f, gR.getCentreY() - 4.5f, 9.0f, 9.0f);
                g.setColour(Colors::dubCyan());
                g.fillEllipse(x2 - 4.5f, dR.getCentreY() - 4.5f, 9.0f, 9.0f);
            }
            else
            {
                // Invalid / conflicting sync pin: dashed red warning line + X badge!
                const float dashes[2] = { 4.0f, 3.0f };
                g.setColour(Colors::captureRed());
                g.drawDashedLine(juce::Line<float>(x1, gR.getY(), x2, dR.getBottom()), dashes, 2, 1.8f);
                g.fillEllipse(x1 - 6.0f, gR.getCentreY() - 6.0f, 12.0f, 12.0f);
                g.setColour(juce::Colours::white);
                g.setFont(juce::FontOptions(9.0f, juce::Font::bold));
                g.drawText("X", juce::Rectangle<float>(x1 - 6.0f, gR.getCentreY() - 6.0f, 12.0f, 12.0f), juce::Justification::centred);
            }
        }
    }

    VoxLockAudioProcessor& processor;
    EditTool editTool = EditTool::Playhead;
    DisplayMode displayMode = DisplayMode::Waveform;
    uint32_t cachedRevision = 0;

    juce::Rectangle<int> rulerRect, scrollBarRect, contentRect, guideRect, dubRect, pitchRect, energyRect;

    double totalDurationSec = 0.0;
    double viewStartSec = 0.0;
    double viewEndSec = 1.0;
    double cachedHopSec = 0.01;
    float  verticalZoom = 1.0f;
    int    cachedSlotIndex = -1;

    std::vector<float> guidePeaks, rawDubPeaks, alignedPeaks;
    std::vector<float> cachedGuidePitch, cachedDubPitch, cachedAlignedPitch;
    std::vector<float> cachedGuideEnergy, cachedDubEnergy, cachedAlignedEnergy;
    std::vector<WarpMarker> cachedMarkers;
    std::vector<SyncPoint> cachedSyncPins;
    std::vector<ProtectedRegion> cachedProtected;

    bool draggingScrollBar = false;
    bool draggingPin = false;
    bool draggingProtect = false;
    double dragStartSec = 0.0;
    double dragCurrentSec = 0.0;

    bool dragHoverActive = false;
    bool dragHoverGuide = true;
};

} // namespace vox
