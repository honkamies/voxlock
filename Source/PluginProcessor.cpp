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
                     .withInput("Guide Sidechain", juce::AudioChannelSet::stereo(), false)),
      juce::Thread("VoxLockAlignWorker"),
      apvts(*this, nullptr, "VoxLockState", vox::createParameterLayout())
{
    formatManager.registerBasicFormats();

    pTimingTight  = apvts.getRawParameterValue(vox::ParamID::timingTightness);
    pMaxShiftMs   = apvts.getRawParameterValue(vox::ParamID::maxShiftMs);
    pWarpSmoothMs = apvts.getRawParameterValue(vox::ParamID::warpSmoothMs);
    pPhraseFlex   = apvts.getRawParameterValue(vox::ParamID::phraseFlex);
    pPitchMode    = apvts.getRawParameterValue(vox::ParamID::pitchMode);
    pPitchTight   = apvts.getRawParameterValue(vox::ParamID::pitchTightness);
    pMaxPitchSt   = apvts.getRawParameterValue(vox::ParamID::maxPitchShiftSt);
    pTransposeSt  = apvts.getRawParameterValue(vox::ParamID::transposeSt);
    pFormantPres  = apvts.getRawParameterValue(vox::ParamID::formantPreserve);
    pFormantShift = apvts.getRawParameterValue(vox::ParamID::formantShiftSt);
    pAlignMix     = apvts.getRawParameterValue(vox::ParamID::alignMix);
    pOutGainDb    = apvts.getRawParameterValue(vox::ParamID::outputGainDb);
    pGuideMonDb   = apvts.getRawParameterValue(vox::ParamID::guideMonitorDb);
    pAuditionMode = apvts.getRawParameterValue(vox::ParamID::auditionMode);

    for (const char* pid : {
            vox::ParamID::timingTightness, vox::ParamID::maxShiftMs, vox::ParamID::warpSmoothMs,
            vox::ParamID::phraseFlex, vox::ParamID::pitchMode, vox::ParamID::pitchTightness,
            vox::ParamID::maxPitchShiftSt, vox::ParamID::transposeSt,
            vox::ParamID::formantPreserve, vox::ParamID::formantShiftSt })
    {
        apvts.addParameterListener(pid, this);
    }

    const char* defaultNames[numDubSlots] = { "DUB 1 (Lead Dbl)", "DUB 2 (Double R)", "DUB 3 (Harm Low)", "DUB 4 (Harm High)" };
    for (int i = 0; i < numDubSlots; ++i)
        dubSlots[static_cast<size_t>(i)].label = defaultNames[i];

    startThread(juce::Thread::Priority::normal);
}

