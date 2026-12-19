#include "PluginEditor.h"

VoxLockAudioProcessorEditor::VoxLockAudioProcessorEditor(VoxLockAudioProcessor& p)
    : AudioProcessorEditor(&p),
      processor(p),
      dragToDawBtn([&p]() { return p.exportAlignedTempWavForDrag(); }),
      waveformView(p),
      kMaxTimingDiff(p.getAPVTS(), vox::ParamID::maxTimingDiffMs, "MAX DIFF",  []() { return vox::Colors::protectGreen(); }),
      kTightness    (p.getAPVTS(), vox::ParamID::timingTightness, "TIGHTNESS", []() { return vox::Colors::dubCyan(); }),
      kMaxShift     (p.getAPVTS(), vox::ParamID::maxShiftMs,      "MAX SHIFT", []() { return vox::Colors::dubCyan(); }),
      kWarpSmooth   (p.getAPVTS(), vox::ParamID::warpSmoothMs,    "SMOOTH",    []() { return vox::Colors::dubCyan(); }),
      kMaxPitchDiff (p.getAPVTS(), vox::ParamID::maxPitchDiffCents, "MAX DIFF", []() { return vox::Colors::protectGreen(); }),
      kPitchTight   (p.getAPVTS(), vox::ParamID::pitchTightness,    "STRENGTH", []() { return vox::Colors::pitchViolet(); }),
      kTranspose    (p.getAPVTS(), vox::ParamID::transposeSt,       "HARMONY",  []() { return vox::Colors::pitchViolet(); }),
      kFormantShift (p.getAPVTS(), vox::ParamID::formantShiftSt,    "FORMANT",  []() { return vox::Colors::pitchViolet(); }),
      kAlignMix     (p.getAPVTS(), vox::ParamID::alignMix,          "ALIGN MIX", []() { return vox::Colors::guideGold(); }),
      kOutGain      (p.getAPVTS(), vox::ParamID::outputGainDb,      "OUT GAIN",  []() { return vox::Colors::guideGold(); }),
      kGuideMon     (p.getAPVTS(), vox::ParamID::guideMonitorDb,    "GUIDE MON", []() { return vox::Colors::guideGold(); })
{
    vox::applyThemeColors(static_cast<vox::ThemeId>(processor.getSelectedThemeIndex()));
    lookAndFeel.refreshThemeColours();
    setLookAndFeel(&lookAndFeel);

    // GitHub Update Sniffer Pill
    btnUpdate.setTooltip("Checks GitHub Releases (honkamies/voxlock) for updates - click to open or re-check");
    btnUpdate.onClick = [this]()
    {
        if (updateChecker.getStatus() == vox::UpdateChecker::Status::UpdateAvailable)
            juce::URL(updateChecker.getReleaseUrl()).launchInDefaultBrowser();
        else
            updateChecker.checkAsync();
    };
    addAndMakeVisible(btnUpdate);

    // Header Transport & Undo/Redo
    btnPlay.setTooltip("Audition aligned vocal right inside the plugin");
    btnPlay.onClick = [this]() { processor.toggleAuditionPlay(); };
    addAndMakeVisible(btnPlay);

    btnStop.onClick = [this]() { processor.stopAuditionPlay(); };
    addAndMakeVisible(btnStop);

    btnUndo.setTooltip("Undo last parameter, Sync Pin, or Protected Area change");
    btnUndo.onClick = [this]() { processor.performUndo(); };
    addAndMakeVisible(btnUndo);

    btnRedo.setTooltip("Redo last undone change");
    btnRedo.onClick = [this]() { processor.performRedo(); };
    addAndMakeVisible(btnRedo);

    // File I/O & Demo
    btnLoadGuide.setTooltip("Optional: Load a Guide reference WAV/AIFF/FLAC file from disk");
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

    btnLoadDub.setTooltip("Optional: Load a Dub vocal WAV/AIFF/FLAC file from disk into the active clip slot");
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

    btnDemoVocal.setTooltip("Load built-in Guide + Unison Dub (Clip 1) + Harmony Dub (Clip 2) to audition SmartAlign & SmartPitch");
    btnDemoVocal.onClick = [this]() { processor.loadDemoVocalTakes(); };
    addAndMakeVisible(btnDemoVocal);

    btnExportWav.setTooltip("Save the aligned Dub audio to a 24-bit WAV file");
    btnExportWav.onClick = [this]()
    {
        fileChooser = std::make_unique<juce::FileChooser>("Export Aligned Vocal WAV",
            juce::File::getSpecialLocation(juce::File::userDesktopDirectory).getChildFile("VoxLock_Aligned.wav"), "*.wav");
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

    // Live Theme Selector
    themeBox.addItemList(vox::getThemeNames(), 1);
    themeBox.setSelectedId(processor.getSelectedThemeIndex() + 1, juce::dontSendNotification);
    themeBox.setTooltip("Switch UI theme live: Dark Obsidian Neon, Light Arctic White, or Pitch-Black Blood Metal");
    themeBox.onChange = [this]()
    {
        const int idx = themeBox.getSelectedId() - 1;
        if (idx >= 0) applyThemeSelection(idx);
    };
    addAndMakeVisible(themeBox);

    // DAW Capture & Cross-Track Link Strip
    linkRoleBox.addItemList(vox::getLinkRoleNames(), 1);
    linkRoleBox.setSelectedId(static_cast<int>(processor.getLinkRole()) + 1, juce::dontSendNotification);
    linkRoleBox.setTooltip("Choose how VoxLock reads your DAW tracks: Sidechain (1 instance) OR VoxLock Link (Guide Send + Dub Align across tracks with zero sidechain wiring!)");
    linkRoleBox.onChange = [this]()
    {
        const int idx = linkRoleBox.getSelectedId() - 1;
        if (idx >= 0)
            processor.setLinkRole(static_cast<vox::LinkRole>(idx));
    };
    addAndMakeVisible(linkRoleBox);

    btnCapture.setTooltip("Arm DAW Capture: Press PLAY in DAW to start recording, press STOP in DAW to auto-stop & align! Capturing a new timeline section automatically creates a new Clip slot without overwriting earlier clips.");
    btnCapture.onClick = [this]() { processor.toggleCapture(true); };
    addAndMakeVisible(btnCapture);

    addAndMakeVisible(dragToDawBtn);

    btnHowTo.setTooltip("Open built-in DAW Sidechain & VoxLock Link setup guide (Logic Pro, FL Studio, Ableton, Reaper, Cubase, Studio One)");
    btnHowTo.onClick = [this]()
    {
        howToOverlay.setVisible(true);
        howToOverlay.toFront(true);
    };
    addAndMakeVisible(btnHowTo);

    // Multi-Clip Timeline Selector (< CLIP 1 [0:15-0:34] >) + Auto-Follow DAW
    btnClipPrev.setTooltip("Previous Clip slot");
    btnClipPrev.onClick = [this]()
    {
        const int cur = processor.getActiveDubSlot();
        processor.setActiveDubSlot((cur + VoxLockAudioProcessor::numDubSlots - 1) % VoxLockAudioProcessor::numDubSlots);
        refreshClipSelector(false);
    };
    addAndMakeVisible(btnClipPrev);

    clipBox.setTooltip("Captured DAW Timeline Clips (1-12). With FOLLOW DAW ON, moving the DAW playhead back/forward automatically displays the waveform of that clip!");
    clipBox.onChange = [this]()
    {
        const int idx = clipBox.getSelectedId() - 1;
        if (idx >= 0 && idx < VoxLockAudioProcessor::numDubSlots)
            processor.setActiveDubSlot(idx);
    };
    addAndMakeVisible(clipBox);

    btnClipNext.setTooltip("Next Clip slot");
    btnClipNext.onClick = [this]()
    {
        const int cur = processor.getActiveDubSlot();
        processor.setActiveDubSlot((cur + 1) % VoxLockAudioProcessor::numDubSlots);
        refreshClipSelector(false);
    };
    addAndMakeVisible(btnClipNext);

    btnFollowDaw.setClickingTogglesState(true);
    btnFollowDaw.setToggleState(processor.isDawAutoFollowClip(), juce::dontSendNotification);
    btnFollowDaw.setTooltip("FOLLOW DAW: When ON, going back or forward in your DAW timeline automatically switches the waveform display and cursor to that clip!");
    btnFollowDaw.onClick = [this]() { processor.setDawAutoFollowClip(btnFollowDaw.getToggleState()); };
    addAndMakeVisible(btnFollowDaw);

    // Process Group Link Toggle
    btnGroupLink.setClickingTogglesState(true);
    btnGroupLink.setTooltip("Process Group: when ON, alignment tweaks re-align all loaded Clips simultaneously");
    addAndMakeVisible(btnGroupLink);
    groupLinkAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), vox::ParamID::groupLink, btnGroupLink);

    // Visible Waveform Zoom Controls (- / 1.0x FIT / + / V- / V+)
    btnZoomOut.setTooltip("Zoom Waveform Out horizontally (or Mouse Wheel down)");
    btnZoomOut.onClick = [this]() { waveformView.zoomHorizontalBy(1.55); };
    btnZoomFit.setTooltip("Reset Zoom to Fit full clip (or Double-Click waveform)");
    btnZoomFit.onClick = [this]() { waveformView.zoomReset(); };
    btnZoomIn.setTooltip("Zoom Waveform In horizontally around playhead (or Mouse Wheel up)");
    btnZoomIn.onClick = [this]() { waveformView.zoomHorizontalBy(1.0 / 1.55); };
    btnVZoomOut.setTooltip("Decrease vertical waveform display gain (or Ctrl/Cmd + Wheel down)");
    btnVZoomOut.onClick = [this]() { waveformView.zoomVerticalBy(1.0f / 1.35f); };
    btnVZoomIn.setTooltip("Boost vertical waveform display gain for quiet vocals (or Ctrl/Cmd + Wheel up)");
    btnVZoomIn.onClick = [this]() { waveformView.zoomVerticalBy(1.35f); };
    for (auto* b : { &btnZoomOut, &btnZoomFit, &btnZoomIn, &btnVZoomOut, &btnVZoomIn })
        addAndMakeVisible(b);

    // Display Mode Switcher
    btnViewWave.onClick   = [this]() { waveformView.setDisplayMode(vox::WaveformAlignView::DisplayMode::Waveform); updateViewModeStyles(); };
    btnViewEnergy.onClick = [this]() { waveformView.setDisplayMode(vox::WaveformAlignView::DisplayMode::Energy);   updateViewModeStyles(); };
    btnViewPitch.onClick  = [this]() { waveformView.setDisplayMode(vox::WaveformAlignView::DisplayMode::Pitch);    updateViewModeStyles(); };
    btnViewWave.setTooltip("3-Lane Waveform view with Guide Gold outline superimposed over Aligned Dub");
    btnViewEnergy.setTooltip("VocAlign-style Energy Profile overlay comparing Guide, Raw Dub, and Aligned dB contours");
    btnViewPitch.setTooltip("Expanded SmartPitch Contour view showing unison vs harmony note tracking");
    for (auto* b : { &btnViewWave, &btnViewEnergy, &btnViewPitch })
        addAndMakeVisible(b);

    // Interactive Waveform Editing Tools
    btnToolPlayhead.onClick = [this]() { waveformView.setEditTool(vox::WaveformAlignView::EditTool::Playhead);    updateToolButtonStyles(); };
    btnToolSyncPin.onClick  = [this]() { waveformView.setEditTool(vox::WaveformAlignView::EditTool::SyncPin);     updateToolButtonStyles(); };
    btnToolProtect.onClick  = [this]() { waveformView.setEditTool(vox::WaveformAlignView::EditTool::ProtectZone); updateToolButtonStyles(); };
    btnClearPins.onClick    = [this]() { processor.clearSyncPoints(); };
    btnClearProtect.onClick = [this]() { processor.clearProtectedRegions(); };
    btnToolSyncPin.setTooltip("Drag from Guide to Dub to lock a Sync Point (Alt+Drag anytime; Right-Click removes nearest)");
    btnToolProtect.setTooltip("Drag across waveform to protect phrasing or pitch (Right-Click zone to choose Timing/Pitch/Both)");
    for (auto* b : { &btnToolPlayhead, &btnToolSyncPin, &btnToolProtect, &btnClearPins, &btnClearProtect })
        addAndMakeVisible(b);

    addAndMakeVisible(waveformView);

    // Control Deck Card 1: SmartAlign & Alignment Rule
    btnSmartAlign.setClickingTogglesState(true);
    btnSmartAlign.setTooltip("SmartAlign: detects active phrase islands so partial dubs or extra guide phrases align without stretching across silence");
    addAndMakeVisible(btnSmartAlign);
    smartAlignAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), vox::ParamID::smartAlign, btnSmartAlign);

    alignRuleBox.addItemList(vox::getAlignmentRuleNames(), 1);
    alignRuleBox.setTooltip("VocAlign Alignment Rules: Low/Normal/High Flexibility, Max Compression, or Max Expansion");
    addAndMakeVisible(alignRuleBox);
    alignRuleAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), vox::ParamID::alignmentRule, alignRuleBox);

    // Control Deck Card 2: SmartPitch & Formant Lock
    pitchModeBox.addItemList(vox::getPitchModeNames(), 1);
    pitchModeBox.setTooltip("SmartPitch automatically detects unison notes vs intentional harmonies");
    addAndMakeVisible(pitchModeBox);
    pitchModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), vox::ParamID::pitchMode, pitchModeBox);

    btnFormantPreserve.setClickingTogglesState(true);
    btnFormantPreserve.setTooltip("Preserve vocal tract formants when shifting pitch to avoid chipmunk/monster coloration");
    addAndMakeVisible(btnFormantPreserve);
    formantPresAttach = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        processor.getAPVTS(), vox::ParamID::formantPreserve, btnFormantPreserve);

    // Control Deck Card 3: Audition Mode
    auditionModeBox.addItemList(vox::getAuditionModeNames(), 1);
    addAndMakeVisible(auditionModeBox);
    auditionModeAttach = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
        processor.getAPVTS(), vox::ParamID::auditionMode, auditionModeBox);

    for (auto* k : { &kMaxTimingDiff, &kTightness, &kMaxShift, &kWarpSmooth,
                     &kMaxPitchDiff, &kPitchTight, &kTranspose, &kFormantShift,
                     &kAlignMix, &kOutGain, &kGuideMon })
        addAndMakeVisible(k);

    addChildComponent(howToOverlay);

    refreshClipSelector(true);
    applyThemeSelection(processor.getSelectedThemeIndex());
    refreshUpdatePill();
    updateChecker.checkAsync();

    setResizable(true, true);
    setResizeLimits(1180, 720, 1850, 1180);
    setSize(1340, 825);

    startTimerHz(60);
}

