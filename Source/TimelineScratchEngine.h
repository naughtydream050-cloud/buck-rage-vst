#pragma once

#include <JuceHeader.h>
#include <array>
#include <cstdint>
#include <cmath>
#include <vector>

// One realtime-safe engine serves the currently playing timeline BAR.  The
// 64 BARs are configuration snapshots, never 64 DSP instances.
class TimelineScratchEngine final
{
public:
    static constexpr double maxHistorySeconds = 10.0;
    enum class Preset : uint8_t { off, forwardCut, backspin, chirp, baby, transform, drag, zigzag, tapeBrake, custom, stairAccelerate };
    enum class Length : uint8_t { sixteenth, eighth, quarter, half, oneBar };
    enum class DiscontinuityReason : uint8_t { none, stopped, start, samplePositionJump, ppqJump, loopWrap };

    struct Slot final
    {
        Preset preset = Preset::off;
        Length length = Length::oneBar;
        float speed = 1.0f, pitch = 0.0f, depth = 1.0f;
        // Internal routing only; never serialized or set by fixed song presets.
        bool customStairControls = false;
    };

    // Immutable optional song schedule. Its zero-based indexes correspond to
    // absolute Host BARs and are never folded into the manual 64-BAR map.
    struct AbsoluteSchedule final
    {
        const Slot* slots = nullptr;
        int slotCount = 0;
        // Optional effective visible-map snapshot for absolute BAR 1-64.
        // Bars beyond this range always use the immutable song schedule above.
        const Slot* visibleSlots = nullptr;
        int visibleSlotCount = 0;

        const Slot& slotAt (int64_t absoluteBar) const noexcept
        {
            static const Slot dry {};
            if (visibleSlots != nullptr && absoluteBar >= 0 && absoluteBar < visibleSlotCount)
                return visibleSlots[(size_t) absoluteBar];
            return slots != nullptr && absoluteBar >= 0 && absoluteBar < slotCount
                ? slots[(size_t) absoluteBar] : dry;
        }

        bool enabled() const noexcept { return slots != nullptr && slotCount > 0; }
    };

    struct Transport final
        {
            bool playing = false, discontinuity = false;
            // A mid-block loop was already applied by the previous process call.
            bool confirmedPredictedLoop = false;
            DiscontinuityReason discontinuityReason = DiscontinuityReason::none;
            // Modulo-64 BAR for DSP slot selection and UI. Remains -1..63 when sync enabled.
            int startBar = -1;
            // Absolute timeline BAR from raw Host PPQ and internal clock. Can be <0 and >=64.
            int64_t absoluteStartBar = -1;
            double startBarPhase = 0.0, barPhasePerSample = 0.0, quartersPerBar = 4.0,
                   secondsPerQuarter = 0.5;
            int loopBoundarySample = -1, loopStartBar = 0;
            // Absolute loop BAR from Host LoopPoints PPQ start.
            int64_t absoluteLoopStartBar = 0;
            double loopStartPhase = 0.0;
        };

    // Zero-based absolute position; deliberately independent of manual BAR modulo.
    static double absoluteBarAtSample (const Transport& t, int sample) noexcept
    {
        const bool loop = t.loopBoundarySample >= 0 && sample >= t.loopBoundarySample;
        const auto base = loop ? t.absoluteLoopStartBar : t.absoluteStartBar;
        const auto phase = loop ? t.loopStartPhase : t.startBarPhase;
        const auto offset = loop ? sample - t.loopBoundarySample : sample;
        return (double) base + phase + t.barPhasePerSample * (double) offset;
    }

    struct BackspinReadState final
    {
        bool active = false, crossfading = false;
        double windowSamples = 0.0, windowStartSerial = 0.0, windowEndSerial = 0.0,
               primaryReadSerial = 0.0, secondaryReadSerial = 0.0,
               historyValidSamples = 0.0,
               reverseReadRate = 0.0;
        float wetRamp = 0.0f;
        uint32_t completedWraps = 0;
    };

    struct Diagnostics final
    {
        int playingBar = -1;
        Preset preset = Preset::off;
        double effectPhase = 0.0, historyValidSamples = 0.0,
               captureWindowSamples = 0.0, readPosition = 0.0, readRate = 0.0;
        double captureStartSerial = 0.0, captureEndSerial = 0.0;
        uint32_t wrapCount = 0, transportResetCount = 0;
        float effectiveWet = 0.0f;
        DiscontinuityReason discontinuityReason = DiscontinuityReason::none;
        double forwardCycleSamples = 0.0, forwardReadSamples = 0.0,
               forwardCyclePosition = 0.0;
        uint32_t forwardRetriggerCount = 0;
        bool forwardSourceEnded = false, motionSourceEnded = false;
        double motionPhase = 0.0, motionCycleSamples = 0.0, motionCapturePhase = 0.0;
        bool motionCaptured = false;
        double motionCandidateStartSerial = -1.0, motionCandidateSilenceSamples = 0.0;
        uint32_t motionCandidateCancelCount = 0;
    };

    void prepare (double sampleRate, int maxBlockSize, int channels);
    void release();
    void resetTransport (bool preserveHistory = false) noexcept;
    void process (juce::AudioBuffer<float>&, const Transport&, const std::array<Slot, 64>&,
                  const AbsoluteSchedule& = {}) noexcept;
    int getAllocatedHistorySamples() const noexcept { return historySamples; }
    BackspinReadState getBackspinReadState() const noexcept;
    Diagnostics getDiagnostics() const noexcept;
    static double tapeBrakePlaybackRate (double effectPhase, float speed) noexcept;

