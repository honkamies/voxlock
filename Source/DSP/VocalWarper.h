#pragma once

#include "AlignmentTypes.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

namespace vox
{

// High-Quality Vocal Resynthesis Engine:
// - Stereo-linked WSOLA (Waveform Similarity Overlap-Add) for phase-coherent, crisp time-warping
// - Cubic-interpolated grain resampling for pitch matching & harmony transposition
// - Real-cepstrum spectral envelope lifter for Formant Preservation & Formant Shifting
class VocalWarper
{
public:
    struct PitchPlan
    {
        std::vector<float> shiftSt;       // Per-guide-frame pitch shift in semitones
        std::vector<float> alignedMidi;   // Resulting aligned pitch curve (for UI display)
        float avgAbsPitchShiftCents = 0.0f;
    };

    static PitchPlan computePitchPlan(const AnalysisTrack& guide,
                                      const AnalysisTrack& dub,
                                      const std::vector<double>& warpDubSample,
                                      const AlignmentSettings& settings)
    {
        PitchPlan plan;
        const size_t Ng = guide.frames.size();
        const size_t Nd = dub.frames.size();
        plan.shiftSt.assign(Ng, 0.0f);
        plan.alignedMidi.assign(Ng, 0.0f);
        if (Ng == 0 || Nd == 0)
            return plan;

        const double hop = static_cast<double>(dub.hopSamples);
        const float pitchTight  = juce::jlimit(0.0f, 1.0f, settings.pitchTightnessPct * 0.01f);
        const float maxSt       = juce::jlimit(0.5f, 12.0f, settings.maxPitchShiftSt);
        const float deadbandSt  = juce::jlimit(0.0f, 1.0f, settings.maxPitchDiffCents * 0.01f);

        auto applyDeadband = [deadbandSt](float diffSt) noexcept -> float
        {
            if (std::abs(diffSt) <= deadbandSt)
                return 0.0f;
            return (diffSt > 0.0f ? 1.0f : -1.0f) * (std::abs(diffSt) - deadbandSt);
        };

        std::vector<float> rawShift(Ng, 0.0f);
        std::vector<float> voiceWeight(Ng, 0.0f);

        for (size_t i = 0; i < Ng; ++i)
        {
            const double dFrameExact = warpDubSample[i] / juce::jmax(1.0, hop);
            const size_t dIdx = static_cast<size_t>(juce::jlimit(0, static_cast<int>(Nd) - 1,
                                    static_cast<int>(std::round(dFrameExact))));

            const auto& gf = guide.frames[i];
            const auto& df = dub.frames[dIdx];

            if (df.voicing > 0.30f && df.pitchMidi > 20.0f)
                plan.alignedMidi[i] = df.pitchMidi;

            if (settings.pitchMode == 0)
            {
                rawShift[i] = 0.0f;
                continue;
            }

            if (df.voicing > 0.35f && df.pitchMidi > 20.0f)
            {
                float targetDelta = 0.0f;
                const bool guideVoiced = (gf.voicing > 0.35f && gf.pitchMidi > 20.0f);

                if (settings.pitchMode == 1) // Match All to Guide
                {
                    if (guideVoiced)
                    {
                        float diff = gf.pitchMidi - df.pitchMidi;
                        while (diff > 6.5f)  diff -= 12.0f;
                        while (diff < -6.5f) diff += 12.0f;
                        targetDelta = applyDeadband(diff) * pitchTight + settings.transposeSt;
                    }
                    else
                    {
                        targetDelta = settings.transposeSt;
                    }
                }
                else if (settings.pitchMode == 2) // SmartPitch: Unison Only (leaves 3rd/5th/octave harmonies untouched!)
                {
                    if (guideVoiced)
                    {
                        const float rawDiff = gf.pitchMidi - df.pitchMidi;
                        if (std::abs(rawDiff) <= 1.85f)
                            targetDelta = applyDeadband(rawDiff) * pitchTight + settings.transposeSt;
                        else
                            targetDelta = settings.transposeSt; // Harmony note! Leave untouched!
                    }
                    else
                    {
                        targetDelta = settings.transposeSt;
                    }
                }
                else // Mode 3: SmartPitch: Unison + Auto-Tune Harmonies!
                {
                    if (guideVoiced && std::abs(gf.pitchMidi - df.pitchMidi) <= 1.85f)
                    {
                        // Unison -> match Guide
                        targetDelta = applyDeadband(gf.pitchMidi - df.pitchMidi) * pitchTight + settings.transposeSt;
                    }
                    else
                    {
                        // Non-unison harmony -> auto-tune cleanly to nearest chromatic semitone!
                        const float nearestSemitone = std::round(df.pitchMidi);
                        const float tuneDiff = nearestSemitone - df.pitchMidi;
                        targetDelta = applyDeadband(tuneDiff) * pitchTight + settings.transposeSt;
                    }
                }

                rawShift[i] = juce::jlimit(-maxSt, maxSt, targetDelta);
                voiceWeight[i] = juce::jmin(1.0f, df.voicing);
            }
        }

        // Apply Pitch Protected Regions (mode == Both || mode == PitchOnly) with smooth 40 ms raised-cosine slopes!
        if (!settings.protectedRegions.empty())
        {
            const double fadeSec = 0.040;
            for (size_t i = 0; i < Ng; ++i)
            {
                const double tSec = guide.frameToSec(i);
                double keepFactor = 1.0;
                for (const auto& reg : settings.protectedRegions)
                {
                    if (reg.mode == ProtectMode::TimingOnly) continue;
                    const double rStart = juce::jmin(reg.startSec, reg.endSec);
                    const double rEnd   = juce::jmax(reg.startSec, reg.endSec);
                    if (rEnd - rStart < 0.01) continue;

                    if (tSec >= rStart && tSec <= rEnd)
                    {
                        keepFactor = 0.0;
                        break;
                    }
                    else if (tSec >= rStart - fadeSec && tSec < rStart)
                    {
                        const double u = (rStart - tSec) / fadeSec;
                        keepFactor = juce::jmin(keepFactor, 0.5 - 0.5 * std::cos(juce::MathConstants<double>::pi * u));
                    }
                    else if (tSec > rEnd && tSec <= rEnd + fadeSec)
                    {
                        const double u = (tSec - rEnd) / fadeSec;
                        keepFactor = juce::jmin(keepFactor, 0.5 - 0.5 * std::cos(juce::MathConstants<double>::pi * u));
                    }
                }
                rawShift[i] *= static_cast<float>(keepFactor);
            }
        }

        // Smooth pitch shift curve over ~50 ms to avoid steps across voiced notes
        double sumAbsCents = 0.0;
        int voicedCount = 0;
        for (size_t i = 0; i < Ng; ++i)
        {
            float num = 0.0f;
            float den = 0.0f;
            for (int k = -2; k <= 2; ++k)
            {
                const int idx = juce::jlimit(0, static_cast<int>(Ng) - 1, static_cast<int>(i) + k);
                const float w = (k == 0 ? 1.0f : (std::abs(k) == 1 ? 0.65f : 0.3f)) * (0.15f + voiceWeight[static_cast<size_t>(idx)]);
                num += rawShift[static_cast<size_t>(idx)] * w;
                den += w;
            }
            const float smoothed = (den > 1.0e-5f) ? (num / den) : 0.0f;
            plan.shiftSt[i] = smoothed * (voiceWeight[i] > 0.25f ? 1.0f : 0.0f);

            if (plan.alignedMidi[i] > 20.0f)
            {
                plan.alignedMidi[i] += plan.shiftSt[i];
                sumAbsCents += std::abs(plan.shiftSt[i]) * 100.0;
                ++voicedCount;
            }
        }

        plan.avgAbsPitchShiftCents = (voicedCount > 0)
            ? static_cast<float>(sumAbsCents / static_cast<double>(voicedCount))
            : 0.0f;
        return plan;
    }

