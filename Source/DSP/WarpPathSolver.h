#pragma once

#include "AlignmentTypes.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace vox
{

// VocAlign 6 Pro-inspired Warp Path Solver:
// - SmartAlign: automatic vocal phrase-island matching across gaps & unmatched sections
// - Alignment Rules: Low / Normal / High Flexibility, Max Compression, Max Expansion
// - True Max Timing Difference deadband (human tolerance window prevents comb-filtering/phasing!)
// - Strict Sync Point pinning with conflict/extreme-stretch validation
// - Protected Areas (Timing + Pitch or Timing-Only) with 40 ms raised-cosine ramps
class WarpPathSolver
{
public:
    struct SolveOutput
    {
        std::vector<double> warpDubSample;
        std::vector<WarpMarker> markers;
        std::vector<SyncPoint> validatedSyncPoints;
        float avgAbsShiftMs = 0.0f;
        float maxAbsShiftMs = 0.0f;
        int matchedPhrases = 0;
        int validSyncCount = 0;
        int invalidSyncCount = 0;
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

        const float guideRefDb = computeActiveEnergyRef(guide);
        const float dubRefDb   = computeActiveEnergyRef(dub);

        // Configure DTW parameters from selected Alignment Rule
        RuleConfig rule = getRuleConfig(settings.alignmentRule);
        const int maxBandFrames = juce::jmax(4, static_cast<int>(std::round((settings.maxShiftMs * 0.001 * sr) / hop)));

        // Validate user Sync Points (flag crossed or impossible >3.5x jumps as invalid!)
        struct Anchor { size_t gIdx; size_t dIdx; };
        std::vector<Anchor> anchors;
        anchors.push_back({ 0, 0 });

        auto sortedPins = settings.syncPoints;
        std::sort(sortedPins.begin(), sortedPins.end(),
                  [](const SyncPoint& a, const SyncPoint& b) { return a.guideTimeSec < b.guideTimeSec; });

        for (auto& pin : sortedPins)
        {
            const size_t gi = static_cast<size_t>(juce::jlimit(0, static_cast<int>(Ng) - 1,
                                static_cast<int>(std::round(pin.guideTimeSec * sr / hop))));
            const size_t di = static_cast<size_t>(juce::jlimit(0, static_cast<int>(Nd) - 1,
                                static_cast<int>(std::round(pin.dubTimeSec * sr / hop))));

            const auto& prev = anchors.back();
            bool ok = (gi > prev.gIdx + 1 && di > prev.dIdx + 1 && gi < Ng - 1 && di < Nd - 1);
            if (ok)
            {
                const double dg = static_cast<double>(gi - prev.gIdx);
                const double dd = static_cast<double>(di - prev.dIdx);
                const double ratio = dd / dg;
                if (ratio < 0.28 || ratio > 3.50)
                    ok = false;
            }

            pin.valid = ok;
            if (ok)
            {
                anchors.push_back({ gi, di });
                ++out.validSyncCount;
            }
            else
            {
                ++out.invalidSyncCount;
            }
        }
        out.validatedSyncPoints = sortedPins;
        anchors.push_back({ Ng - 1, Nd - 1 });

        // Compute raw Dub frame mapping
        std::vector<double> rawDubFrame(Ng, 0.0);
        for (size_t i = 0; i < Ng; ++i)
            rawDubFrame[i] = static_cast<double>(juce::jmin(i, Nd - 1));

        if (settings.smartAlign && out.validSyncCount == 0)
        {
            // SmartAlign: detect active vocal phrase islands and align only matched regions!
            auto guideIslands = detectActiveIslands(guide, guideRefDb);
            auto dubIslands   = detectActiveIslands(dub, dubRefDb);

            if (!guideIslands.empty() && !dubIslands.empty())
            {
                std::vector<double> smartMask(Ng, 0.0);
                for (const auto& di : dubIslands)
                {
                    // Find overlapping or nearby Guide phrase(s) within ±maxBandFrames
                    int bestG0 = -1, bestG1 = -1;
                    for (const auto& gi : guideIslands)
                    {
                        const bool overlaps = (gi.end + maxBandFrames >= di.start) && (gi.start - maxBandFrames <= di.end);
                        if (overlaps)
                        {
                            if (bestG0 < 0 || gi.start < bestG0) bestG0 = gi.start;
                            if (gi.end > bestG1) bestG1 = gi.end;
                        }
                    }

                    if (bestG0 >= 0 && bestG1 > bestG0)
                    {
                        // Pad phrase slightly by 4 frames (40 ms) for crisp attack/release alignment
                        const size_t g0 = static_cast<size_t>(juce::jmax(0, bestG0 - 4));
                        const size_t g1 = static_cast<size_t>(juce::jmin(static_cast<int>(Ng) - 1, bestG1 + 4));
                        const size_t d0 = static_cast<size_t>(juce::jmax(0, di.start - 4));
                        const size_t d1 = static_cast<size_t>(juce::jmin(static_cast<int>(Nd) - 1, di.end + 4));

                        // Also allow wider DTW search if Dub onset sits shifted relative to Guide onset
                        const int localBand = juce::jmax(maxBandFrames, std::abs(static_cast<int>(g0) - static_cast<int>(d0)) + 12);
                        solveSegmentDtw(guide, dub, g0, g1, d0, d1, localBand, guideRefDb, dubRefDb, rule, rawDubFrame);

                        for (size_t i = g0; i <= g1; ++i)
                            smartMask[i] = 1.0;
                        ++out.matchedPhrases;
                    }
                }

                // Smoothly blend unmatched gaps back to identity (zero shift outside matched islands!)
                auto smoothMask = gaussianSmooth(smartMask, 3.0);
                for (size_t i = 0; i < Ng; ++i)
                {
                    const double ident = static_cast<double>(juce::jmin(i, Nd - 1));
                    rawDubFrame[i] = ident + (rawDubFrame[i] - ident) * juce::jlimit(0.0, 1.0, smoothMask[i]);
                }
            }
            else
            {
                solveSegmentDtw(guide, dub, 0, Ng - 1, 0, Nd - 1, maxBandFrames, guideRefDb, dubRefDb, rule, rawDubFrame);
                out.matchedPhrases = 1;
            }
        }
        else
        {
            // Global / Sync-Point segmented DTW
            for (size_t seg = 0; seg + 1 < anchors.size(); ++seg)
            {
                solveSegmentDtw(guide, dub,
                                anchors[seg].gIdx, anchors[seg + 1].gIdx,
                                anchors[seg].dIdx, anchors[seg + 1].dIdx,
                                maxBandFrames, guideRefDb, dubRefDb, rule, rawDubFrame);
            }
            out.matchedPhrases = static_cast<int>(anchors.size() - 1);
        }

        // Convert to shift offset + apply VocAlign-style Max Timing Difference deadband!
        std::vector<double> shiftFrames(Ng, 0.0);
        const double deadbandFrames = (static_cast<double>(juce::jmax(0.0f, settings.maxTimingDiffMs)) * 0.001 * sr) / hop;
        const double tightness      = juce::jlimit(0.0, 1.0, static_cast<double>(settings.timingTightnessPct) * 0.01);

        for (size_t i = 0; i < Ng; ++i)
        {
            double delta = rawDubFrame[i] - static_cast<double>(i);

            if (out.validSyncCount == 0)
                delta = juce::jlimit(static_cast<double>(-maxBandFrames), static_cast<double>(maxBandFrames), delta);

            // Deadband: leave timing differences already within ±maxTimingDiffMs completely untouched!
            if (std::abs(delta) <= deadbandFrames)
                delta = 0.0;
            else
                delta = (delta > 0.0 ? 1.0 : -1.0) * (std::abs(delta) - deadbandFrames);

            shiftFrames[i] = delta * tightness;
        }

        // Apply Timing Protected Regions (mode == Both || mode == TimingOnly) with 40 ms smooth slopes
        if (!settings.protectedRegions.empty())
        {
            const double fadeSec = 0.040;
            for (size_t i = 0; i < Ng; ++i)
            {
                const double tSec = guide.frameToSec(i);
                double keepFactor = 1.0;
                for (const auto& reg : settings.protectedRegions)
                {
                    if (reg.mode == ProtectMode::PitchOnly) continue;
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
                shiftFrames[i] *= keepFactor;
            }
        }

        // Gaussian temporal smoothing on warp curve
        const double sigmaFrames = juce::jmax(0.6, (settings.warpSmoothMs * 0.001 * sr) / (hop * 2.0));
        std::vector<double> smoothShift = gaussianSmooth(shiftFrames, sigmaFrames);

        // Enforce monotonic non-reversing Dub read position bounded by Alignment Rule rates
        out.warpDubSample.resize(Ng, 0.0);
        const double maxDubSample = static_cast<double>(juce::jmax(1, dub.totalSamples - 1));
        double prevSample = 0.0;

        double sumAbsMs = 0.0;
        double maxAbsMs = 0.0;
        int activeCount = 0;

        for (size_t i = 0; i < Ng; ++i)
        {
            const double targetFrame = static_cast<double>(i) + smoothShift[i];
            double samplePos = juce::jlimit(0.0, maxDubSample, targetFrame * hop);

            if (i > 0)
            {
                const double minStep = hop * rule.minRate;
                const double maxStep = hop * rule.maxRate;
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

        // Extract visual correspondence markers at syllable/transient peaks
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
    struct RuleConfig
    {
        float upBias   = 0.28f; // Stretch Dub (repeat guide step)
        float leftBias = 0.28f; // Compress Dub (skip dub step)
        double minRate = 0.40;
        double maxRate = 2.20;
    };

    static RuleConfig getRuleConfig(int ruleIdx) noexcept
    {
        switch (ruleIdx)
        {
            case 0:  return { 0.54f, 0.54f, 0.65, 1.55 }; // Low Flexibility
            case 2:  return { 0.14f, 0.14f, 0.25, 2.80 }; // High Flexibility
            case 3:  return { 0.45f, 0.12f, 0.22, 2.60 }; // Max Compression
            case 4:  return { 0.12f, 0.45f, 0.55, 3.10 }; // Max Expansion
            default: return { 0.28f, 0.28f, 0.35, 2.35 }; // Normal Flexibility
        }
    }

    struct PhraseIsland { int start = 0; int end = 0; };

    static std::vector<PhraseIsland> detectActiveIslands(const AnalysisTrack& track, float refDb)
    {
        const int N = static_cast<int>(track.frames.size());
        const float threshDb = refDb - 28.0f;
        std::vector<bool> act(static_cast<size_t>(N), false);
        for (int i = 0; i < N; ++i)
            act[static_cast<size_t>(i)] = (track.frames[static_cast<size_t>(i)].logEnergy > threshDb);

        // Bridge short internal pauses (< 160 ms = 16 frames) inside a continuous vocal phrase
        int gapStart = -1;
        for (int i = 0; i < N; ++i)
        {
            if (!act[static_cast<size_t>(i)])
            {
                if (gapStart < 0) gapStart = i;
            }
            else
            {
                if (gapStart > 0 && (i - gapStart) <= 16)
                    for (int k = gapStart; k < i; ++k) act[static_cast<size_t>(k)] = true;
                gapStart = -1;
            }
        }

        std::vector<PhraseIsland> islands;
        int curStart = -1;
        for (int i = 0; i < N; ++i)
        {
            if (act[static_cast<size_t>(i)] && curStart < 0)
                curStart = i;
            else if (!act[static_cast<size_t>(i)] && curStart >= 0)
            {
                if (i - curStart >= 5) // Ignore tiny < 50 ms clicks
                    islands.push_back({ curStart, i - 1 });
                curStart = -1;
            }
        }
        if (curStart >= 0 && N - curStart >= 5)
            islands.push_back({ curStart, N - 1 });

        return islands;
    }

    static float computeActiveEnergyRef(const AnalysisTrack& track)
    {
        std::vector<float> active;
        active.reserve(track.frames.size());
        for (const auto& f : track.frames)
            if (f.logEnergy > -54.0f) active.push_back(f.logEnergy);
        if (active.empty()) return -24.0f;
        std::sort(active.begin(), active.end());
        return active[active.size() * 3 / 4];
    }

    static float frameDistance(const FrameFeature& g, float gRef,
                               const FrameFeature& d, float dRef) noexcept
    {
        const float gE = juce::jmax(-45.0f, g.logEnergy - gRef);
        const float dE = juce::jmax(-45.0f, d.logEnergy - dRef);
        const float energyCost = std::abs(gE - dE) * 0.12f;

        float bandCost = 0.0f;
        for (size_t b = 0; b < FrameFeature::numBands; ++b)
        {
            const float gb = juce::jmax(-50.0f, g.bandDb[b] - gRef);
            const float db = juce::jmax(-50.0f, d.bandDb[b] - dRef);
            bandCost += std::abs(gb - db);
        }
        bandCost *= (1.0f / static_cast<float>(FrameFeature::numBands)) * 0.14f;
        const float fluxCost = std::abs(g.onsetFlux - d.onsetFlux) * 0.35f;
        return energyCost + bandCost + fluxCost;
    }

    static void solveSegmentDtw(const AnalysisTrack& guide,
                                const AnalysisTrack& dub,
                                size_t g0, size_t g1,
                                size_t d0, size_t d1,
                                int maxBandFrames,
                                float gRef, float dRef,
                                const RuleConfig& rule,
                                std::vector<double>& outDubFrame)
    {
        const int M = static_cast<int>(g1 - g0) + 1;
        const int N = static_cast<int>(d1 - d0) + 1;
        if (M <= 1) { outDubFrame[g0] = static_cast<double>(d0); return; }
        if (N <= 1)
        {
            for (int i = 0; i < M; ++i) outDubFrame[g0 + static_cast<size_t>(i)] = static_cast<double>(d0);
            return;
        }

        const int halfBand = juce::jmax(maxBandFrames, std::abs(M - N) + 6);
        const int bandWidth = halfBand * 2 + 1;
        constexpr float INF = 1.0e28f;

        std::vector<float> dp(static_cast<size_t>(M) * static_cast<size_t>(bandWidth), INF);
        std::vector<uint8_t> back(static_cast<size_t>(M) * static_cast<size_t>(bandWidth), 0);

        const double slope = static_cast<double>(N - 1) / static_cast<double>(M - 1);
        auto centerCol = [&](int i) -> int { return static_cast<int>(std::round(static_cast<double>(i) * slope)); };
        auto toBandIdx = [&](int i, int j) -> int { return (j - centerCol(i)) + halfBand; };
        auto getDp = [&](int i, int j) -> float
        {
            if (i < 0 || i >= M || j < 0 || j >= N) return INF;
            const int b = toBandIdx(i, j);
            if (b < 0 || b >= bandWidth) return INF;
            return dp[static_cast<size_t>(i) * static_cast<size_t>(bandWidth) + static_cast<size_t>(b)];
        };

        dp[static_cast<size_t>(toBandIdx(0, 0))] = frameDistance(guide.frames[g0], gRef, dub.frames[d0], dRef);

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

                const float cDiag = getDp(i - 1, j - 1) + cost;
                const float cUp   = getDp(i - 1, j)     + cost + rule.upBias;
                const float cLeft = getDp(i, j - 1)     + cost + rule.leftBias;

                float best = cDiag; uint8_t step = 1;
                if (cUp < best)   { best = cUp;   step = 2; }
                if (cLeft < best) { best = cLeft; step = 3; }

                const size_t flat = static_cast<size_t>(i) * static_cast<size_t>(bandWidth) + static_cast<size_t>(toBandIdx(i, j));
                dp[flat] = best;
                back[flat] = step;
            }
        }

        std::vector<double> sumJ(static_cast<size_t>(M), 0.0);
        std::vector<int> cntJ(static_cast<size_t>(M), 0);

        int ci = M - 1, cj = N - 1;
        while (ci >= 0 && cj >= 0)
        {
            sumJ[static_cast<size_t>(ci)] += static_cast<double>(d0 + static_cast<size_t>(cj));
            cntJ[static_cast<size_t>(ci)] += 1;
            if (ci == 0 && cj == 0) break;

            const int b = toBandIdx(ci, cj);
            uint8_t step = (b >= 0 && b < bandWidth)
                ? back[static_cast<size_t>(ci) * static_cast<size_t>(bandWidth) + static_cast<size_t>(b)]
                : 1;
            if (step == 1)      { --ci; --cj; }
            else if (step == 2) { --ci; }
            else if (step == 3) { --cj; }
            else                { --ci; --cj; }
            ci = juce::jmax(0, ci);
            cj = juce::jmax(0, cj);
        }

        for (int i = 0; i < M; ++i)
        {
            outDubFrame[g0 + static_cast<size_t>(i)] = (cntJ[static_cast<size_t>(i)] > 0)
                ? (sumJ[static_cast<size_t>(i)] / static_cast<double>(cntJ[static_cast<size_t>(i)]))
                : (static_cast<double>(d0) + static_cast<double>(i) * slope);
        }
    }

    static std::vector<double> gaussianSmooth(const std::vector<double>& input, double sigma)
    {
        const size_t N = input.size();
        if (N < 3 || sigma <= 0.35) return input;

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
