#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

namespace
{
float linToDb(float x) noexcept
{
    return (x > 1.0e-5f) ? juce::jmax(-96.0f, 20.0f * std::log10(x)) : -96.0f;
}

float dbToLin(float db) noexcept
{
    return (db <= -90.0f) ? 0.0f : std::pow(10.0f, db * 0.05f);
}
} // namespace

VoxLockAudioProcessor::VoxLockAudioProcessor()
    : AudioProcessor(BusesProperties()
                     .withInput("Dub Input", juce::AudioChannelSet::stereo(), true)
                     .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                     .withInput("Sidechain", juce::AudioChannelSet::stereo(), true)),
      juce::Thread("VoxLockAlignWorker"),
      apvts(*this, nullptr, "VoxLockState", vox::createParameterLayout())
{
    formatManager.registerBasicFormats();

    pSmartAlign    = apvts.getRawParameterValue(vox::ParamID::smartAlign);
    pAlignRule     = apvts.getRawParameterValue(vox::ParamID::alignmentRule);
    pMaxTimDiffMs  = apvts.getRawParameterValue(vox::ParamID::maxTimingDiffMs);
    pTimingTight   = apvts.getRawParameterValue(vox::ParamID::timingTightness);
    pMaxShiftMs    = apvts.getRawParameterValue(vox::ParamID::maxShiftMs);
    pWarpSmoothMs  = apvts.getRawParameterValue(vox::ParamID::warpSmoothMs);
    pPitchMode     = apvts.getRawParameterValue(vox::ParamID::pitchMode);
    pMaxPitchDiffC = apvts.getRawParameterValue(vox::ParamID::maxPitchDiffCents);
    pPitchTight    = apvts.getRawParameterValue(vox::ParamID::pitchTightness);
    pMaxPitchSt    = apvts.getRawParameterValue(vox::ParamID::maxPitchShiftSt);
    pTransposeSt   = apvts.getRawParameterValue(vox::ParamID::transposeSt);
    pFormantPres   = apvts.getRawParameterValue(vox::ParamID::formantPreserve);
    pFormantShift  = apvts.getRawParameterValue(vox::ParamID::formantShiftSt);
    pGroupLink     = apvts.getRawParameterValue(vox::ParamID::groupLink);
    pAlignMix      = apvts.getRawParameterValue(vox::ParamID::alignMix);
    pOutGainDb     = apvts.getRawParameterValue(vox::ParamID::outputGainDb);
    pGuideMonDb    = apvts.getRawParameterValue(vox::ParamID::guideMonitorDb);
    pAuditionMode  = apvts.getRawParameterValue(vox::ParamID::auditionMode);

    for (const char* pid : {
            vox::ParamID::smartAlign, vox::ParamID::alignmentRule, vox::ParamID::maxTimingDiffMs,
            vox::ParamID::timingTightness, vox::ParamID::maxShiftMs, vox::ParamID::warpSmoothMs,
            vox::ParamID::pitchMode, vox::ParamID::maxPitchDiffCents, vox::ParamID::pitchTightness,
            vox::ParamID::maxPitchShiftSt, vox::ParamID::transposeSt,
            vox::ParamID::formantPreserve, vox::ParamID::formantShiftSt })
    {
        apvts.addParameterListener(pid, this);
    }

    for (int i = 0; i < numDubSlots; ++i)
        dubSlots[static_cast<size_t>(i)].label = "CLIP " + juce::String(i + 1);

    lastHandledArmSeq = vox::VoxLockLinkHub::instance().getArmSequence();

    startThread(juce::Thread::Priority::normal);
}

VoxLockAudioProcessor::~VoxLockAudioProcessor()
{
    signalThreadShouldExit();
    workerWakeEvent.signal();
    stopThread(4000);

    for (const char* pid : {
            vox::ParamID::smartAlign, vox::ParamID::alignmentRule, vox::ParamID::maxTimingDiffMs,
            vox::ParamID::timingTightness, vox::ParamID::maxShiftMs, vox::ParamID::warpSmoothMs,
            vox::ParamID::pitchMode, vox::ParamID::maxPitchDiffCents, vox::ParamID::pitchTightness,
            vox::ParamID::maxPitchShiftSt, vox::ParamID::transposeSt,
            vox::ParamID::formantPreserve, vox::ParamID::formantShiftSt })
    {
        apvts.removeParameterListener(pid, this);
    }
}

const juce::String VoxLockAudioProcessor::getName() const { return JucePlugin_Name; }
bool VoxLockAudioProcessor::acceptsMidi() const  { return false; }
bool VoxLockAudioProcessor::producesMidi() const { return false; }
bool VoxLockAudioProcessor::isMidiEffect() const { return false; }
double VoxLockAudioProcessor::getTailLengthSeconds() const { return 0.0; }

int VoxLockAudioProcessor::getNumPrograms() { return static_cast<int>(vox::getFactoryPresets().size()); }
int VoxLockAudioProcessor::getCurrentProgram() { return currentPresetIndex.load(std::memory_order_relaxed); }
void VoxLockAudioProcessor::setCurrentProgram(int index) { applyFactoryPreset(index); }

const juce::String VoxLockAudioProcessor::getProgramName(int index)
{
    const auto& presets = vox::getFactoryPresets();
    if (index >= 0 && index < static_cast<int>(presets.size()))
        return presets[static_cast<size_t>(index)].name;
    return "Default";
}

void VoxLockAudioProcessor::changeProgramName(int, const juce::String&) {}

VoxLockAudioProcessor::EditSnapshot VoxLockAudioProcessor::captureEditSnapshot()
{
    EditSnapshot snap;
    snap.paramTree = apvts.copyState();
    const juce::ScopedLock sl(dataLock);
    for (size_t i = 0; i < numDubSlots; ++i)
    {
        snap.pins[i]    = dubSlots[i].syncPoints;
        snap.regions[i] = dubSlots[i].protectedRegions;
    }
    return snap;
}

void VoxLockAudioProcessor::restoreEditSnapshot(const EditSnapshot& snap)
{
    restoringUndo = true;
    apvts.replaceState(snap.paramTree.createCopy());
    {
        const juce::ScopedLock sl(dataLock);
        for (size_t i = 0; i < numDubSlots; ++i)
        {
            dubSlots[i].syncPoints       = snap.pins[i];
            dubSlots[i].protectedRegions = snap.regions[i];
        }
    }
    restoringUndo = false;
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    if (pGroupLink->load() > 0.5f) requestRealignAllLoaded();
    else                           requestRealign(getActiveDubSlot());
}

void VoxLockAudioProcessor::pushUndoSnapshot()
{
    if (restoringUndo) return;
    const juce::ScopedLock ul(undoLock);
    undoStack.push_back(captureEditSnapshot());
    if (undoStack.size() > 30)
        undoStack.erase(undoStack.begin());
    redoStack.clear();
}

bool VoxLockAudioProcessor::canUndo() const noexcept
{
    const juce::ScopedLock ul(undoLock);
    return !undoStack.empty();
}

bool VoxLockAudioProcessor::canRedo() const noexcept
{
    const juce::ScopedLock ul(undoLock);
    return !redoStack.empty();
}

void VoxLockAudioProcessor::performUndo()
{
    EditSnapshot target;
    {
        const juce::ScopedLock ul(undoLock);
        if (undoStack.empty()) return;
        redoStack.push_back(captureEditSnapshot());
        target = std::move(undoStack.back());
        undoStack.pop_back();
    }
    restoreEditSnapshot(target);
}