VoxLockAudioProcessor::~VoxLockAudioProcessor()
{
    signalThreadShouldExit();
    workerWakeEvent.signal();
    stopThread(4000);

    for (const char* pid : {
            vox::ParamID::timingTightness, vox::ParamID::maxShiftMs, vox::ParamID::warpSmoothMs,
            vox::ParamID::phraseFlex, vox::ParamID::pitchMode, vox::ParamID::pitchTightness,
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

void VoxLockAudioProcessor::applyFactoryPreset(int idx)
{
    const auto& presets = vox::getFactoryPresets();
    if (idx < 0 || idx >= static_cast<int>(presets.size()))
        return;

    for (const auto& [pid, val] : presets[static_cast<size_t>(idx)].values)
    {
        if (auto* p = apvts.getParameter(pid))
            p->setValueNotifyingHost(p->convertTo0to1(val));
    }
    currentPresetIndex.store(idx, std::memory_order_relaxed);
    requestRealign(getActiveDubSlot());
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
    const int clamped = juce::jlimit(0, numDubSlots - 1, slotIndex);
    activeDubSlot.store(clamped, std::memory_order_relaxed);
    visualRevision.fetch_add(1, std::memory_order_relaxed);
}

void VoxLockAudioProcessor::toggleCapture()
{
    if (capturing.load(std::memory_order_relaxed))
    {
        stopCaptureAndAlign();
        return;
    }

    stopAuditionPlay();
    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    const int capSamples = static_cast<int>(std::round(sr * maxCaptureSeconds));
    if (captureGuideBuf.getNumSamples() < capSamples)
    {
        captureGuideBuf.setSize(2, capSamples, false, true, true);
        captureDubBuf.setSize(2, capSamples, false, true, true);
        captureMaxSamples.store(capSamples, std::memory_order_relaxed);
    }

    captureWritePos.store(0, std::memory_order_relaxed);
    captureHostPosSet.store(false, std::memory_order_relaxed);
    captureHadSidechain.store(false, std::memory_order_relaxed);
    capturing.store(true, std::memory_order_release);
    setStatusMessage("CAPTURING... Play your DAW (Dub on Track, Guide on Sidechain), then click STOP & ALIGN");
}

void VoxLockAudioProcessor::stopCaptureAndAlign()
{
    if (!capturing.load(std::memory_order_relaxed))
        return;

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
    if (reader == nullptr || reader->lengthInSamples <= 0)
        return false;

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

    // Resample via LagrangeInterpolator to match session sample rate cleanly
    const double ratio = reader->sampleRate / targetSr;
    const int outSamples = juce::jmax(1, static_cast<int>(std::floor(static_cast<double>(maxFileSamples) / ratio)));
    dest.setSize(2, outSamples);

    for (int ch = 0; ch < 2; ++ch)
    {
        juce::LagrangeInterpolator interp;
        interp.reset();
        const float* inPtr = raw.getReadPointer(ch < srcCh ? ch : 0);
        interp.process(ratio, inPtr, dest.getWritePointer(ch), outSamples);
    }
    return true;
}

bool VoxLockAudioProcessor::loadGuideFromFile(const juce::File& file)
{
    juce::AudioBuffer<float> loaded;
    if (!loadAudioFileResampled(file, loaded))
    {
        setStatusMessage("Could not read Guide file: " + file.getFileName());
        return false;
    }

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
    requestRealign(getActiveDubSlot());
    return true;
}

bool VoxLockAudioProcessor::loadDubFromFile(const juce::File& file, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    juce::AudioBuffer<float> loaded;
    if (!loadAudioFileResampled(file, loaded))
    {
        setStatusMessage("Could not read Dub file: " + file.getFileName());
        return false;
    }

    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    auto analysis = vox::FeatureAnalyzer::analyze(loaded, sr);

    {
        const juce::ScopedLock sl(dataLock);
        auto& s = dubSlots[static_cast<size_t>(slot)];
        s.rawDub = loaded;
        s.dubAnalysis = std::move(analysis);
        s.hasCapturedRegion = false;
    }
    {
        const juce::SpinLock::ScopedLockType pl(playbackLock);
        playbackRawDub[static_cast<size_t>(slot)] = std::make_shared<const juce::AudioBuffer<float>>(loaded);
        playbackHasHostRegion[static_cast<size_t>(slot)] = false;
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
    if (!res || res->alignedAudio.getNumSamples() <= 0)
    {
        setStatusMessage("Nothing aligned yet to export!");
        return false;
    }

    destFile.deleteFile();
    std::unique_ptr<juce::FileOutputStream> stream(destFile.createOutputStream());
    if (stream == nullptr)
        return false;

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer(
        wav.createWriterFor(stream.get(), res->sampleRate,
                            static_cast<unsigned int>(res->alignedAudio.getNumChannels()),
                            24, {}, 0));
    if (writer == nullptr)
        return false;

    stream.release(); // owned by writer now
    writer->writeFromAudioSampleBuffer(res->alignedAudio, 0, res->alignedAudio.getNumSamples());
    setStatusMessage("Exported aligned 24-bit WAV -> " + destFile.getFileName());
    return true;
}

// Synthesizes a realistic 3.2-second multi-syllable vowel-phrase Guide + slightly rushed/dragged & flat Dub
// so users can immediately see and audition VoxLock aligning vocals in 1 click!
void VoxLockAudioProcessor::loadDemoVocalTakes()
{
    const double sr = sessionSampleRate.load(std::memory_order_relaxed);
    const int totalSamples = static_cast<int>(std::round(3.2 * sr));

    auto synthPhrase = [&](bool isDub) -> juce::AudioBuffer<float>
    {
        juce::AudioBuffer<float> buf(2, totalSamples);
        buf.clear();

        struct Syllable { double start; double dur; double baseHz; double endHz; double f1; double f2; };
        // Guide vs. intentionally mistimed & slightly detuned Dub
        const std::vector<Syllable> guideSyls = {
            { 0.18, 0.36, 220.0, 235.0, 700.0, 1250.0 },  // "Ah"
            { 0.64, 0.32, 261.6, 261.6, 480.0, 2000.0 },  // "Eh"
            { 1.08, 0.44, 293.7, 329.6, 350.0, 2250.0 },  // "Ee"
            { 1.66, 0.38, 329.6, 293.7, 560.0, 1050.0 },  // "Oh"
            { 2.18, 0.56, 246.9, 220.0, 680.0, 1200.0 }   // "Ah-"
        };
        const std::vector<Syllable> dubSyls = {
            { 0.27, 0.34, 214.0, 228.0, 720.0, 1280.0 },  // +90 ms late, -48 cents flat
            { 0.57, 0.36, 268.0, 266.0, 490.0, 1980.0 },  // -70 ms early, +40 cents sharp
            { 1.18, 0.40, 286.0, 320.0, 360.0, 2200.0 },  // +100 ms late, flat
            { 1.59, 0.42, 336.0, 299.0, 570.0, 1080.0 },  // -70 ms early, sharp
            { 2.27, 0.52, 241.0, 215.0, 695.0, 1210.0 }   // +90 ms late, flat
        };

        const auto& syls = isDub ? dubSyls : guideSyls;
        double phase = 0.0;
        juce::Random rng(isDub ? 42 : 7);

        for (const auto& s : syls)
        {
            const int i0 = juce::jlimit(0, totalSamples - 1, static_cast<int>(std::round(s.start * sr)));
            const int len = juce::jmax(64, static_cast<int>(std::round(s.dur * sr)));
            const int i1 = juce::jmin(totalSamples, i0 + len);

            for (int i = i0; i < i1; ++i)
            {
                const double u = static_cast<double>(i - i0) / static_cast<double>(len);
                // Smooth vocal syllable envelope (crisp consonant onset + natural decay)
                const double att = juce::jmin(1.0, u / 0.08);
                const double rel = juce::jmin(1.0, (1.0 - u) / 0.14);
                const double env = std::sin(att * juce::MathConstants<double>::halfPi) * std::sin(rel * juce::MathConstants<double>::halfPi);

                const double vibrato = 1.0 + 0.008 * std::sin(2.0 * juce::MathConstants<double>::pi * 5.4 * (i / sr));
                const double f0 = (s.baseHz + (s.endHz - s.baseHz) * u) * vibrato;
                phase += 2.0 * juce::MathConstants<double>::pi * f0 / sr;

                // Additive harmonic vocal-tract formant synthesis (rich realistic spectrum!)
                double sample = 0.0;
                for (int h = 1; h <= 16; ++h)
                {
                    const double hf = f0 * h;
                    if (hf > sr * 0.42) break;
                    const double g1 = std::exp(-0.5 * std::pow((hf - s.f1) / 140.0, 2.0));
                    const double g2 = 0.7 * std::exp(-0.5 * std::pow((hf - s.f2) / 220.0, 2.0));
                    const double baseRoll = 0.35 / std::pow(static_cast<double>(h), 0.85);
                    sample += (baseRoll + g1 + g2) * std::sin(phase * h);
                }
                // Subtle breathy consonant burst at syllable attack
                const double breath = (u < 0.06) ? ((rng.nextFloat() * 2.0f - 1.0f) * 0.22 * (1.0 - u / 0.06)) : 0.0;

                const float out = static_cast<float>((sample * 0.24 + breath) * env);
                buf.addSample(0, i, out);
                buf.addSample(1, i, out * (isDub ? 0.96f : 1.0f));
            }
        }
        return buf;
    };

    auto guide = synthPhrase(false);
    auto dub   = synthPhrase(true);

    auto gAn = vox::FeatureAnalyzer::analyze(guide, sr);
    auto dAn = vox::FeatureAnalyzer::analyze(dub, sr);

    const int slot = getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        guideBuffer = guide;
        guideAnalysis = std::move(gAn);
        dubSlots[static_cast<size_t>(slot)].rawDub = dub;
        dubSlots[static_cast<size_t>(slot)].dubAnalysis = std::move(dAn);
        dubSlots[static_cast<size_t>(slot)].syncPoints.clear();
        dubSlots[static_cast<size_t>(slot)].protectedRegions.clear();
        dubSlots[static_cast<size_t>(slot)].hasCapturedRegion = false;
    }
    {
        const juce::SpinLock::ScopedLockType pl(playbackLock);
        playbackGuide = std::make_shared<const juce::AudioBuffer<float>>(guide);
        playbackRawDub[static_cast<size_t>(slot)] = std::make_shared<const juce::AudioBuffer<float>>(dub);
        playbackHasHostRegion[static_cast<size_t>(slot)] = false;
    }

    visualRevision.fetch_add(1, std::memory_order_relaxed);
    setStatusMessage("Loaded Demo Vocal (5 syllables with +/-90 ms timing & pitch drift) - Aligning...");
    requestRealign(slot);
}

void VoxLockAudioProcessor::requestRealign(int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    pendingAlignMask.fetch_or(1 << slot, std::memory_order_release);
    lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release); // immediate!
    workerWakeEvent.signal();
}

void VoxLockAudioProcessor::addSyncPoint(double guideSec, double dubSec, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].syncPoints.push_back({ guideSec, dubSec });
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
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].syncPoints.clear();
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    requestRealign(slot);
}

