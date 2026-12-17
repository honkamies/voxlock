#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../PluginProcessor.h"
#include "VoxLookAndFeel.h"
#include <vector>
#include <cmath>

namespace vox
{

// Interactive 3-Lane Vocal Alignment Visualizer:
// - Lane 1 (Gold):   Guide Vocal waveform + onset ticks
// - Lane 2 (Cyan):   Dub Vocal (ghost raw + glowing aligned waveform) + Warp Correspondence Lines
// - Lane 3 (Violet): Pitch Contours (Guide gold vs Raw Dub gray vs Aligned Pitch cyan/violet)
// - Drag & Drop WAV/AIFF/FLAC onto Guide or Dub lanes!
// - Interactive tools: Playhead scrub, + Sync Pin (or Alt+Click), + Protect Region (or Shift+Drag), Wheel Zoom!
class WaveformAlignView : public juce::Component,
                          public juce::FileDragAndDropTarget
{
public:
    enum class EditTool { Playhead = 0, SyncPin = 1, ProtectZone = 2 };

    explicit WaveformAlignView(VoxLockAudioProcessor& p) : processor(p) {}

    void setEditTool(EditTool t) { editTool = t; repaint(); }
    EditTool getEditTool() const noexcept { return editTool; }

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

    // Drag and Drop Audio Files straight onto Guide (top half) or Dub (bottom half)!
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

        const int gap = 6;
        const int availH = b.getHeight() - gap * 2;
        const int hGuide = static_cast<int>(availH * 0.34f);
        const int hDub   = static_cast<int>(availH * 0.42f);

        guideRect = b.removeFromTop(hGuide);
        b.removeFromTop(gap);
        dubRect   = b.removeFromTop(hDub);
        b.removeFromTop(gap);
        pitchRect = b;
    }