    static juce::AudioBuffer<float> renderAligned(const juce::AudioBuffer<float>& dubAudio,
                                                  double sampleRate,
                                                  int targetNumSamples,
                                                  int hopSamples,
                                                  const std::vector<double>& warpDubSample,
                                                  const std::vector<float>& pitchShiftSt,
                                                  bool formantPreserve,
                                                  float formantShiftSt)
    {
        const int numCh = juce::jmax(1, dubAudio.getNumChannels());
        const int dubLen = dubAudio.getNumSamples();
        const int outLen = juce::jmax(1, targetNumSamples);

        juce::AudioBuffer<float> output(numCh, outLen);
        output.clear();
        if (dubLen <= 0 || warpDubSample.empty())
            return output;

        // Mono sum of Dub for fast stereo-linked WSOLA cross-correlation
        std::vector<float> dubMono(static_cast<size_t>(dubLen), 0.0f);
        const float chScale = 1.0f / static_cast<float>(numCh);
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* s = dubAudio.getReadPointer(ch);
            for (int i = 0; i < dubLen; ++i)
                dubMono[static_cast<size_t>(i)] += s[i] * chScale;
        }

        // WSOLA parameters: ~32 ms Hann grain, 50% overlap (exact COLA), ±8 ms correlation search
        int winSize = static_cast<int>(std::round(0.032 * sampleRate));
        winSize = juce::jlimit(512, 2048, winSize & ~1); // even integer <= 2048
        const int synHop    = winSize / 2;
        const int searchRad = juce::jlimit(64, 512, static_cast<int>(std::round(0.008 * sampleRate)));

