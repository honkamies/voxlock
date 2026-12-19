#include <iostream>
#include <cmath>
#include <vector>
#include "Parameters.h"
#include "DSP/AlignmentEngine.h"
#include "DSP/VoxLockLinkHub.h"
#include "UI/UpdateChecker.h"

namespace
{

bool checkFinite(const juce::AudioBuffer<float>& buf)
{
    for (int ch = 0; ch < buf.getNumChannels(); ++ch)
    {
        const float* p = buf.getReadPointer(ch);
        for (int i = 0; i < buf.getNumSamples(); ++i)
            if (!std::isfinite(p[i])) return false;
    }
    return true;
}

void addVocalBurst(juce::AudioBuffer<float>& buf, double sr, double startSec, double durSec, double f0Hz)
{
    const int i0 = juce::jlimit(0, buf.getNumSamples() - 1, static_cast<int>(std::round(startSec * sr)));
    const int len = juce::jmax(16, static_cast<int>(std::round(durSec * sr)));
    const int i1 = juce::jmin(buf.getNumSamples(), i0 + len);

    for (int i = i0; i < i1; ++i)
    {
        const double u = static_cast<double>(i - i0) / static_cast<double>(len);
        const double env = std::sin(juce::jmin(1.0, u / 0.05) * juce::MathConstants<double>::halfPi)
                         * std::sin(juce::jmin(1.0, (1.0 - u) / 0.10) * juce::MathConstants<double>::halfPi);
        const double t = static_cast<double>(i - i0) / sr;
        double s = 0.0;
        for (int h = 1; h <= 8; ++h)
            s += (1.0 / h) * std::sin(2.0 * juce::MathConstants<double>::pi * f0Hz * h * t);
        const float out = static_cast<float>(s * 0.35 * env);
        for (int ch = 0; ch < buf.getNumChannels(); ++ch)
            buf.addSample(ch, i, out);
    }
}

double detectOnsetSec(const juce::AudioBuffer<float>& buf, double sr, double winStartSec, double winEndSec)
{
    const int i0 = juce::jlimit(0, buf.getNumSamples() - 1, static_cast<int>(std::round(winStartSec * sr)));
    const int i1 = juce::jlimit(i0 + 1, buf.getNumSamples(), static_cast<int>(std::round(winEndSec * sr)));
    const float* p = buf.getReadPointer(0);

    float peak = 0.0f;
    for (int i = i0; i < i1; ++i)
        peak = juce::jmax(peak, std::abs(p[i]));

    const float thresh = peak * 0.25f;
    for (int i = i0; i < i1; ++i)
    {
        if (std::abs(p[i]) >= thresh)
            return static_cast<double>(i) / sr;
    }
    return winStartSec;
}

double measureAvgMidi(const juce::AudioBuffer<float>& buf, double sr, double startSec, double endSec)
{
    auto an = vox::FeatureAnalyzer::analyze(buf, sr);
    const double hopSec = static_cast<double>(an.hopSamples) / sr;
    double sum = 0.0;
    int count = 0;
    for (size_t i = 0; i < an.frames.size(); ++i)
    {
        const double t = static_cast<double>(i) * hopSec;
        if (t < startSec || t > endSec) continue;
        if (an.frames[i].voicing > 0.38f && an.frames[i].pitchMidi > 30.0f)
        {
            sum += an.frames[i].pitchMidi;
            ++count;
        }
    }
    return (count > 5) ? (sum / count) : 0.0;
}

} // namespace

