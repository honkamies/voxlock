#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "AlignmentTypes.h"
#include "FeatureAnalyzer.h"
#include <atomic>
#include <cstdint>
#include <memory>

namespace vox
{

// DAW Input / Linking Role for each VoxLock instance:
// - Sidechain:  1-instance workflow (Dub on main track input, Guide on DAW Sidechain bus)
// - GuideSend:  Multi-instance workflow (put on Lead Vocal track; passes audio through untouched & shares Guide to all Dub instances!)
// - DubReceive: Multi-instance workflow (put on Dub/Harmony track(s); pulls Guide automatically from GuideSend instance with sample-accurate timeline offset!)
enum class LinkRole : int
{
    Sidechain  = 0,
    GuideSend  = 1,
    DubReceive = 2
};

inline const juce::StringArray& getLinkRoleNames()
{
    static const juce::StringArray names {
        "Mode: Sidechain (2-Track)",
        "Mode: Link GUIDE Send",
        "Mode: Link DUB Align"
    };
    return names;
}

struct SharedGuidePayload
{
    uint64_t revision = 0;
    double sampleRate = 48000.0;
    int64_t hostStartSample = 0;
    bool hasHostStart = false;
    juce::String sourceName { "Linked Guide" };
    std::shared_ptr<const juce::AudioBuffer<float>> audio;
    std::shared_ptr<const AnalysisTrack> analysis;
};

// Cross-Track Multi-Instance Bridge ("VoxLock Link"):
// - Instant zero-copy in-process memory hub for all DAWs running plugins in-process (FL Studio, Ableton, Cubase, Reaper, Studio One, Logic Intel/Rosetta).
// - Automatic temp-file fallback bridge (in OS temp dir) for out-of-process/sandboxed plugin hosts (Bitwig, Logic Apple Silicon AUHostingService, Reaper dedicated process)!
class VoxLockLinkHub
{
public:
    static VoxLockLinkHub& instance() noexcept
    {
        static VoxLockLinkHub hub;
        return hub;
    }

    // Broadcast a newly captured Guide vocal from a GuideSend instance to all DubReceive instances
    void publishGuide(const juce::AudioBuffer<float>& guideBuf,
                      const AnalysisTrack& guideAn,
                      double sampleRate,
                      int64_t hostStartSample,
                      bool hasHostStart,
                      const juce::String& sourceName = "Linked Guide Track")
    {
        if (guideBuf.getNumSamples() <= 0)
            return;

        const uint64_t newRev = static_cast<uint64_t>(juce::Time::currentTimeMillis()) * 1000ULL
                              + (localRevCounter.fetch_add(1, std::memory_order_relaxed) % 1000ULL);

        auto audioPtr = std::make_shared<const juce::AudioBuffer<float>>(guideBuf);
        auto anPtr    = std::make_shared<const AnalysisTrack>(guideAn);

        {
            const juce::ScopedLock sl(lock);
            currentGuide.revision        = newRev;
            currentGuide.sampleRate      = sampleRate;
            currentGuide.hostStartSample = hostStartSample;
            currentGuide.hasHostStart    = hasHostStart;
            currentGuide.sourceName      = sourceName;
            currentGuide.audio           = audioPtr;
            currentGuide.analysis        = anPtr;
        }

        // Write lightweight atomic temp bridge so even sandboxed out-of-process DAW hosts receive the Guide!
        writeDiskBridge(guideBuf, sampleRate, hostStartSample, hasHostStart, newRev);
    }

    // Arm all linked instances (GuideSend + DubReceive) simultaneously with 1 click!
    void broadcastArmCapture()
    {
        const uint64_t seq = armSequence.fetch_add(1, std::memory_order_acq_rel) + 1;
        writeArmFile(seq);
    }

    uint64_t getArmSequence() const
    {
        const uint64_t memSeq = armSequence.load(std::memory_order_acquire);
        const uint64_t diskSeq = readArmFile();
        return juce::jmax(memSeq, diskSeq);
    }

    bool hasPublishedGuide() const
    {
        {
            const juce::ScopedLock sl(lock);
            if (currentGuide.revision > 0 && currentGuide.audio != nullptr)
                return true;
        }
        return readDiskMetaRevision() > 0;
    }

