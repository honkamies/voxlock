#pragma once

#include "AlignmentTypes.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace vox
{

// Constrained Dynamic Time Warping (DTW) Warp Path Solver with Vocal Guardrails:
// - Spectral band + onset flux + energy matching (normalized against gain differences!)
// - Sakoe-Chiba Max Shift constraint (prevents aligning wrong words)
// - Slope preference (prefers natural 1:1 diagonal pacing)
// - Strict Sync Point pinning (splits problem at user pins)
// - Protected Regions (smooth raised-cosine return to 1:1 timing inside protected zones)
// - Phrase Flex (relaxes quiet pauses/breaths) & Gaussian smoothing (eliminates jitter)
class WarpPathSolver
{
public:
    struct SolveOutput
    {
        std::vector<double> warpDubSample; // size = guide.frames.size(), value = target dub sample position
        std::vector<WarpMarker> markers;
        float avgAbsShiftMs = 0.0f;
        float maxAbsShiftMs = 0.0f;
    };

    static SolveOutput solve(const AnalysisTrack& guide,
                             const AnalysisTrack& dub,
                             const AlignmentSettings& settings)
    {
        SolveOutput out;
        const size_t Ng = guide.frames.size();
        const size_t Nd = dub.frames.size();
        if (Ng == 0 || Nd == 0)
            return out;

        const double sr = guide.sampleRate;
        const double hop = static_cast<double>(guide.hopSamples);

        // Compute robust per-track median active energy so quieter dubs align accurately to louder guides
        const float guideRefDb = computeActiveEnergyRef(guide);
        const float dubRefDb   = computeActiveEnergyRef(dub);

        // Build sorted anchor segments including endpoints + valid user Sync Points
        struct Anchor { size_t gIdx; size_t dIdx; };
        std::vector<Anchor> anchors;
        anchors.push_back({ 0, 0 });

        auto sortedPins = settings.syncPoints;
        std::sort(sortedPins.begin(), sortedPins.end(),
                  [](const SyncPoint& a, const SyncPoint& b) { return a.guideTimeSec < b.guideTimeSec; });

        for (const auto& pin : sortedPins)
        {
            const size_t gi = static_cast<size_t>(juce::jlimit(0, static_cast<int>(Ng) - 1,
                                static_cast<int>(std::round(pin.guideTimeSec * sr / hop))));
            const size_t di = static_cast<size_t>(juce::jlimit(0, static_cast<int>(Nd) - 1,
                                static_cast<int>(std::round(pin.dubTimeSec * sr / hop))));
            if (gi > anchors.back().gIdx && di > anchors.back().dIdx && gi < Ng - 1 && di < Nd - 1)
                anchors.push_back({ gi, di });
        }
        anchors.push_back({ Ng - 1, Nd - 1 });

        // Raw warp curve in Dub frame coordinates (one value per Guide frame)
        std::vector<double> rawDubFrame(Ng, 0.0);
        const int maxBandFrames = juce::jmax(4, static_cast<int>(std::round((settings.maxShiftMs * 0.001 * sr) / hop)));

        for (size_t seg = 0; seg + 1 < anchors.size(); ++seg)
        {
            const size_t g0 = anchors[seg].gIdx;
            const size_t g1 = anchors[seg + 1].gIdx;
            const size_t d0 = anchors[seg].dIdx;
            const size_t d1 = anchors[seg + 1].dIdx;

            solveSegmentDtw(guide, dub, g0, g1, d0, d1, maxBandFrames, guideRefDb, dubRefDb, rawDubFrame);
        }

        // Convert to time-shift offset delta(i) = rawDubFrame[i] - i (in frames)
        std::vector<double> shiftFrames(Ng, 0.0);
        const float flex = juce::jlimit(0.0f, 1.0f, settings.phraseFlexPct * 0.01f);

        for (size_t i = 0; i < Ng; ++i)
        {
            double delta = rawDubFrame[i] - static_cast<double>(i);

            // Clamp to Max Shift guardrail (unless overridden by an explicit user Sync Point)
            if (settings.syncPoints.empty())
                delta = juce::jlimit(static_cast<double>(-maxBandFrames), static_cast<double>(maxBandFrames), delta);

            // Phrase Flex: gently reduce warping in very quiet breaths/pauses
            if (flex > 0.01f)
            {
                const float gNorm = guide.frames[i].logEnergy - guideRefDb;
                if (gNorm < -22.0f)
                {
                    const float quietAmt = juce::jlimit(0.0f, 1.0f, (-22.0f - gNorm) / 18.0f);
                    delta *= (1.0 - static_cast<double>(flex * quietAmt * 0.85f));
                }
            }

            shiftFrames[i] = delta;
        }

        // Apply Protected Regions (smooth 40 ms raised-cosine blend to 0 shift inside protected zones)
        if (!settings.protectedRegions.empty())
        {
            const double fadeSec = 0.040;
            for (size_t i = 0; i < Ng; ++i)
            {
                const double tSec = guide.frameToSec(i);
                double keepFactor = 1.0;
                for (const auto& reg : settings.protectedRegions)
                {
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
                        const double u = (rStart - tSec) / fadeSec; // 0 at edge, 1 outside
                        keepFactor = juce::jmin(keepFactor, 0.5 - 0.5 * std::cos(juce::MathConstants<double>::pi * u));
                    }
                    else if (tSec > rEnd && tSec <= rEnd + fadeSec)
                    {
                        const double u = (tSec - rEnd) / fadeSec;
                        keepFactor = juce::jmin(keepFactor, 0.5 - 0.5 * std::cos(juce::MathConstants<double>::pi * u));
                    }
                }
                shiftFrames[i] *= keepFactor;
            }
        }

        // Gaussian temporal smoothing on shift curve (prevents jitter/phasing!)
        const double sigmaFrames = juce::jmax(0.6, (settings.warpSmoothMs * 0.001 * sr) / (hop * 2.0));
        std::vector<double> smoothShift = gaussianSmooth(shiftFrames, sigmaFrames);

        // Apply Timing Tightness (0..100%) and enforce monotonic non-reversing Dub read position
        const double tightness = juce::jlimit(0.0, 1.0, static_cast<double>(settings.timingTightnessPct) * 0.01);
        out.warpDubSample.resize(Ng, 0.0);

        const double maxDubSample = static_cast<double>(juce::jmax(1, dub.totalSamples - 1));
        double prevSample = 0.0;

        double sumAbsMs = 0.0;
        double maxAbsMs = 0.0;
        int activeCount = 0;

        for (size_t i = 0; i < Ng; ++i)
        {
            const double targetFrame = static_cast<double>(i) + smoothShift[i] * tightness;
            double samplePos = juce::jlimit(0.0, maxDubSample, targetFrame * hop);

            // Prevent backward time reversal (cap minimum playback rate at 0.25x, max rate at 2.5x)
            if (i > 0)
            {
                const double minStep = hop * 0.25;
                const double maxStep = hop * 2.50;
                samplePos = juce::jlimit(prevSample + minStep, prevSample + maxStep, samplePos);
                samplePos = juce::jlimit(0.0, maxDubSample, samplePos);
            }
            prevSample = samplePos;
            out.warpDubSample[i] = samplePos;

            if (guide.frames[i].logEnergy > guideRefDb - 24.0f)
            {
                const double diffMs = std::abs(samplePos - static_cast<double>(i) * hop) * 1000.0 / sr;
                sumAbsMs += diffMs;
                if (diffMs > maxAbsMs) maxAbsMs = diffMs;
                ++activeCount;
            }
        }

        out.avgAbsShiftMs = (activeCount > 0) ? static_cast<float>(sumAbsMs / static_cast<double>(activeCount)) : 0.0f;
        out.maxAbsShiftMs = static_cast<float>(maxAbsMs);

        // Extract clean visual correspondence markers at syllable/transient peaks (every >= 120 ms)
        int lastMarkerFrame = -20;
        for (size_t i = 2; i + 2 < Ng; ++i)
        {
            const auto& f = guide.frames[i];
            if (f.logEnergy > guideRefDb - 20.0f
                && f.onsetFlux > 1.6f
                && f.onsetFlux >= guide.frames[i - 1].onsetFlux
                && f.onsetFlux >= guide.frames[i + 1].onsetFlux
                && static_cast<int>(i) - lastMarkerFrame >= 14)
            {
                WarpMarker m;
                m.guideSec = guide.frameToSec(i);
                m.dubSec   = out.warpDubSample[i] / sr;
                m.strength = juce::jlimit(0.2f, 1.0f, f.onsetFlux / 6.0f);
                out.markers.push_back(m);
                lastMarkerFrame = static_cast<int>(i);
            }
        }

        return out;
    }

private:
    static float computeActiveEnergyRef(const AnalysisTrack& track)
    {
        std::vector<float> active;
        active.reserve(track.frames.size());
        for (const auto& f : track.frames)
            if (f.logEnergy > -54.0f)
                active.push_back(f.logEnergy);
        if (active.empty())
            return -24.0f;
        std::sort(active.begin(), active.end());
        return active[active.size() * 3 / 4]; // 75th percentile active vocal level
    }

    static float frameDistance(const FrameFeature& g, float gRef,
                               const FrameFeature& d, float dRef) noexcept
    {
        // Gain-invariant overall energy difference
        const float gE = juce::jmax(-45.0f, g.logEnergy - gRef);
        const float dE = juce::jmax(-45.0f, d.logEnergy - dRef);
        const float energyCost = std::abs(gE - dE) * 0.12f;

        // Spectral shape cost across 8 vocal bands (gain-normalized!)
        float bandCost = 0.0f;
        for (size_t b = 0; b < FrameFeature::numBands; ++b)
        {
            const float gb = juce::jmax(-50.0f, g.bandDb[b] - gRef);
            const float db = juce::jmax(-50.0f, d.bandDb[b] - dRef);
            bandCost += std::abs(gb - db);
        }
        bandCost *= (1.0f / static_cast<float>(FrameFeature::numBands)) * 0.14f;

        // Sharp onset/consonant alignment bonus
        const float fluxCost = std::abs(g.onsetFlux - d.onsetFlux) * 0.35f;

        return energyCost + bandCost + fluxCost;
    }

    static void solveSegmentDtw(const AnalysisTrack& guide,
                                const AnalysisTrack& dub,
                                size_t g0, size_t g1,
                                size_t d0, size_t d1,
                                int maxBandFrames,
                                float gRef, float dRef,
                                std::vector<double>& outDubFrame)
    {
        const int M = static_cast<int>(g1 - g0) + 1;
        const int N = static_cast<int>(d1 - d0) + 1;
        if (M <= 1)
        {
            outDubFrame[g0] = static_cast<double>(d0);
            return;
        }
        if (N <= 1)
        {
            for (int i = 0; i < M; ++i)
                outDubFrame[g0 + static_cast<size_t>(i)] = static_cast<double>(d0);
            return;
        }

        // Band half-width around the straight line connecting (g0, d0) -> (g1, d1)
        const int halfBand = juce::jmax(maxBandFrames, std::abs(M - N) + 6);
        const int bandWidth = halfBand * 2 + 1;
        constexpr float INF = 1.0e28f;

        std::vector<float> dp(static_cast<size_t>(M) * static_cast<size_t>(bandWidth), INF);
        std::vector<uint8_t> back(static_cast<size_t>(M) * static_cast<size_t>(bandWidth), 0); // 1=diag, 2=up(stretch), 3=left(compress)

        const double slope = static_cast<double>(N - 1) / static_cast<double>(M - 1);

        auto centerCol = [&](int i) -> int
        {
            return static_cast<int>(std::round(static_cast<double>(i) * slope));
        };

        auto toBandIdx = [&](int i, int j) -> int
        {
            return (j - centerCol(i)) + halfBand;
        };

        auto getDp = [&](int i, int j) -> float
        {
            if (i < 0 || i >= M || j < 0 || j >= N) return INF;
            const int b = toBandIdx(i, j);
            if (b < 0 || b >= bandWidth) return INF;
            return dp[static_cast<size_t>(i) * static_cast<size_t>(bandWidth) + static_cast<size_t>(b)];
        };

        // Initialize origin (0, 0)
        {
            const int b0 = toBandIdx(0, 0);
            dp[static_cast<size_t>(b0)] = frameDistance(guide.frames[g0], gRef, dub.frames[d0], dRef);
        }

        // Gentle penalty on non-diagonal steps encourages smooth natural vocal pacing
        constexpr float diagWeight    = 1.0f;
        constexpr float nonDiagBias   = 0.28f;

        for (int i = 0; i < M; ++i)
        {
            const int cCol = centerCol(i);
            const int jMin = juce::jmax(0, cCol - halfBand);
            const int jMax = juce::jmin(N - 1, cCol + halfBand);

            for (int j = jMin; j <= jMax; ++j)
            {
                if (i == 0 && j == 0) continue;

                const float cost = frameDistance(guide.frames[g0 + static_cast<size_t>(i)], gRef,
                                                 dub.frames[d0 + static_cast<size_t>(j)], dRef);

                const float cDiag = getDp(i - 1, j - 1) + cost * diagWeight;
                const float cUp   = getDp(i - 1, j)     + cost + nonDiagBias;
                const float cLeft = getDp(i, j - 1)     + cost + nonDiagBias;

                float best = cDiag;
                uint8_t step = 1;
                if (cUp < best)   { best = cUp;   step = 2; }
                if (cLeft < best) { best = cLeft; step = 3; }

                const int b = toBandIdx(i, j);
                const size_t flat = static_cast<size_t>(i) * static_cast<size_t>(bandWidth) + static_cast<size_t>(b);
                dp[flat] = best;
                back[flat] = step;
            }
        }

        // Backtrack from (M-1, N-1) to (0, 0), averaging multiple dub frames that map to the same guide frame
        std::vector<double> sumJ(static_cast<size_t>(M), 0.0);
        std::vector<int> cntJ(static_cast<size_t>(M), 0);

        int ci = M - 1;
        int cj = N - 1;
        while (ci >= 0 && cj >= 0)
        {
            sumJ[static_cast<size_t>(ci)] += static_cast<double>(d0 + static_cast<size_t>(cj));
            cntJ[static_cast<size_t>(ci)] += 1;

            if (ci == 0 && cj == 0) break;

            const int b = toBandIdx(ci, cj);
            uint8_t step = 1;
            if (b >= 0 && b < bandWidth)
                step = back[static_cast<size_t>(ci) * static_cast<size_t>(bandWidth) + static_cast<size_t>(b)];

            if (step == 1)      { --ci; --cj; }
            else if (step == 2) { --ci; }
            else if (step == 3) { --cj; }
            else                { --ci; --cj; }

            if (ci < 0) ci = 0;
            if (cj < 0) cj = 0;
        }

        for (int i = 0; i < M; ++i)
        {
            if (cntJ[static_cast<size_t>(i)] > 0)
                outDubFrame[g0 + static_cast<size_t>(i)] = sumJ[static_cast<size_t>(i)] / static_cast<double>(cntJ[static_cast<size_t>(i)]);
            else
                outDubFrame[g0 + static_cast<size_t>(i)] = static_cast<double>(d0) + static_cast<double>(i) * slope;
        }
    }

    static std::vector<double> gaussianSmooth(const std::vector<double>& input, double sigma)
    {
        const size_t N = input.size();
        if (N < 3 || sigma <= 0.35)
            return input;

        const int radius = juce::jmin(40, static_cast<int>(std::ceil(sigma * 2.5)));
        std::vector<double> kernel(static_cast<size_t>(radius * 2 + 1), 0.0);
        double kSum = 0.0;
        for (int k = -radius; k <= radius; ++k)
        {
            const double w = std::exp(-0.5 * (static_cast<double>(k) * static_cast<double>(k)) / (sigma * sigma));
            kernel[static_cast<size_t>(k + radius)] = w;
            kSum += w;
        }
        for (auto& w : kernel) w /= kSum;

        std::vector<double> out(N, 0.0);
        for (size_t i = 0; i < N; ++i)
        {
            double acc = 0.0;
            for (int k = -radius; k <= radius; ++k)
            {
                const int idx = juce::jlimit(0, static_cast<int>(N) - 1, static_cast<int>(i) + k);
                acc += input[static_cast<size_t>(idx)] * kernel[static_cast<size_t>(k + radius)];
            }
            out[i] = acc;
        }
        return out;
    }
};

} // namespace vox