    // Diagnostic-only POD. Configure the observer outside process(); its callback
    // must only copy into preallocated storage and must never block or do I/O.
    struct SampleTrace final
    {
        uint64_t sampleIndex = 0, writerSerial = 0, barEntrySerial = 0;
        int localBar = -1, activeBar = -1;
        Preset preset = Preset::off;
        double barPhase = 0.0, effectPhase = 0.0, historyValidSamples = 0.0;
        double captureStartSerial = 0.0, captureEndSerial = 0.0;
        bool captured = false, motionGateEnabled = false, wetEvaluated = false;
        double motionCandidateStartSerial = -1.0, motionCandidateSilenceSamples = 0.0;
        uint32_t motionCandidateCancelCount = 0;
        double motionPhase = 0.0, motionCycle = 0.0, gate = 0.0;
        float dryLeft = 0.0f, dryRight = 0.0f, wetLeft = 0.0f, wetRight = 0.0f;
        float outputLeft = 0.0f, outputRight = 0.0f, effectiveWet = 0.0f;
        double readPosition = 0.0, readRate = 0.0;
        bool sourceEnded = false, waitingForDry = false;
        uint32_t transportResetCount = 0;
        DiscontinuityReason resetReason = DiscontinuityReason::none;
    };
    using SampleTraceObserver = void (*) (const SampleTrace&, void* context) noexcept;
    void setSampleTraceObserver (SampleTraceObserver observer, void* context) noexcept
    {
        traceObserver = observer;
        traceContext = context;
    }

private:
    static double lengthInQuarters (Length, double quartersPerBar) noexcept;
    bool canRead (double serial) const noexcept;
    float read (const std::vector<float>&, double serial) const noexcept;
    void write (int channel, float sample) noexcept;
    void beginBar (int bar, const Slot&, double quartersPerBar, double secondsPerQuarter) noexcept;
    bool beginBackspinCapture() noexcept;
    bool beginTapeBrakeCapture() noexcept;
    bool beginBabyCapture() noexcept;
    bool beginForwardCutCapture() noexcept;
    bool beginDragCapture() noexcept;
    bool beginMotionCapture() noexcept;
    bool beginStairCapture() noexcept;
    float wetSample (int channel, double barPhase, double quartersPerBar) noexcept;
    void advanceBackspinReadHeads() noexcept;
    void advanceBabyReadHead() noexcept;
    void advanceForwardCutReadHead() noexcept;
    double historyValidSamples() const noexcept;
    bool isWetReady() const noexcept;

    double sampleRateHz = 0.0;
    int historySamples = 0, channelCount = 0;
    std::array<std::vector<float>, 2> history;
    uint64_t writeSerial = 0, minimumReadableSerial = 0;
    int activeBar = -1;
    int64_t activeAbsoluteBar = -1;
    Slot activeSlot {};
    double activeDurationQuarters = 0.25, activeDurationSamples = 0.0,
           tapeReadSerial = 0.0, tapeWindowStartSerial = 0.0, tapeWindowEndSerial = 0.0,
           backspinWindowSamples = 0.0, backspinWindowStartSerial = 0.0,
           backspinWindowEndSerial = 0.0, backspinPrimaryReadSerial = 0.0,
           backspinSecondaryReadSerial = 0.0;
    double babyWindowSamples = 0.0, babyWindowStartSerial = 0.0,
           babyWindowEndSerial = 0.0, babyReadSerial = 0.0, babyCycleSample = 0.0;
    double dragWindowSamples = 0.0, dragWindowStartSerial = 0.0,
           dragWindowEndSerial = 0.0, dragReadSerial = 0.0;
    double forwardWindowSamples = 0.0, forwardWindowStartSerial = 0.0,
           forwardWindowEndSerial = 0.0, forwardReadSerial = 0.0,
           forwardSecondaryReadSerial = 0.0;
    double forwardCycleSamples = 0.0, forwardReadSamples = 0.0,
           forwardFadeSamples = 0.0, forwardCyclePosition = 0.0,
           forwardSourceSilenceSamples = 0.0;
    double motionWindowSamples = 0.0, motionWindowStartSerial = 0.0,
           motionWindowEndSerial = 0.0, motionPhase = 0.0,
           motionCycleSamples = 0.0, motionCapturePhase = 0.0,
           motionSourceSilenceSamples = 0.0,
           motionCandidateStartSerial = -1.0,
           motionCandidateSilenceSamples = 0.0;
    double stairWindowSamples = 0.0, stairSourceStartSerial = 0.0;
    double stairReadSerial = 0.0, stairRateMultiplier = 1.0;
    int stairLastAttack = -1;
    int backspinWrapSamples = 1, backspinWrapProgress = 1;
    int forwardWrapSamples = 1, forwardWrapProgress = 1;
    uint32_t backspinCompletedWraps = 0, forwardCompletedWraps = 0;
    float wetRamp = 0.0f;
    bool waitingForDry = false, backspinCaptured = false, tapeBrakeCaptured = false,
         babyCaptured = false, forwardCaptured = false, forwardSourceEnded = false,
         forwardSourceHasSignal = false, dragCaptured = false,
         motionCaptured = false, motionSourceEnded = false,
         motionSourceHasSignal = false, motionCandidateActive = false,
         stairCaptured = false;
    uint32_t motionCandidateCancelCount = 0;
    double diagnosticEffectPhase = 0.0, diagnosticReadPosition = 0.0, diagnosticReadRate = 0.0;
    float diagnosticEffectiveWet = 0.0f, diagnosticGate = 0.0f;
    uint32_t transportResetCount = 0;
    DiscontinuityReason lastDiscontinuityReason = DiscontinuityReason::none;
    SampleTraceObserver traceObserver = nullptr;
    void* traceContext = nullptr;
    uint64_t barEntrySerial = 0;
};
