#pragma once

#include "AlignmentTypes.h"
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace vox
{

// Extracts 10 ms vocal alignment features:
// - 8 log-spaced vocal spectral band energies (80 Hz - 10 kHz)
// - Frame log-RMS energy & half-wave onset flux (consonants/plosives)
// - YIN pitch estimation (f0 Hz, continuous MIDI note, voicing confidence) with median filtering
class FeatureAnalyzer
{
public:
    static constexpr int fftOrder = 11;
    static constexpr int fftSize  = 1 << fftOrder; // 2048
    static constexpr int numBins  = fftSize / 2;

    static AnalysisTrack analyze(const juce::AudioBuffer<float>& buffer, double sampleRate)
    {
        AnalysisTrack track;
        track.sampleRate = juce::jmax(8000.0, sampleRate);
        track.hopSamples = juce::jmax(128, static_cast<int>(std::round(0.010 * track.sampleRate))); // 10 ms
        track.totalSamples = buffer.getNumSamples();

        const int numSamples = buffer.getNumSamples();
        const int numCh = buffer.getNumChannels();
        if (numSamples <= 0 || numCh <= 0)
            return track;

        // Mono sum for analysis
        std::vector<float> mono(static_cast<size_t>(numSamples), 0.0f);
        const float chScale = 1.0f / static_cast<float>(numCh);
        for (int ch = 0; ch < numCh; ++ch)
        {
            const float* src = buffer.getReadPointer(ch);
            for (int i = 0; i < numSamples; ++i)
                mono[static_cast<size_t>(i)] += src[i] * chScale;
        }

        const int numFrames = juce::jmax(1, (numSamples + track.hopSamples - 1) / track.hopSamples);
        track.frames.resize(static_cast<size_t>(numFrames));

        juce::dsp::FFT fft(fftOrder);
        std::vector<float> hann(static_cast<size_t>(fftSize), 0.0f);
        for (int i = 0; i < fftSize; ++i)
            hann[static_cast<size_t>(i)] = 0.5f * (1.0f - std::cos(2.0f * juce::MathConstants<float>::pi * static_cast<float>(i) / static_cast<float>(fftSize - 1)));

        // Precompute 8 log-spaced vocal band bin ranges (80 Hz .. 10 kHz)
        constexpr float bandEdgesHz[FrameFeature::numBands + 1] = {
            80.0f, 160.0f, 320.0f, 640.0f, 1250.0f, 2500.0f, 4500.0f, 7000.0f, 10500.0f
        };
        std::array<std::pair<int, int>, FrameFeature::numBands> bandBins {};
        const float binHz = static_cast<float>(track.sampleRate) / static_cast<float>(fftSize);
        for (size_t b = 0; b < FrameFeature::numBands; ++b)
        {
            int bStart = juce::jlimit(1, numBins - 2, static_cast<int>(std::floor(bandEdgesHz[b] / binHz)));
            int bEnd   = juce::jlimit(bStart + 1, numBins - 1, static_cast<int>(std::ceil(bandEdgesHz[b + 1] / binHz)));
            bandBins[b] = { bStart, bEnd };
        }

        // YIN lag bounds for human voice (65 Hz .. 1100 Hz)
        const int minLag = juce::jmax(12, static_cast<int>(std::floor(track.sampleRate / 1100.0)));
        const int maxLag = juce::jmin(fftSize / 2 - 2, static_cast<int>(std::ceil(track.sampleRate / 65.0)));
        const int yinWin = juce::jmin(fftSize / 2, static_cast<int>(std::round(0.024 * track.sampleRate)));

        std::vector<float> fftBuf(static_cast<size_t>(fftSize * 2), 0.0f);
        std::vector<float> prevLogMag(static_cast<size_t>(numBins), -80.0f);
        std::vector<float> yinDiff(static_cast<size_t>(maxLag + 2), 0.0f);
        std::vector<float> yinCmnd(static_cast<size_t>(maxLag + 2), 1.0f);

        const int halfWin = fftSize / 2;

        for (int f = 0; f < numFrames; ++f)
        {
            const int center = f * track.hopSamples;
            const int start  = center - halfWin;

            // Fill FFT frame + measure RMS
            double sumSq = 0.0;
            int rmsCount = 0;
            const int rmsHalf = track.hopSamples;

            for (int i = 0; i < fftSize; ++i)
            {
                const int sIdx = start + i;
                const float s = (sIdx >= 0 && sIdx < numSamples) ? mono[static_cast<size_t>(sIdx)] : 0.0f;
                fftBuf[static_cast<size_t>(i)] = s * hann[static_cast<size_t>(i)];

                if (std::abs(i - halfWin) <= rmsHalf)
                {
                    sumSq += static_cast<double>(s) * static_cast<double>(s);
                    ++rmsCount;
                }
            }
            std::fill(fftBuf.begin() + fftSize, fftBuf.end(), 0.0f);

            const float rms = static_cast<float>(std::sqrt(sumSq / static_cast<double>(juce::jmax(1, rmsCount))));
            const float logEnergy = (rms > 1.0e-5f) ? juce::jmax(-80.0f, 20.0f * std::log10(rms)) : -80.0f;

            fft.performFrequencyOnlyForwardTransform(fftBuf.data(), true);

            FrameFeature feat;
            feat.logEnergy = logEnergy;

            // Band energies & spectral flux
            const float normScale = 2.0f / static_cast<float>(fftSize);
            float fluxSum = 0.0f;
            for (int k = 1; k < numBins; ++k)
            {
                const float mag = fftBuf[static_cast<size_t>(k)] * normScale;
                const float db = (mag > 1.0e-5f) ? juce::jmax(-80.0f, 20.0f * std::log10(mag)) : -80.0f;
                const float delta = db - prevLogMag[static_cast<size_t>(k)];
                if (delta > 0.0f && k < numBins / 2)
                    fluxSum += delta;
                prevLogMag[static_cast<size_t>(k)] = db;
            }
            feat.onsetFlux = fluxSum / static_cast<float>(numBins / 2);

            for (size_t b = 0; b < FrameFeature::numBands; ++b)
            {
                const auto [b0, b1] = bandBins[b];
                double eSum = 0.0;
                for (int k = b0; k < b1; ++k)
                {
                    const float m = fftBuf[static_cast<size_t>(k)] * normScale;
                    eSum += static_cast<double>(m) * static_cast<double>(m);
                }
                const float bandRms = static_cast<float>(std::sqrt(eSum / static_cast<double>(juce::jmax(1, b1 - b0))));
                feat.bandDb[b] = (bandRms > 1.0e-5f) ? juce::jmax(-80.0f, 20.0f * std::log10(bandRms)) : -80.0f;
            }

            // YIN Pitch Detection (only on non-silent frames above -48 dBFS)
            if (logEnergy > -48.0f && maxLag > minLag)
            {
                const int pStart = center - yinWin / 2;
                yinDiff[0] = 0.0f;
                yinCmnd[0] = 1.0f;
                double runningSum = 0.0;

                for (int tau = 1; tau <= maxLag; ++tau)
                {
                    double diff = 0.0;
                    for (int j = 0; j < yinWin; ++j)
                    {
                        const int i1 = pStart + j;
                        const int i2 = i1 + tau;
                        const float s1 = (i1 >= 0 && i1 < numSamples) ? mono[static_cast<size_t>(i1)] : 0.0f;
                        const float s2 = (i2 >= 0 && i2 < numSamples) ? mono[static_cast<size_t>(i2)] : 0.0f;
                        const float d = s1 - s2;
                        diff += static_cast<double>(d) * static_cast<double>(d);
                    }
                    yinDiff[static_cast<size_t>(tau)] = static_cast<float>(diff);
                    runningSum += diff;
                    yinCmnd[static_cast<size_t>(tau)] = (runningSum > 1.0e-12)
                        ? static_cast<float>(diff * static_cast<double>(tau) / runningSum)
                        : 1.0f;
                }

                // Absolute threshold search (classic YIN threshold = 0.18)
                constexpr float yinThresh = 0.18f;
                int bestTau = -1;
                float bestVal = 1.0f;

                for (int tau = minLag; tau <= maxLag; ++tau)
                {
                    const float val = yinCmnd[static_cast<size_t>(tau)];
                    if (val < yinThresh)
                    {
                        while (tau + 1 <= maxLag && yinCmnd[static_cast<size_t>(tau + 1)] < yinCmnd[static_cast<size_t>(tau)])
                            ++tau;
                        bestTau = tau;
                        bestVal = yinCmnd[static_cast<size_t>(tau)];
                        break;
                    }
                    if (val < bestVal)
                    {
                        bestVal = val;
                        bestTau = tau;
                    }
                }

                if (bestTau >= minLag && bestVal < 0.35f)
                {
                    // Parabolic interpolation around bestTau
                    float betterTau = static_cast<float>(bestTau);
                    if (bestTau > minLag && bestTau < maxLag)
                    {
                        const float y0 = yinCmnd[static_cast<size_t>(bestTau - 1)];
                        const float y1 = yinCmnd[static_cast<size_t>(bestTau)];
                        const float y2 = yinCmnd[static_cast<size_t>(bestTau + 1)];
                        const float denom = 2.0f * (2.0f * y1 - y0 - y2);
                        if (std::abs(denom) > 1.0e-6f)
                            betterTau += juce::jlimit(-0.5f, 0.5f, (y2 - y0) / denom);
                    }

                    const float f0 = static_cast<float>(track.sampleRate / static_cast<double>(betterTau));
                    if (f0 >= 65.0f && f0 <= 1100.0f)
                    {
                        feat.pitchHz = f0;
                        feat.pitchMidi = hzToMidi(f0);
                        feat.voicing = juce::jlimit(0.0f, 1.0f, 1.0f - (bestVal / 0.38f));
                    }
                }
            }

            track.frames[static_cast<size_t>(f)] = feat;
        }

        // 5-frame median filter on voiced pitch track to kill single-frame octave glitches
        medianSmoothPitch(track);

        return track;
    }

private:
    static void medianSmoothPitch(AnalysisTrack& track)
    {
        const size_t N = track.frames.size();
        if (N < 5) return;

        std::vector<float> origMidi(N, 0.0f);
        for (size_t i = 0; i < N; ++i)
            origMidi[i] = track.frames[i].pitchMidi;

        std::array<float, 5> win {};
        for (size_t i = 2; i + 2 < N; ++i)
        {
            if (track.frames[i].voicing < 0.25f)
                continue;

            int count = 0;
            for (int k = -2; k <= 2; ++k)
            {
                const float m = origMidi[i + static_cast<size_t>(k)];
                if (m > 20.0f)
                    win[static_cast<size_t>(count++)] = m;
            }
            if (count >= 3)
            {
                std::sort(win.begin(), win.begin() + count);
                const float med = win[static_cast<size_t>(count / 2)];
                track.frames[i].pitchMidi = med;
                track.frames[i].pitchHz   = midiToHz(med);
            }
        }
    }
};

} // namespace vox