void VoxLockAudioProcessor::performRedo()
{
    EditSnapshot target;
    {
        const juce::ScopedLock ul(undoLock);
        if (redoStack.empty()) return;
        undoStack.push_back(captureEditSnapshot());
        target = std::move(redoStack.back());
        redoStack.pop_back();
    }
    restoreEditSnapshot(target);
}

void VoxLockAudioProcessor::applyFactoryPreset(int idx)
{
    const auto& presets = vox::getFactoryPresets();
    if (idx < 0 || idx >= static_cast<int>(presets.size()))
        return;

    pushUndoSnapshot();
    for (const auto& [pid, val] : presets[static_cast<size_t>(idx)].values)
    {
        if (auto* p = apvts.getParameter(pid))
            p->setValueNotifyingHost(p->convertTo0to1(val));
    }
    currentPresetIndex.store(idx, std::memory_order_relaxed);
    if (pGroupLink->load() > 0.5f) requestRealignAllLoaded();
    else                           requestRealign(getActiveDubSlot());
}

void VoxLockAudioProcessor::prepareToPlay(double sampleRate, int /*samplesPerBlock*/)
{
    sessionSampleRate.store(juce::jmax(8000.0, sampleRate), std::memory_order_relaxed);
    const int capSamples = static_cast<int>(std::round(sampleRate * maxCaptureSeconds));
    if (captureGuideBuf.getNumSamples() != capSamples)
    {
        captureGuideBuf.setSize(2, capSamples, false, true, true);
        captureDubBuf.setSize(2, capSamples, false, true, true);
        captureMaxSamples.store(capSamples, std::memory_order_relaxed);
    }
}

void VoxLockAudioProcessor::releaseResources() {}

bool VoxLockAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainOut = layouts.getMainOutputChannelSet();
    const auto& mainIn  = layouts.getMainInputChannelSet();
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;
    if (mainIn != mainOut)
        return false;
    if (layouts.inputBuses.size() > 1)
    {
        const auto& sc = layouts.inputBuses[1];
        if (!sc.isDisabled() && sc != juce::AudioChannelSet::mono() && sc != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void VoxLockAudioProcessor::setActiveDubSlot(int slotIndex)
{
    activeDubSlot.store(juce::jlimit(0, numDubSlots - 1, slotIndex), std::memory_order_relaxed);
    visualRevision.fetch_add(1, std::memory_order_relaxed);
}

void VoxLockAudioProcessor::setLinkRole(vox::LinkRole role)
{
    const int r = static_cast<int>(role);
    linkRole.store(r, std::memory_order_release);

    if (role == vox::LinkRole::GuideSend)
        setStatusMessage("LINK: GUIDE SEND mode - Put on Lead Vocal track, press CAPTURE, then Play/Stop DAW!");
    else if (role == vox::LinkRole::DubReceive)
    {
        setStatusMessage("LINK: DUB ALIGN mode - Auto-receives Guide from your Lead Vocal VoxLock instance!");
        workerWakeEvent.signal();
    }
    else
        setStatusMessage("SIDECHAIN mode - Route Guide track to Sidechain input, click CAPTURE, then Play/Stop DAW!");

    visualRevision.fetch_add(1, std::memory_order_relaxed);
}

void VoxLockAudioProcessor::armCaptureFromLinkHub()
{
    if (capturing.load(std::memory_order_relaxed))
        return;
    toggleCapture(false);
}

void VoxLockAudioProcessor::toggleCapture(bool allowBroadcastArm)
{
    if (capturing.load(std::memory_order_relaxed)) { stopCaptureAndAlign(); return; }

    stopAuditionPlay();
    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    const int capSamples = static_cast<int>(std::round(sr * maxCaptureSeconds));
    if (captureGuideBuf.getNumSamples() < capSamples)
    {
        captureGuideBuf.setSize(2, capSamples, false, true, true);
        captureDubBuf.setSize(2, capSamples, false, true, true);
        captureMaxSamples.store(capSamples, std::memory_order_relaxed);
    }

    const auto role = getLinkRole();
    captureRoleSnapshot.store(static_cast<int>(role), std::memory_order_release);
    captureWritePos.store(0, std::memory_order_relaxed);
    captureHostPosSet.store(false, std::memory_order_relaxed);
    captureHadSidechain.store(false, std::memory_order_relaxed);
    captureSawHostPlay.store(false, std::memory_order_relaxed);
    capturing.store(true, std::memory_order_release);

    // If user armed a Linked instance (GuideSend or DubReceive), arm all peer Link instances automatically!
    if (allowBroadcastArm && role != vox::LinkRole::Sidechain)
    {
        vox::VoxLockLinkHub::instance().broadcastArmCapture();
        lastHandledArmSeq = vox::VoxLockLinkHub::instance().getArmSequence();
    }

    if (role == vox::LinkRole::GuideSend)
        setStatusMessage("ARMED (GUIDE SEND) - Press PLAY in DAW; stops & broadcasts Guide automatically when DAW stops!");
    else if (role == vox::LinkRole::DubReceive)
        setStatusMessage("ARMED (LINK DUB) - Press PLAY in DAW; auto-stops & aligns to Linked Guide when DAW stops!");
    else
        setStatusMessage("ARMED (SIDECHAIN) - Press PLAY in DAW (Dub + Guide SC); auto-stops & aligns when DAW stops!");
}

void VoxLockAudioProcessor::stopCaptureAndAlign()
{
    if (!capturing.load(std::memory_order_relaxed)) return;
    capturing.store(false, std::memory_order_release);
    capturePendingFinalize.store(true, std::memory_order_release);
    workerWakeEvent.signal();
}

double VoxLockAudioProcessor::getCapturedSeconds() const noexcept
{
    const double sr = juce::jmax(8000.0, sessionSampleRate.load(std::memory_order_relaxed));
    return static_cast<double>(captureWritePos.load(std::memory_order_relaxed)) / sr;
}

bool VoxLockAudioProcessor::loadAudioFileResampled(const juce::File& file, juce::AudioBuffer<float>& dest)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formatManager.createReaderFor(file));
    if (reader == nullptr || reader->lengthInSamples <= 0) return false;

    const int maxFileSamples = static_cast<int>(juce::jmin<int64_t>(reader->lengthInSamples, static_cast<int64_t>(reader->sampleRate * 120.0)));
    const int srcCh = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
    juce::AudioBuffer<float> raw(srcCh, maxFileSamples);
    reader->read(&raw, 0, maxFileSamples, 0, true, srcCh > 1);

    const double targetSr = sessionSampleRate.load(std::memory_order_relaxed);
    if (std::abs(reader->sampleRate - targetSr) < 1.0)
    {
        dest.setSize(2, maxFileSamples);
        dest.copyFrom(0, 0, raw, 0, 0, maxFileSamples);
        dest.copyFrom(1, 0, raw, srcCh > 1 ? 1 : 0, 0, maxFileSamples);
        return true;
    }

    const double ratio = reader->sampleRate / targetSr;
    const int outSamples = juce::jmax(1, static_cast<int>(std::floor(static_cast<double>(maxFileSamples) / ratio)));
    dest.setSize(2, outSamples);
    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.reset();
        interp.process(ratio, raw.getReadPointer(ch < srcCh ? ch : 0), dest.getWritePointer(ch), outSamples);
    }
    return true;
}