VoxLockAudioProcessorEditor::~VoxLockAudioProcessorEditor()
{
    stopTimer();
    setLookAndFeel(nullptr);
}

void VoxLockAudioProcessorEditor::refreshClipSelector(bool forceRebuild)
{
    const uint32_t rev = processor.getVisualRevision();
    if (forceRebuild || rev != lastClipListRev)
    {
        lastClipListRev = rev;
        clipBox.clear(juce::dontSendNotification);
        for (int i = 0; i < VoxLockAudioProcessor::numDubSlots; ++i)
            clipBox.addItem(processor.getClipDisplayName(i), i + 1);
    }
    const int activeId = processor.getActiveDubSlot() + 1;
    if (clipBox.getSelectedId() != activeId)
        clipBox.setSelectedId(activeId, juce::dontSendNotification);
}

void VoxLockAudioProcessorEditor::applyThemeSelection(int themeIndex)
{
    processor.setSelectedThemeIndex(themeIndex);
    vox::applyThemeColors(static_cast<vox::ThemeId>(juce::jlimit(0, 2, themeIndex)));
    lookAndFeel.refreshThemeColours();
    sendLookAndFeelChange();

    const bool isLight = vox::currentTheme().isLight;
    auto styleAccentToggle = [isLight](juce::TextButton& b, juce::Colour col)
    {
        b.setColour(juce::TextButton::buttonColourId,   vox::Colors::bgPanelLight());
        b.setColour(juce::TextButton::buttonOnColourId, col.withAlpha(isLight ? 0.20f : 0.28f));
        b.setColour(juce::TextButton::textColourOffId,  vox::Colors::textMuted());
        b.setColour(juce::TextButton::textColourOnId,   isLight ? col.darker(0.20f) : col.brighter(0.25f));
    };

    styleAccentToggle(btnSmartAlign,      vox::Colors::dubCyan());
    styleAccentToggle(btnFormantPreserve, vox::Colors::pitchViolet());
    styleAccentToggle(btnFollowDaw,       vox::Colors::protectGreen());
    styleAccentToggle(btnGroupLink,       vox::Colors::dubCyan());

    btnDemoVocal.setColour(juce::TextButton::buttonColourId,  vox::Colors::guideGold().withAlpha(isLight ? 0.16f : 0.20f));
    btnDemoVocal.setColour(juce::TextButton::textColourOffId, isLight ? vox::Colors::guideGold().darker(0.25f) : vox::Colors::guideGold().brighter(0.22f));

    btnHowTo.setColour(juce::TextButton::buttonColourId,  vox::Colors::guideGold().withAlpha(isLight ? 0.18f : 0.24f));
    btnHowTo.setColour(juce::TextButton::textColourOffId, isLight ? vox::Colors::guideGold().darker(0.28f) : vox::Colors::guideGold().brighter(0.25f));

    for (auto* b : { &btnLoadGuide, &btnLoadDub, &btnExportWav, &btnStop, &btnUndo, &btnRedo,
                     &btnClipPrev, &btnClipNext, &btnZoomOut, &btnZoomFit, &btnZoomIn, &btnVZoomOut, &btnVZoomIn,
                     &btnClearPins, &btnClearProtect })
    {
        b->setColour(juce::TextButton::buttonColourId,  vox::Colors::bgPanelLight());
        b->setColour(juce::TextButton::textColourOffId, vox::Colors::textPrimary());
    }

    for (auto* k : { &kMaxTimingDiff, &kTightness, &kMaxShift, &kWarpSmooth,
                     &kMaxPitchDiff, &kPitchTight, &kTranspose, &kFormantShift,
                     &kAlignMix, &kOutGain, &kGuideMon })
        k->refreshTheme();

    howToOverlay.refreshTheme();
    updateViewModeStyles();
    updateToolButtonStyles();
    refreshUpdatePill();
    repaint();
}