void VoxLockAudioProcessor::addProtectedRegion(double startSec, double endSec, int slotIndex)
{
    const int slot = (slotIndex >= 0 && slotIndex < numDubSlots) ? slotIndex : getActiveDubSlot();
    const double s0 = juce::jmin(startSec, endSec);
    const double s1 = juce::jmax(startSec, endSec);
    if (s1 - s0 < 0.03) return;
    {
        const juce::ScopedLock sl(dataLock);
        dubSlots[static_cast<size_t>(slot)].protectedRegions.push_back({ s0, s1 });
    }
    visualRevision.fetch_add(1, std::memory_order_relaxed);
    requestRealign(slot);
}

void VoxLockAudioProcessor::clearProtectedRegions(int slotIndex)
{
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
    if (next)
        capturing.store(false, std::memory_order_relaxed);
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

void VoxLockAudioProcessor::parameterChanged(const juce::String&, float)
{
    const int slot = getActiveDubSlot();
    lastParamTouchMs.store(juce::Time::currentTimeMillis(), std::memory_order_release);
    pendingAlignMask.fetch_or(1 << slot, std::memory_order_release);
    workerWakeEvent.signal();
}

vox::AlignmentSettings VoxLockAudioProcessor::readCurrentSettings(int slotIndex) const
{
    vox::AlignmentSettings s;
    s.timingTightnessPct = pTimingTight->load(std::memory_order_relaxed);
    s.maxShiftMs         = pMaxShiftMs->load(std::memory_order_relaxed);
    s.warpSmoothMs       = pWarpSmoothMs->load(std::memory_order_relaxed);
    s.phraseFlexPct      = pPhraseFlex->load(std::memory_order_relaxed);
    s.pitchMode          = static_cast<int>(std::round(pPitchMode->load(std::memory_order_relaxed)));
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

void VoxLockAudioProcessor::setStatusMessage(const juce::String& msg)
{
    const juce::ScopedLock sl(statusLock);
    statusMessage = msg;
}

juce::String VoxLockAudioProcessor::getStatusMessage() const
{
    const juce::ScopedLock sl(statusLock);
    return statusMessage;
}

void VoxLockAudioProcessor::run()
{
    while (!threadShouldExit())
    {
        workerWakeEvent.wait(120);
        if (threadShouldExit())
            break;

        // 1. Finalize any completed sidechain capture
        if (capturePendingFinalize.exchange(false, std::memory_order_acq_rel))
        {
            const int capturedN = captureWritePos.load(std::memory_order_acquire);
            const double sr = sessionSampleRate.load(std::memory_order_relaxed);
            const int slot = getActiveDubSlot();
            const bool hadSc = captureHadSidechain.load(std::memory_order_relaxed);
            const int64_t hostStart = captureFirstHostSample.load(std::memory_order_relaxed);
            const bool hostSet = captureHostPosSet.load(std::memory_order_relaxed);

            if (capturedN > static_cast<int>(sr * 0.15))
            {
                juce::AudioBuffer<float> newDub(2, capturedN);
                newDub.copyFrom(0, 0, captureDubBuf, 0, 0, capturedN);
                newDub.copyFrom(1, 0, captureDubBuf, 1, 0, capturedN);
                auto dubAn = vox::FeatureAnalyzer::analyze(newDub, sr);

                juce::AudioBuffer<float> newGuide;
                vox::AnalysisTrack guideAn;
                if (hadSc)
                {
                    newGuide.setSize(2, capturedN);
                    newGuide.copyFrom(0, 0, captureGuideBuf, 0, 0, capturedN);
                    newGuide.copyFrom(1, 0, captureGuideBuf, 1, 0, capturedN);
                    guideAn = vox::FeatureAnalyzer::analyze(newGuide, sr);
                }

                {
                    const juce::ScopedLock sl(dataLock);
                    if (hadSc)
                    {
                        guideBuffer = newGuide;
                        guideAnalysis = std::move(guideAn);
                    }
                    auto& ds = dubSlots[static_cast<size_t>(slot)];
                    ds.rawDub = newDub;
                    ds.dubAnalysis = std::move(dubAn);
                    ds.captureStartHostSample = hostStart;
                    ds.hasCapturedRegion = hostSet;
                }
                {
                    const juce::SpinLock::ScopedLockType pl(playbackLock);
                    if (hadSc)
                        playbackGuide = std::make_shared<const juce::AudioBuffer<float>>(newGuide);
                    playbackRawDub[static_cast<size_t>(slot)] = std::make_shared<const juce::AudioBuffer<float>>(newDub);
                    playbackStartHostSample[static_cast<size_t>(slot)] = hostStart;
                    playbackHasHostRegion[static_cast<size_t>(slot)] = hostSet;
                }

                visualRevision.fetch_add(1, std::memory_order_relaxed);
                pendingAlignMask.fetch_or(1 << slot, std::memory_order_release);
                lastParamTouchMs.store(juce::Time::currentTimeMillis() - 200, std::memory_order_release);
            }
            else
            {
                setStatusMessage("Capture too short (< 0.15 s) - play audio while CAPTURING");
            }
        }

        // 2. Debounced alignment execution
        const int mask = pendingAlignMask.load(std::memory_order_acquire);
        if (mask == 0)
            continue;

        const int64_t elapsed = juce::Time::currentTimeMillis() - lastParamTouchMs.load(std::memory_order_acquire);
        if (elapsed < 120)
            continue;

        const int workMask = pendingAlignMask.exchange(0, std::memory_order_acq_rel);
        for (int slot = 0; slot < numDubSlots; ++slot)
        {
            if ((workMask & (1 << slot)) == 0)
                continue;
            if (threadShouldExit())
                break;

            juce::AudioBuffer<float> gCopy, dCopy;
            vox::AnalysisTrack gAnCopy, dAnCopy;
            {
                const juce::ScopedLock sl(dataLock);
                if (guideBuffer.getNumSamples() <= 0 || dubSlots[static_cast<size_t>(slot)].rawDub.getNumSamples() <= 0)
                    continue;
                gCopy = guideBuffer;
                gAnCopy = guideAnalysis;
                dCopy = dubSlots[static_cast<size_t>(slot)].rawDub;
                dAnCopy = dubSlots[static_cast<size_t>(slot)].dubAnalysis;
            }

            aligning.store(true, std::memory_order_release);
            setStatusMessage("Aligning " + dubSlots[static_cast<size_t>(slot)].label + "...");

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

            setStatusMessage("Aligned! Avg Shift: " + juce::String(res->stats.avgAbsShiftMs, 1)
                             + " ms | Max: " + juce::String(res->stats.maxAbsShiftMs, 1)
                             + " ms | Pitch: " + juce::String(res->stats.avgPitchShiftCt, 0) + " ct");
        }
    }
}

void VoxLockAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused(midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    auto mainBus = getBusBuffer(buffer, true, 0);
    auto outBus  = getBusBuffer(buffer, false, 0);
    const bool hasSidechainBus = (getBusCount(true) > 1 && getBus(true, 1)->isEnabled());
    juce::AudioBuffer<float> scBus = hasSidechainBus ? getBusBuffer(buffer, true, 1) : juce::AudioBuffer<float>();

    const int mainCh = mainBus.getNumChannels();
    const int outCh  = outBus.getNumChannels();

    // Measure live peaks for UI meters
    float dubPk = 0.0f;
    for (int ch = 0; ch < mainCh; ++ch)
        dubPk = juce::jmax(dubPk, mainBus.getMagnitude(ch, 0, numSamples));
    dubLivePeakDb.store(linToDb(dubPk), std::memory_order_relaxed);

    float guidePk = 0.0f;
    if (hasSidechainBus && scBus.getNumChannels() > 0)
    {
        for (int ch = 0; ch < scBus.getNumChannels(); ++ch)
            guidePk = juce::jmax(guidePk, scBus.getMagnitude(ch, 0, numSamples));
    }
    guideLivePeakDb.store(linToDb(guidePk), std::memory_order_relaxed);

    // Query DAW PlayHead
    bool hostIsPlaying = false;
    int64_t hostTimeSamples = 0;
    bool hasHostTime = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            hostIsPlaying = pos->getIsPlaying();
            if (auto t = pos->getTimeInSamples())
            {
                hostTimeSamples = *t;
                hasHostTime = true;
            }
        }
    }

    // 1. SIDECHAIN ARMED CAPTURE MODE
    if (capturing.load(std::memory_order_acquire))
    {
        const int maxCap = captureMaxSamples.load(std::memory_order_relaxed);
        const int curPos = captureWritePos.load(std::memory_order_relaxed);
        const int canWrite = juce::jmin(numSamples, maxCap - curPos);

        if (canWrite > 0 && (hostIsPlaying || !hasHostTime))
        {
            if (!captureHostPosSet.load(std::memory_order_relaxed) && hasHostTime)
            {
                captureFirstHostSample.store(hostTimeSamples, std::memory_order_relaxed);
                captureHostPosSet.store(true, std::memory_order_relaxed);
            }

            for (int ch = 0; ch < 2; ++ch)
            {
                const float* srcDub = mainBus.getReadPointer(juce::jmin(ch, mainCh - 1));
                captureDubBuf.copyFrom(ch, curPos, srcDub, canWrite);

                if (hasSidechainBus && scBus.getNumChannels() > 0)
                {
                    const float* srcSc = scBus.getReadPointer(juce::jmin(ch, scBus.getNumChannels() - 1));
                    captureGuideBuf.copyFrom(ch, curPos, srcSc, canWrite);
                }
                else
                {
                    captureGuideBuf.clear(ch, curPos, canWrite);
                }
            }

            if (guidePk > 1.0e-4f)
                captureHadSidechain.store(true, std::memory_order_relaxed);

            captureWritePos.store(curPos + canWrite, std::memory_order_release);
        }

        // Pass live Dub straight through during capture
        float outPk = 0.0f;
        for (int ch = 0; ch < outCh; ++ch)
            outPk = juce::jmax(outPk, outBus.getMagnitude(ch, 0, numSamples));
        outLivePeakDb.store(linToDb(outPk), std::memory_order_relaxed);
        return;
    }

    // 2. PLAYBACK (Internal Audition OR DAW Transport-Synced Aligned Output)
    const int slot = getActiveDubSlot();
    const float mixWet = juce::jlimit(0.0f, 1.0f, pAlignMix->load(std::memory_order_relaxed) * 0.01f);
    const float outGain = dbToLin(pOutGainDb->load(std::memory_order_relaxed));
    const float guideMonGain = dbToLin(pGuideMonDb->load(std::memory_order_relaxed));
    const int audMode = static_cast<int>(std::round(pAuditionMode->load(std::memory_order_relaxed)));

    std::shared_ptr<const juce::AudioBuffer<float>> pGuide;
    std::shared_ptr<const juce::AudioBuffer<float>> pRawDub;
    std::shared_ptr<const vox::AlignmentResult> pAligned;
    int64_t regionStart = 0;
    bool hasHostRegion = false;

    {
        const juce::SpinLock::ScopedTryLockType tryLock(playbackLock);
        if (tryLock.isLocked())
        {
            pGuide        = playbackGuide;
            pRawDub       = playbackRawDub[static_cast<size_t>(slot)];
            pAligned      = playbackAligned[static_cast<size_t>(slot)];
            regionStart   = playbackStartHostSample[static_cast<size_t>(slot)];
            hasHostRegion = playbackHasHostRegion[static_cast<size_t>(slot)];
        }
    }

    auto renderSampleAt = [&](int idx, int ch) noexcept -> float
    {
        float gSamp = 0.0f;
        if (pGuide && idx >= 0 && idx < pGuide->getNumSamples())
            gSamp = pGuide->getSample(juce::jmin(ch, pGuide->getNumChannels() - 1), idx);

        float rawSamp = 0.0f;
        if (pRawDub && idx >= 0 && idx < pRawDub->getNumSamples())
            rawSamp = pRawDub->getSample(juce::jmin(ch, pRawDub->getNumChannels() - 1), idx);

        float alnSamp = rawSamp;
        if (pAligned && idx >= 0 && idx < pAligned->alignedAudio.getNumSamples())
            alnSamp = pAligned->alignedAudio.getSample(juce::jmin(ch, pAligned->alignedAudio.getNumChannels() - 1), idx);

        const float blendedDub = rawSamp * (1.0f - mixWet) + alnSamp * mixWet;

        switch (audMode)
        {
            case 0: return blendedDub * outGain;                                       // Aligned Dub
            case 1: return (blendedDub * outGain + gSamp * guideMonGain) * 0.72f;      // Guide + Aligned
            case 2: return rawSamp * outGain;                                          // Raw Dub
            case 3: return gSamp * guideMonGain;                                       // Guide Only
            default: return blendedDub * outGain;
        }
    };

    if (auditionPlaying.load(std::memory_order_acquire))
    {
        const int maxPlayLen = juce::jmax(pGuide ? pGuide->getNumSamples() : 0,
                                          pAligned ? pAligned->alignedAudio.getNumSamples() : 0);
        if (maxPlayLen <= 0)
        {
            auditionPlaying.store(false, std::memory_order_relaxed);
            outBus.clear();
        }
        else
        {
            int pos = auditionSamplePos.load(std::memory_order_relaxed);
            for (int i = 0; i < numSamples; ++i)
            {
                if (pos >= maxPlayLen)
                    pos = 0; // loop seamlessly during audition!
                for (int ch = 0; ch < outCh; ++ch)
                    outBus.setSample(ch, i, renderSampleAt(pos, ch));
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
            {
                for (int ch = 0; ch < outCh; ++ch)
                    outBus.setSample(ch, i, renderSampleAt(static_cast<int>(rel), ch));
            }
        }
    }

    float outPk = 0.0f;
    for (int ch = 0; ch < outCh; ++ch)
        outPk = juce::jmax(outPk, outBus.getMagnitude(ch, 0, numSamples));
    outLivePeakDb.store(linToDb(outPk), std::memory_order_relaxed);
}

bool VoxLockAudioProcessor::hasEditor() const { return true; }

juce::AudioProcessorEditor* VoxLockAudioProcessor::createEditor()
{
    return new VoxLockAudioProcessorEditor(*this);
}

void VoxLockAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty("activeDubSlot", getActiveDubSlot(), nullptr);
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    copyXmlToBinary(*xml, destData);
}

void VoxLockAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml(getXmlFromBinary(data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName(apvts.state.getType()))
    {
        auto tree = juce::ValueTree::fromXml(*xml);
        if (tree.hasProperty("activeDubSlot"))
            setActiveDubSlot(static_cast<int>(tree.getProperty("activeDubSlot")));
        apvts.replaceState(tree);
    }
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new VoxLockAudioProcessor();
}