bool VoxLockAudioProcessor::loadGuideFromFile(const juce::File& file)
{
    juce::AudioBuffer<float> loaded;
    if (!loadAudioFileResampled(file, loaded)) { setStatusMessage("Could not read Guide: " + file.getFileName()); return false; }

    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    auto analysis = vox::FeatureAnalyzer::analyze(loaded, sr);
    {
        const juce::ScopedLock sl(dataLock);
        guideBuffer = loaded;
        guideAnalysis = std::move(analysis);
    }
    {
        const juce::SpinLock::ScopedLockType pl(playbackLock);
        playbackGuide = std::make_shared<const juce::AudioBuffer<float>>(loaded);
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    setStatusMessage("Loaded Guide: " + file.getFileName() + " (" + juce::String(loaded.getNumSamples() / sr, 2) + " s)");
    requestRealignAllLoaded();
    return true;
}

bool VoxLockAudioProcessor::loadDubFromFile(const juce::File& file, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    juce::AudioBuffer<float> loaded;
    if (!loadAudioFileResampled(file, loaded)) { setStatusMessage("Could not read Dub: " + file.getFileName()); return false; }

    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    auto analysis = vox::FeatureAnalyzer::analyze(loaded, sr);
    {
        const juce::ScopedLock sl(dataLock);
        auto& s = dubSlots[static_cast<size_t>(slot)];
        s.rawDub = loaded;
        s.dubAnalysis = std::move(analysis);
        s.captureStartHostSample = 0;
        s.captureLengthSamples = loaded.getNumSamples();
        s.hasCapturedRegion = false;
        s.label = "CLIP " + juce::String(slot + 1) + " (" + file.getFileNameWithoutExtension().substring(0, 12) + ")";
    }
    {
        const juce::SpinLock::ScopedLockType pl(playbackLock);
        playbackRawDub[static_cast<size_t>(slot)] = std::make_shared<const juce::AudioBuffer<float>>(loaded);
        playbackSpans[static_cast<size_t>(slot)] = { 0, loaded.getNumSamples(), false };
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    setStatusMessage("Loaded " + dubSlots[static_cast<size_t>(slot)].label + ": " + file.getFileName());
    requestRealign(slot);
    return true;
}

bool VoxLockAudioProcessor::exportAlignedWav(const juce::File& destFile, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    std::shared_ptr<const vox::AlignmentResult> res;
    {
        const juce::ScopedLock sl(dataLock);
        res = dubSlots[static_cast<size_t>(slot)].result;
    }
    if (!res || res->alignedAudio.getNumSamples() <= 0) { setStatusMessage("Nothing aligned yet to export!"); return false; }

    destFile.deleteFile();
    std::unique_ptr<juce::OutputStream> stream(destFile.createOutputStream());
    if (stream == nullptr) return false;

    juce::WavAudioFormat wav;
    auto opts = juce::AudioFormatWriterOptions()
        .withSampleRate(res->sampleRate)
        .withNumChannels(res->alignedAudio.getNumChannels())
        .withBitsPerSample(24);
    auto writer = wav.createWriterFor(stream, opts);
    if (writer == nullptr) return false;

    writer->writeFromAudioSampleBuffer(res->alignedAudio, 0, res->alignedAudio.getNumSamples());
    setStatusMessage("Exported 24-bit WAV -> " + destFile.getFileName());
    return true;
}

juce::File VoxLockAudioProcessor::exportAlignedTempWavForDrag(int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("VoxLockDragExport");
    if (!dir.exists())
        dir.createDirectory();
    auto dest = dir.getChildFile("VoxLock_Aligned_Dub" + juce::String(slot + 1) + ".wav");
    if (exportAlignedWav(dest, slot))
        return dest;
    return {};
}

void VoxLockAudioProcessor::loadDemoVocalTakes()
{
    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    const int totalSamples = static_cast<int>(std::round(3.4 * sr));

    auto synthPhrase = [&](int mode) -> juce::AudioBuffer<float>
    {
        // mode 0 = Guide, mode 1 = Unison mistimed Dub, mode 2 = Harmony 3rd mistimed Dub!
        juce::AudioBuffer<float> buf(2, totalSamples);
        buf.clear();

        struct Syl { double start; double dur; double baseHz; double endHz; double f1; double f2; };
        const std::vector<Syl> guideSyls = {
            { 0.18, 0.36, 220.0, 235.0, 700.0, 1250.0 },
            { 0.66, 0.32, 261.6, 261.6, 480.0, 2000.0 },
            { 1.12, 0.44, 293.7, 329.6, 350.0, 2250.0 },
            { 1.72, 0.38, 329.6, 293.7, 560.0, 1050.0 },
            { 2.26, 0.56, 246.9, 220.0, 680.0, 1200.0 }
        };
        const std::vector<Syl> dubSyls = {
            { 0.27, 0.34, 214.0, 228.0, 720.0, 1280.0 },
            { 0.59, 0.36, 268.0, 266.0, 490.0, 1980.0 },
            { 1.22, 0.40, 286.0, 320.0, 360.0, 2200.0 },
            { 1.65, 0.42, 336.0, 299.0, 570.0, 1080.0 },
            { 2.35, 0.52, 241.0, 215.0, 695.0, 1210.0 }
        };

        const auto& syls = (mode == 0) ? guideSyls : dubSyls;
        const double pitchMul = (mode == 2) ? std::pow(2.0, 3.85 / 12.0) : 1.0; // slightly flat Major 3rd harmony for Dub 2!
        double phase = 0.0;
        juce::Random rng(mode == 0 ? 7 : (mode == 1 ? 42 : 99));

        for (const auto& s : syls)
        {
            const int i0 = juce::jlimit(0, totalSamples - 1, static_cast<int>(std::round(s.start * sr)));
            const int len = juce::jmax(64, static_cast<int>(std::round(s.dur * sr)));
            const int i1 = juce::jmin(totalSamples, i0 + len);
            for (int i = i0; i < i1; ++i)
            {
                const double u = static_cast<double>(i - i0) / static_cast<double>(len);
                const double env = std::sin(juce::jmin(1.0, u / 0.08) * juce::MathConstants<double>::halfPi)
                                 * std::sin(juce::jmin(1.0, (1.0 - u) / 0.14) * juce::MathConstants<double>::halfPi);
                const double vib = 1.0 + 0.007 * std::sin(2.0 * juce::MathConstants<double>::pi * 5.4 * (i / sr));
                const double f0  = (s.baseHz + (s.endHz - s.baseHz) * u) * pitchMul * vib;
                phase += 2.0 * juce::MathConstants<double>::pi * f0 / sr;

                double sample = 0.0;
                for (int h = 1; h <= 16; ++h)
                {
                    const double hf = f0 * h;
                    if (hf > sr * 0.42) break;
                    const double g1 = std::exp(-0.5 * std::pow((hf - s.f1) / 140.0, 2.0));
                    const double g2 = 0.7 * std::exp(-0.5 * std::pow((hf - s.f2) / 220.0, 2.0));
                    sample += (0.35 / std::pow(static_cast<double>(h), 0.85) + g1 + g2) * std::sin(phase * h);
                }
                const double breath = (u < 0.06) ? ((rng.nextFloat() * 2.0f - 1.0f) * 0.22 * (1.0 - u / 0.06)) : 0.0;
                const float out = static_cast<float>((sample * 0.24 + breath) * env);
                buf.addSample(0, i, out);
                buf.addSample(1, i, out);
            }
        }
        return buf;
    };

    auto guide  = synthPhrase(0);
    auto dub1   = synthPhrase(1);
    auto dub2   = synthPhrase(2);

    auto gAn  = vox::FeatureAnalyzer::analyze(guide, sr);
    auto d1An = vox::FeatureAnalyzer::analyze(dub1, sr);
    auto d2An = vox::FeatureAnalyzer::analyze(dub2, sr);

    {
        const juce::ScopedLock sl(dataLock);
        guideBuffer = guide;
        guideAnalysis = gAn;
        dubSlots[0].guideAudio = guide; dubSlots[0].guideAnalysis = gAn;
        dubSlots[0].rawDub = dub1; dubSlots[0].dubAnalysis = std::move(d1An);
        dubSlots[0].syncPoints.clear(); dubSlots[0].protectedRegions.clear();
        dubSlots[0].hasCapturedRegion = false; dubSlots[0].captureLengthSamples = dub1.getNumSamples();
        dubSlots[0].label = "CLIP 1 (Demo Unison)";

        dubSlots[1].guideAudio = guide; dubSlots[1].guideAnalysis = gAn;
        dubSlots[1].rawDub = dub2; dubSlots[1].dubAnalysis = std::move(d2An);
        dubSlots[1].syncPoints.clear(); dubSlots[1].protectedRegions.clear();
        dubSlots[1].hasCapturedRegion = false; dubSlots[1].captureLengthSamples = dub2.getNumSamples();
        dubSlots[1].label = "CLIP 2 (Demo Harmony)";
    }
    {
        const juce::SpinLock::ScopedLockType pl(playbackLock);
        auto gPtr = std::make_shared<const juce::AudioBuffer<float>>(guide);
        playbackGuide = gPtr;
        playbackSlotGuide[0] = gPtr;
        playbackSlotGuide[1] = gPtr;
        playbackRawDub[0] = std::make_shared<const juce::AudioBuffer<float>>(dub1);
        playbackRawDub[1] = std::make_shared<const juce::AudioBuffer<float>>(dub2);
        playbackSpans[0] = { 0, dub1.getNumSamples(), false };
        playbackSpans[1] = { 0, dub2.getNumSamples(), false };
    }

    visualRevision.fetch_add(1, std::memory_order_relaxed);
    setStatusMessage("Loaded Demo Stack (Dub 1: Unison Double, Dub 2: Harmony 3rd) - Aligning...");
    requestRealignAllLoaded();
}

void VoxLockAudioProcessor::requestRealign(int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    pendingAlignMask.fetch_or(1 << slot, std::memory_order_release);
    lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release);
    workerWakeEvent.signal();
}

void VoxLockAudioProcessor::requestRealignAllLoaded()
{
    int mask = 0;
    {
        const juce::ScopedLock sl(dataLock);
        for (int i = 0; i < numDubSlots; ++i)
            if (dubSlots[static_cast<size_t>(i)].rawDub.getNumSamples() > 0)
                mask |= (1 << i);
    }
    if (mask != 0)
    {
        pendingAlignMask.fetch_or(mask, std::memory_order_release);
        lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release);
        workerWakeEvent.signal();
    }
}