void VoxLockAudioProcessorEditor::refreshUpdatePill()
{
    const auto st = updateChecker.getStatus();
    const bool isLight = vox::currentTheme().isLight;

    if (st == vox::UpdateChecker::Status::UpdateAvailable)
    {
        const auto tag = updateChecker.getLatestTag();
        btnUpdate.setButtonText("UPDATE " + tag);
        btnUpdate.setColour(juce::TextButton::buttonColourId,  vox::Colors::guideGold().withAlpha(isLight ? 0.24f : 0.30f));
        btnUpdate.setColour(juce::TextButton::textColourOffId, isLight ? vox::Colors::guideGold().darker(0.30f) : vox::Colors::guideGold().brighter(0.25f));
    }
    else if (st == vox::UpdateChecker::Status::UpToDate)
    {
        btnUpdate.setButtonText("v2.2.0 OK");
        btnUpdate.setColour(juce::TextButton::buttonColourId,  vox::Colors::protectGreen().withAlpha(isLight ? 0.15f : 0.18f));
        btnUpdate.setColour(juce::TextButton::textColourOffId, isLight ? vox::Colors::protectGreen().darker(0.22f) : vox::Colors::protectGreen().brighter(0.20f));
    }
    else if (st == vox::UpdateChecker::Status::Checking)
    {
        btnUpdate.setButtonText("v2.2.0 ...");
        btnUpdate.setColour(juce::TextButton::buttonColourId,  vox::Colors::bgPanelLight());
        btnUpdate.setColour(juce::TextButton::textColourOffId, vox::Colors::textMuted());
    }
    else
    {
        btnUpdate.setButtonText("v2.2.0");
        btnUpdate.setColour(juce::TextButton::buttonColourId,  vox::Colors::bgPanelLight());
        btnUpdate.setColour(juce::TextButton::textColourOffId, vox::Colors::textDim());
    }
}

