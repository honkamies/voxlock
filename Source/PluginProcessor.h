#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Parameters.h"
#include "DSP/AlignmentTypes.h"
#include "DSP/AlignmentEngine.h"
#include "DSP/VoxLockLinkHub.h"
#include <array>
#include <atomic>
#include <memory>
#include <vector>

class VoxLockAudioProcessor : public juce::AudioProcessor,
                              private juce::Thread,
                              private juce::AudioProcessorValueTreeState::Listener
{
public:
    // Up to 12 independent DAW Timeline Clips / Dub Slots (each stores its own Guide + Dub + Aligned audio + DAW time range!)
    static constexpr int numDubSlots = 12;
    static constexpr int maxCaptureSeconds = 60;

    struct DubSlotSnapshot
    {
        juce::String label;
        juce::AudioBuffer<float> guideAudio;
        vox::AnalysisTrack guideAnalysis;
        juce::AudioBuffer<float> rawDub;
        vox::AnalysisTrack dubAnalysis;
        std::shared_ptr<const vox::AlignmentResult> result;
        std::vector<vox::SyncPoint> syncPoints;
        std::vector<vox::ProtectedRegion> protectedRegions;
        int64_t captureStartHostSample = 0;
        int64_t captureLengthSamples = 0;
        bool hasCapturedRegion = false;
    };

    // Pure helper for DAW timeline multi-clip matching (defined in vox::AlignmentTypes.h & unit-tested directly!)
    using TimelineRegionSpan = vox::TimelineRegionSpan;

    static int findClipIndexForHostSample(const TimelineRegionSpan* spans, int count,
                                          int64_t hostSample, int64_t preRollToleranceSamples) noexcept
    {
        return vox::findClipIndexForHostSample(spans, count, hostSample, preRollToleranceSamples);
    }

    static int chooseSlotIndexForCapture(const TimelineRegionSpan* spans, int count,
                                         int currentActiveSlot, int64_t newStart, int64_t newLen,
                                         bool hasHostPos) noexcept
    {
        return vox::chooseSlotIndexForCapture(spans, count, currentActiveSlot, newStart, newLen, hasHostPos);
    }

    VoxLockAudioProcessor();
    ~VoxLockAudioProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    void applyFactoryPreset(int idx);
    int getCurrentPresetIndex() const noexcept { return currentPresetIndex.load(std::memory_order_relaxed); }

    // Theme Selection Persistence (0=Obsidian Neon, 1=Arctic White, 2=Blood Metal)
    int getSelectedThemeIndex() const noexcept { return selectedThemeIndex.load(std::memory_order_relaxed); }
    void setSelectedThemeIndex(int idx) noexcept { selectedThemeIndex.store(juce::jlimit(0, 2, idx), std::memory_order_relaxed); }

    // DAW Input / Multi-Track Link Role (0=Sidechain, 1=Link GUIDE Send, 2=Link DUB Align)
    vox::LinkRole getLinkRole() const noexcept { return static_cast<vox::LinkRole>(linkRole.load(std::memory_order_relaxed)); }
    void setLinkRole(vox::LinkRole role);
    bool isSidechainBusEnabled() const noexcept { return sidechainBusActive.load(std::memory_order_relaxed); }
    bool isLinkGuideAvailable() const { return vox::VoxLockLinkHub::instance().hasPublishedGuide(); }
    bool isWaitingForHostPlay() const noexcept { return capturing.load(std::memory_order_relaxed) && !captureSawHostPlay.load(std::memory_order_relaxed) && hostPlayheadKnown.load(std::memory_order_relaxed); }

    // Multi-Clip / Dub Stack selection (0..11) + DAW Auto-Follow Clip Switching
    int getActiveDubSlot() const noexcept { return activeDubSlot.load(std::memory_order_relaxed); }
    void setActiveDubSlot(int slotIndex);
    bool isDawAutoFollowClip() const noexcept { return dawAutoFollowClip.load(std::memory_order_relaxed); }
    void setDawAutoFollowClip(bool enabled) noexcept { dawAutoFollowClip.store(enabled, std::memory_order_relaxed); }
    juce::String getClipDisplayName(int slotIndex) const;

    // Undo / Redo for parameters, Sync Pins & Protected Regions
    void pushUndoSnapshot();
    bool canUndo() const noexcept;
    bool canRedo() const noexcept;
    void performUndo();
    void performRedo();

    // Sidechain & VoxLock Link Capture Control (Auto-Starts & Auto-Stops on DAW Play/Stop!)
    void toggleCapture(bool allowBroadcastArm = true);
    void armCaptureFromLinkHub();
    void stopCaptureAndAlign();
    bool isCapturing() const noexcept { return capturing.load(std::memory_order_relaxed); }
    bool isAligning() const noexcept  { return aligning.load(std::memory_order_relaxed); }
    double getCapturedSeconds() const noexcept;

    // File I/O, Drag-to-DAW & Built-in Demo Vocal
    bool loadGuideFromFile(const juce::File& file);
    bool loadDubFromFile(const juce::File& file, int slotIndex = -1);
    bool exportAlignedWav(const juce::File& destFile, int slotIndex = -1);
    juce::File exportAlignedTempWavForDrag(int slotIndex = -1);
    void loadDemoVocalTakes();

    // Alignment Trigger & Guardrail Editing
    void requestRealign(int slotIndex = -1);
    void requestRealignAllLoaded();
    void addSyncPoint(double guideSec, double dubSec, int slotIndex = -1);
    void removeNearestSyncPoint(double guideSec, int slotIndex = -1);
    void clearSyncPoints(int slotIndex = -1);
    void addProtectedRegion(double startSec, double endSec, vox::ProtectMode mode = vox::ProtectMode::Both, int slotIndex = -1);
    void setProtectedRegionMode(int regionIndex, vox::ProtectMode mode, int slotIndex = -1);
    void removeProtectedRegion(int regionIndex, int slotIndex = -1);
    void clearProtectedRegions(int slotIndex = -1);

    // Audition & DAW-Synced Transport Control
    void toggleAuditionPlay();
    void stopAuditionPlay();
    bool isAuditionPlaying() const noexcept { return auditionPlaying.load(std::memory_order_relaxed); }
    bool isHostPlaying() const noexcept     { return hostTransportPlaying.load(std::memory_order_relaxed); }
    bool isAnyTransportPlaying() const noexcept { return auditionPlaying.load(std::memory_order_relaxed) || hostTransportPlaying.load(std::memory_order_relaxed) || capturing.load(std::memory_order_relaxed); }
    bool isDawTimelineSynced() const noexcept   { return hostPlayheadSynced.load(std::memory_order_relaxed); }
    double getCaptureRegionOriginSec() const noexcept { return captureRegionOriginSec.load(std::memory_order_relaxed); }
    void setAuditionPositionSec(double sec);
    double getAuditionPositionSec() const noexcept;
    double getActivePlayheadSec() const noexcept;
    double getCurrentSampleRate() const noexcept { return sessionSampleRate.load(std::memory_order_relaxed); }

    // Thread-safe snapshots for UI (uses per-clip Guide when available, falling back to shared guideBuffer!)
    juce::CriticalSection& getDataLock() noexcept { return dataLock; }
    const juce::AudioBuffer<float>& getGuideBufferLocked() const noexcept
    {
        const auto& s = dubSlots[static_cast<size_t>(juce::jlimit(0, numDubSlots - 1, getActiveDubSlot()))];
        return (s.guideAudio.getNumSamples() > 0) ? s.guideAudio : guideBuffer;
    }
    const vox::AnalysisTrack& getGuideAnalysisLocked() const noexcept
    {
        const auto& s = dubSlots[static_cast<size_t>(juce::jlimit(0, numDubSlots - 1, getActiveDubSlot()))];
        return (s.guideAudio.getNumSamples() > 0) ? s.guideAnalysis : guideAnalysis;
    }
    const DubSlotSnapshot& getDubSlotLocked(int idx) const noexcept { return dubSlots[static_cast<size_t>(juce::jlimit(0, numDubSlots - 1, idx))]; }
    juce::String getStatusMessage() const;

    // Live Input/Output Meters
    float getGuideLivePeakDb() const noexcept { return guideLivePeakDb.load(std::memory_order_relaxed); }
    float getDubLivePeakDb() const noexcept   { return dubLivePeakDb.load(std::memory_order_relaxed); }
    float getOutLivePeakDb() const noexcept   { return outLivePeakDb.load(std::memory_order_relaxed); }
    uint32_t getVisualRevision() const noexcept { return visualRevision.load(std::memory_order_relaxed); }

private:
    struct EditSnapshot
    {
        juce::ValueTree paramTree;
        std::array<std::vector<vox::SyncPoint>, numDubSlots> pins;
        std::array<std::vector<vox::ProtectedRegion>, numDubSlots> regions;
    };

    EditSnapshot captureEditSnapshot();
    void restoreEditSnapshot(const EditSnapshot& snap);

    void run() override;
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    bool loadAudioFileResampled(const juce::File& file, juce::AudioBuffer<float>& dest);
    vox::AlignmentSettings readCurrentSettings(int slotIndex) const;
    void setStatusMessage(const juce::String& msg);
    static juce::String formatTimestampMmSs(double sec);

    juce::AudioProcessorValueTreeState apvts;

    // Raw parameter atomics
    std::atomic<float>* pSmartAlign    = nullptr;
    std::atomic<float>* pAlignRule     = nullptr;
    std::atomic<float>* pMaxTimDiffMs  = nullptr;
    std::atomic<float>* pTimingTight   = nullptr;
    std::atomic<float>* pMaxShiftMs    = nullptr;
    std::atomic<float>* pWarpSmoothMs  = nullptr;
    std::atomic<float>* pPitchMode     = nullptr;
    std::atomic<float>* pMaxPitchDiffC = nullptr;
    std::atomic<float>* pPitchTight    = nullptr;
    std::atomic<float>* pMaxPitchSt    = nullptr;
    std::atomic<float>* pTransposeSt   = nullptr;
    std::atomic<float>* pFormantPres   = nullptr;
    std::atomic<float>* pFormantShift  = nullptr;
    std::atomic<float>* pGroupLink     = nullptr;
    std::atomic<float>* pAlignMix      = nullptr;
    std::atomic<float>* pOutGainDb     = nullptr;
    std::atomic<float>* pGuideMonDb    = nullptr;
    std::atomic<float>* pAuditionMode  = nullptr;

    mutable juce::CriticalSection dataLock;
    juce::AudioBuffer<float> guideBuffer;
    vox::AnalysisTrack guideAnalysis;
    std::array<DubSlotSnapshot, numDubSlots> dubSlots;

    // Undo / Redo stacks
    mutable juce::CriticalSection undoLock;
    std::vector<EditSnapshot> undoStack;
    std::vector<EditSnapshot> redoStack;
    bool restoringUndo = false;

    // Lock-free multi-clip playback pointers
    juce::SpinLock playbackLock;
    std::shared_ptr<const juce::AudioBuffer<float>> playbackGuide;
    std::array<std::shared_ptr<const juce::AudioBuffer<float>>, numDubSlots> playbackSlotGuide;
    std::array<std::shared_ptr<const juce::AudioBuffer<float>>, numDubSlots> playbackRawDub;
    std::array<std::shared_ptr<const vox::AlignmentResult>, numDubSlots> playbackAligned;
    std::array<TimelineRegionSpan, numDubSlots> playbackSpans {};

    // Pre-allocated audio-thread capture buffers
    juce::AudioBuffer<float> captureGuideBuf;
    juce::AudioBuffer<float> captureDubBuf;
    std::atomic<int> captureWritePos { 0 };
    std::atomic<int> captureMaxSamples { 0 };
    std::atomic<int64_t> captureFirstHostSample { 0 };
    std::atomic<bool> captureHostPosSet { false };
    std::atomic<bool> captureHadSidechain { false };
    std::atomic<bool> captureSawHostPlay { false };
    std::atomic<bool> hostPlayheadKnown { false };
    std::atomic<bool> sidechainBusActive { false };
    std::atomic<bool> capturing { false };
    std::atomic<bool> capturePendingFinalize { false };
    std::atomic<int>  captureRoleSnapshot { 0 };

    // VoxLock Link Multi-Track Sync State
    std::atomic<int> linkRole { static_cast<int>(vox::LinkRole::Sidechain) };
    uint64_t lastSyncedGuideRev { 0 };
    uint64_t lastHandledArmSeq  { 0 };
    vox::SharedGuidePayload cachedLinkedGuide;
    void syncGuideFromLinkHubForSlot(int slotIndex, bool forceRealign);

    // Background worker coordination
    std::atomic<bool> aligning { false };
    std::atomic<int>  pendingAlignMask { 0 };
    std::atomic<int64_t> lastParamTouchMs { 0 };
    juce::WaitableEvent workerWakeEvent;

    // Audition & DAW-synced transport
    std::atomic<bool> auditionPlaying { false };
    std::atomic<int>  auditionSamplePos { 0 };
    std::atomic<bool> hostTransportPlaying { false };
    std::atomic<bool> prevHostTransportPlaying { false };
    std::atomic<bool> hostPlayheadSynced { false };
    std::atomic<double> hostPlayheadRelSec { -1.0 };
    std::atomic<double> captureRegionOriginSec { 0.0 };
    std::atomic<bool> dawAutoFollowClip { true };

    std::atomic<int> activeDubSlot { 0 };
    std::atomic<int> currentPresetIndex { 0 };
    std::atomic<int> selectedThemeIndex { 0 };
    std::atomic<double> sessionSampleRate { 48000.0 };
    std::atomic<uint32_t> visualRevision { 1 };

    std::atomic<float> guideLivePeakDb { -96.0f };
    std::atomic<float> dubLivePeakDb   { -96.0f };
    std::atomic<float> outLivePeakDb   { -96.0f };

    mutable juce::CriticalSection statusLock;
    juce::String statusMessage { "Ready - Capture clips across your DAW timeline, drop WAVs, or click DEMO" };

    juce::AudioFormatManager formatManager;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxLockAudioProcessor)
};