void VoxLockAudioProcessor::addSyncPoint(double guideSec, double dubSec, int slotIndex)
{
    pushUndoSnapshot();
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].syncPoints.push_back({ guideSec, dubSec, true });
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    requestRealign(slot);
}

void VoxLockAudioProcessor::removeNearestSyncPoint(double guideSec, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    bool removed = false;
    {
        const juce::ScopedLock sl(dataLock);
        auto& pins = dubSlots[static_cast<size_t>(slot)].syncPoints;
        if (!pins.empty())
        {
            auto best = pins.begin();
            double bestDist = std::abs(best->guideTimeSec - guideSec);
            for (auto it = pins.begin(); it != pins.end(); ++it)
            {
                const double d = std::abs(it->guideTimeSec - guideSec);
                if (d < bestDist) { bestDist = d; best = it; }
            }
            if (bestDist < 0.25)
            {
                pushUndoSnapshot();
                pins.erase(best);
                removed = true;
            }
        }
    }
    if (removed)
    {
        visualRevision.fetch_add(1, std::memory_order_relaxed);
        requestRealign(slot);
    }
}

void VoxLockAudioProcessor::clearSyncPoints(int slotIndex)
{
    pushUndoSnapshot();
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].syncPoints.clear();
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    requestRealign(slot);
}

void VoxLockAudioProcessor::addProtectedRegion(double startSec, double endSec, vox::ProtectMode mode, int slotIndex)
{
    const double s0 = juce::jmin(startSec, endSec);
    const double s1 = juce::jmax(startSec, endSec);
    if (s1 - s0 < 0.03) return;
    pushUndoSnapshot();
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].protectedRegions.push_back({ s0, s1, mode });
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    requestRealign(slot);
}

void VoxLockAudioProcessor::setProtectedRegionMode(int regionIndex, vox::ProtectMode mode, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    bool changed = false;
    {
        const juce::ScopedLock sl(dataLock);
        auto& regs = dubSlots[static_cast<size_t>(slot)].protectedRegions;
        if (regionIndex >= 0 && regionIndex < static_cast<int>(regs.size()))
        {
            pushUndoSnapshot();
            regs[static_cast<size_t>(regionIndex)].mode = mode;
            changed = true;
        }
    }
    if (changed) { visualRevision.fetch_add(1, std::memory_order_relaxed); requestRealign(slot); }
}

void VoxLockAudioProcessor::removeProtectedRegion(int regionIndex, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    bool changed = false;
    {
        const juce::ScopedLock sl(dataLock);
        auto& regs = dubSlots[static_cast<size_t>(slot)].protectedRegions;
        if (regionIndex >= 0 && regionIndex < static_cast<int>(regs.size()))
        {
            pushUndoSnapshot();
            regs.erase(regs.begin() + regionIndex);
            changed = true;
        }
    }
    if (changed) { visualRevision.fetch_add(1, std::memory_order_relaxed); requestRealign(slot); }
}

void VoxLockAudioProcessor::clearProtectedRegions(int slotIndex)
{
    pushUndoSnapshot();
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].protectedRegions.clear();
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    requestRealign(slot);
}

void VoxLockAudioProcessor::toggleAuditionPlay()
{
    const bool next = !auditionPlaying.load(std::memory_order_relaxed);
    if (next) capturing.store(false, std::memory_order_relaxed);
    auditionPlaying.store(next, std::memory_order_release);
}

void VoxLockAudioProcessor::stopAuditionPlay()
{
    auditionPlaying.store(false, std::memory_order_release);
    auditionSamplePos.store(0, std::memory_order_relaxed);
}

void VoxLockAudioProcessor::setAuditionPositionSec(double sec)
{
    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    auditionSamplePos.store(juce::jmax(0, static_cast<int>(std::round(sec * sr))), std::memory_order_relaxed);
}

double VoxLockAudioProcessor::getAuditionPositionSec() const noexcept
{
    const double sr = juce::jmax(8000.0, sessionSampleRate.load(std::memory_order_relaxed));
    return static_cast<double>(auditionSamplePos.load(std::memory_order_relaxed)) / sr;
}

double VoxLockAudioProcessor::getActivePlayheadSec() const noexcept
{
    if (capturing.load(std::memory_order_relaxed))
        return getCapturedSeconds();
    if (auditionPlaying.load(std::memory_order_relaxed))
        return getAuditionPositionSec();
    if (hostPlayheadSynced.load(std::memory_order_relaxed))
        return hostPlayheadRelSec.load(std::memory_order_relaxed);
    return getAuditionPositionSec();
}

void VoxLockAudioProcessor::parameterChanged(const juce::String&, float)
{
    if (restoringUndo) return;
    lastParamTouchMs.store(juce::Time::currentTimeMillis(), std::memory_order_release);
    if (pGroupLink->load(std::memory_order_relaxed) > 0.5f)
    {
        int mask = 0;
        const juce::ScopedLock sl(dataLock);
        for (int i = 0; i < numDubSlots; ++i)
            if (dubSlots[static_cast<size_t>(i)].rawDub.getNumSamples() > 0)
                mask |= (1 << i);
        pendingAlignMask.fetch_or(mask, std::memory_order_release);
    }
    else
    {
        pendingAlignMask.fetch_or(1 << getActiveDubSlot(), std::memory_order_release);
    }
    workerWakeEvent.signal();
}

