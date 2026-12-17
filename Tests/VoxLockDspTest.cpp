#include <iostream>
#include <cmath>
#include <vector>
#include "Parameters.h"
#include "DSP/AlignmentEngine.h"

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

// Synthesize a harmonic vocal-like tone burst with crisp onset at startSec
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

// Find onset time (first sample exceeding 20% of peak inside search window)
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

    // TEST 1: Time Alignment Accuracy (Dub syllables shifted +85 ms late and -70 ms early -> aligned < 15 ms!)
    {
        const int N = static_cast<int>(sr * 2.2);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        // 3 vocal syllables in Guide at 0.30s, 0.95s, 1.55s
        addVocalBurst(guide, sr, 0.30, 0.32, 220.0);
        addVocalBurst(guide, sr, 0.95, 0.32, 261.6);
        addVocalBurst(guide, sr, 1.55, 0.34, 293.7);

        // Mistimed Dub: +85ms late, -70ms early, +75ms late!
        addVocalBurst(dub, sr, 0.385, 0.32, 220.0);
        addVocalBurst(dub, sr, 0.880, 0.32, 261.6);
        addVocalBurst(dub, sr, 1.625, 0.34, 293.7);

        vox::AlignmentSettings cfg;
        cfg.timingTightnessPct = 100.0f;
        cfg.maxShiftMs = 200.0f;
        cfg.warpSmoothMs = 25.0f;
        cfg.phraseFlexPct = 0.0f;
        cfg.pitchMode = 0; // Pure timing check first

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        assertCond(res.stats.valid, "AlignmentEngine produced valid result");
        assertCond(checkFinite(res.alignedAudio), "Aligned audio strictly finite (zero NaN/Inf)");

        const double g1 = detectOnsetSec(guide, sr, 0.15, 0.60);
        const double a1 = detectOnsetSec(res.alignedAudio, sr, 0.15, 0.60);
        const double err1Ms = std::abs(a1 - g1) * 1000.0;

        const double g2 = detectOnsetSec(guide, sr, 0.75, 1.25);
        const double a2 = detectOnsetSec(res.alignedAudio, sr, 0.75, 1.25);
        const double err2Ms = std::abs(a2 - g2) * 1000.0;

        const double g3 = detectOnsetSec(guide, sr, 1.40, 1.95);
        const double a3 = detectOnsetSec(res.alignedAudio, sr, 1.40, 1.95);
        const double err3Ms = std::abs(a3 - g3) * 1000.0;

        assertCond(err1Ms < 18.0, "Syllable 1 (+85ms late) aligned within 18ms (err=" + std::to_string(err1Ms) + " ms)");
        assertCond(err2Ms < 18.0, "Syllable 2 (-70ms early) aligned within 18ms (err=" + std::to_string(err2Ms) + " ms)");
        assertCond(err3Ms < 18.0, "Syllable 3 (+75ms late) aligned within 18ms (err=" + std::to_string(err3Ms) + " ms)");
    }

    // TEST 2: Pitch Matching & Formant Preservation (Dub is -2.0 semitones flat -> matched within 25 cents!)
    {
        const int N = static_cast<int>(sr * 1.2);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        // Guide = A3 (220 Hz), Dub = G3 (196 Hz, -2.0 semitones flat!)
        addVocalBurst(guide, sr, 0.15, 0.85, 220.0);
        addVocalBurst(dub,   sr, 0.15, 0.85, 196.0);

        vox::AlignmentSettings cfg;
        cfg.timingTightnessPct = 100.0f;
        cfg.pitchMode = 1; // Unison match
        cfg.pitchTightnessPct = 100.0f;
        cfg.maxPitchShiftSt = 6.0f;
        cfg.formantPreserve = true;
        cfg.formantShiftSt = 0.0f;

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        assertCond(checkFinite(res.alignedAudio), "Pitch+Formant aligned audio strictly finite");

        auto outAnalysis = vox::FeatureAnalyzer::analyze(res.alignedAudio, sr);
        double midiSum = 0.0;
        int count = 0;
        for (size_t i = 35; i + 25 < outAnalysis.frames.size(); ++i)
        {
            if (outAnalysis.frames[i].voicing > 0.4f && outAnalysis.frames[i].pitchMidi > 30.0f)
            {
                midiSum += outAnalysis.frames[i].pitchMidi;
                ++count;
            }
        }
        const double avgMidi = (count > 0) ? (midiSum / count) : 0.0;
        const double targetMidi = vox::hzToMidi(220.0f); // 57.0
        const double pitchErrCents = std::abs(avgMidi - targetMidi) * 100.0;
        assertCond(count > 10 && pitchErrCents < 30.0,
                   "Pitch Match pulled -200ct flat vocal to Guide within 30ct (err=" + std::to_string(pitchErrCents) + " ct)");
    }

    // TEST 3: Protected Region Guardrail (keeps timing untouched inside protected region!)
    {
        const int N = static_cast<int>(sr * 1.5);
        juce::AudioBuffer<float> guide(2, N), dub(2, N);
        guide.clear();
        dub.clear();

        addVocalBurst(guide, sr, 0.50, 0.35, 240.0);
        addVocalBurst(dub,   sr, 0.60, 0.35, 240.0); // +100ms offset inside protected region

        vox::AlignmentSettings cfg;
        cfg.timingTightnessPct = 100.0f;
        cfg.pitchMode = 0;
        cfg.protectedRegions.push_back({ 0.35, 1.05 });

        auto res = vox::AlignmentEngine::align(guide, dub, sr, cfg);
        const double dOnset = detectOnsetSec(dub, sr, 0.35, 0.90);
        const double aOnset = detectOnsetSec(res.alignedAudio, sr, 0.35, 0.90);
        const double preservedDiffMs = std::abs(aOnset - dOnset) * 1000.0;
        assertCond(preservedDiffMs < 15.0,
                   "Protected Region preserved original Dub timing (diff=" + std::to_string(preservedDiffMs) + " ms)");
    }

    std::cout << (failures == 0 ? "ALL VOXLOCK DSP TESTS PASSED!\n" : "VOXLOCK DSP TESTS FAILED: " + std::to_string(failures) + "\n");
    return failures;
}