void VoxLockAudioProcessorEditor::updateViewModeStyles()
{
    const auto mode = waveformView.getDisplayMode();
    const bool isLight = vox::currentTheme().isLight;
    auto style = [isLight](juce::TextButton& b, bool on, juce::Colour col)
    {
        b.setToggleState(on, juce::dontSendNotification);
        b.setColour(juce::TextButton::buttonColourId,  on ? col.withAlpha(isLight ? 0.18f : 0.24f) : vox::Colors::bgPanelLight());
        b.setColour(juce::TextButton::textColourOffId, on ? (isLight ? col.darker(0.20f) : col.brighter(0.25f)) : vox::Colors::textMuted());
    };
    style(btnViewWave,   mode == vox::WaveformAlignView::DisplayMode::Waveform, vox::Colors::dubCyan());
    style(btnViewEnergy, mode == vox::WaveformAlignView::DisplayMode::Energy,   vox::Colors::guideGold());
    style(btnViewPitch,  mode == vox::WaveformAlignView::DisplayMode::Pitch,    vox::Colors::pitchViolet());
}

void VoxLockAudioProcessorEditor::updateToolButtonStyles()
{
    const auto mode = waveformView.getEditTool();
    const bool isLight = vox::currentTheme().isLight;
    auto style = [isLight](juce::TextButton& b, bool on, juce::Colour col)
    {
        b.setToggleState(on, juce::dontSendNotification);
        b.setColour(juce::TextButton::buttonColourId,  on ? col.withAlpha(isLight ? 0.18f : 0.24f) : vox::Colors::bgPanelLight());
        b.setColour(juce::TextButton::textColourOffId, on ? (isLight ? col.darker(0.20f) : col.brighter(0.25f)) : vox::Colors::textMuted());
    };
    style(btnToolPlayhead, mode == vox::WaveformAlignView::EditTool::Playhead,    vox::Colors::dubCyan());
    style(btnToolSyncPin,  mode == vox::WaveformAlignView::EditTool::SyncPin,     vox::Colors::captureRed());
    style(btnToolProtect,  mode == vox::WaveformAlignView::EditTool::ProtectZone, vox::Colors::protectGreen());
}