    uint64_t getLatestGuideRevision() const
    {
        uint64_t memRev = 0;
        {
            const juce::ScopedLock sl(lock);
            memRev = currentGuide.revision;
        }
        const uint64_t diskRev = readDiskMetaRevision();
        return juce::jmax(memRev, diskRev);
    }

    // Fetch latest Guide payload (in-process memory first; disk bridge fallback for sandboxed hosts)
    bool fetchGuide(uint64_t knownRevision, SharedGuidePayload& outPayload)
    {
        {
            const juce::ScopedLock sl(lock);
            if (currentGuide.revision > knownRevision && currentGuide.audio != nullptr)
            {
                outPayload = currentGuide;
                return true;
            }
        }

        // Check cross-process temp file bridge
        uint64_t diskRev = 0;
        double diskSr = 48000.0;
        int64_t diskStart = 0;
        bool diskHasStart = false;
        if (!readDiskMeta(diskRev, diskSr, diskStart, diskHasStart))
            return false;

        if (diskRev <= knownRevision)
            return false;

        const auto wavFile = getBridgeDir().getChildFile("voxlock_link_guide.wav");
        if (!wavFile.existsAsFile())
            return false;

        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(wavFile));
        if (reader == nullptr || reader->lengthInSamples <= 0)
            return false;

        const int nSamples = static_cast<int>(juce::jmin<int64_t>(reader->lengthInSamples, static_cast<int64_t>(reader->sampleRate * 120.0)));
        const int chs = juce::jlimit(1, 2, static_cast<int>(reader->numChannels));
        juce::AudioBuffer<float> buf(2, nSamples);
        buf.clear();
        reader->read(&buf, 0, nSamples, 0, true, chs > 1);
        if (chs == 1)
            buf.copyFrom(1, 0, buf, 0, 0, nSamples);

        auto an = FeatureAnalyzer::analyze(buf, diskSr);
        outPayload.revision        = diskRev;
        outPayload.sampleRate      = diskSr;
        outPayload.hostStartSample = diskStart;
        outPayload.hasHostStart    = diskHasStart;
        outPayload.sourceName      = "Linked Guide (Cross-Process)";
        outPayload.audio           = std::make_shared<const juce::AudioBuffer<float>>(std::move(buf));
        outPayload.analysis        = std::make_shared<const AnalysisTrack>(std::move(an));
        return true;
    }

    // Align a linked Guide buffer onto the exact timeline start sample of a Dub capture!
    // If Guide started 256 samples later than Dub, pads 256 samples of leading silence.
    // If Guide started 256 samples earlier than Dub, trims the first 256 samples.
    static juce::AudioBuffer<float> alignBufferToTimelineOrigin(const juce::AudioBuffer<float>& src,
                                                                int64_t srcStartSample,
                                                                int64_t targetStartSample,
                                                                int targetNumSamples)
    {
        const int chs = juce::jmax(1, src.getNumChannels());
        const int outLen = juce::jmax(1, targetNumSamples);
        juce::AudioBuffer<float> aligned(chs, outLen);
        aligned.clear();

        if (src.getNumSamples() <= 0)
            return aligned;

        const int64_t delta = srcStartSample - targetStartSample;
        // Sanity clamp: if delta exceeds +/- 30 seconds, fall back to direct copy from 0
        if (std::abs(delta) > 48000LL * 30LL)
        {
            const int copyN = juce::jmin(outLen, src.getNumSamples());
            for (int ch = 0; ch < chs; ++ch)
                aligned.copyFrom(ch, 0, src, ch, 0, copyN);
            return aligned;
        }

        const int srcOffset = (delta < 0) ? static_cast<int>(-delta) : 0;
        const int dstOffset = (delta > 0) ? static_cast<int>(delta)  : 0;
        const int availSrc  = src.getNumSamples() - srcOffset;
        const int availDst  = outLen - dstOffset;
        const int copyN     = juce::jmin(availSrc, availDst);

        if (copyN > 0)
        {
            for (int ch = 0; ch < chs; ++ch)
                aligned.copyFrom(ch, dstOffset, src, ch, srcOffset, copyN);
        }
        return aligned;
    }

