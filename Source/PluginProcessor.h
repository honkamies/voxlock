#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_audio_formats/juce_audio_formats.h>
#include "Parameters.h"
#include "DSP/AlignmentTypes.h"
#include "DSP/AlignmentEngine.h"
#include <array>
#include <atomic>
#include <memory>

class VoxLockAudioProcessor : public juce::AudioProcessor,
                              private juce::Thread,
                              private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr int numDubSlots = 4;
    static constexpr int maxCaptureSeconds = 60;

    struct DubSlotSnapshot
    {
        juce::String label;
        juce::AudioBuffer<float> rawDub;
        vox::AnalysisTrack dubAnalysis;
        std::shared_ptr<const vox::AlignmentResult> result;
        std::vector<vox::SyncPoint> syncPoints;
        std::vector<vox::ProtectedRegion> protectedRegions;
        int64_t captureStartHostSample = 0;
        bool hasCapturedRegion = false;
    };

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

    // Multi-Dub Stack selection (0..3)
    int getActiveDubSlot() const noexcept { return activeDubSlot.load(std::memory_order_relaxed); }
    void setActiveDubSlot(int slotIndex);

    // Sidechain Capture Control
    void toggleCapture();
    void stopCaptureAndAlign();
    bool isCapturing() const noexcept { return capturing.load(std::memory_order_relaxed); }
    bool isAligning() const noexcept  { return aligning.load(std::memory_order_relaxed); }
    double getCapturedSeconds() const noexcept;

    // File I/O & Built-in Demo Vocal
    bool loadGuideFromFile(const juce::File& file);
    bool loadDubFromFile(const juce::File& file, int slotIndex = -1);
    bool exportAlignedWav(const juce::File& destFile, int slotIndex = -1);
    void loadDemoVocalTakes();

    // Alignment Trigger & Guardrail Editing
    void requestRealign(int slotIndex = -1);
    void addSyncPoint(double guideSec, double dubSec, int slotIndex = -1);
    void removeNearestSyncPoint(double guideSec, int slotIndex = -1);
    void clearSyncPoints(int slotIndex = -1);
    void addProtectedRegion(double startSec, double endSec, int slotIndex = -1);
    void clearProtectedRegions(int slotIndex = -1);

    // Audition Transport Control
    void toggleAuditionPlay();
    void stopAuditionPlay();
    bool isAuditionPlaying() const noexcept { return auditionPlaying.load(std::memory_order_relaxed); }
    void setAuditionPositionSec(double sec);
    double getAuditionPositionSec() const noexcept;
    double getCurrentSampleRate() const noexcept { return sessionSampleRate.load(std::memory_order_relaxed); }

    // Thread-safe snapshots for UI
    juce::CriticalSection& getDataLock() noexcept { return dataLock; }
    const juce::AudioBuffer<float>& getGuideBufferLocked() const noexcept { return guideBuffer; }
    const vox::AnalysisTrack& getGuideAnalysisLocked() const noexcept     { return guideAnalysis; }
    const DubSlotSnapshot& getDubSlotLocked(int idx) const noexcept       { return dubSlots[static_cast<size_t>(juce::jlimit(0, numDubSlots - 1, idx))]; }
    juce::String getStatusMessage() const;

    // Live Input/Output Meters
    float getGuideLivePeakDb() const noexcept { return guideLivePeakDb.load(std::memory_order_relaxed); }
    float getDubLivePeakDb() const noexcept   { return dubLivePeakDb.load(std::memory_order_relaxed); }
    float getOutLivePeakDb() const noexcept   { return outLivePeakDb.load(std::memory_order_relaxed); }

    // Revision counter increments whenever audio/alignment changes so UI knows when to redraw waveforms
    uint32_t getVisualRevision() const noexcept { return visualRevision.load(std::memory_order_relaxed); }

private:
    void run() override; // Background alignment worker thread
    void parameterChanged(const juce::String& parameterID, float newValue) override;
    bool loadAudioFileResampled(const juce::File& file, juce::AudioBuffer<float>& dest);
    vox::AlignmentSettings readCurrentSettings(int slotIndex) const;
    void setStatusMessage(const juce::String& msg);

    juce::AudioProcessorValueTreeState apvts;

    // Raw parameter atomics
    std::atomic<float>* pTimingTight  = nullptr;
    std::atomic<float>* pMaxShiftMs   = nullptr;
    std::atomic<float>* pWarpSmoothMs = nullptr;
    std::atomic<float>* pPhraseFlex   = nullptr;
    std::atomic<float>* pPitchMode    = nullptr;
    std::atomic<float>* pPitchTight   = nullptr;
    std::atomic<float>* pMaxPitchSt   = nullptr;
    std::atomic<float>* pTransposeSt  = nullptr;
    std::atomic<float>* pFormantPres  = nullptr;
    std::atomic<float>* pFormantShift = nullptr;
    std::atomic<float>* pAlignMix     = nullptr;
    std::atomic<float>* pOutGainDb    = nullptr;
    std::atomic<float>* pGuideMonDb   = nullptr;
    std::atomic<float>* pAuditionMode = nullptr;

    mutable juce::CriticalSection dataLock;
    juce::AudioBuffer<float> guideBuffer;
    vox::AnalysisTrack guideAnalysis;
    std::array<DubSlotSnapshot, numDubSlots> dubSlots;

    // Lock-free playback pointers (copied under lightweight SpinLock on audio thread)
    juce::SpinLock playbackLock;
    std::shared_ptr<const juce::AudioBuffer<float>> playbackGuide;
    std::array<std::shared_ptr<const juce::AudioBuffer<float>>, numDubSlots> playbackRawDub;
    std::array<std::shared_ptr<const vox::AlignmentResult>, numDubSlots> playbackAligned;
    std::array<int64_t, numDubSlots> playbackStartHostSample { 0, 0, 0, 0 };
    std::array<bool, numDubSlots> playbackHasHostRegion { false, false, false, false };

    // Pre-allocated audio-thread capture buffers (no allocation in processBlock)
    juce::AudioBuffer<float> captureGuideBuf;
    juce::AudioBuffer<float> captureDubBuf;
    std::atomic<int> captureWritePos { 0 };
    std::atomic<int> captureMaxSamples { 0 };
    std::atomic<int64_t> captureFirstHostSample { 0 };
    std::atomic<bool> captureHostPosSet { false };
    std::atomic<bool> captureHadSidechain { false };
    std::atomic<bool> capturing { false };
    std::atomic<bool> capturePendingFinalize { false };

    // Background worker coordination
    std::atomic<bool> aligning { false };
    std::atomic<int>  pendingAlignMask { 0 };
    std::atomic<int64_t> lastParamTouchMs { 0 };
    juce::WaitableEvent workerWakeEvent;

    // Audition transport
    std::atomic<bool> auditionPlaying { false };
    std::atomic<int>  auditionSamplePos { 0 };

    std::atomic<int> activeDubSlot { 0 };
    std::atomic<int> currentPresetIndex { 0 };
    std::atomic<double> sessionSampleRate { 48000.0 };
    std::atomic<uint32_t> visualRevision { 1 };

    std::atomic<float> guideLivePeakDb { -96.0f };
    std::atomic<float> dubLivePeakDb   { -96.0f };
    std::atomic<float> outLivePeakDb   { -96.0f };

    mutable juce::CriticalSection statusLock;
    juce::String statusMessage { "Ready - Load Demo Vocal, drop WAVs, or click CAPTURE with Sidechain" };

    juce::AudioFormatManager formatManager;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoxLockAudioProcessor)
};