void VoxLockAudioProcessorEditor::paint(juce::Graphics& g)
{
    const bool isLight = vox::currentTheme().isLight;
    auto b = getLocalBounds().toFloat();
    juce::ColourGradient bg(isLight ? vox::Colors::bgDeep().brighter(0.05f) : vox::Colors::bgPanel().darker(0.3f),
                            b.getCentreX(), 0.0f,
                            vox::Colors::bgDeep(), b.getCentreX(), b.getBottom(), false);
    g.setGradientFill(bg);
    g.fillRect(b);

    // 1. Top Header Bar
    auto hdr = getLocalBounds().removeFromTop(54).toFloat();
    g.setColour(isLight ? vox::Colors::bgPanel() : vox::Colors::bgPanel().darker(0.22f));
    g.fillRect(hdr);
    g.setColour(vox::Colors::borderSubtle());
    g.drawHorizontalLine(static_cast<int>(hdr.getBottom()) - 1, 0.0f, b.getWidth());

    // Brand Logo
    auto logo = hdr.reduced(12.0f, 5.0f).removeFromLeft(166.0f);
    g.setFont(juce::FontOptions(19.5f, juce::Font::bold));
    g.setColour(vox::Colors::textPrimary());
    g.drawText("VOX", logo.withWidth(46.0f).withHeight(27.0f), juce::Justification::centredLeft);
    g.setColour(vox::Colors::dubCyan());
    g.drawText("LOCK", logo.withTrimmedLeft(43.0f).withWidth(60.0f).withHeight(27.0f), juce::Justification::centredLeft);
    g.setFont(juce::FontOptions(12.0f, juce::Font::bold));
    g.setColour(vox::Colors::guideGold());
    g.drawText("2.2", logo.withTrimmedLeft(102.0f).withHeight(27.0f), juce::Justification::centredLeft);

    g.setFont(juce::FontOptions(8.0f, juce::Font::bold));
    g.setColour(vox::Colors::textMuted());
    g.drawText("SMARTALIGN, SMARTPITCH & DAW LINK", logo.withTrimmedTop(28.0f), juce::Justification::centredLeft);

    // 2. DAW Capture & Live Signal LED Bar
    auto dBar = dawBarRect.toFloat();
    g.setColour(isLight ? vox::Colors::bgPanelLight() : vox::Colors::bgPanel().darker(0.08f));
    g.fillRect(dBar);
    g.setColour(vox::Colors::borderSubtle());
    g.drawHorizontalLine(static_cast<int>(dBar.getBottom()) - 1, 0.0f, b.getWidth());

    // Live Signal & Link Status LED Pill
    {
        auto lr = signalLedRect.toFloat();
        g.setColour(vox::Colors::bgCanvas());
        g.fillRoundedRectangle(lr, 6.0f);
        g.setColour(vox::Colors::borderSubtle());
        g.drawRoundedRectangle(lr, 6.0f, 1.0f);

        const auto role = processor.getLinkRole();
        const float dubDb   = processor.getDubLivePeakDb();
        const float guideDb = processor.getGuideLivePeakDb();
        const bool dubHot   = dubDb > -52.0f;
        const bool guideHot = guideDb > -52.0f;
        const bool scBusOn  = processor.isSidechainBusEnabled();
        const bool hubReady = processor.isLinkGuideAvailable();

        auto drawLedPill = [&](juce::Rectangle<float> r, juce::Colour dotCol, const juce::String& txt, bool lit)
        {
            const float cy = r.getCentreY();
            const float dx = r.getX() + 10.0f;
            if (lit)
            {
                g.setColour(dotCol.withAlpha(0.28f));
                g.fillEllipse(dx - 6.0f, cy - 6.0f, 12.0f, 12.0f);
            }
            g.setColour(lit ? dotCol : vox::Colors::textDim().withAlpha(0.55f));
            g.fillEllipse(dx - 3.5f, cy - 3.5f, 7.0f, 7.0f);
            g.setFont(juce::FontOptions(9.5f, juce::Font::bold));
            g.setColour(lit ? vox::Colors::textPrimary() : vox::Colors::textMuted());
            g.drawText(txt, r.withTrimmedLeft(18.0f), juce::Justification::centredLeft);
        };

        auto leftHalf = lr.reduced(4.0f, 1.0f);
        auto rightHalf = leftHalf.removeFromRight(leftHalf.getWidth() * 0.62f);

        if (role == vox::LinkRole::GuideSend)
        {
            drawLedPill(leftHalf,  vox::Colors::guideGold(),    guideHot ? "LEAD IN: LIVE" : "LEAD IN", guideHot);
            drawLedPill(rightHalf, vox::Colors::protectGreen(), hubReady ? "LINK HUB: GUIDE SENT" : "LINK HUB: HIT CAPTURE", hubReady);
        }
        else if (role == vox::LinkRole::DubReceive)
        {
            drawLedPill(leftHalf,  vox::Colors::dubCyan(),      dubHot   ? "DUB IN: LIVE" : "DUB IN", dubHot);
            drawLedPill(rightHalf, hubReady ? vox::Colors::protectGreen() : vox::Colors::guideGold(),
                        hubReady ? "LINK GUIDE: READY" : "WAIT FOR GUIDE SEND", hubReady);
        }
        else
        {
            drawLedPill(leftHalf, vox::Colors::dubCyan(), dubHot ? "DUB IN: LIVE" : "DUB IN", dubHot);
            if (guideHot)
                drawLedPill(rightHalf, vox::Colors::protectGreen(), "GUIDE SC: LIVE", true);
            else if (scBusOn)
                drawLedPill(rightHalf, vox::Colors::guideGold(), "GUIDE SC: READY (PICK IN DAW)", true);
            else
                drawLedPill(rightHalf, vox::Colors::captureRed(), "GUIDE SC: NOT ROUTED", false);
        }
    }

    // 3. Paint the 3 Bottom Control Deck Cards
    auto drawCard = [&](juce::Rectangle<int> rInt, const juce::String& title, const juce::String& sub, juce::Colour accent)
    {
        auto r = rInt.toFloat();
        juce::ColourGradient cg(isLight ? vox::Colors::bgPanel() : vox::Colors::bgPanel().brighter(0.03f), r.getX(), r.getY(),
                                isLight ? vox::Colors::bgPanelLight() : vox::Colors::bgPanel().darker(0.14f), r.getX(), r.getBottom(), false);
        g.setGradientFill(cg);
        g.fillRoundedRectangle(r, 9.0f);
        g.setColour(accent.withAlpha(0.85f));
        g.fillRoundedRectangle(r.getX() + 10.0f, r.getY() + 1.0f, r.getWidth() - 20.0f, 3.0f, 1.5f);
        g.setColour(vox::Colors::borderBright().withAlpha(0.75f));
        g.drawRoundedRectangle(r.reduced(0.5f), 9.0f, 1.0f);

        auto h = r.reduced(10.0f, 7.0f).removeFromTop(24.0f);
        g.setFont(juce::FontOptions(11.2f, juce::Font::bold));
        g.setColour(accent);
        g.drawText(title, h.removeFromTop(13.0f), juce::Justification::centredLeft);
        g.setFont(juce::FontOptions(8.5f));
        g.setColour(vox::Colors::textMuted());
        g.drawText(sub, h, juce::Justification::centredLeft);
    };

    drawCard(cardTimingRect, "TIMING & SMARTALIGN", "Phrase-Island Lock, Rules & Max Diff Deadband", vox::Colors::dubCyan());
    drawCard(cardPitchRect,  "SMARTPITCH & FORMANT", "Auto Unison/Harmony Split & Vocal Tract Lock", vox::Colors::pitchViolet());
    drawCard(cardOutputRect, "OUTPUT & AUDITION",    "Mix, Monitoring & Live Alignment Telemetry",   vox::Colors::guideGold());

    vox::AlignmentStats stats {};
    {
        const juce::ScopedLock sl(processor.getDataLock());
        const auto& slot = processor.getDubSlotLocked(processor.getActiveDubSlot());
        if (slot.result) stats = slot.result->stats;
    }

    auto statBox = cardOutputRect.reduced(10, 8).removeFromBottom(26).toFloat();
    g.setColour(vox::Colors::bgCanvas());
    g.fillRoundedRectangle(statBox, 5.0f);
    g.setColour(stats.invalidSyncPins > 0 ? vox::Colors::captureRed() : vox::Colors::borderSubtle());
    g.drawRoundedRectangle(statBox, 5.0f, 0.9f);
    g.setFont(juce::FontOptions(9.2f, juce::Font::bold));
    g.setColour(stats.invalidSyncPins > 0 ? vox::Colors::captureRed()
                : (stats.valid ? vox::Colors::dubCyan() : vox::Colors::textDim()));

    juce::String statText;
    if (!stats.valid)
    {
        statText = "CAPTURE IN DAW OR CLICK DEMO TO ALIGN";
    }
    else
    {
        statText = "PHR: " + juce::String(stats.matchedPhrases)
                 + " | AVG: " + juce::String(stats.avgAbsShiftMs, 1) + "ms"
                 + " | MAX: " + juce::String(stats.maxAbsShiftMs, 1) + "ms"
                 + " | PITCH: " + juce::String(stats.avgPitchShiftCt, 0) + "ct"
                 + " | PINS: " + juce::String(stats.activeSyncPins);
        if (stats.invalidSyncPins > 0)
            statText += " (" + juce::String(stats.invalidSyncPins) + " ERR)";
    }
    g.drawText(statText, statBox.reduced(4.0f, 0.0f), juce::Justification::centred);

    // Bottom Status Bar
    auto sb = statusBarRect.toFloat();
    g.setColour(isLight ? vox::Colors::bgPanel() : vox::Colors::bgPanel().darker(0.35f));
    g.fillRect(sb);
    g.setColour(vox::Colors::borderSubtle());
    g.drawHorizontalLine(static_cast<int>(sb.getY()), 0.0f, b.getWidth());

    g.setFont(juce::FontOptions(9.8f));
    g.setColour(processor.isCapturing() ? vox::Colors::captureRed() : vox::Colors::textMuted());
    g.drawText(processor.getStatusMessage(), sb.reduced(12.0f, 0.0f), juce::Justification::centredLeft);

    const juce::String meterInfo = "GUIDE SC: " + juce::String(processor.getGuideLivePeakDb(), 1) + " dB  |  DUB IN: "
                                 + juce::String(processor.getDubLivePeakDb(), 1) + " dB  |  OUT: "
                                 + juce::String(processor.getOutLivePeakDb(), 1) + " dB";
    g.setColour(vox::Colors::textDim());
    g.drawText(meterInfo, sb.reduced(12.0f, 0.0f), juce::Justification::centredRight);
}

