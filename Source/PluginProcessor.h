#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <array>
#include <cstdint>
#include "PluginStateModel.h"
#include "TimelineScratchEngine.h"
#include "BravoProjectPresets.h"
#include "RealHostDiagnostic.h"
#include "XYPadEngine.h"

class ToyotomiHideyoshiAudioProcessor final : public juce::AudioProcessor
{
public:
    ToyotomiHideyoshiAudioProcessor();
    ~ToyotomiHideyoshiAudioProcessor() override;

    void prepareToPlay (double sampleRate, int maximumExpectedSamplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    float consumeOutputPeak (int channel) noexcept;
    double getHostBpm() const noexcept { return hostBpm.load (std::memory_order_relaxed); }
    int getTimeSignatureNumerator() const noexcept { return timeSignatureNumerator.load (std::memory_order_relaxed); }
    int getTimeSignatureDenominator() const noexcept { return timeSignatureDenominator.load (std::memory_order_relaxed); }
    bool getHostSyncAvailable() const noexcept { return hostSyncAvailable.load (std::memory_order_relaxed); }
    bool getHostPlaying() const noexcept { return hostPlaying.load (std::memory_order_relaxed); }
    bool isHostSyncEnabled() const noexcept { return hostSyncEnabled.load (std::memory_order_relaxed); }
    double getEffectiveBpm() const noexcept;
    int getEffectiveTimeSignatureNumerator() const noexcept;
    int getEffectiveTimeSignatureDenominator() const noexcept;
    void setHostSyncEnabled (bool enabled) noexcept;
    int getCurrentTimelineSlot() const noexcept { return currentTimelineSlot.load (std::memory_order_relaxed); }
    bool isProjectPresetBarEditPending (int profileId, int bar,
                                        const PluginStateModel::TimelineSlot& desired) const noexcept
    {
        if (profileId < 1 || profileId > 3
            || currentTimelineSlot.load (std::memory_order_relaxed) != bar
            || latchedOverlayVisibleBarForUi.load (std::memory_order_relaxed) != bar)
            return false;
        return latchedOverlayPackedForUi.load (std::memory_order_relaxed) != packDspSlot (desired);
    }
    TimelineScratchEngine::Diagnostics getScratchDiagnostics() const noexcept { return scratchEngine.getDiagnostics(); }
    PluginStateModel& getStateModel() noexcept { return stateModel; }
    const PluginStateModel& getStateModel() const noexcept { return stateModel; }
    // Non-audio diagnostic/test interface; not UI, APVTS, state or automation.
    bool startHostDiagnosticForTest (const juce::File& folder, double seconds,
                                      size_t capacity = 32768, bool consumer = true);
    void stopHostDiagnosticForTest();

private:
    friend class RuntimeSmokeTestAccess;
    static void publishPeak (std::atomic<float>& destination, float value) noexcept;
    static uint64_t packDspSlot (const PluginStateModel::TimelineSlot&) noexcept;
    static TimelineScratchEngine::Slot unpackDspSlot (uint64_t) noexcept;
    void publishDspSlot (int, const PluginStateModel::TimelineSlot&) noexcept;

    std::atomic<float> outputPeakLeft { 0.0f };
    std::atomic<float> outputPeakRight { 0.0f };
    std::atomic<double> hostBpm { 120.0 };
    std::atomic<int> timeSignatureNumerator { 4 };
    std::atomic<int> timeSignatureDenominator { 4 };
    std::atomic<bool> hostSyncAvailable { false };
    std::atomic<bool> hostPlaying { false };
    std::atomic<bool> hostSyncEnabled { true };
    std::atomic<bool> xyBypass { false };
    std::atomic<int> projectPresetIdForDsp { 0 };
    std::atomic<uint32_t> projectPresetOverrideSequence { 0 };
    std::array<std::atomic<uint64_t>, PluginStateModel::kNumBars> projectPresetOverrideSlots;
    // Audio-thread cache of the last coherent state-model publication.
    std::array<uint64_t, PluginStateModel::kNumBars> projectPresetOverrideCache {};
    uint32_t projectPresetOverrideCacheSequence = 0;
    int projectPresetOverrideCacheProfile = 0;
    int64_t latchedOverlayAbsoluteBar = -1;
    TimelineScratchEngine::Slot latchedOverlaySlot {};
    std::atomic<double> internalBpmForDsp { 120.0 };
    std::atomic<int> internalTimeSigNumeratorForDsp { 4 }, internalTimeSigDenominatorForDsp { 4 };
    std::atomic<int> currentTimelineSlot { -1 };
    std::atomic<int> latchedOverlayVisibleBarForUi { -1 };
    std::atomic<uint64_t> latchedOverlayPackedForUi { 0 };
    std::array<std::atomic<uint64_t>, PluginStateModel::kNumBars> dspSlots;
    std::array<TimelineScratchEngine::Slot, PluginStateModel::kNumBars> bravo1Slots, bravo2Slots, bravoPatternSlots;
    TimelineScratchEngine scratchEngine;
    juce::AudioBuffer<float> xyDryBuffer, xyRenderedBuffer, xyReadyMask;
    XYPadEngine::Transport xyTransport;
    static constexpr int xyReportedLatencySamples = 1024;
    std::array<std::array<float, xyReportedLatencySamples>, 2> delayedDry {};
    std::array<std::array<float, xyReportedLatencySamples>, 2> delayedPreset {};
    std::array<float, xyReportedLatencySamples> delayedDepth {};
    std::array<uint8_t, xyReportedLatencySamples> delayedPresetActive {}, delayedXyBypass {}, delayedXyBar {};
    int outputDelayWriteIndex = 0;
    uint32_t xyTimingGeneration = 1;
    int64_t xyTimingKey = 0;
    RealHostDiagnostic hostDiagnostic;
    double preparedSampleRate = 44100.0, internalQuarterPosition = 0.0,
           lastHostPpq = 0.0, lastObservedHostPpq = 0.0,
           lastHostBpmForContinuity = 120.0;
    int64_t lastHostSamplePosition = 0;
    int64_t predictedLoopNextSample = 0, predictedLoopWrappedSample = 0,
            predictedLoopPreviousSample = 0;
    int lastHostBlockSize = 0;
    double predictedLoopStartPpq = 0.0, predictedLoopEndPpq = 0.0,
           predictedLoopNextPpq = 0.0;
    bool internalWasPlaying = false, haveLastHostPpq = false,
         haveLastHostSamplePosition = false, haveLastObservedHostPpq = false,
         lastHostPpqWasExtrapolated = false,
         predictedLoopPending = false, predictedLoopHadSamples = false;
    PluginStateModel stateModel;
    XYPadEngine xyEngine;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ToyotomiHideyoshiAudioProcessor)
};