        // Periodic Hann window (sums to exactly 1.0 at 50% overlap!)
        std::vector<float> hann(static_cast<size_t>(winSize), 0.0f);
        for (int i = 0; i < winSize; ++i)
            hann[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * static_cast<float>(i) / static_cast<float>(winSize)));

        // FFT & buffers for cepstral formant correction (only invoked when pitch/formant shift active)
        constexpr int fftOrder = 11;
        constexpr int fftSize  = 1 << fftOrder; // 2048
        juce::dsp::FFT formantFft(fftOrder);
        std::vector<std::complex<float>> specComplex(static_cast<size_t>(fftSize));
        std::vector<std::complex<float>> timeComplex(static_cast<size_t>(fftSize));
        std::vector<std::complex<float>> cepIn(static_cast<size_t>(fftSize));
        std::vector<std::complex<float>> cepOut(static_cast<size_t>(fftSize));
        std::vector<float> envLogMag(static_cast<size_t>(fftSize / 2 + 1), 0.0f);

        std::vector<float> grain(static_cast<size_t>(winSize), 0.0f);
        std::vector<float> normWeights(static_cast<size_t>(outLen), 0.0f);

        auto lookupWarpSample = [&](double outSampleCenter) -> double
        {
            const double fExact = outSampleCenter / static_cast<double>(juce::jmax(1, hopSamples));
            const int maxIdx = static_cast<int>(warpDubSample.size()) - 1;
            const int i0 = juce::jlimit(0, maxIdx, static_cast<int>(std::floor(fExact)));
            const int i1 = juce::jlimit(0, maxIdx, i0 + 1);
            const double frac = juce::jlimit(0.0, 1.0, fExact - static_cast<double>(i0));
            return warpDubSample[static_cast<size_t>(i0)] * (1.0 - frac) + warpDubSample[static_cast<size_t>(i1)] * frac;
        };