void VoxLockAudioProcessorEditor::resized()
{
    auto area = getLocalBounds();

    // 1. Top Header Bar (54 px)
    auto hdr = area.removeFromTop(54).reduced(10, 11);
    hdr.removeFromLeft(168);

    btnUpdate.setBounds(hdr.removeFromLeft(80).reduced(2, 1));
    hdr.removeFromLeft(8);
    btnPlay.setBounds(hdr.removeFromLeft(62).reduced(2, 1));
    btnStop.setBounds(hdr.removeFromLeft(52).reduced(2, 1));
    hdr.removeFromLeft(6);
    btnUndo.setBounds(hdr.removeFromLeft(54).reduced(2, 1));
    btnRedo.setBounds(hdr.removeFromLeft(54).reduced(2, 1));

    themeBox.setBounds(hdr.removeFromRight(154).reduced(2, 1));
    presetBox.setBounds(hdr.removeFromRight(192).reduced(2, 1));
    hdr.removeFromRight(6);
    btnExportWav.setBounds(hdr.removeFromRight(66).reduced(2, 1));
    btnDemoVocal.setBounds(hdr.removeFromRight(58).reduced(2, 1));
    btnLoadDub.setBounds(hdr.removeFromRight(50).reduced(2, 1));
    btnLoadGuide.setBounds(hdr.removeFromRight(58).reduced(2, 1));

    // 2. DAW Capture & Live Signal LED Bar (36 px)
    dawBarRect = area.removeFromTop(36);
    {
        auto d = dawBarRect.reduced(10, 5);
        linkRoleBox.setBounds(d.removeFromLeft(204).reduced(2, 0));
        d.removeFromLeft(6);
        btnCapture.setBounds(d.removeFromLeft(142).reduced(2, 0));
        d.removeFromLeft(8);

        btnHowTo.setBounds(d.removeFromRight(116).reduced(2, 0));
        d.removeFromRight(6);
        dragToDawBtn.setBounds(d.removeFromRight(136).reduced(2, 0));
        d.removeFromRight(10);

        signalLedRect = d.removeFromLeft(juce::jmin(360, d.getWidth()));
    }

    // Bottom Status Bar (24 px)
    statusBarRect = area.removeFromBottom(24);

    // Main Content Area
    auto body = area.reduced(10, 7);

    // 3. Multi-Clip Selector, FOLLOW DAW, Zoom Buttons, Display Modes & Edit Tools Strip (28 px)
    auto strip = body.removeFromTop(28);
    btnClipPrev.setBounds(strip.removeFromLeft(24).reduced(1, 1));
    clipBox.setBounds(strip.removeFromLeft(190).reduced(2, 1));
    btnClipNext.setBounds(strip.removeFromLeft(24).reduced(1, 1));
    strip.removeFromLeft(4);
    btnFollowDaw.setBounds(strip.removeFromLeft(90).reduced(2, 1));
    btnGroupLink.setBounds(strip.removeFromLeft(84).reduced(2, 1));
    strip.removeFromLeft(8);

    // Visible Waveform Zoom Controls (- / FIT / + / V- / V+)
    btnZoomOut.setBounds(strip.removeFromLeft(28).reduced(1, 1));
    btnZoomFit.setBounds(strip.removeFromLeft(46).reduced(1, 1));
    btnZoomIn.setBounds(strip.removeFromLeft(28).reduced(1, 1));
    strip.removeFromLeft(6);
    btnVZoomOut.setBounds(strip.removeFromLeft(36).reduced(1, 1));
    btnVZoomIn.setBounds(strip.removeFromLeft(36).reduced(1, 1));

    // Right side: Edit tools & View Switcher
    btnClearProtect.setBounds(strip.removeFromRight(72).reduced(2, 1));
    btnClearPins.setBounds(strip.removeFromRight(64).reduced(2, 1));
    strip.removeFromRight(4);
    btnToolProtect.setBounds(strip.removeFromRight(74).reduced(2, 1));
    btnToolSyncPin.setBounds(strip.removeFromRight(54).reduced(2, 1));
    btnToolPlayhead.setBounds(strip.removeFromRight(54).reduced(2, 1));
    strip.removeFromRight(8);

    btnViewPitch.setBounds(strip.removeFromRight(52).reduced(2, 1));
    btnViewEnergy.setBounds(strip.removeFromRight(60).reduced(2, 1));
    btnViewWave.setBounds(strip.removeFromRight(74).reduced(2, 1));

    body.removeFromTop(6);

    // 4. Bottom Control Deck (202 px tall)
    auto deck = body.removeFromBottom(202);
    body.removeFromBottom(8);

    // 5. Centerpiece Multi-Lane Visualizer
    waveformView.setBounds(body);

    const int gap = 10;
    const int availW = deck.getWidth() - gap * 2;
    const int wTiming = static_cast<int>(availW * 0.35f);
    const int wPitch  = static_cast<int>(availW * 0.35f);

    cardTimingRect = deck.removeFromLeft(wTiming);
    deck.removeFromLeft(gap);
    cardPitchRect  = deck.removeFromLeft(wPitch);
    deck.removeFromLeft(gap);
    cardOutputRect = deck;

    {
        auto c = cardTimingRect.reduced(10, 8).withTrimmedTop(30);
        auto topRow = c.removeFromTop(25);
        btnSmartAlign.setBounds(topRow.removeFromLeft(102).reduced(1, 1));
        topRow.removeFromLeft(6);
        alignRuleBox.setBounds(topRow.reduced(1, 1));

        c.removeFromTop(6);
        const int kw = c.getWidth() / 4;
        kMaxTimingDiff.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kTightness.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kMaxShift.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kWarpSmooth.setBounds(c.reduced(2, 4));
    }

    {
        auto c = cardPitchRect.reduced(10, 8).withTrimmedTop(30);
        auto topRow = c.removeFromTop(25);
        btnFormantPreserve.setBounds(topRow.removeFromRight(106).reduced(1, 1));
        topRow.removeFromRight(6);
        pitchModeBox.setBounds(topRow.reduced(1, 1));

        c.removeFromTop(6);
        const int kw = c.getWidth() / 4;
        kMaxPitchDiff.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kPitchTight.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kTranspose.setBounds(c.removeFromLeft(kw).reduced(2, 4));
        kFormantShift.setBounds(c.reduced(2, 4));
    }

    {
        auto c = cardOutputRect.reduced(10, 8).withTrimmedTop(30).withTrimmedBottom(30);
        auto topRow = c.removeFromTop(25);
        auditionModeBox.setBounds(topRow.reduced(1, 1));

        c.removeFromTop(6);
        const int kw = c.getWidth() / 3;
        kAlignMix.setBounds(c.removeFromLeft(kw).reduced(2, 2));
        kOutGain.setBounds(c.removeFromLeft(kw).reduced(2, 2));
        kGuideMon.setBounds(c.reduced(2, 2));
    }

    howToOverlay.setBounds(getLocalBounds());
}