vox::AlignmentSettings VoxLockAudioProcessor::readCurrentSettings(int slotIndex) const
{
    vox::AlignmentSettings s;
    s.smartAlign         = pSmartAlign->load(std::memory_order_relaxed) > 0.5f;
    s.alignmentRule      = static_cast<int>(std::round(pAlignRule->load(std::memory_order_relaxed)));
    s.maxTimingDiffMs    = pMaxTimDiffMs->load(std::memory_order_relaxed);
    s.timingTightnessPct = pTimingTight->load(std::memory_order_relaxed);
    s.maxShiftMs         = pMaxShiftMs->load(std::memory_order_relaxed);
    s.warpSmoothMs       = pWarpSmoothMs->load(std::memory_order_relaxed);
    s.pitchMode          = static_cast<int>(std::round(pPitchMode->load(std::memory_order_relaxed)));
    s.maxPitchDiffCents  = pMaxPitchDiffC->load(std::memory_order_relaxed);
    s.pitchTightnessPct  = pPitchTight->load(std::memory_order_relaxed);
    s.maxPitchShiftSt    = pMaxPitchSt->load(std::memory_order_relaxed);
    s.transposeSt        = pTransposeSt->load(std::memory_order_relaxed);
    s.formantPreserve    = pFormantPres->load(std::memory_order_relaxed) > 0.5f;
    s.formantShiftSt     = pFormantShift->load(std::memory_order_relaxed);

    const juce::ScopedLock sl(dataLock);
    const auto& slot = dubSlots[static_cast<size_t>(juce::jlimit(0, numDubSlots - 1, slotIndex))];
    s.syncPoints       = slot.syncPoints;
    s.protectedRegions = slot.protectedRegions;
    return s;
}

void VoxLockAudioProcessor::setStatusMessage(const juce::String& msg) { const juce::ScopedLock sl(statusLock); statusMessage = msg; }
juce::String VoxLockAudioProcessor::getStatusMessage() const { const juce::ScopedLock sl(statusLock); return statusMessage; }

juce::String VoxLockAudioProcessor::formatTimestampMmSs(double sec)
{
    sec = juce::jmax(0.0, sec);
    const int mins = static_cast<int>(sec) / 60;
    const double rem = sec - mins * 60.0;
    return juce::String(mins) + ":" + (rem < 10.0 ? "0" : "") + juce::String(rem, 1);
}

juce::String VoxLockAudioProcessor::getClipDisplayName(int slotIndex) const
{
    const int s = juce::jlimit(0, numDubSlots - 1, slotIndex);
    const juce::ScopedLock sl(dataLock);
    const auto& ds = dubSlots[static_cast<size_t>(s)];
    const bool hasAudio = (ds.rawDub.getNumSamples() > 0 || ds.guideAudio.getNumSamples() > 0);
    if (!hasAudio)
        return "CLIP " + juce::String(s + 1) + "  (Empty)";
    return ds.label;
}

void VoxLockAudioProcessor::syncGuideFromLinkHubForSlot(int slotIndex, bool forceRealign)
{
    if (cachedLinkedGuide.audio == nullptr || cachedLinkedGuide.audio->getNumSamples() <= 0)
        return;

    const int safeSlot = juce::jlimit(0, numDubSlots - 1, slotIndex);
    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    int64_t dubStart = 0;
    bool dubHasStart = false;
    int dubNumSamples = 0;
    {
        const juce::ScopedLock sl(dataLock);
        const auto& ds = dubSlots[static_cast<size_t>(safeSlot)];
        dubStart      = ds.captureStartHostSample;
        dubHasStart   = ds.hasCapturedRegion;
        dubNumSamples = ds.rawDub.getNumSamples();
    }

    juce::AudioBuffer<float> finalGuide;
    vox::AnalysisTrack finalGuideAn;

    if (cachedLinkedGuide.hasHostStart && dubHasStart && dubNumSamples > 0)
    {
        const int targetLen = juce::jmax(dubNumSamples, cachedLinkedGuide.audio->getNumSamples());
        finalGuide = vox::VoxLockLinkHub::alignBufferToTimelineOrigin(
            *cachedLinkedGuide.audio,
            cachedLinkedGuide.hostStartSample,
            dubStart,
            targetLen);
        finalGuideAn = vox::FeatureAnalyzer::analyze(finalGuide, sr);
    }
    else
    {
        finalGuide = *cachedLinkedGuide.audio;
        finalGuideAn = (cachedLinkedGuide.analysis != nullptr)
            ? *cachedLinkedGuide.analysis
            : vox::FeatureAnalyzer::analyze(finalGuide, sr);
    }

    {
        const juce::ScopedLock sl(dataLock);
        guideBuffer   = finalGuide;
        guideAnalysis = finalGuideAn;
        dubSlots[static_cast<size_t>(safeSlot)].guideAudio    = finalGuide;
        dubSlots[static_cast<size_t>(safeSlot)].guideAnalysis = std::move(finalGuideAn);
    }
    {
        const juce::SpinLock::ScopedLockType pl(playbackLock);
        auto gPtr = std::make_shared<const juce::AudioBuffer<float>>(finalGuide);
        playbackGuide = gPtr;
        playbackSlotGuide[static_cast<size_t>(safeSlot)] = gPtr;
    }

    visualRevision.fetch_add(1, std::memory_order_relaxed);
    if (forceRealign && dubNumSamples > 0)
    {
        pendingAlignMask.fetch_or(1 << safeSlot, std::memory_order_release);
        lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release);
    }
}