int main()
{
    constexpr double sr = 48000.0;
    int failures = 0;

    auto assertCond = [&](bool cond, const std::string& msg)
    {
        if (cond) std::cout << "[PASS] " << msg << "\n";
        else { std::cerr << "[FAIL] " << msg << "\n"; ++failures; }
    };

    // TEST 1: Core Time Alignment Accuracy (3 mistimed syllables)
    {
        const int N = static_cast<int>(sr * 2.2);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        addVocalBurst(guide, sr, 0.30, 0.32, 220.0);
        addVocalBurst(guide, sr, 0.95, 0.32, 261.6);
        addVocalBurst(guide, sr, 1.55, 0.34, 293.7);

        addVocalBurst(dub, sr, 0.385, 0.32, 220.0); // +85ms late
        addVocalBurst(dub, sr, 0.880, 0.32, 261.6); // -70ms early
        addVocalBurst(dub, sr, 1.625, 0.34, 293.7); // +75ms late

        vox::AlignmentSettings cfg;
        cfg.smartAlign = true;
        cfg.alignmentRule = 1;
        cfg.maxTimingDiffMs = 0.0f;
        cfg.timingTightnessPct = 100.0f;
        cfg.maxShiftMs = 200.0f;
        cfg.warpSmoothMs = 25.0f;
        cfg.pitchMode = 0;

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        assertCond(res.stats.valid, "AlignmentEngine produced valid result");
        assertCond(checkFinite(res.alignedAudio), "Aligned audio strictly finite (zero NaN/Inf)");
        assertCond(!res.alignedEnergyDb.empty(), "Energy profile overlay data generated");

        const double err1Ms = std::abs(detectOnsetSec(res.alignedAudio, sr, 0.15, 0.60) - detectOnsetSec(guide, sr, 0.15, 0.60)) * 1000.0;
        const double err2Ms = std::abs(detectOnsetSec(res.alignedAudio, sr, 0.75, 1.25) - detectOnsetSec(guide, sr, 0.75, 1.25)) * 1000.0;
        const double err3Ms = std::abs(detectOnsetSec(res.alignedAudio, sr, 1.40, 1.95) - detectOnsetSec(guide, sr, 1.40, 1.95)) * 1000.0;

        assertCond(err1Ms < 18.0, "Syllable 1 (+85ms late) aligned within 18ms (err=" + std::to_string(err1Ms) + " ms)");
        assertCond(err2Ms < 18.0, "Syllable 2 (-70ms early) aligned within 18ms (err=" + std::to_string(err2Ms) + " ms)");
        assertCond(err3Ms < 18.0, "Syllable 3 (+75ms late) aligned within 18ms (err=" + std::to_string(err3Ms) + " ms)");
    }

    // TEST 2: SmartAlign Phrase-Island Matching (Guide has 3 phrases, Partial Dub only sings middle phrase!)
    {
        const int N = static_cast<int>(sr * 2.4);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        addVocalBurst(guide, sr, 0.25, 0.32, 220.0);
        addVocalBurst(guide, sr, 1.05, 0.35, 261.6);
        addVocalBurst(guide, sr, 1.80, 0.32, 293.7);

        // Partial Dub only has the middle phrase shifted +80 ms late
        addVocalBurst(dub, sr, 1.13, 0.35, 261.6);

        vox::AlignmentSettings cfg;
        cfg.smartAlign = true;
        cfg.maxTimingDiffMs = 0.0f;
        cfg.timingTightnessPct = 100.0f;
        cfg.maxShiftMs = 220.0f;
        cfg.warpSmoothMs = 24.0f;
        cfg.pitchMode = 0;

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        assertCond(checkFinite(res.alignedAudio), "SmartAlign partial dub strictly finite");
        assertCond(res.stats.matchedPhrases >= 1, "SmartAlign detected matched phrase island (matched=" + std::to_string(res.stats.matchedPhrases) + ")");
        const double errMidMs = std::abs(detectOnsetSec(res.alignedAudio, sr, 0.85, 1.45) - detectOnsetSec(guide, sr, 0.85, 1.45)) * 1000.0;
        assertCond(errMidMs < 20.0, "SmartAlign locked middle phrase across missing outer phrases (err=" + std::to_string(errMidMs) + " ms)");
    }

    // TEST 3: Max Timing Difference Deadband (20 ms offset stays untouched with 45 ms deadband; 95 ms offset gets pulled in!)
    {
        const int N = static_cast<int>(sr * 1.4);
        juce::AudioBuffer<float> guide(2, N), dubSmall(2, N), dubLarge(2, N);
        guide.clear();
        dubSmall.clear();
        dubLarge.clear();

        addVocalBurst(guide,    sr, 0.40,  0.40, 240.0);
        addVocalBurst(dubSmall, sr, 0.42,  0.40, 240.0); // +20 ms (inside 45 ms deadband)
        addVocalBurst(dubLarge, sr, 0.495, 0.40, 240.0); // +95 ms (outside 45 ms deadband)

        vox::AlignmentSettings cfg;
        cfg.smartAlign = true;
        cfg.maxTimingDiffMs = 45.0f;
        cfg.timingTightnessPct = 100.0f;
        cfg.warpSmoothMs = 20.0f;
        cfg.pitchMode = 0;

        auto resSmall = vox::AlignmentEngine::align(guide, dubSmall, sr, cfg);
        auto resLarge = vox::AlignmentEngine::align(guide, dubLarge, sr, cfg);

        const double gOn  = detectOnsetSec(guide, sr, 0.25, 0.70);
        const double sOn  = detectOnsetSec(resSmall.alignedAudio, sr, 0.25, 0.70);
        const double lOn  = detectOnsetSec(resLarge.alignedAudio, sr, 0.25, 0.70);

        const double smallOffsetMs = (sOn - gOn) * 1000.0;
        const double largeOffsetMs = (lOn - gOn) * 1000.0;

        assertCond(smallOffsetMs > 10.0 && smallOffsetMs < 32.0,
                   "Max Timing Diff deadband preserved small +20ms human feel (out=" + std::to_string(smallOffsetMs) + " ms)");
        assertCond(largeOffsetMs < 62.0,
                   "Max Timing Diff pulled large +95ms error back toward 45ms boundary (out=" + std::to_string(largeOffsetMs) + " ms)");
    }

    // TEST 4: Pitch Matching + Formant Preservation (Match All Mode 1: -2.0 st flat -> matched within 30 ct)
    {
        const int N = static_cast<int>(sr * 1.2);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        addVocalBurst(guide, sr, 0.15, 0.85, 220.0); // A3 (MIDI 57)
        addVocalBurst(dub,   sr, 0.15, 0.85, 196.0); // G3 (MIDI 55, -200 ct)

        vox::AlignmentSettings cfg;
        cfg.maxTimingDiffMs = 0.0f;
        cfg.timingTightnessPct = 100.0f;
        cfg.pitchMode = 1; // Match All to Guide
        cfg.maxPitchDiffCents = 0.0f;
        cfg.pitchTightnessPct = 100.0f;
        cfg.maxPitchShiftSt = 6.0f;
        cfg.formantPreserve = true;

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        assertCond(checkFinite(res.alignedAudio), "Pitch+Formant aligned audio strictly finite");

        const double avgMidi = measureAvgMidi(res.alignedAudio, sr, 0.35, 0.80);
        const double errCt = std::abs(avgMidi - vox::hzToMidi(220.0f)) * 100.0;
        assertCond(avgMidi > 40.0 && errCt < 30.0,
                   "Match All pulled -200ct flat vocal to Guide within 30ct (err=" + std::to_string(errCt) + " ct)");
    }

    // TEST 5: SmartPitch Mode 2 (Unison Only) vs Mode 3 (Unison + Auto-Tune Harmonies)
    {
        const int N = static_cast<int>(sr * 1.2);
        juce::AudioBuffer<float> guide(2, N), dubHarm(2, N);
        guide.clear();
        dubHarm.clear();

        // Guide = A3 (MIDI 57.0, 220 Hz)
        // Harmony Dub = flat Major 3rd at MIDI 60.65 (35 cents flat of C#4 = MIDI 61.0)
        const double guideHz = 220.0;
        const double flatHarmHz = 440.0 * std::pow(2.0, (60.65 - 69.0) / 12.0);
        addVocalBurst(guide,   sr, 0.15, 0.85, guideHz);
        addVocalBurst(dubHarm, sr, 0.15, 0.85, flatHarmHz);

        // Mode 2: SmartPitch Unison Only -> leaves the Major 3rd harmony untouched (~60.65), NEVER collapses to 57.0!
        vox::AlignmentSettings cfgUnisonOnly;
        cfgUnisonOnly.pitchMode = 2;
        cfgUnisonOnly.maxPitchDiffCents = 0.0f;
        cfgUnisonOnly.pitchTightnessPct = 100.0f;
        cfgUnisonOnly.maxPitchShiftSt = 6.0f;
        auto resU = vox::AlignmentEngine::align(guide, dubHarm, sr, cfgUnisonOnly);
        const double midiU = measureAvgMidi(resU.alignedAudio, sr, 0.35, 0.80);
        assertCond(std::abs(midiU - 60.65) < 0.25,
                   "SmartPitch Unison Only left Major-3rd harmony untouched (midi=" + std::to_string(midiU) + ")");

        // Mode 3: SmartPitch Unison + Tune Harmonies -> snaps flat 60.65 harmony cleanly to C#4 (61.0)!
        vox::AlignmentSettings cfgTuneHarm = cfgUnisonOnly;
        cfgTuneHarm.pitchMode = 3;
        auto resH = vox::AlignmentEngine::align(guide, dubHarm, sr, cfgTuneHarm);
        const double midiH = measureAvgMidi(resH.alignedAudio, sr, 0.35, 0.80);
        assertCond(std::abs(midiH - 61.0) < 0.25,
                   "SmartPitch Auto-Tune Harmonies snapped 60.65 flat 3rd to 61.0 without collapsing to unison (midi=" + std::to_string(midiH) + ")");
    }

    // TEST 6: Protected Regions (Timing Protection + Pitch-Only Protection!)
    {
        const int N = static_cast<int>(sr * 1.4);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        addVocalBurst(guide, sr, 0.40, 0.45, 220.0); // A3 (57.0)
        addVocalBurst(dub,   sr, 0.50, 0.45, 196.0); // +100ms late AND -200ct flat (55.0)

        // ProtectMode::Both preserves original timing AND original pitch!
        vox::AlignmentSettings cfg;
        cfg.maxTimingDiffMs = 0.0f;
        cfg.timingTightnessPct = 100.0f;
        cfg.pitchMode = 1;
        cfg.maxPitchDiffCents = 0.0f;
        cfg.pitchTightnessPct = 100.0f;
        cfg.protectedRegions.push_back({ 0.25, 1.10, vox::ProtectMode::Both });

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        const double timeDiffMs = std::abs(detectOnsetSec(res.alignedAudio, sr, 0.25, 0.90) - detectOnsetSec(dub, sr, 0.25, 0.90)) * 1000.0;
        const double midiProt = measureAvgMidi(res.alignedAudio, sr, 0.62, 0.85);
        assertCond(timeDiffMs < 15.0,
                   "Protected Area (Both) preserved original timing (diff=" + std::to_string(timeDiffMs) + " ms)");
        assertCond(std::abs(midiProt - 55.0) < 0.35,
                   "Protected Area (Both) preserved original -200ct pitch (midi=" + std::to_string(midiProt) + ")");
    }

    // TEST 7: Sync Point Conflict Validation (crossed pins flagged invalid!)
    {
        const int N = static_cast<int>(sr * 1.5);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();
        addVocalBurst(guide, sr, 0.25, 0.90, 220.0);
        addVocalBurst(dub,   sr, 0.25, 0.90, 220.0);

        vox::AlignmentSettings cfg;
        cfg.pitchMode = 0;
        cfg.syncPoints.push_back({ 0.40, 0.70, true });
        cfg.syncPoints.push_back({ 0.80, 0.50, true }); // Crossed! dubTime goes backwards!

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        assertCond(res.stats.invalidSyncPins >= 1,
                   "Sync Point validation detected crossed pin conflict (invalid=" + std::to_string(res.stats.invalidSyncPins) + ")");
        assertCond(checkFinite(res.alignedAudio), "Output remains strictly finite even with conflicting Sync Pins");
    }

    // TEST 8: VoxLockLinkHub Cross-Track Bridge & Sample-Accurate DAW Timeline Alignment
    {
        auto& hub = vox::VoxLockLinkHub::instance();
        hub.resetMemoryForTests();

        // Build a 1-second Guide with an impulse burst at sample 2400
        juce::AudioBuffer<float> gBuf(2, 48000);
        gBuf.clear();
        gBuf.setSample(0, 2400, 0.85f);
        gBuf.setSample(1, 2400, 0.85f);
        auto gAn = vox::FeatureAnalyzer::analyze(gBuf, sr);

        // Publish Guide captured starting at DAW sample 100500
        hub.publishGuide(gBuf, gAn, sr, 100500, true, "Test Lead");
        assertCond(hub.hasPublishedGuide(), "VoxLockLinkHub reports published Guide available");

        vox::SharedGuidePayload fetched;
        const bool okFetch = hub.fetchGuide(0, fetched);
        assertCond(okFetch && fetched.audio != nullptr && fetched.hostStartSample == 100500,
                   "VoxLockLinkHub fetched Guide payload with exact DAW hostStartSample");

        // Case A: Dub started 500 samples EARLIER (at 100000) -> Guide impulse at 2400 must land at 2400 + 500 = 2900!
        auto alignedA = vox::VoxLockLinkHub::alignBufferToTimelineOrigin(*fetched.audio, fetched.hostStartSample, 100000, 48000);
        assertCond(std::abs(alignedA.getSample(0, 2900) - 0.85f) < 1e-4f && std::abs(alignedA.getSample(0, 2400)) < 1e-5f,
                   "VoxLockLinkHub positive timeline offset aligned Guide impulse sample-accurately (+500 samples)");

        // Case B: Dub started 400 samples LATER (at 100900) -> Guide impulse at 2400 must land at 2400 - 400 = 2000!
        auto alignedB = vox::VoxLockLinkHub::alignBufferToTimelineOrigin(*fetched.audio, fetched.hostStartSample, 100900, 48000);
        assertCond(std::abs(alignedB.getSample(0, 2000) - 0.85f) < 1e-4f && std::abs(alignedB.getSample(0, 2400)) < 1e-5f,
                   "VoxLockLinkHub negative timeline offset aligned Guide impulse sample-accurately (-400 samples)");
    }

    // TEST 9: Multi-Clip DAW Timeline Auto-Slot Allocation & Playhead Clip Following
    {
        std::array<vox::TimelineRegionSpan, 12> spans {};
        const int64_t s10 = static_cast<int64_t>(10.0 * sr);
        const int64_t s20 = static_cast<int64_t>(20.0 * sr);
        const int64_t s45 = static_cast<int64_t>(45.0 * sr);
        const int64_t s15 = static_cast<int64_t>(15.0 * sr);

        // First capture (Verse 1: 10s..20s) -> Slot 0
        const int slotA = vox::chooseSlotIndexForCapture(spans.data(), 12, 0, s10, s10, true);
        assertCond(slotA == 0, "Multi-clip capture #1 allocated Slot 0 (Verse 1: 10s..20s)");
        spans[0] = { s10, s10, true };

        // Second capture later in song (Chorus 1: 45s..60s) -> must allocate Slot 1 without overwriting Slot 0!
        const int slotB = vox::chooseSlotIndexForCapture(spans.data(), 12, 0, s45, s15, true);
        assertCond(slotB == 1, "Multi-clip capture #2 allocated Slot 1 (Chorus 1: 45s..60s) preserving Slot 0");
        spans[1] = { s45, s15, true };

        // Re-capturing overlapping Verse 1 (11s..19s) -> updates Slot 0 in-place (>=40% overlap)
        const int slotRe = vox::chooseSlotIndexForCapture(spans.data(), 12, 1, static_cast<int64_t>(11.0 * sr), static_cast<int64_t>(8.0 * sr), true);
        assertCond(slotRe == 0, "Re-capturing overlapping Verse 1 reused Slot 0 in-place");

        // DAW playhead jumps back to 12.5s (inside Verse 1) -> selects Slot 0!
        const int64_t preRoll = static_cast<int64_t>(1.5 * sr);
        const int matchVerse = vox::findClipIndexForHostSample(spans.data(), 12, static_cast<int64_t>(12.5 * sr), preRoll);
        assertCond(matchVerse == 0, "DAW playhead jumping back to 12.5s switched to Verse 1 (Slot 0)");

        // DAW playhead moves to 50.0s (inside Chorus 1) -> selects Slot 1!
        const int matchChorus = vox::findClipIndexForHostSample(spans.data(), 12, static_cast<int64_t>(50.0 * sr), preRoll);
        assertCond(matchChorus == 1, "DAW playhead moving to 50.0s switched to Chorus 1 (Slot 1)");

        // DAW playhead stopped 0.8s before Verse 1 (9.2s) -> previews upcoming Slot 0 within 1.5s pre-roll!
        const int matchPre = vox::findClipIndexForHostSample(spans.data(), 12, static_cast<int64_t>(9.2 * sr), preRoll);
        assertCond(matchPre == 0, "DAW playhead stopped 0.8s before Verse 1 previewed upcoming Slot 0");

        // DAW playhead far away in empty silence (30.0s) -> returns -1 (no spurious jump)
        const int matchGap = vox::findClipIndexForHostSample(spans.data(), 12, static_cast<int64_t>(30.0 * sr), preRoll);
        assertCond(matchGap == -1, "DAW playhead in empty gap (30.0s) returned -1 (no spurious clip switch)");
        (void) s20;
    }

    // TEST 10: GitHub UpdateChecker SemVer comparison
    {
        assertCond(vox::UpdateChecker::isNewerVersion("v2.3.0", "2.2.0"),  "UpdateChecker: v2.3.0 > 2.2.0");
        assertCond(vox::UpdateChecker::isNewerVersion("v2.2.1", "2.2.0"),  "UpdateChecker: v2.2.1 > 2.2.0");
        assertCond(!vox::UpdateChecker::isNewerVersion("v2.2.0", "2.2.0"), "UpdateChecker: v2.2.0 == 2.2.0 (not newer)");
        assertCond(!vox::UpdateChecker::isNewerVersion("v2.1.2", "2.2.0"), "UpdateChecker: v2.1.2 < 2.2.0");
    }

    std::cout << (failures == 0 ? "ALL VOXLOCK 2.2 DSP, MULTI-CLIP & LINK TESTS PASSED!\n" : "VOXLOCK 2.2 TESTS FAILED: " + std::to_string(failures) + "\n");
    return failures;
}