    void paint(juce::Graphics& g) override
    {
        auto bounds = getLocalBounds().toFloat();
        g.setColour(Colors::bgPanel);
        g.fillRoundedRectangle(bounds, 10.0f);
        g.setColour(Colors::borderBright.withAlpha(0.75f));
        g.drawRoundedRectangle(bounds.reduced(0.5f), 10.0f, 1.1f);

        paintRuler(g, rulerRect.toFloat());
        paintLaneBackground(g, guideRect.toFloat(), "GUIDE VOCAL (Reference)", Colors::guideGold);
        paintLaneBackground(g, dubRect.toFloat(),   "DUB VOCAL (Ghost: Raw  |  Glow: Aligned)", Colors::dubCyan);
        paintLaneBackground(g, pitchRect.toFloat(), "PITCH CONTOUR (Gold: Guide  |  Violet: Aligned Pitch)", Colors::pitchViolet);

        if (totalDurationSec <= 0.01)
        {
            g.setFont(juce::FontOptions(13.5f, juce::Font::bold));
            g.setColour(Colors::textMuted);
            g.drawText("Drop WAV files onto GUIDE or DUB, click 'DEMO VOCAL', or arm 'CAPTURE' with DAW Sidechain",
                       dubRect.toFloat(), juce::Justification::centred);
            return;
        }

        // Protected Regions shaded vertically across all 3 lanes
        for (const auto& reg : cachedProtected)
            paintProtectedBand(g, reg.startSec, reg.endSec, false);

        if (draggingProtect)
            paintProtectedBand(g, dragStartSec, dragCurrentSec, true);

        // Waveforms
        paintWaveformPeaks(g, guideRect.toFloat(), guidePeaks, Colors::guideGold, 0.32f, 0.92f);
        paintWaveformPeaks(g, dubRect.toFloat(),   rawDubPeaks, Colors::textMuted, 0.14f, 0.32f);
        paintWaveformPeaks(g, dubRect.toFloat(),   alignedPeaks, Colors::dubCyan, 0.28f, 0.96f);

        // Warp Correspondence Vectors connecting Guide transients -> Raw Dub -> Aligned Dub
        paintWarpConnectors(g);

        // Pitch Contours
        paintPitchLane(g, pitchRect.toFloat());

        // User Sync Pins
        paintSyncPins(g);

        if (draggingPin)
        {
            const float x1 = secToX(dragStartSec, guideRect.toFloat());
            const float x2 = secToX(dragCurrentSec, dubRect.toFloat());
            g.setColour(Colors::captureRed);
            g.drawLine(x1, guideRect.toFloat().getCentreY(), x2, dubRect.toFloat().getCentreY(), 2.0f);
            g.fillEllipse(x1 - 5.0f, guideRect.toFloat().getCentreY() - 5.0f, 10.0f, 10.0f);
            g.fillEllipse(x2 - 5.0f, dubRect.toFloat().getCentreY() - 5.0f, 10.0f, 10.0f);
        }

        // Live Audition Playhead Cursor
        const double playSec = processor.getAuditionPositionSec();
        if (playSec >= viewStartSec && playSec <= viewEndSec)
        {
            const float px = secToX(playSec, guideRect.toFloat());
            g.setColour(Colors::textPrimary.withAlpha(processor.isAuditionPlaying() ? 0.95f : 0.45f));
            g.drawLine(px, static_cast<float>(rulerRect.getY()), px, static_cast<float>(pitchRect.getBottom()), 1.5f);
        }

        // Drag-and-drop highlight overlay
        if (dragHoverActive)
        {
            auto target = (dragHoverGuide ? guideRect : dubRect).toFloat();
            auto col = dragHoverGuide ? Colors::guideGold : Colors::dubCyan;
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
        const auto pos = e.position;
        const double clickSec = xToSec(pos.x, guideRect.toFloat());

        if (e.mods.isRightButtonDown())
        {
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

        // Playhead scrub
        processor.setAuditionPositionSec(clickSec);
        repaint();
    }

    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (totalDurationSec <= 0.01) return;
        const double curSec = xToSec(e.position.x, guideRect.toFloat());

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
        if (draggingPin)
        {
            draggingPin = false;
            processor.addSyncPoint(dragStartSec, dragCurrentSec);
            repaint();
        }
        else if (draggingProtect)
        {
            draggingProtect = false;
            processor.addProtectedRegion(dragStartSec, dragCurrentSec);
            repaint();
        }
    }

    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
    {
        if (totalDurationSec <= 0.1) return;

        const double span = viewEndSec - viewStartSec;
        const double anchorSec = xToSec(e.position.x, guideRect.toFloat());
        const double anchorNorm = (anchorSec - viewStartSec) / juce::jmax(1e-4, span);

        const double zoomFactor = std::pow(0.84, wheel.deltaY * 3.0);
        const double newSpan = juce::jlimit(0.25, totalDurationSec, span * zoomFactor);

        viewStartSec = juce::jlimit(0.0, juce::jmax(0.0, totalDurationSec - newSpan), anchorSec - anchorNorm * newSpan);
        viewEndSec   = juce::jmin(totalDurationSec, viewStartSec + newSpan);
        repaint();
    }

    void mouseDoubleClick(const juce::MouseEvent&) override
    {
        viewStartSec = 0.0;
        viewEndSec = totalDurationSec;
        repaint();
    }

private:
    static constexpr int numPeakBuckets = 900;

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
        const auto& gBuf = processor.getGuideBufferLocked();
        const auto& gAn  = processor.getGuideAnalysisLocked();
        const auto& slot = processor.getDubSlotLocked(processor.getActiveDubSlot());

        const int maxSamples = juce::jmax(gBuf.getNumSamples(), slot.rawDub.getNumSamples());
        const double newDur = static_cast<double>(maxSamples) / sr;
        if (std::abs(newDur - totalDurationSec) > 0.05 || viewEndSec <= 0.01)
        {
            totalDurationSec = newDur;
            viewStartSec = 0.0;
            viewEndSec = totalDurationSec;
        }

        buildPeaks(gBuf, guidePeaks);
        buildPeaks(slot.rawDub, rawDubPeaks);
        if (slot.result)
            buildPeaks(slot.result->alignedAudio, alignedPeaks);
        else
            alignedPeaks.clear();

        cachedGuidePitch.clear();
        cachedGuidePitch.reserve(gAn.frames.size());
        for (const auto& f : gAn.frames)
            cachedGuidePitch.push_back(f.voicing > 0.30f ? f.pitchMidi : 0.0f);

        cachedDubPitch.clear();
        cachedDubPitch.reserve(slot.dubAnalysis.frames.size());
        for (const auto& f : slot.dubAnalysis.frames)
            cachedDubPitch.push_back(f.voicing > 0.30f ? f.pitchMidi : 0.0f);

        cachedAlignedPitch.clear();
        cachedMarkers.clear();
        if (slot.result)
        {
            cachedAlignedPitch = slot.result->alignedPitchMidi;
            cachedMarkers      = slot.result->visualMarkers;
        }

        cachedSyncPins  = slot.syncPoints;
        cachedProtected = slot.protectedRegions;
        cachedHopSec    = static_cast<double>(juce::jmax(1, gAn.hopSamples)) / sr;
    }