void VoxLockAudioProcessorEditor::timerCallback()
{
    const bool isLight = vox::currentTheme().isLight;
    const bool cap = processor.isCapturing();
    const bool waitPlay = processor.isWaitingForHostPlay();

    if (cap)
    {
        btnCapture.setButtonText(waitPlay
            ? "ARMED: HIT PLAY"
            : ("REC " + juce::String(processor.getCapturedSeconds(), 1) + "s [STOP]"));
        btnCapture.setColour(juce::TextButton::buttonColourId,
                             waitPlay ? vox::Colors::guideGold().withAlpha(0.75f) : vox::Colors::captureRed().withAlpha(0.85f));
        btnCapture.setColour(juce::TextButton::textColourOffId, juce::Colours::white);
    }
    else
    {
        const auto role = processor.getLinkRole();
        btnCapture.setButtonText(role == vox::LinkRole::GuideSend ? "CAPTURE GUIDE"
                               : (role == vox::LinkRole::DubReceive ? "CAPTURE LINK" : "CAPTURE (2-TRK)"));
        btnCapture.setColour(juce::TextButton::buttonColourId,  vox::Colors::captureRed().withAlpha(isLight ? 0.14f : 0.20f));
        btnCapture.setColour(juce::TextButton::textColourOffId, isLight ? vox::Colors::captureRed().darker(0.15f) : vox::Colors::captureRed().brighter(0.25f));
    }

    const int roleId = static_cast<int>(processor.getLinkRole()) + 1;
    if (linkRoleBox.getSelectedId() != roleId)
        linkRoleBox.setSelectedId(roleId, juce::dontSendNotification);

    const bool playing = processor.isAuditionPlaying();
    btnPlay.setButtonText(playing ? "PAUSE" : "PLAY");
    btnPlay.setColour(juce::TextButton::buttonColourId,
                      playing ? vox::Colors::protectGreen().withAlpha(isLight ? 0.22f : 0.30f) : vox::Colors::bgPanelLight());
    btnPlay.setColour(juce::TextButton::textColourOffId,
                      playing ? (isLight ? vox::Colors::protectGreen().darker(0.20f) : vox::Colors::protectGreen().brighter(0.2f)) : vox::Colors::textPrimary());

    btnUndo.setEnabled(processor.canUndo());
    btnRedo.setEnabled(processor.canRedo());

    // Live Zoom readout on the FIT button (e.g. "1.0x" or "4.2x")
    const double hz = waveformView.getHorizontalZoomFactor();
    const juce::String zTxt = (hz < 1.05) ? "FIT" : (juce::String(hz, 1) + "x");
    if (btnZoomFit.getButtonText() != zTxt)
        btnZoomFit.setButtonText(zTxt);

    refreshClipSelector(false);

    const auto upStatus = updateChecker.getStatus();
    if (upStatus != lastUpdateStatus)
    {
        lastUpdateStatus = upStatus;
        refreshUpdatePill();
    }

    waveformView.refreshIfNeeded();
    repaint(dawBarRect);
    repaint(statusBarRect);
    repaint(cardOutputRect);
}
