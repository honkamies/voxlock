#include "PluginEditor.h"

VoxLockAudioProcessorEditor::VoxLockAudioProcessorEditor(VoxLockAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processor(p),
      waveformView(p),
      kTightness(p.getAPVTS(), vox::ParamID::timingTightness, "TIGHTNESS", vox::Colors::dubCyan),
      kMaxShift(p.getAPVTS(), vox::ParamID::maxShiftMs, "MAX SHIFT", vox::Colors::dubCyan),
      kWarpSmooth(p.getAPVTS(), vox::ParamID::warpSmoothMs, "SMOOTH", vox::Colors::dubCyan),
      kPhraseFlex(p.getAPVTS(), vox::ParamID::phraseFlex, "PHRASE FLEX", vox::Colors::protectGreen),
      kPitchTight(p.getAPVTS(), vox::ParamID::pitchTightness, "PITCH MATCH", vox::Colors::pitchViolet),
      kMaxPitch(p.getAPVTS(), vox::ParamID::maxPitchShiftSt, "MAX PITCH", vox::Colors::pitchViolet),
      kTranspose(p.getAPVTS(), vox::ParamID::transposeSt, "HARMONY", vox::Colors::pitchViolet),
      kFormantShift(p.getAPVTS(), vox::ParamID::formantShiftSt, "FORMANT", vox::Colors::pitchViolet),
      kAlignMix(p.getAPVTS(), vox::ParamID::alignMix, "ALIGN MIX", vox::Colors::guideGold),
      kOutGain(p.getAPVTS(), vox::ParamID::outputGainDb, "OUT GAIN", vox::Colors::guideGold),
      kGuideMon(p.getAPVTS(), vox::ParamID::guideMonitorDb, "GUIDE MON", vox::Colors::guideGold)
{
    setLookAndFeel(&lookAndFeel);

    // Header Transport & File Buttons
    btnCapture.setTooltip("Arm Sidechain Capture (Dub on Track, Guide on Sidechain bus)");
    btnCapture.onClick = [this]() { processor.toggleCapture(); };
    addAndMakeVisible(btnCapture);

    btnPlay.setTooltip("Audition aligned vocal right inside the plugin");
    btnPlay.onClick = [this]() { processor.toggleAuditionPlay(); };
    addAndMakeVisible(btnPlay);

    btnStop.onClick = [this]() { processor.stopAuditionPlay(); };
    addAndMakeVisible(btnStop);

    btnLoadGuide.setTooltip("Load a Guide reference WAV/AIFF/FLAC file");
    btnLoadGuide.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser>("Select Guide Vocal Audio", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f.existsAsFile()) processor.loadGuideFromFile(f);
            });
    };
    addAndMakeVisible(btnLoadGuide);

    btnLoadDub.setTooltip("Load a Dub vocal WAV/AIFF/FLAC file into the active Dub slot");
    btnLoadDub.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser>("Select Dub Vocal Audio", juce::File(), "*.wav;*.aif;*.aiff;*.flac");
        fileChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f.existsAsFile()) processor.loadDubFromFile(f);
            });
    };
    addAndMakeVisible(btnLoadDub);

    btnDemoVocal.setTooltip("Generate a built-in mistimed Guide + Dub vocal demo and align it immediately");
    btnDemoVocal.setColour(juce::TextButton::buttonColourId, vox::Colors::guideGold.withAlpha(0.18f));
    btnDemoVocal.setColour(juce::TextButton::textColourOffId, vox::Colors::guideGold.brighter(0.2f));
    btnDemoVocal.onClick = [this]() { processor.loadDemoVocalTakes(); };
    addAndMakeVisible(btnDemoVocal);

    btnExportWav.setTooltip("Export the aligned Dub audio to a 24-bit WAV file");
    btnExportWav.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser>("Export Aligned Vocal WAV", juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile("VoxLock_Aligned.wav"), "*.wav");
        fileChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles,
            [this](const juce::FileChooser& fc)
            {
                auto f = fc.getResult();
                if (f != juce::File()) processor.exportAlignedWav(f);
            });
    };
    addAndMakeVisible(btnExportWav);

    // Preset selector
    const auto& presets = vox::getFactoryPresets();
    for (size_t i = 0; i < presets.size(); ++i)
        presetBox.addItem(presets[i].name, static_cast<int>(i) + 1);
    presetBox.setSelectedId(processor.getCurrentPresetIndex() + 1, juce::dontSendNotification);
    presetBox.onChange = [this]()
    {
        const int idx = presetBox.getSelectedId() - 1;
        if (idx >= 0) processor.applyFactoryPreset(idx);
    };
    addAndMakeVisible(presetBox);

    // Multi-Dub Stack Tabs
    const char* slotLabels[VoxLockAudioProcessor::numDubSlots] = {
        "DUB 1  Lead Dbl", "DUB 2  Double R", "DUB 3  Harm Low", "DUB 4  Harm High"
    };
    for (int i = 0; i < VoxLockAudioProcessor::numDubSlots; ++i)
    {
        auto& btn = slotButtons[static_cast<size_t>(i)];
        btn.setButtonText(slotLabels[i]);
        btn.onClick = [this, i]()
        {
            processor.setActiveDubSlot(i);
            updateSlotButtonStyles();
        };
        addAndMakeVisible(btn);
    }

    // Interactive Waveform Editing Tools
    btnToolPlayhead.onClick = [this]() { waveformView.setEditTool(vox::WaveformAlignView::EditTool::Playhead); updateToolButtonStyles(); };
    btnToolSyncPin.onClick  = [this]() { waveformView.setEditTool(vox::WaveformAlignView::EditTool::SyncPin);  updateToolButtonStyles(); };
    btnToolProtect.onClick  = [this]() { waveformView.setEditTool(vox::WaveformAlignView::EditTool::ProtectZone); updateToolButtonStyles(); };
    btnClearPins.onClick    = [this]() { processor.clearSyncPoints(); };
    btnClearProtect.onClick = [this]() { processor.clearProtectedRegions(); };
    btnToolSyncPin.setTooltip("Click & drag from Guide to Dub to lock a Sync Point (or Alt+Drag anytime)");
    btnToolProtect.setTooltip("Drag across waveform to protect phrasing/vibrato from warping (or Shift+Drag anytime)");

    for (auto* b : { &btnToolPlayhead, &btnToolSyncPin, &btnToolProtect, &btnClearPins, &btnClearProtect })
        addAndMakeVisible(b);

    addAndMakeVisible(waveformView);

    // Control Deck Knobs & Combos
    for (auto* k : { &kTightness, &kMaxShift, &kWarpSmooth, &kPhraseFlex,
                     &kPitchTight, &kMaxPitch, &kTranspose, &kFormantShift,
                     &kAlignMix, &kOutGain, &kGuideMon })
        addAndMakeVisible(k);

    pitchModeBox.addItemList(vox::getPitchModeNames(), 1);
    addAndMakeVisible(pitchModeBox);
    pitchModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), vox::ParamID::pitchMode, pitchModeBox);

    btnFormantPreserve.setClickingTogglesState(true);
    btnFormantPreserve.setColour(juce::TextButton::buttonOnColourId, vox::Colors::pitchViolet.withAlpha(0.30f));
    btnFormantPreserve.setColour(juce::TextButton::textColourOnId, vox::Colors::pitchViolet.brighter(0.25f));
    addAndMakeVisible(btnFormantPreserve);
    formantPresAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), vox::ParamID::formantPreserve, btnFormantPreserve);

    auditionModeBox.addItemList(vox::getAuditionModeNames(), 1);
    addAndMakeVisible(auditionModeBox);
    auditionModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), vox::ParamID::auditionMode, auditionModeBox);

    updateSlotButtonStyles();
    updateToolButtonStyles();

    setResizable(true, true);
    setResizeLimits(1060, 680, 1800, 1100);
    setSize(1260, 780);

    startTimerHz(30);
}