        auto lookupPitchSt = [&](double outSampleCenter) -> float
        {
            if (pitchShiftSt.empty()) return 0.0f;
            const double fExact = outSampleCenter / static_cast<double>(juce::jmax(1, hopSamples));
            const int maxIdx = static_cast<int>(pitchShiftSt.size()) - 1;
            const int i0 = juce::jlimit(0, maxIdx, static_cast<int>(std::floor(fExact)));
            const int i1 = juce::jlimit(0, maxIdx, i0 + 1);
            const float frac = static_cast<float>(juce::jlimit(0.0, 1.0, fExact - static_cast<double>(i0)));
            return pitchShiftSt[static_cast<size_t>(i0)] * (1.0f - frac) + pitchShiftSt[static_cast<size_t>(i1)] * frac;
        };

        // Catmull-Rom 4-point cubic interpolation sample reader
        auto readCubic = [](const float* data, int len, double pos) noexcept -> float
        {
            const int i1 = static_cast<int>(std::floor(pos));
            if (i1 < -1 || i1 >= len + 1) return 0.0f;
            const float t = static_cast<float>(pos - static_cast<double>(i1));

            auto at = [data, len](int idx) noexcept -> float
            {
                return (idx >= 0 && idx < len) ? data[idx] : 0.0f;
            };

            const float y0 = at(i1 - 1);
            const float y1 = at(i1);
            const float y2 = at(i1 + 1);
            const float y3 = at(i1 + 2);

            const float a0 = -0.5f * y0 + 1.5f * y1 - 1.5f * y2 + 0.5f * y3;
            const float a1 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float a2 = -0.5f * y0 + 0.5f * y2;
            const float a3 = y1;
            return ((a0 * t + a1) * t + a2) * t + a3;
        };

        // Natural continuation reference buffer from previous placed grain
        std::vector<float> naturalRef(static_cast<size_t>(winSize), 0.0f);
        bool hasPrevGrain = false;
        double prevStartSample = 0.0;
        double prevPitchRatio  = 1.0;