    void paintRuler(juce::Graphics& g, juce::Rectangle<float> r)
    {
        g.setColour(Colors::bgCanvas);
        g.fillRoundedRectangle(r, 4.0f);
        if (totalDurationSec <= 0.01) return;

        const double span = viewEndSec - viewStartSec;
        const double step = (span > 12.0) ? 2.0 : ((span > 4.0) ? 0.5 : 0.2);
        const double firstTick = std::ceil(viewStartSec / step) * step;

        g.setFont(juce::FontOptions(9.0f));
        for (double t = firstTick; t <= viewEndSec + 1e-4; t += step)
        {
            const float x = secToX(t, r);
            g.setColour(Colors::borderBright);
            g.drawVerticalLine(static_cast<int>(x), r.getBottom() - 6.0f, r.getBottom());
            g.setColour(Colors::textMuted);
            g.drawText(juce::String(t, 1) + "s",
                       juce::Rectangle<float>(x + 3.0f, r.getY(), 38.0f, r.getHeight()),
                       juce::Justification::centredLeft);
        }
    }

    void paintLaneBackground(juce::Graphics& g, juce::Rectangle<float> r, const juce::String& title, juce::Colour col)
    {
        g.setColour(Colors::bgCanvas);
        g.fillRoundedRectangle(r, 6.0f);
        g.setColour(Colors::borderSubtle);
        g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
        g.drawHorizontalLine(static_cast<int>(r.getCentreY()), r.getX() + 1.0f, r.getRight() - 1.0f);

        g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
        g.setColour(col.withAlpha(0.85f));
        g.drawText(title, r.reduced(8.0f, 3.0f).withHeight(13.0f), juce::Justification::centredLeft);
    }