VoxLockAudioProcessorEditor::~VoxLockAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VoxLockAudioProcessorEditor::updateSlotButtonStyles()
{
    const int active = processor.getActiveDubSlot();
    for (int i = 0; i < VoxLockAudioProcessor::numDubSlots; ++i)
    {
        auto& b = slotButtons[static_cast<size_t>(i)];
        const bool on = (i == active);
        b.setToggleState(on, juce::dontSendNotification);
        b.setColour(juce::TextButton::buttonColourId, on ? vox::Colors::dubCyan.withAlpha(0.22f) : vox::Colors::bgPanel);
        b.setColour(juce::TextButton::textColourOffId, on ? vox::Colors::dubCyan.brighter(0.2f) : vox::Colors::textMuted);
    }
}

void VoxLockAudioProcessorEditor::updateToolButtonStyles()
{
    const auto mode = waveformView.getEditTool();
    auto style = [](juce::TextButton& b, bool on, juce::Colour col)
    {
        b.setToggleState(on, juce::dontSendNotification);
        b.setColour(juce::TextButton::buttonColourId, on ? col.withAlpha(0.24f) : vox::Colors::bgPanelLight);
        b.setColour(juce::TextButton::textColourOffId, on ? col.brighter(0.25f) : vox::Colors::textMuted);
    };
    style(btnToolPlayhead, mode == vox::WaveformAlignView::EditTool::Playhead,    vox::Colors::dubCyan);
    style(btnToolSyncPin,  mode == vox::WaveformAlignView::EditTool::SyncPin,     vox::Colors::captureRed);
    style(btnToolProtect,  mode == vox::WaveformAlignView::EditTool::ProtectZone, vox::Colors::protectGreen);
}