        for (int outStart = 0; outStart < outLen; outStart += synHop)
        {
            const double outCenter = static_cast<double>(outStart) + 0.5 * static_cast<double>(winSize);
            const double targetCenter = lookupWarpSample(outCenter);
            const float pSt = lookupPitchSt(outCenter);
            const double pitchRatio = std::pow(2.0, static_cast<double>(pSt) / 12.0);
            const double nominalStart = targetCenter - 0.5 * static_cast<double>(winSize) * pitchRatio;

            double chosenStart = nominalStart;

            // WSOLA phase-locking search against natural continuation of previous grain
            if (hasPrevGrain)
            {
                const double natStart = prevStartSample + static_cast<double>(synHop) * prevPitchRatio;
                // Extract natural continuation reference at current pitch ratio (stride 2 for speed)
                double refEnergy = 1.0e-9;
                for (int i = 0; i < winSize; i += 2)
                {
                    const double pos = natStart + static_cast<double>(i) * prevPitchRatio;
                    const float s = readCubic(dubMono.data(), dubLen, pos);
                    naturalRef[static_cast<size_t>(i)] = s;
                    refEnergy += static_cast<double>(s) * static_cast<double>(s);
                }

                if (refEnergy > 1.0e-6)
                {
                    int bestDelta = 0;
                    double bestScore = -1.0e18;

                    // Coarse-to-fine search (step 2 then ±2 fine refinement)
                    for (int delta = -searchRad; delta <= searchRad; delta += 2)
                    {
                        const double candStart = nominalStart + static_cast<double>(delta);
                        double cross = 0.0;
                        double candEnergy = 1.0e-9;
                        for (int i = 0; i < winSize; i += 2)
                        {
                            const double pos = candStart + static_cast<double>(i) * pitchRatio;
                            const float s = readCubic(dubMono.data(), dubLen, pos);
                            cross += static_cast<double>(naturalRef[static_cast<size_t>(i)]) * static_cast<double>(s);
                            candEnergy += static_cast<double>(s) * static_cast<double>(s);
                        }
                        // Slight preference toward zero offset when correlation is tied
                        const double score = cross / std::sqrt(refEnergy * candEnergy)
                                           - 0.00008 * static_cast<double>(std::abs(delta));
                        if (score > bestScore)
                        {
                            bestScore = score;
                            bestDelta = delta;
                        }
                    }

                    // Fine ±2 sample refinement
                    for (int delta = bestDelta - 2; delta <= bestDelta + 2; ++delta)
                    {
                        const double candStart = nominalStart + static_cast<double>(delta);
                        double cross = 0.0;
                        double candEnergy = 1.0e-9;
                        for (int i = 0; i < winSize; i += 2)
                        {
                            const double pos = candStart + static_cast<double>(i) * pitchRatio;
                            const float s = readCubic(dubMono.data(), dubLen, pos);
                            cross += static_cast<double>(naturalRef[static_cast<size_t>(i)]) * static_cast<double>(s);
                            candEnergy += static_cast<double>(s) * static_cast<double>(s);
                        }
                        const double score = cross / std::sqrt(refEnergy * candEnergy);
                        if (score > bestScore)
                        {
                            bestScore = score;
                            bestDelta = delta;
                        }
                    }

                    chosenStart = nominalStart + static_cast<double>(bestDelta);
                }
            }

            // Compute net formant correction ratio
            const double desiredFormantRatio = std::pow(2.0, static_cast<double>(formantShiftSt) / 12.0)
                                             * (formantPreserve ? 1.0 : pitchRatio);
            const double formantCorr = desiredFormantRatio / juce::jmax(0.25, pitchRatio);
            const bool applyFormantShaping = (std::abs(formantCorr - 1.0) > 0.015);

            // Synthesize each stereo channel with identical chosenStart (perfect stereo phase lock!)
            for (int ch = 0; ch < numCh; ++ch)
            {
                const float* src = dubAudio.getReadPointer(ch);
                for (int i = 0; i < winSize; ++i)
                {
                    const double pos = chosenStart + static_cast<double>(i) * pitchRatio;
                    grain[static_cast<size_t>(i)] = readCubic(src, dubLen, pos);
                }

                if (applyFormantShaping)
                {
                    applyCepstralFormantWarp(grain, hann, winSize, formantCorr,
                                             formantFft, fftSize, timeComplex, specComplex, cepIn, cepOut, envLogMag);
                }

                float* dst = output.getWritePointer(ch);
                for (int i = 0; i < winSize; ++i)
                {
                    const int oi = outStart + i;
                    if (oi >= outLen) break;
                    dst[oi] += grain[static_cast<size_t>(i)] * hann[static_cast<size_t>(i)];
                }
            }

            for (int i = 0; i < winSize; ++i)
            {
                const int oi = outStart + i;
                if (oi >= outLen) break;
                normWeights[static_cast<size_t>(oi)] += hann[static_cast<size_t>(i)];
            }

            prevStartSample = chosenStart;
            prevPitchRatio  = pitchRatio;
            hasPrevGrain    = true;
        }

        // Exact overlap-add normalization + soft safety guard
        for (int ch = 0; ch < numCh; ++ch)
        {
            float* dst = output.getWritePointer(ch);
            for (int i = 0; i < outLen; ++i)
            {
                const float w = normWeights[static_cast<size_t>(i)];
                float s = (w > 1.0e-4f) ? (dst[i] / w) : 0.0f;
                if (!std::isfinite(s)) s = 0.0f;
                dst[i] = juce::jlimit(-2.0f, 2.0f, s);
            }
        }

        return output;
    }