    // Reset in-memory hub (mainly for unit tests)
    void resetMemoryForTests()
    {
        const juce::ScopedLock sl(lock);
        currentGuide = {};
    }

private:
    VoxLockLinkHub() = default;

    static juce::File getBridgeDir()
    {
        auto dir = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("VoxLockLinkBridge");
        if (!dir.exists())
            dir.createDirectory();
        return dir;
    }

    static void writeDiskBridge(const juce::AudioBuffer<float>& buf,
                                double sr,
                                int64_t hostStart,
                                bool hasStart,
                                uint64_t rev)
    {
        auto dir = getBridgeDir();
        auto tmpWav = dir.getChildFile("voxlock_link_guide.tmp.wav");
        auto finWav = dir.getChildFile("voxlock_link_guide.wav");
        auto tmpMeta = dir.getChildFile("voxlock_link_meta.tmp");
        auto finMeta = dir.getChildFile("voxlock_link_meta.txt");

        tmpWav.deleteFile();
        std::unique_ptr<juce::OutputStream> os(tmpWav.createOutputStream());
        if (os == nullptr)
            return;

        juce::WavAudioFormat wav;
        auto opts = juce::AudioFormatWriterOptions()
            .withSampleRate(sr)
            .withNumChannels(buf.getNumChannels())
            .withBitsPerSample(24);
        auto writer = wav.createWriterFor(os, opts);
        if (writer == nullptr)
            return;

        writer->writeFromAudioSampleBuffer(buf, 0, buf.getNumSamples());
        writer.reset();

        tmpWav.moveFileTo(finWav);

        const juce::String metaText = juce::String(rev) + "\n"
                                    + juce::String(sr, 2) + "\n"
                                    + juce::String(hostStart) + "\n"
                                    + (hasStart ? "1" : "0") + "\n";
        tmpMeta.replaceWithText(metaText);
        tmpMeta.moveFileTo(finMeta);
    }

    static bool readDiskMeta(uint64_t& outRev, double& outSr, int64_t& outStart, bool& outHasStart)
    {
        auto finMeta = getBridgeDir().getChildFile("voxlock_link_meta.txt");
        if (!finMeta.existsAsFile())
            return false;

        juce::StringArray lines;
        lines.addLines(finMeta.loadFileAsString());
        if (lines.size() < 4)
            return false;

        outRev      = static_cast<uint64_t>(lines[0].trim().getLargeIntValue());
        outSr       = lines[1].trim().getDoubleValue();
        outStart    = lines[2].trim().getLargeIntValue();
        outHasStart = (lines[3].trim() == "1");
        return outRev > 0 && outSr >= 8000.0;
    }

    static uint64_t readDiskMetaRevision()
    {
        uint64_t rev = 0; double sr = 0.0; int64_t st = 0; bool hs = false;
        return readDiskMeta(rev, sr, st, hs) ? rev : 0;
    }

    static void writeArmFile(uint64_t seq)
    {
        auto dir = getBridgeDir();
        auto f = dir.getChildFile("voxlock_link_arm.txt");
        const int64_t ts = juce::Time::currentTimeMillis();
        f.replaceWithText(juce::String(seq) + "\n" + juce::String(ts) + "\n");
    }

    static uint64_t readArmFile()
    {
        auto f = getBridgeDir().getChildFile("voxlock_link_arm.txt");
        if (!f.existsAsFile())
            return 0;
        juce::StringArray lines;
        lines.addLines(f.loadFileAsString());
        if (lines.size() < 2)
            return 0;
        const int64_t ts = lines[1].trim().getLargeIntValue();
        // Ignore stale arm timestamps older than 3 seconds
        if (std::abs(juce::Time::currentTimeMillis() - ts) > 3000)
            return 0;
        return static_cast<uint64_t>(lines[0].trim().getLargeIntValue());
    }

    mutable juce::CriticalSection lock;
    SharedGuidePayload currentGuide;
    std::atomic<uint64_t> localRevCounter { 1 };
    std::atomic<uint64_t> armSequence { 0 };
};

} // namespace vox