    void paintWaveformPeaks(juce::Graphics& g, juce::Rectangle<float> r,
                            const std::vector<float>& peaks, juce::Colour col,
                            float fillAlpha, float strokeAlpha)
    {
        if (peaks.empty() || totalDurationSec <= 0.01) return;

        g.saveState();
        g.reduceClipRegion(r.toNearestInt().reduced(1));

        const float midY = r.getCentreY();
        const float halfH = r.getHeight() * 0.44f;

        juce::Path topPath, fillPath;
        const int drawSteps = juce::jmin(static_cast<int>(r.getWidth()), 700);
        if (drawSteps < 2) { g.restoreState(); return; }

        fillPath.startNewSubPath(r.getX(), midY);
        for (int s = 0; s < drawSteps; ++s)
        {
            const float normX = static_cast<float>(s) / static_cast<float>(drawSteps - 1);
            const double sec = viewStartSec + normX * (viewEndSec - viewStartSec);
            const int idx = juce::jlimit(0, static_cast<int>(peaks.size()) - 1,
                                         static_cast<int>((sec / totalDurationSec) * static_cast<double>(peaks.size())));
            const float amp = juce::jlimit(0.0f, 1.0f, peaks[static_cast<size_t>(idx)]);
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
            const float amp = juce::jlimit(0.0f, 1.0f, peaks[static_cast<size_t>(idx)]);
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

    void paintWarpConnectors(juce::Graphics& g)
    {
        if (cachedMarkers.empty()) return;
        const auto gR = guideRect.toFloat();
        const auto dR = dubRect.toFloat();

        for (const auto& m : cachedMarkers)
        {
            if (m.guideSec < viewStartSec || m.guideSec > viewEndSec) continue;
            const float xg = secToX(m.guideSec, gR);
            const float xd = secToX(m.dubSec, dR);

            // Slanted amber-cyan correspondence line connecting Guide onset -> original Dub onset
            g.setColour(Colors::guideGold.withAlpha(0.35f * m.strength));
            g.drawLine(xg, gR.getBottom() - 2.0f, xd, dR.getY() + 14.0f, 1.1f);
            g.setColour(Colors::guideGold.withAlpha(0.7f));
            g.fillEllipse(xg - 2.2f, gR.getBottom() - 4.2f, 4.4f, 4.4f);
        }
    }

    void paintPitchLane(juce::Graphics& g, juce::Rectangle<float> r)
    {
        if (cachedGuidePitch.empty()) return;

        g.saveState();
        g.reduceClipRegion(r.toNearestInt().reduced(1));

        // Auto-range vertical MIDI bounds around voiced notes
        float minM = 48.0f, maxM = 74.0f;
        float lo = 120.0f, hi = 20.0f;
        for (float m : cachedGuidePitch)
            if (m > 25.0f) { lo = juce::jmin(lo, m); hi = juce::jmax(hi, m); }
        for (float m : cachedAlignedPitch)
            if (m > 25.0f) { lo = juce::jmin(lo, m); hi = juce::jmax(hi, m); }
        if (hi > lo)
        {
            minM = lo - 3.5f;
            maxM = hi + 3.5f;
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

        drawContour(cachedDubPitch,     Colors::textMuted.withAlpha(0.38f), 1.4f);
        drawContour(cachedGuidePitch,   Colors::guideGold.withAlpha(0.88f), 2.0f);
        drawContour(cachedAlignedPitch, Colors::pitchViolet.withAlpha(0.95f), 2.1f);

        g.restoreState();
    }

    void paintProtectedBand(juce::Graphics& g, double s0, double s1, bool isPreview)
    {
        const double lo = juce::jmin(s0, s1);
        const double hi = juce::jmax(s0, s1);
        const float x0 = secToX(lo, guideRect.toFloat());
        const float x1 = secToX(hi, guideRect.toFloat());
        if (x1 < guideRect.getX() || x0 > guideRect.getRight()) return;

        auto band = juce::Rectangle<float>(juce::jmax(static_cast<float>(guideRect.getX()), x0),
                                           static_cast<float>(guideRect.getY()),
                                           juce::jmax(3.0f, juce::jmin(static_cast<float>(guideRect.getRight()), x1) - juce::jmax(static_cast<float>(guideRect.getX()), x0)),
                                           static_cast<float>(pitchRect.getBottom() - guideRect.getY()));
        g.setColour(Colors::protectGreen.withAlpha(isPreview ? 0.22f : 0.13f));
        g.fillRect(band);
        g.setColour(Colors::protectGreen.withAlpha(0.75f));
        g.drawRect(band, 1.1f);
        g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
        g.drawText("PROTECTED", band.withHeight(13.0f), juce::Justification::centred);
    }

    void paintSyncPins(juce::Graphics& g)
    {
        const auto gR = guideRect.toFloat();
        const auto dR = dubRect.toFloat();
        for (const auto& pin : cachedSyncPins)
        {
            const float x1 = secToX(pin.guideTimeSec, gR);
            const float x2 = secToX(pin.dubTimeSec, dR);
            g.setColour(Colors::captureRed.withAlpha(0.92f));
            g.drawLine(x1, gR.getY(), x1, gR.getBottom(), 1.4f);
            g.drawLine(x1, gR.getBottom(), x2, dR.getY(), 1.8f);
            g.drawLine(x2, dR.getY(), x2, dR.getBottom(), 1.4f);

            g.fillEllipse(x1 - 4.5f, gR.getCentreY() - 4.5f, 9.0f, 9.0f);
            g.fillEllipse(x2 - 4.5f, dR.getCentreY() - 4.5f, 9.0f, 9.0f);
        }
    }

    VoxLockAudioProcessor& processor;
    EditTool editTool = EditTool::Playhead;
    uint32_t cachedRevision = 0;

    juce::Rectangle<int> rulerRect, guideRect, dubRect, pitchRect;

    double totalDurationSec = 0.0;
    double viewStartSec = 0.0;
    double viewEndSec = 1.0;
    double cachedHopSec = 0.01;

    std::vector<float> guidePeaks, rawDubPeaks, alignedPeaks;
    std::vector<float> cachedGuidePitch, cachedDubPitch, cachedAlignedPitch;
    std::vector<WarpMarker> cachedMarkers;
    std::vector<SyncPoint> cachedSyncPins;
    std::vector<ProtectedRegion> cachedProtected;

    bool draggingPin = false;
    bool draggingProtect = false;
    double dragStartSec = 0.0;
    double dragCurrentSec = 0.0;

    bool dragHoverActive = false;
    bool dragHoverGuide = true;
};

} // namespace vox