void VoxLockAudioProcessor::run()
{
    while (!threadShouldExit())
    {
        workerWakeEvent.wait(90);
        if (threadShouldExit()) break;

        // 1. Check cross-track 1-click Arm broadcast (for Link GuideSend & DubReceive instances)
        const auto curRole = getLinkRole();
        if (curRole != vox::LinkRole::Sidechain)
        {
            const uint64_t hubArm = vox::VoxLockLinkHub::instance().getArmSequence();
            if (hubArm > lastHandledArmSeq)
            {
                lastHandledArmSeq = hubArm;
                armCaptureFromLinkHub();
            }
        }

        // 2. Finalize completed DAW capture
        if (capturePendingFinalize.exchange(false, std::memory_order_acq_rel))
        {
            const int capturedN = captureWritePos.load(std::memory_order_acquire);
            const double sr = sessionSampleRate.load(std::memory_order_relaxed);
            const int slot = getActiveDubSlot();
            const bool hadSc = captureHadSidechain.load(std::memory_order_relaxed);
            const int64_t hostStart = captureFirstHostSample.load(std::memory_order_relaxed);
            const bool hostSet = captureHostPosSet.load(std::memory_order_relaxed);
            const auto capRole = static_cast<vox::LinkRole>(captureRoleSnapshot.load(std::memory_order_acquire));

            if (capturedN > static_cast<int>(sr * 0.15))
            {
                // Auto-select clip slot by DAW timeline position (never overwrites earlier clips; updates overlapping clips in-place!)
                std::array<TimelineRegionSpan, numDubSlots> curSpans {};
                {
                    const juce::ScopedLock sl(dataLock);
                    for (int i = 0; i < numDubSlots; ++i)
                    {
                        const auto& d = dubSlots[static_cast<size_t>(i)];
                        curSpans[static_cast<size_t>(i)] = { d.captureStartHostSample,
                                                             juce::jmax<int64_t>(d.captureLengthSamples, juce::jmax(d.rawDub.getNumSamples(), d.guideAudio.getNumSamples())),
                                                             d.hasCapturedRegion };
                    }
                }
                const int targetSlot = chooseSlotIndexForCapture(curSpans.data(), numDubSlots, slot, hostStart, capturedN, hostSet);
                const juce::String clipTimeTag = hostSet
                    ? ("CLIP " + juce::String(targetSlot + 1) + " [" + formatTimestampMmSs(hostStart / sr) + "-" + formatTimestampMmSs((hostStart + capturedN) / sr) + "]")
                    : ("CLIP " + juce::String(targetSlot + 1) + " (" + juce::String(capturedN / sr, 1) + "s)");

                if (capRole == vox::LinkRole::GuideSend)
                {
                    juce::AudioBuffer<float> newGuide(2, capturedN);
                    newGuide.copyFrom(0, 0, captureGuideBuf, 0, 0, capturedN);
                    newGuide.copyFrom(1, 0, captureGuideBuf, 1, 0, capturedN);
                    auto guideAn = vox::FeatureAnalyzer::analyze(newGuide, sr);

                    {
                        const juce::ScopedLock sl(dataLock);
                        guideBuffer   = newGuide;
                        guideAnalysis = guideAn;
                        auto& ds = dubSlots[static_cast<size_t>(targetSlot)];
                        ds.guideAudio    = newGuide;
                        ds.guideAnalysis = guideAn;
                        ds.captureStartHostSample = hostStart;
                        ds.captureLengthSamples   = capturedN;
                        ds.hasCapturedRegion      = hostSet;
                        ds.label                  = clipTimeTag;
                    }
                    {
                        const juce::SpinLock::ScopedLockType pl(playbackLock);
                        auto gPtr = std::make_shared<const juce::AudioBuffer<float>>(newGuide);
                        playbackGuide = gPtr;
                        playbackSlotGuide[static_cast<size_t>(targetSlot)] = gPtr;
                        playbackSpans[static_cast<size_t>(targetSlot)] = { hostStart, capturedN, hostSet };
                    }

                    activeDubSlot.store(targetSlot, std::memory_order_relaxed);
                    vox::VoxLockLinkHub::instance().publishGuide(newGuide, guideAn, sr, hostStart, hostSet, clipTimeTag);
                    visualRevision.fetch_add(1, std::memory_order_relaxed);
                    setStatusMessage("LINK SENT " + clipTimeTag + " -> Broadcast to all Dub VoxLock instances!");
                }
                else
                {
                    juce::AudioBuffer<float> newDub(2, capturedN);
                    newDub.copyFrom(0, 0, captureDubBuf, 0, 0, capturedN);
                    newDub.copyFrom(1, 0, captureDubBuf, 1, 0, capturedN);
                    auto dubAn = vox::FeatureAnalyzer::analyze(newDub, sr);

                    juce::AudioBuffer<float> newGuide;
                    vox::AnalysisTrack guideAn;
                    if (capRole == vox::LinkRole::Sidechain && hadSc)
                    {
                        newGuide.setSize(2, capturedN);
                        newGuide.copyFrom(0, 0, captureGuideBuf, 0, 0, capturedN);
                        newGuide.copyFrom(1, 0, captureGuideBuf, 1, 0, capturedN);
                        guideAn = vox::FeatureAnalyzer::analyze(newGuide, sr);
                    }

                    bool hasAnyGuide = false;
                    {
                        const juce::ScopedLock sl(dataLock);
                        auto& ds = dubSlots[static_cast<size_t>(targetSlot)];
                        if (capRole == vox::LinkRole::Sidechain && hadSc)
                        {
                            guideBuffer      = newGuide;
                            guideAnalysis    = guideAn;
                            ds.guideAudio    = newGuide;
                            ds.guideAnalysis = std::move(guideAn);
                        }
                        ds.rawDub = newDub;
                        ds.dubAnalysis = std::move(dubAn);
                        ds.captureStartHostSample = hostStart;
                        ds.captureLengthSamples   = capturedN;
                        ds.hasCapturedRegion      = hostSet;
                        ds.label                  = clipTimeTag;
                        hasAnyGuide = (ds.guideAudio.getNumSamples() > 0 || guideBuffer.getNumSamples() > 0);
                    }
                    {
                        const juce::SpinLock::ScopedLockType pl(playbackLock);
                        if (capRole == vox::LinkRole::Sidechain && hadSc)
                        {
                            auto gPtr = std::make_shared<const juce::AudioBuffer<float>>(newGuide);
                            playbackGuide = gPtr;
                            playbackSlotGuide[static_cast<size_t>(targetSlot)] = gPtr;
                        }
                        playbackRawDub[static_cast<size_t>(targetSlot)] = std::make_shared<const juce::AudioBuffer<float>>(newDub);
                        playbackSpans[static_cast<size_t>(targetSlot)]  = { hostStart, capturedN, hostSet };
                    }

                    activeDubSlot.store(targetSlot, std::memory_order_relaxed);
                    visualRevision.fetch_add(1, std::memory_order_relaxed);

                    if (capRole == vox::LinkRole::DubReceive)
                    {
                        vox::SharedGuidePayload latest;
                        if (vox::VoxLockLinkHub::instance().fetchGuide(0, latest))
                        {
                            cachedLinkedGuide = latest;
                            lastSyncedGuideRev = latest.revision;
                            syncGuideFromLinkHubForSlot(targetSlot, true);
                        }
                        else if (hasAnyGuide)
                        {
                            pendingAlignMask.fetch_or(1 << targetSlot, std::memory_order_release);
                            lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release);
                        }
                        else
                        {
                            setStatusMessage("Captured " + clipTimeTag + " - waiting for GUIDE SEND instance!");
                        }
                    }
                    else
                    {
                        if (!hadSc && !hasAnyGuide)
                        {
                            setStatusMessage("Captured " + clipTimeTag + ", but NO Guide Sidechain! Route Sidechain or use LINK mode (? HOW TO)");
                        }
                        else
                        {
                            pendingAlignMask.fetch_or(1 << targetSlot, std::memory_order_release);
                            lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release);
                        }
                    }
                }
            }
            else
            {
                setStatusMessage("Capture too short (< 0.15 s) - press PLAY in DAW while ARMED");
            }
        }

        // 3. Auto-sync incoming Guide from VoxLockLinkHub when in DubReceive mode!
        if (curRole == vox::LinkRole::DubReceive && !capturing.load(std::memory_order_relaxed))
        {
            const uint64_t hubRev = vox::VoxLockLinkHub::instance().getLatestGuideRevision();
            if (hubRev > lastSyncedGuideRev)
            {
                vox::SharedGuidePayload payload;
                if (vox::VoxLockLinkHub::instance().fetchGuide(lastSyncedGuideRev, payload))
                {
                    cachedLinkedGuide = payload;
                    lastSyncedGuideRev = payload.revision;
                    syncGuideFromLinkHubForSlot(getActiveDubSlot(), true);
                }
            }
        }

        const int mask = pendingAlignMask.load(std::memory_order_acquire);
        if (mask == 0) continue;
        if (juce::Time::currentTimeMillis() - lastParamTouchMs.load(std::memory_order_acquire) < 120) continue;

        const int workMask = pendingAlignMask.exchange(0, std::memory_order_acq_rel);
        for (int slot = 0; slot < numDubSlots; ++slot)
        {
            if ((workMask & (1 << slot)) == 0) continue;
            if (threadShouldExit()) break;

            juce::AudioBuffer<float> gCopy, dCopy;
            vox::AnalysisTrack gAnCopy, dAnCopy;
            {
                const juce::ScopedLock sl(dataLock);
                const auto& ds = dubSlots[static_cast<size_t>(slot)];
                const bool useSlotGuide = (ds.guideAudio.getNumSamples() > 0);
                if ((!useSlotGuide && guideBuffer.getNumSamples() <= 0) || ds.rawDub.getNumSamples() <= 0)
                    continue;
                gCopy   = useSlotGuide ? ds.guideAudio    : guideBuffer;
                gAnCopy = useSlotGuide ? ds.guideAnalysis : guideAnalysis;
                dCopy   = ds.rawDub;
                dAnCopy = ds.dubAnalysis;
            }

            aligning.store(true, std::memory_order_release);
            const auto settings = readCurrentSettings(slot);
            const double sr = sessionSampleRate.load(std::memory_order_relaxed);
            auto res = std::make_shared<vox::AlignmentResult>(
                vox::AlignmentEngine::align(gCopy, dCopy, sr, settings, &gAnCopy, &dAnCopy));

            {
                const juce::ScopedLock sl(dataLock);
                dubSlots[static_cast<size_t>(slot)].result = res;
            }
            {
                const juce::SpinLock::ScopedLockType pl(playbackLock);
                playbackAligned[static_cast<size_t>(slot)] = res;
            }

            aligning.store(false, std::memory_order_release);
            visualRevision.fetch_add(1, std::memory_order_relaxed);

            setStatusMessage("Aligned " + dubSlots[static_cast<size_t>(slot)].label
                             + " | Phrases: " + juce::String(res->stats.matchedPhrases)
                             + " | Avg Shift: " + juce::String(res->stats.avgAbsShiftMs, 1) + " ms"
                             + " | Pitch: " + juce::String(res->stats.avgPitchShiftCt, 0) + " ct");
        }
    }
}

void VoxLockAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0) return;

    auto mainBus = getBusBuffer(buffer, true, 0);
    auto outBus  = getBusBuffer(buffer, false, 0);
    const bool hasSidechainBus = (getBusCount(true) > 1 && getBus(true, 1)->isEnabled());
    sidechainBusActive.store(hasSidechainBus, std::memory_order_relaxed);
    juce::AudioBuffer<float> scBus = hasSidechainBus ? getBusBuffer(buffer, true, 1) : juce::AudioBuffer<float>();

    const int mainCh = mainBus.getNumChannels();
    const int outCh  = outBus.getNumChannels();
    const auto role  = getLinkRole();

    float mainPk = 0.0f;
    for (int ch = 0; ch < mainCh; ++ch) mainPk = juce::jmax(mainPk, mainBus.getMagnitude(ch, 0, numSamples));

    float scPk = 0.0f;
    if (hasSidechainBus && scBus.getNumChannels() > 0)
        for (int ch = 0; ch < scBus.getNumChannels(); ++ch) scPk = juce::jmax(scPk, scBus.getMagnitude(ch, 0, numSamples));

    if (role == vox::LinkRole::GuideSend)
    {
        guideLivePeakDb.store(linToDb(mainPk), std::memory_order_relaxed);
        dubLivePeakDb.store(-96.0f, std::memory_order_relaxed);
    }
    else
    {
        dubLivePeakDb.store(linToDb(mainPk), std::memory_order_relaxed);
        guideLivePeakDb.store(linToDb(scPk), std::memory_order_relaxed);
    }

    bool hostIsPlaying = false;
    int64_t hostTimeSamples = 0;
    bool hasHostTime = false;
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
        {
            hostIsPlaying = pos->getIsPlaying();
            if (auto t = pos->getTimeInSamples()) { hostTimeSamples = *t; hasHostTime = true; }
        }
    hostPlayheadKnown.store(hasHostTime, std::memory_order_relaxed);
    const bool wasHostPlaying = prevHostTransportPlaying.exchange(hostIsPlaying, std::memory_order_relaxed);
    hostTransportPlaying.store(hostIsPlaying, std::memory_order_relaxed);

    // If user starts DAW playback while plugin internal audition was running, hand off cleanly to DAW transport!
    if (hostIsPlaying && !wasHostPlaying && auditionPlaying.load(std::memory_order_relaxed))
        auditionPlaying.store(false, std::memory_order_release);

    const double curSr = juce::jmax(8000.0, sessionSampleRate.load(std::memory_order_relaxed));

    if (capturing.load(std::memory_order_acquire))
    {
        const int maxCap = captureMaxSamples.load(std::memory_order_relaxed);
        const int curPos = captureWritePos.load(std::memory_order_relaxed);
        const int canWrite = juce::jmin(numSamples, maxCap - curPos);
        const auto capRole = static_cast<vox::LinkRole>(captureRoleSnapshot.load(std::memory_order_acquire));

        if (canWrite > 0 && (hostIsPlaying || !hasHostTime))
        {
            if (hostIsPlaying)
                captureSawHostPlay.store(true, std::memory_order_relaxed);

            if (!captureHostPosSet.load(std::memory_order_relaxed) && hasHostTime)
            {
                captureFirstHostSample.store(hostTimeSamples, std::memory_order_relaxed);
                captureHostPosSet.store(true, std::memory_order_relaxed);
            }

            for (int ch = 0; ch < 2; ++ch)
            {
                const float* mainPtr = mainBus.getReadPointer(juce::jmin(ch, mainCh - 1));
                if (capRole == vox::LinkRole::GuideSend)
                {
                    captureGuideBuf.copyFrom(ch, curPos, mainPtr, canWrite);
                    captureDubBuf.clear(ch, curPos, canWrite);
                }
                else
                {
                    captureDubBuf.copyFrom(ch, curPos, mainPtr, canWrite);
                    if (capRole == vox::LinkRole::Sidechain && hasSidechainBus && scBus.getNumChannels() > 0)
                        captureGuideBuf.copyFrom(ch, curPos, scBus.getReadPointer(juce::jmin(ch, scBus.getNumChannels() - 1)), canWrite);
                    else
                        captureGuideBuf.clear(ch, curPos, canWrite);
                }
            }
            if (capRole == vox::LinkRole::GuideSend && mainPk > 1.0e-4f)
                captureHadSidechain.store(true, std::memory_order_relaxed);
            else if (capRole == vox::LinkRole::Sidechain && scPk > 1.0e-4f)
                captureHadSidechain.store(true, std::memory_order_relaxed);

            captureWritePos.store(curPos + canWrite, std::memory_order_release);
        }
        else if (hasHostTime && !hostIsPlaying && captureSawHostPlay.load(std::memory_order_relaxed))
        {
            // AUTO-STOP ON DAW TRANSPORT STOP! Immediately finalize & trigger alignment!
            const double sr = juce::jmax(8000.0, sessionSampleRate.load(std::memory_order_relaxed));
            if (curPos > static_cast<int>(sr * 0.15))
            {
                capturing.store(false, std::memory_order_release);
                capturePendingFinalize.store(true, std::memory_order_release);
                workerWakeEvent.signal();
            }
        }

        float outPk = 0.0f;
        for (int ch = 0; ch < outCh; ++ch) outPk = juce::jmax(outPk, outBus.getMagnitude(ch, 0, numSamples));
        outLivePeakDb.store(linToDb(outPk), std::memory_order_relaxed);
        return;
    }

    // --- MULTI-CLIP DAW TIMELINE AUTO-FOLLOW (automatically switches displayed waveform & playback when DAW playhead moves to any captured clip!) ---
    int slot = getActiveDubSlot();
    const bool autoFollow = dawAutoFollowClip.load(std::memory_order_relaxed);
    std::shared_ptr<const juce::AudioBuffer<float>> pGuide, pRawDub;
    std::shared_ptr<const vox::AlignmentResult> pAligned;
    int64_t regionStart = 0;
    bool hasHostRegion = false;

    {
        const juce::SpinLock::ScopedTryLockType tryLock(playbackLock);
        if (tryLock.isLocked())
        {
            if (hasHostTime && !auditionPlaying.load(std::memory_order_relaxed))
            {
                // Pre-roll tolerance (1.5s) when stopped/scrubbing so clicking right before an earlier clip loads its waveform immediately!
                const int64_t preRollTol = hostIsPlaying ? 0 : static_cast<int64_t>(curSr * 1.5);
                const int matchedSlot = findClipIndexForHostSample(playbackSpans.data(), numDubSlots, hostTimeSamples, preRollTol);
                if (matchedSlot >= 0)
                {
                    if (autoFollow && matchedSlot != slot)
                    {
                        slot = matchedSlot;
                        activeDubSlot.store(slot, std::memory_order_relaxed);
                        visualRevision.fetch_add(1, std::memory_order_relaxed);
                    }
                    else if (hostIsPlaying)
                    {
                        // Even if auto-follow UI switch is OFF, always play back the clip matching the DAW timeline!
                        slot = matchedSlot;
                    }
                }
            }

            const size_t sIdx = static_cast<size_t>(juce::jlimit(0, numDubSlots - 1, slot));
            pGuide        = playbackSlotGuide[sIdx] ? playbackSlotGuide[sIdx] : playbackGuide;
            pRawDub       = playbackRawDub[sIdx];
            pAligned      = playbackAligned[sIdx];
            regionStart   = playbackSpans[sIdx].startSample;
            hasHostRegion = playbackSpans[sIdx].hasRegion;
        }
    }

    // Always keep VoxLock's timeline playhead locked 1:1 to the DAW's playhead (both playing AND scrubbing!)
    if (hasHostTime && hasHostRegion)
    {
        const double relSec = static_cast<double>(hostTimeSamples - regionStart) / curSr;
        hostPlayheadRelSec.store(relSec, std::memory_order_relaxed);
        hostPlayheadSynced.store(true, std::memory_order_relaxed);
        captureRegionOriginSec.store(static_cast<double>(regionStart) / curSr, std::memory_order_relaxed);
        if (!auditionPlaying.load(std::memory_order_relaxed))
        {
            const int clampedSamp = static_cast<int>(juce::jmax<int64_t>(0, hostTimeSamples - regionStart));
            auditionSamplePos.store(clampedSamp, std::memory_order_relaxed);
        }
    }
    else
    {
        hostPlayheadSynced.store(false, std::memory_order_relaxed);
        captureRegionOriginSec.store(0.0, std::memory_order_relaxed);
    }

    // In GuideSend mode, Lead Vocal track ALWAYS passes cleanly through untouched (unless auditioning inside plugin)
    if (role == vox::LinkRole::GuideSend && !auditionPlaying.load(std::memory_order_acquire))
    {
        float outPk = 0.0f;
        for (int ch = 0; ch < outCh; ++ch) outPk = juce::jmax(outPk, outBus.getMagnitude(ch, 0, numSamples));
        outLivePeakDb.store(linToDb(outPk), std::memory_order_relaxed);
        return;
    }

    const float mixWet = juce::jlimit(0.0f, 1.0f, pAlignMix->load(std::memory_order_relaxed) * 0.01f);
    const float outGain = dbToLin(pOutGainDb->load(std::memory_order_relaxed));
    const float guideMonGain = dbToLin(pGuideMonDb->load(std::memory_order_relaxed));
    const int audMode = static_cast<int>(std::round(pAuditionMode->load(std::memory_order_relaxed)));

    auto renderSampleAt = [&](int idx, int ch) noexcept -> float
    {
        float gSamp = (pGuide && idx >= 0 && idx < pGuide->getNumSamples())
            ? pGuide->getSample(juce::jmin(ch, pGuide->getNumChannels() - 1), idx) : 0.0f;
        float rawSamp = (pRawDub && idx >= 0 && idx < pRawDub->getNumSamples())
            ? pRawDub->getSample(juce::jmin(ch, pRawDub->getNumChannels() - 1), idx) : 0.0f;
        float alnSamp = (pAligned && idx >= 0 && idx < pAligned->alignedAudio.getNumSamples())
            ? pAligned->alignedAudio.getSample(juce::jmin(ch, pAligned->alignedAudio.getNumChannels() - 1), idx) : rawSamp;

        const float blendedDub = rawSamp * (1.0f - mixWet) + alnSamp * mixWet;
        switch (audMode)
        {
            case 0: return blendedDub * outGain;
            case 1: return (blendedDub * outGain + gSamp * guideMonGain) * 0.72f;
            case 2: return rawSamp * outGain;
            case 3: return gSamp * guideMonGain;
            default: return blendedDub * outGain;
        }
    };

    if (auditionPlaying.load(std::memory_order_acquire))
    {
        const int maxPlayLen = juce::jmax(pGuide ? pGuide->getNumSamples() : 0,
                                          pAligned ? pAligned->alignedAudio.getNumSamples() : 0);
        if (maxPlayLen <= 0) { auditionPlaying.store(false, std::memory_order_relaxed); outBus.clear(); }
        else
        {
            int pos = auditionSamplePos.load(std::memory_order_relaxed);
            for (int i = 0; i < numSamples; ++i)
            {
                if (pos >= maxPlayLen) pos = 0;
                for (int ch = 0; ch < outCh; ++ch) outBus.setSample(ch, i, renderSampleAt(pos, ch));
                ++pos;
            }
            auditionSamplePos.store(pos, std::memory_order_relaxed);
        }
    }
    else if (hostIsPlaying && hasHostTime && hasHostRegion && pAligned && pAligned->alignedAudio.getNumSamples() > 0)
    {
        const int alnLen = pAligned->alignedAudio.getNumSamples();
        for (int i = 0; i < numSamples; ++i)
        {
            const int64_t rel = (hostTimeSamples + i) - regionStart;
            if (rel >= 0 && rel < alnLen)
                for (int ch = 0; ch < outCh; ++ch) outBus.setSample(ch, i, renderSampleAt(static_cast<int>(rel), ch));
        }
    }

    float outPk = 0.0f;
    for (int ch = 0; ch < outCh; ++ch) outPk = juce::jmax(outPk, outBus.getMagnitude(ch, 0, numSamples));
    outLivePeakDb.store(linToDb(outPk), std::memory_order_relaxed);
}

bool VoxLockAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* VoxLockAudioProcessor::createEditor() { return new VoxLockAudioProcessorEditor(*this); }

void VoxLockAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("activeDubSlot", getActiveDubSlot(), nullptr);
    state.setProperty("selectedTheme", getSelectedThemeIndex(), nullptr);
    state.setProperty("linkRole", static_cast<int>(getLinkRole()), nullptr);
    state.setProperty("dawAutoFollowClip", isDawAutoFollowClip(), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void VoxLockAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml(*xml);
        if (tree.hasProperty("activeDubSlot"))     setActiveDubSlot(static_cast<int>(tree.getProperty("activeDubSlot")));
        if (tree.hasProperty("selectedTheme"))     setSelectedThemeIndex(static_cast<int>(tree.getProperty("selectedTheme")));
        if (tree.hasProperty("linkRole"))          setLinkRole(static_cast<vox::LinkRole>(static_cast<int>(tree.getProperty("linkRole"))));
        if (tree.hasProperty("dawAutoFollowClip")) setDawAutoFollowClip(static_cast<bool>(tree.getProperty("dawAutoFollowClip")));
        apvts.replaceState(tree);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxLockAudioProcessor();
}