void VoxLockAudioProcessorEditor::paint(juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    juce::ColourGradient bg(vox::Colors::bgPanel.darker(0.3f), b.getCentreX(), 0.0f,
                            vox::Colors::bgDeep, b.getCentreX(), b.getBottom(), false);
    g.setGradientFill(bg);
    g.fillRect(b);

    // Top Header Bar
    auto hdr = getLocalBounds().removeFromTop(58).toFloat();
    g.setColour(vox::Colors::bgPanel.darker(0.22f));
    g.fillRect(hdr);
    g.setColour(vox::Colors::borderSubtle);
    g.drawHorizontalLine(static_cast<int>(hdr.getBottom()) - 1, 0.0f, b.getWidth());

    // Brand Logo
    auto logo = hdr.reduced(14.0f, 6.0f).removeFromLeft(185.0f);
    g.setFont(juce::FontOptions(20.0f, juce::Font::bold));
    g.setColour(vox::Colors::textPrimary);
    g.drawText("VOX", logo.withWidth(48.0f), juce::Justification::centredLeft);
    g.setColour(vox::Colors::dubCyan);
    g.drawText("LOCK", logo.withTrimmedLeft(44.0f), juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(8.5f, juce::Font::bold));
    g.setColour(vox::Colors::textMuted);
    g.drawText("VOCAL TIME, PITCH & FORMANT ALIGNER", logo.withTrimmedTop(28.0f), juce::Justification::centredLeft);

    // Paint the 3 Bottom Control Deck Cards
    auto drawCard = [&](juce::Rectangle<int> rInt, const juce::String& title, const juce::String& sub, juce::Colour accent)
    {
        auto r = rInt.toFloat();
        juce::ColourGradient cg(vox::Colors::bgPanel.brighter(0.03f), r.getX(), r.getY(),
                                vox::Colors::bgPanel.darker(0.14f), r.getX(), r.getBottom(), false);
        g.setGradientFill(cg);
        g.fillRoundedRectangle(r, 9.0f);
        g.setColour(accent.withAlpha(0.85f));
        g.fillRoundedRectangle(r.getX() + 10.0f, r.getY() + 1.0f, r.getWidth() - 20.0f, 3.0f, 1.5f);
        g.setColour(vox::Colors::borderBright.withAlpha(0.75f));
        g.drawRoundedRectangle(r.reduced(0.5f), 9.0f, 1.0f);

        auto h = r.reduced(10.0f, 8.0f).removeFromTop(24.0f);
        g.setFont(juce::FontOptions(11.5f, juce::Font::bold));
        g.setColour(accent);
        g.drawText(title, h.removeFromTop(13.0f), juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(8.8f));
        g.setColour(vox::Colors::textMuted);
        g.drawText(sub, h, juce::Justification::centredLeft);
    };

    drawCard(cardTimingRect, "TIMING & GUARDRAILS", "DTW Contour Lock & Natural Phrasing", vox::Colors::dubCyan);
    drawCard(cardPitchRect,  "PITCH & FORMANT",     "YIN Unison / Harmony & Vocal Tract Lock", vox::Colors::pitchViolet);
    drawCard(cardOutputRect, "OUTPUT & AUDITION",   "Mix, Monitoring & Live Alignment Stats", vox::Colors::guideGold);

    // Alignment Statistics Badges inside Card 3
    vox::AlignmentStats stats {};
    {
        const juce::ScopedLock sl(processor.getDataLock());
        const auto& slot = processor.getDubSlotLocked(processor.getActiveDubSlot());
        if (slot.result) stats = slot.result->stats;
    }

    auto statBox = cardOutputRect.reduced(10, 8).removeFromBottom(26).toFloat();
    g.setColour(vox::Colors::bgCanvas);
    g.fillRoundedRectangle(statBox, 5.0f);
    g.setColour(vox::Colors::borderSubtle);
    g.drawRoundedRectangle(statBox, 5.0f, 0.9f);
    g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
    g.setColour(stats.valid ? vox::Colors::dubCyan : vox::Colors::textDim);
    const juce::String statText = stats.valid
        ? ("AVG SHIFT: " + juce::String(stats.avgAbsShiftMs, 1) + " ms  |  MAX: "
           + juce::String(stats.maxAbsShiftMs, 1) + " ms  |  PITCH: "
           + juce::String(stats.avgPitchShiftCt, 0) + " ct  |  PINS: " + juce::String(stats.activeSyncPins))
        : "NO ALIGNMENT COMPUTED YET - LOAD AUDIO OR CLICK DEMO VOCAL";
    g.drawText(statText, statBox, juce::Justification::centred);

    // Bottom Status Bar
    auto sb = statusBarRect.toFloat();
    g.setColour(vox::Colors::bgPanel.darker(0.35f));
    g.fillRect(sb);
    g.setColour(vox::Colors::borderSubtle);
    g.drawHorizontalLine(static_cast<int>(sb.getY()), 0.0f, b.getWidth());

    g.setFont(juce::FontOptions(10.0f));
    g.setColour(processor.isCapturing() ? vox::Colors::captureRed : vox::Colors::textMuted);
    g.drawText(processor.getStatusMessage(), sb.reduced(12.0f, 0.0f), juce::Justification::centredLeft);

    // Live Sidechain/Dub Peak Indicator on right of status bar
    const juce::String meterInfo = "GUIDE SC: " + juce::String(processor.getGuideLivePeakDb(), 1) + " dB   |   DUB IN: "
                                 + juce::String(processor.getDubLivePeakDb(), 1) + " dB   |   OUT: "
                                 + juce::String(processor.getOutLivePeakDb(), 1) + " dB";
    g.setColour(vox::Colors::textDim);
    g.drawText(meterInfo, sb.reduced(12.0f, 0.0f), juce::Justification::centredRight);
}

void VoxLockAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    // 1. Top Header Bar (58 px)
    auto hdr = area.removeFromTop(58).reduced(12, 12);
    hdr.removeFromLeft(195); // Logo space

    presetBox.setBounds(hdr.removeFromRight(205).reduced(2, 2));
    hdr.removeFromRight(8);
    btnExportWav.setBounds(hdr.removeFromRight(88).reduced(2, 2));
    btnDemoVocal.setBounds(hdr.removeFromRight(92).reduced(2, 2));
    btnLoadDub.setBounds(hdr.removeFromRight(78).reduced(2, 2));
    btnLoadGuide.setBounds(hdr.removeFromRight(86).reduced(2, 2));
    hdr.removeFromRight(10);

    btnCapture.setBounds(hdr.removeFromLeft(112).reduced(2, 2));
    hdr.removeFromLeft(6);
    btnPlay.setBounds(hdr.removeFromLeft(72).reduced(2, 2));
    btnStop.setBounds(hdr.removeFromLeft(56).reduced(2, 2));

    // Bottom Status Bar (24 px)
    statusBarRect = area.removeFromBottom(24);

    // Main Content Area
    auto body = area.reduced(10, 8);

    // 2. Multi-Dub Stack Tabs & Waveform Tool Strip (28 px)
    auto strip = body.removeFromTop(28);
    for (int i = 0; i < VoxLockAudioProcessor::numDubSlots; ++i)
        slotButtons[static_cast<size_t>(i)].setBounds(strip.removeFromLeft(126).reduced(2, 1));

    btnClearProtect.setBounds(strip.removeFromRight(86).reduced(2, 1));
    btnClearPins.setBounds(strip.removeFromRight(80).reduced(2, 1));
    strip.removeFromRight(6);
    btnToolProtect.setBounds(strip.removeFromRight(86).reduced(2, 1));
    btnToolSyncPin.setBounds(strip.removeFromRight(88).reduced(2, 1));
    btnToolPlayhead.setBounds(strip.removeFromRight(68).reduced(2, 1));

    body.removeFromTop(6);

    // 3. Bottom Control Deck (196 px tall)
    auto deck = body.removeFromBottom(198);
    body.removeFromBottom(8);

    // 4. Centerpiece Multi-Lane Waveform View takes remaining middle space!
    waveformView.setBounds(body);

    // Layout 3 Control Deck Cards
    const int gap = 10;
    const int availW = deck.getWidth() - gap * 2;
    const int wTiming = static_cast<int>(availW * 0.32f);
    const int wPitch  = static_cast<int>(availW * 0.37f);

    cardTimingRect = deck.removeFromLeft(wTiming);
    deck.removeFromLeft(gap);
    cardPitchRect  = deck.removeFromLeft(wPitch);
    deck.removeFromLeft(gap);
    cardOutputRect = deck;

    // Card 1: Timing & Guardrails (4 knobs)
    {
        auto c = cardTimingRect.reduced(10, 8).withTrimmedTop(32);
        const int kw = c.getWidth() / 4;
        kTightness.setBounds(c.removeFromLeft(kw).reduced(2, 12));
        kMaxShift.setBounds(c.removeFromLeft(kw).reduced(2, 12));
        kWarpSmooth.setBounds(c.removeFromLeft(kw).reduced(2, 12));
        kPhraseFlex.setBounds(c.reduced(2, 12));
    }

    // Card 2: Pitch & Formant (Mode dropdown + Formant Lock + 4 knobs)
    {
        auto c = cardPitchRect.reduced(10, 8).withTrimmedTop(32);
        auto topRow = c.removeFromTop(26);
        btnFormantPreserve.setBounds(topRow.removeFromRight(116).reduced(1, 1));
        topRow.removeFromRight(6);
        pitchModeBox.setBounds(topRow.reduced(1, 1));

        c.removeFromTop(6);
        const int kw = c.getWidth() / 4;
        kPitchTight.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kMaxPitch.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kTranspose.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kFormantShift.setBounds(c.reduced(2, 4));
    }

    // Card 3: Output & Audition (Audition Mode dropdown + 3 knobs + stats bar at bottom)
    {
        auto c = cardOutputRect.reduced(10, 8).withTrimmedTop(32).withTrimmedBottom(30);
        auto topRow = c.removeFromTop(24);
        auditionModeBox.setBounds(topRow.reduced(1, 0));

        c.removeFromTop(4);
        const int kw = c.getWidth() / 3;
        kAlignMix.setBounds(c.removeFromLeft(kw).reduced(2, 2));
        kOutGain.setBounds(c.removeFromLeft(kw).reduced(2, 2));
        kGuideMon.setBounds(c.reduced(2, 2));
    }
}

void VoxLockAudioProcessorEditor::timerCallback()
{
    const bool cap = processor.isCapturing();
    btnCapture.setButtonText(cap ? ("STOP (" + juce::String(processor.getCapturedSeconds(), 1) + "s)") : "CAPTURE");
    btnCapture.setColour(juce::TextButton::buttonColourId,
                         cap ? vox::Colors::captureRed.withAlpha(0.75f) : vox::Colors::captureRed.withAlpha(0.18f));
    btnCapture.setColour(juce::TextButton::textColourOffId,
                         cap ? juce::Colours::white : vox::Colors::captureRed.brighter(0.25f));

    const bool playing = processor.isAuditionPlaying();
    btnPlay.setButtonText(playing ? "PAUSE" : "PLAY");
    btnPlay.setColour(juce::TextButton::buttonColourId,
                      playing ? vox::Colors::protectGreen.withAlpha(0.30f) : vox::Colors::bgPanelLight);
    btnPlay.setColour(juce::TextButton::textColourOffId,
                      playing ? vox::Colors::protectGreen.brighter(0.2f) : vox::Colors::textPrimary);

    waveformView.refreshIfNeeded();
    repaint(statusBarRect);
    repaint(cardOutputRect);
}