private:
    static void applyCepstralFormantWarp(std::vector<float>& grain,
                                         const std::vector<float>& hann,
                                         int winSize,
                                         double formantCorr,
                                         juce::dsp::FFT& fft,
                                         int fftSize,
                                         std::vector<std::complex<float>>& timeC,
                                         std::vector<std::complex<float>>& specC,
                                         std::vector<std::complex<float>>& cepIn,
                                         std::vector<std::complex<float>>& cepOut,
                                         std::vector<float>& envLogMag)
    {
        const int halfBins = fftSize / 2;
        std::fill(timeC.begin(), timeC.end(), std::complex<float>(0.0f, 0.0f));

        // Windowed analysis grain into FFT
        for (int i = 0; i < winSize; ++i)
            timeC[static_cast<size_t>(i)] = std::complex<float>(grain[static_cast<size_t>(i)] * hann[static_cast<size_t>(i)], 0.0f);

        fft.perform(timeC.data(), specC.data(), false);

        // Log-magnitude spectrum -> real cepstrum via complex symmetric IFFT -> low-quefrency lifter -> FFT
        std::fill(cepIn.begin(), cepIn.end(), std::complex<float>(0.0f, 0.0f));
        for (int k = 0; k <= halfBins; ++k)
        {
            const float mag = std::abs(specC[static_cast<size_t>(k)]);
            const float lm  = std::log(juce::jmax(1.0e-5f, mag));
            cepIn[static_cast<size_t>(k)] = std::complex<float>(lm, 0.0f);
            if (k > 0 && k < halfBins)
                cepIn[static_cast<size_t>(fftSize - k)] = std::complex<float>(lm, 0.0f);
        }

        fft.perform(cepIn.data(), cepOut.data(), true);

        // Low-quefrency lifter (order ~36 smoothly captures vocal tract F1/F2/F3 formants)
        constexpr int lifterOrder = 36;
        for (int q = lifterOrder; q <= fftSize - lifterOrder; ++q)
            cepOut[static_cast<size_t>(q)] = std::complex<float>(0.0f, 0.0f);
        for (int q = lifterOrder - 6; q < lifterOrder; ++q)
        {
            const float t = static_cast<float>(lifterOrder - q) / 6.0f;
            const float w = 0.5f * (1.0f - std::cos(juce::MathConstants<float>::pi * t));
            cepOut[static_cast<size_t>(q)] *= w;
            cepOut[static_cast<size_t>(fftSize - q)] *= w;
        }

        // Back to smooth log spectral envelope (exact unity scale since inverse + forward cancel 1/N)
        fft.perform(cepOut.data(), cepIn.data(), false);
        for (int k = 0; k <= halfBins; ++k)
            envLogMag[static_cast<size_t>(k)] = cepIn[static_cast<size_t>(k)].real();

        // Apply formant envelope warp ratio: G(k) = exp(env(k / formantCorr) - env(k))
        const float invCorr = static_cast<float>(1.0 / juce::jlimit(0.4, 2.5, formantCorr));
        for (int k = 1; k < halfBins; ++k)
        {
            const float srcBin = juce::jlimit(0.0f, static_cast<float>(halfBins - 1), static_cast<float>(k) * invCorr);
            const int b0 = static_cast<int>(srcBin);
            const int b1 = juce::jmin(halfBins, b0 + 1);
            const float frac = srcBin - static_cast<float>(b0);
            const float targetEnv = envLogMag[static_cast<size_t>(b0)] * (1.0f - frac)
                                  + envLogMag[static_cast<size_t>(b1)] * frac;

            const float diffLog = juce::jlimit(-2.0f, 2.0f, targetEnv - envLogMag[static_cast<size_t>(k)]); // clamp ~ ±17 dB
            const float gain = std::exp(diffLog);
            specC[static_cast<size_t>(k)] *= gain;
            specC[static_cast<size_t>(fftSize - k)] *= gain;
        }

        // Inverse FFT back to time domain
        fft.perform(specC.data(), timeC.data(), true);

        // Normalize back (remove analysis Hann gently within core, keeping smooth grain amplitude)
        for (int i = 0; i < winSize; ++i)
        {
            const float h = hann[static_cast<size_t>(i)];
            const float v = timeC[static_cast<size_t>(i)].real();
            grain[static_cast<size_t>(i)] = (h > 0.08f) ? (v / h) : v;
        }
    }
};

} // namespace vox
