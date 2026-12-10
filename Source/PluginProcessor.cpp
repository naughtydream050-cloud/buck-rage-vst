#include "PluginProcessor.h"
#include "PluginEditorV2.h"
#include <cmath>
namespace
{
constexpr uint64_t kQuant = 65535;
constexpr uint64_t kProjectPresetOverridePresent = uint64_t { 1 } << 63;
uint64_t quantise (float value, float low, float high) noexcept
{
    return (uint64_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, (value - low) / (high - low)) * (float) kQuant);
}
float dequantise (uint64_t value, float low, float high) noexcept
{
    return low + (float) value / (float) kQuant * (high - low);
}
}
ToyotomiHideyoshiAudioProcessor::ToyotomiHideyoshiAudioProcessor()
    : AudioProcessor(BusesProperties().withInput("Input",juce::AudioChannelSet::stereo(),true).withOutput("Output",juce::AudioChannelSet::stereo(),true))
{
    xyEngine.useContinuousLivePath (true);
    for (auto& slot : dspSlots) slot.store (packDspSlot (PluginStateModel::TimelineSlot {}), std::memory_order_relaxed);
    for (auto& slot : projectPresetOverrideSlots) slot.store (0, std::memory_order_relaxed);
    bravo1Slots = BravoProjectPresets::make (1);
    bravo2Slots = BravoProjectPresets::make (2);
    bravoPatternSlots = BravoProjectPresets::make (3);
    stateModel.setDspSlotChangedCallback ([this] (int bar, const PluginStateModel::TimelineSlot& slot) { publishDspSlot (bar, slot); });
    stateModel.setDspXYMotionChangedCallback ([this] (int bar,
        const std::vector<PluginStateModel::MotionPoint>& points, uint32_t revision)
    {
        xyEngine.setTrajectory (bar, points, revision);
    });
    stateModel.setDspTimingChangedCallback ([this] (const PluginStateModel::UiState& ui)
    {
        xyBypass.store (ui.bypass, std::memory_order_relaxed);
        // Publish the active profile and its 64 BAR overrides as one bounded
        // lock-free snapshot. The audio thread accepts only an even, stable
        // sequence and otherwise keeps its previous snapshot.
        projectPresetOverrideSequence.fetch_add (1, std::memory_order_acq_rel);
        for (int bar = 0; bar < PluginStateModel::kNumBars; ++bar)
        {
            const auto& entry = stateModel.getProjectPresetBarOverride (ui.projectPresetId, bar);
            const auto packed = entry.present
                ? (packDspSlot (entry.slot) | kProjectPresetOverridePresent) : uint64_t { 0 };
            projectPresetOverrideSlots[(size_t) bar].store (packed, std::memory_order_relaxed);
        }
        projectPresetIdForDsp.store (ui.projectPresetId, std::memory_order_relaxed);
        projectPresetOverrideSequence.fetch_add (1, std::memory_order_release);
        hostSyncEnabled.store (ui.hostSync, std::memory_order_relaxed);
        internalBpmForDsp.store (ui.internalBpm, std::memory_order_relaxed);
        internalTimeSigNumeratorForDsp.store (ui.internalTimeSigNumerator, std::memory_order_relaxed);
        internalTimeSigDenominatorForDsp.store (ui.internalTimeSigDenominator, std::memory_order_relaxed);
    });
}
void ToyotomiHideyoshiAudioProcessor::prepareToPlay(double sampleRate, int maximumExpectedSamplesPerBlock)
{
    scratchEngine.setSampleTraceObserver (nullptr, nullptr);
    preparedSampleRate = juce::jmax (1.0, sampleRate);
    setLatencySamples (xyReportedLatencySamples);
    delayedDry = {};
    delayedPreset = {};
    delayedDepth = {};
    delayedPresetActive = {};
    delayedXyBypass = {};
    delayedXyBar.fill (255u);
    outputDelayWriteIndex = 0;
    scratchEngine.prepare (preparedSampleRate, maximumExpectedSamplesPerBlock, getTotalNumInputChannels());
    xyDryBuffer.setSize (2, maximumExpectedSamplesPerBlock, false, true, true);
    xyRenderedBuffer.setSize (2, maximumExpectedSamplesPerBlock, false, true, true);
    xyReadyMask.setSize (1, maximumExpectedSamplesPerBlock, false, true, true);
    // Reserve the bounded XY bank before processBlock can run. A later UI
    // recording only publishes atomic trajectory data and never reallocates.
    xyEngine.prepare (preparedSampleRate, maximumExpectedSamplesPerBlock, true, true);
    hostDiagnostic.configureFromMarker (preparedSampleRate);
    if (hostDiagnostic.isEnabled())
        scratchEngine.setSampleTraceObserver (RealHostDiagnostic::observe, &hostDiagnostic);
    internalQuarterPosition = lastHostPpq = lastObservedHostPpq = 0.0;
    lastHostBpmForContinuity = 120.0;
    lastHostSamplePosition = 0; lastHostBlockSize = 0;
    haveLastHostPpq = haveLastHostSamplePosition = haveLastObservedHostPpq = internalWasPlaying = false;
    lastHostPpqWasExtrapolated = false;
    predictedLoopPending = predictedLoopHadSamples = false;
    xyTimingKey = 0;
    xyTimingGeneration = 1;
}
ToyotomiHideyoshiAudioProcessor::~ToyotomiHideyoshiAudioProcessor()
{
    scratchEngine.setSampleTraceObserver (nullptr, nullptr);
    hostDiagnostic.stopAndFlush();
}
void ToyotomiHideyoshiAudioProcessor::releaseResources()
{
    scratchEngine.setSampleTraceObserver (nullptr, nullptr);
    hostDiagnostic.stopAndFlush();
    scratchEngine.release();
    xyEngine.release();
    xyDryBuffer.setSize (0, 0);
    xyRenderedBuffer.setSize (0, 0);
    xyReadyMask.setSize (0, 0);
}
bool ToyotomiHideyoshiAudioProcessor::startHostDiagnosticForTest (const juce::File& folder,
                                                                double seconds, size_t capacity, bool consumer)
{
    scratchEngine.setSampleTraceObserver (nullptr, nullptr);
    const auto started = hostDiagnostic.startForTest (folder, preparedSampleRate, seconds, capacity, consumer);
    if (started) scratchEngine.setSampleTraceObserver (RealHostDiagnostic::observe, &hostDiagnostic);
    return started;
}
void ToyotomiHideyoshiAudioProcessor::stopHostDiagnosticForTest()
{
    scratchEngine.setSampleTraceObserver (nullptr, nullptr);
    hostDiagnostic.stopAndFlush();
}
void ToyotomiHideyoshiAudioProcessor::getStateInformation(juce::MemoryBlock& d){if(auto x=stateModel.toValueTree().createXml())copyXmlToBinary(*x,d);} void ToyotomiHideyoshiAudioProcessor::setStateInformation(const void*d,int s){if(auto x=getXmlFromBinary(d,s))if(stateModel.fromValueTree(juce::ValueTree::fromXml(*x)))hostSyncEnabled.store(stateModel.getUiState().hostSync,std::memory_order_relaxed);}
bool ToyotomiHideyoshiAudioProcessor::isBusesLayoutSupported(const BusesLayout& l)const{auto o=l.getMainOutputChannelSet();return(o==juce::AudioChannelSet::mono()||o==juce::AudioChannelSet::stereo())&&o==l.getMainInputChannelSet();}
void ToyotomiHideyoshiAudioProcessor::publishPeak(std::atomic<float>&d,float v)noexcept{auto c=d.load();while(v>c&&!d.compare_exchange_weak(c,v)){}}
uint64_t ToyotomiHideyoshiAudioProcessor::packDspSlot (const PluginStateModel::TimelineSlot& slot) noexcept
{
    const auto fixedBravoStair = slot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::fixedBravoStair;
    const auto customBravoStair = slot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::customBravoStair
        || (slot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::preset
            && slot.preset == PluginStateModel::ScratchPreset::custom
            && slot.customEffectId == PluginStateModel::kBravoStairCustomEffectId);
    const auto preset = fixedBravoStair || customBravoStair
        ? TimelineScratchEngine::Preset::stairAccelerate
        : static_cast<TimelineScratchEngine::Preset> (static_cast<uint8_t> (slot.preset));
    return (uint64_t) static_cast<uint8_t> (preset)
         | ((uint64_t) static_cast<uint8_t> (slot.length) << 4)
         | (quantise (slot.speed, PluginStateModel::kMinSpeed, PluginStateModel::kMaxSpeed) << 7)
         | (quantise (slot.pitch, PluginStateModel::kMinPitch, PluginStateModel::kMaxPitch) << 23)
         | (quantise (slot.depth, 0.0f, 1.0f) << 39)
         | ((uint64_t) customBravoStair << 55);
}
TimelineScratchEngine::Slot ToyotomiHideyoshiAudioProcessor::unpackDspSlot (uint64_t packed) noexcept
{
    TimelineScratchEngine::Slot slot;
    slot.preset = static_cast<TimelineScratchEngine::Preset> (packed & 0x0f);
    slot.length = static_cast<TimelineScratchEngine::Length> ((packed >> 4) & 0x07);
    slot.speed = dequantise ((packed >> 7) & kQuant, PluginStateModel::kMinSpeed, PluginStateModel::kMaxSpeed);
    slot.pitch = dequantise ((packed >> 23) & kQuant, PluginStateModel::kMinPitch, PluginStateModel::kMaxPitch);
    slot.depth = dequantise ((packed >> 39) & kQuant, 0.0f, 1.0f);
    slot.customStairControls = ((packed >> 55) & 1u) != 0;
    return slot;
}
void ToyotomiHideyoshiAudioProcessor::publishDspSlot (int bar, const PluginStateModel::TimelineSlot& slot) noexcept
{
    if (PluginStateModel::hasSelectedBar (bar)) dspSlots[(size_t) bar].store (packDspSlot (slot), std::memory_order_release);
}
void ToyotomiHideyoshiAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;
    for (int channel = getTotalNumInputChannels(); channel < getTotalNumOutputChannels(); ++channel)
        buffer.clear (channel, 0, buffer.getNumSamples());
    bool readPosition = false, playing = false, hostIsLooping = false;
    juce::Optional<juce::AudioPlayHead::LoopPoints> hostLoopPoints;
    int timelineSlot = -1; double hostPpq = 0.0;
    double rawHostPpq = 0.0;
    bool rawHostPpqPresent = false;
    int64_t hostSamplePosition = 0;
    bool hasHostPpq = false, hasHostSamplePosition = false, discontinuity = false;
    auto discontinuityReason = TimelineScratchEngine::DiscontinuityReason::none;
    if (auto* playHead = getPlayHead())
        if (auto position = playHead->getPosition())
        {
            readPosition = true;
            playing = position->getIsPlaying();
            hostIsLooping = position->getIsLooping();
            hostLoopPoints = position->getLoopPoints();
            if (auto ppq = position->getPpqPosition())
            {
                rawHostPpq = *ppq;
                rawHostPpqPresent = true;
            }
            if (auto bpm = position->getBpm()) hostBpm.store (*bpm, std::memory_order_relaxed);
            if (auto time = position->getTimeSignature())
            {
                timeSignatureNumerator.store (time->numerator, std::memory_order_relaxed);
                timeSignatureDenominator.store (time->denominator, std::memory_order_relaxed);
            }
            if (auto timeInSamples = position->getTimeInSamples())
            {
                hostSamplePosition = *timeInSamples;
                hasHostSamplePosition = true;
            }
            if (playing && hostSyncEnabled.load (std::memory_order_relaxed))
                if (auto ppq = position->getPpqPosition(); ppq.hasValue() && std::isfinite (*ppq))
                {
                    hostPpq = *ppq; hasHostPpq = true;
                }
        }
    const auto syncEnabled = hostSyncEnabled.load (std::memory_order_relaxed);
    const auto effectiveBpm = juce::jmax (1.0, getEffectiveBpm());
    const auto numerator = getEffectiveTimeSignatureNumerator();
    const auto denominator = getEffectiveTimeSignatureDenominator();
    const auto quartersPerBar = juce::jmax (0.25, (double) numerator * 4.0 / (double) denominator);
    TimelineScratchEngine::Transport transport;
    bool hostPpqIsExtrapolated = false;
    transport.playing = playing;
    transport.quartersPerBar = quartersPerBar;
    transport.secondsPerQuarter = 60.0 / effectiveBpm;
    transport.barPhasePerSample = effectiveBpm / (60.0 * preparedSampleRate * quartersPerBar);
    // A missing PPQ can be extrapolated only from a prior valid host position.
    // Without one, Host Sync must remain dry rather than inventing an internal BAR.
    if (syncEnabled && playing && ! hasHostPpq && haveLastHostPpq)
    {
        const auto elapsedSamples = (double) juce::jmax (1, lastHostBlockSize);
        hostPpq = lastHostPpq + elapsedSamples / preparedSampleRate
            * (lastHostBpmForContinuity + effectiveBpm) / 120.0;
        hasHostPpq = true;
        hostPpqIsExtrapolated = true;
    }

    if (syncEnabled && hasHostPpq)
    {
        // The previous block may have crossed a known loop boundary inside
        // the block. Match the next host callback to that already-applied
        // event before considering its backward PPQ a second reset.
        bool confirmedPredictedLoop = false;
        if (predictedLoopPending)
        {
            const auto ppqTolerance = juce::jmax (1.0e-6,
                4.0 * effectiveBpm / (60.0 * preparedSampleRate));
            const auto sameLoop = hostIsLooping && hostLoopPoints.hasValue()
                && std::abs (hostLoopPoints->ppqStart - predictedLoopStartPpq) <= ppqTolerance
                && std::abs (hostLoopPoints->ppqEnd - predictedLoopEndPpq) <= ppqTolerance;
            const auto samePosition = std::abs (hostPpq - predictedLoopNextPpq) <= ppqTolerance;
            const auto sampleMatches = ! predictedLoopHadSamples || ! hasHostSamplePosition
                || std::abs (hostSamplePosition - predictedLoopNextSample) <= 4
                || std::abs (hostSamplePosition - predictedLoopWrappedSample) <= 4
                || hostSamplePosition == predictedLoopPreviousSample;
            confirmedPredictedLoop = sameLoop && samePosition && sampleMatches;
            predictedLoopPending = false;
        }
        // Prefer sample positions when they are trustworthy, but some hosts
        // expose a stale value while their PPQ stream remains continuous. A
        // stale sample position alone must not repeatedly clear history and
        // starve a buffer-based effect of its capture material.
        if (! internalWasPlaying || ! haveLastHostPpq)
        {
            discontinuity = true;
            discontinuityReason = TimelineScratchEngine::DiscontinuityReason::start;
        }
        const auto previousHostBlockSize = lastHostBlockSize;
        bool samplePositionJump = false;
        if (hasHostSamplePosition)
        {
            if (haveLastHostSamplePosition)
            {
                const auto expected = lastHostSamplePosition + (int64_t) lastHostBlockSize;
                const auto error = hostSamplePosition - expected;
                samplePositionJump = std::abs (error) > 2;
            }
            lastHostSamplePosition = hostSamplePosition;
            lastHostBlockSize = buffer.getNumSamples();
            haveLastHostSamplePosition = true;
        }

        bool ppqJump = false;
        bool stalePpq = false;
        const auto expectedDelta = (double) juce::jmax (1, previousHostBlockSize)
            / preparedSampleRate * (lastHostBpmForContinuity + effectiveBpm) / 120.0;
        const auto ppqTolerance = juce::jmax (1.0e-6,
            4.0 * effectiveBpm / (60.0 * preparedSampleRate));
        if (haveLastHostPpq)
        {
            const auto rawDelta = rawHostPpqPresent ? rawHostPpq - lastObservedHostPpq : 0.0;
            // A host can resume its PPQ stream at the synthetic position we
            // extrapolated during the preceding stale/missing callback. That
            // catch-up callback may have zero PPQ delta even though the audio
            // clock advanced normally; it is synchronization, not a seek.
            const auto ppqCaughtUpToExtrapolation = rawHostPpqPresent
                && lastHostPpqWasExtrapolated
                && std::abs (rawHostPpq - lastHostPpq) <= ppqTolerance
                && expectedDelta > ppqTolerance;
            if (ppqCaughtUpToExtrapolation)
                hostPpq = rawHostPpq;
            stalePpq = ! ppqCaughtUpToExtrapolation
                && rawHostPpqPresent && haveLastObservedHostPpq
                && std::abs (rawDelta) <= ppqTolerance && expectedDelta > ppqTolerance;
            if (stalePpq)
            {
                hostPpq = lastHostPpq + expectedDelta;
                hostPpqIsExtrapolated = true;
            }

            const auto actualDelta = hostPpq - lastHostPpq;
            const auto error = actualDelta - expectedDelta;
            const auto jumpTolerance = juce::jmax (ppqTolerance, std::abs (expectedDelta) * 0.35);
            if (! stalePpq && ! ppqCaughtUpToExtrapolation
                && (actualDelta < -ppqTolerance || std::abs (error) > jumpTolerance))
                ppqJump = true;
        }

        if (ppqJump)
        {
            discontinuity = true;
            discontinuityReason = samplePositionJump
                ? TimelineScratchEngine::DiscontinuityReason::samplePositionJump
                : TimelineScratchEngine::DiscontinuityReason::ppqJump;
            // Some FL transport paths expose isLooping but omit LoopPoints.
            // A backwards PPQ/sample jump in that state is still a loop
            // re-entry, so preserve the continuously-written history while
            // resetting the preset runtime at BAR1.
            if (hostIsLooping && (samplePositionJump || hostPpq < lastHostPpq))
                discontinuityReason = TimelineScratchEngine::DiscontinuityReason::loopWrap;
            if (hostIsLooping && hostLoopPoints.hasValue())
            {
                const auto ppqPerSample = effectiveBpm / (60.0 * preparedSampleRate);
                const auto tolerance = ppqPerSample * (double) juce::jmax (4, buffer.getNumSamples());
                if (hostPpq <= hostLoopPoints->ppqStart + tolerance)
                    discontinuityReason = TimelineScratchEngine::DiscontinuityReason::loopWrap;
            }
        }

        // A confirmed callback describes the mid-block loop event already
        // applied by the engine, so suppress the block-start reset. It still
        // carries loopWrap telemetry for the confirmation.
        if (confirmedPredictedLoop)
        {
            discontinuity = true;
            discontinuityReason = TimelineScratchEngine::DiscontinuityReason::loopWrap;
            transport.confirmedPredictedLoop = true;
        }

        // Use absolute PPQ for both DSP slot selection and the red playback
        // indicator. The edit-selected (yellow) BAR remains independent.
        const auto barPosition = hostPpq / quartersPerBar;
        const auto hostBar = (int64_t) std::floor (barPosition);
        transport.absoluteStartBar = hostBar;
        transport.startBar = (int) (((hostBar % PluginStateModel::kNumBars)
            + PluginStateModel::kNumBars) % PluginStateModel::kNumBars);
        transport.startBarPhase = barPosition - std::floor (barPosition);
        timelineSlot = transport.startBar;

        if (rawHostPpqPresent && ! stalePpq)
        {
            lastObservedHostPpq = rawHostPpq;
            haveLastObservedHostPpq = true;
        }
        lastHostPpq = hostPpq;
        lastHostPpqWasExtrapolated = hostPpqIsExtrapolated;
        lastHostBpmForContinuity = effectiveBpm;
        lastHostBlockSize = buffer.getNumSamples();
        haveLastHostPpq = true;

        if (hostIsLooping && hostLoopPoints.hasValue())
        {
            const auto ppqPerSample = effectiveBpm / (60.0 * preparedSampleRate);
            const auto blockPpqEnd = hostPpq + ppqPerSample * (double) buffer.getNumSamples();
            if (hostPpq < hostLoopPoints->ppqEnd && blockPpqEnd > hostLoopPoints->ppqEnd)
            {
                const auto offset = juce::jlimit (0, buffer.getNumSamples() - 1,
                    (int) std::ceil ((hostLoopPoints->ppqEnd - hostPpq) / ppqPerSample));
                const auto loopBarPosition = hostLoopPoints->ppqStart / quartersPerBar;
                const auto loopStartBar = (int) ((((int64_t) std::floor (loopBarPosition)
                    % PluginStateModel::kNumBars) + PluginStateModel::kNumBars) % PluginStateModel::kNumBars);
                const auto loopStartPhase = loopBarPosition - std::floor (loopBarPosition);
                transport.loopBoundarySample = offset;
                transport.loopStartBar = loopStartBar;
                transport.absoluteLoopStartBar = (int64_t) std::floor (loopBarPosition);
                transport.loopStartPhase = loopStartPhase;
                predictedLoopPending = true;
                predictedLoopHadSamples = hasHostSamplePosition;
                predictedLoopStartPpq = hostLoopPoints->ppqStart;
                predictedLoopEndPpq = hostLoopPoints->ppqEnd;
                predictedLoopNextPpq = hostLoopPoints->ppqStart
                    + (blockPpqEnd - hostLoopPoints->ppqEnd);
                predictedLoopPreviousSample = hostSamplePosition;
                predictedLoopNextSample = hostSamplePosition + buffer.getNumSamples();
                predictedLoopWrappedSample = predictedLoopNextSample - (int64_t) std::llround (
                    (hostLoopPoints->ppqEnd - hostLoopPoints->ppqStart)
                    * 60.0 * preparedSampleRate / effectiveBpm);
            }
        }
    }
    else if (! syncEnabled)
    {
        predictedLoopPending = false;
        if (playing && ! internalWasPlaying)
        {
            internalQuarterPosition = 0.0;
            discontinuity = true;
            discontinuityReason = TimelineScratchEngine::DiscontinuityReason::start;
        }
        const auto barPosition = internalQuarterPosition / quartersPerBar;
        const auto internalBar = (int64_t) std::floor (barPosition);
        transport.absoluteStartBar = playing ? (int64_t) internalBar : -1;
        transport.startBar = playing ? (int) (((internalBar % PluginStateModel::kNumBars) + PluginStateModel::kNumBars) % PluginStateModel::kNumBars) : -1;
        transport.startBarPhase = barPosition - std::floor (barPosition);
        if (playing) internalQuarterPosition += effectiveBpm * (double) buffer.getNumSamples() / (60.0 * preparedSampleRate);
        timelineSlot = transport.startBar;
        haveLastHostPpq = haveLastHostSamplePosition = false;
        haveLastObservedHostPpq = false;
        lastHostPpqWasExtrapolated = false;
    }
    else
    {
        // Host Sync is active, but there is no valid host position to publish.
        // Keep DSP dry and do not synthesize an internal BAR/slot.
        predictedLoopPending = false;
        if (! playing)
        {
            haveLastHostPpq = haveLastHostSamplePosition = haveLastObservedHostPpq = false;
            lastHostPpq = lastObservedHostPpq = 0.0;
            lastHostSamplePosition = 0;
            lastHostBlockSize = 0;
            lastHostPpqWasExtrapolated = false;
        }
        transport.playing = false;
        transport.startBar = -1;
        transport.absoluteStartBar = -1;
        timelineSlot = -1;
    }
    transport.discontinuity = discontinuity;
    transport.discontinuityReason = discontinuityReason;
    internalWasPlaying = playing;
    std::array<TimelineScratchEngine::Slot, PluginStateModel::kNumBars> snapshot;
    for (int bar = 0; bar < PluginStateModel::kNumBars; ++bar)
        snapshot[(size_t) bar] = unpackDspSlot (dspSlots[(size_t) bar].load (std::memory_order_acquire));
    for (int attempt = 0; attempt < 2; ++attempt)
    {
        const auto before = projectPresetOverrideSequence.load (std::memory_order_acquire);
        if ((before & 1u) != 0 || before == projectPresetOverrideCacheSequence) break;
        std::array<uint64_t, PluginStateModel::kNumBars> candidate {};
        for (int bar = 0; bar < PluginStateModel::kNumBars; ++bar)
            candidate[(size_t) bar] = projectPresetOverrideSlots[(size_t) bar].load (std::memory_order_relaxed);
        const auto profile = projectPresetIdForDsp.load (std::memory_order_relaxed);
        const auto after = projectPresetOverrideSequence.load (std::memory_order_acquire);
        if (before == after && (after & 1u) == 0)
        {
            projectPresetOverrideCache = candidate;
            projectPresetOverrideCacheProfile = profile;
            projectPresetOverrideCacheSequence = after;
            break;
        }
    }
    const auto projectPresetId = projectPresetOverrideCacheProfile;
    const auto& audibleSlots = projectPresetId == 1 ? bravo1Slots
                             : projectPresetId == 2 ? bravo2Slots
                             : projectPresetId == 3 ? bravoPatternSlots
                                                    : snapshot;
    auto effectiveSlots = audibleSlots;
    if (projectPresetId >= 1 && projectPresetId <= 3)
        for (int bar = 0; bar < PluginStateModel::kNumBars; ++bar)
        {
            const auto packed = projectPresetOverrideCache[(size_t) bar];
            if ((packed & kProjectPresetOverridePresent) != 0)
                effectiveSlots[(size_t) bar] = unpackDspSlot (packed & ~kProjectPresetOverridePresent);
        }
    auto absoluteSchedule = BravoProjectPresets::absoluteSchedule (projectPresetId);
    if (absoluteSchedule.enabled())
    {
        absoluteSchedule.visibleSlots = effectiveSlots.data();
        absoluteSchedule.visibleSlotCount = PluginStateModel::kNumBars;
    }
    const auto absoluteStartBar = transport.playing && transport.startBar >= 0
        ? (int64_t) std::floor (TimelineScratchEngine::absoluteBarAtSample (transport, 0)) : -1;
    const auto packEngineSlot = [] (const TimelineScratchEngine::Slot& source) noexcept
    {
        return (uint64_t) static_cast<uint8_t> (source.preset)
             | ((uint64_t) static_cast<uint8_t> (source.length) << 4)
             | (quantise (source.speed, PluginStateModel::kMinSpeed, PluginStateModel::kMaxSpeed) << 7)
             | (quantise (source.pitch, PluginStateModel::kMinPitch, PluginStateModel::kMaxPitch) << 23)
             | (quantise (source.depth, 0.0f, 1.0f) << 39)
             | ((uint64_t) source.customStairControls << 55);
    };
    if (absoluteStartBar >= 0)
    {
        if (latchedOverlayAbsoluteBar != absoluteStartBar || transport.discontinuity)
        {
            latchedOverlayAbsoluteBar = absoluteStartBar;
            latchedOverlaySlot = absoluteSchedule.enabled()
                ? absoluteSchedule.slotAt (absoluteStartBar) : snapshot[(size_t) transport.startBar];
            latchedOverlayPackedForUi.store (packEngineSlot (latchedOverlaySlot), std::memory_order_relaxed);
            latchedOverlayVisibleBarForUi.store (absoluteStartBar < PluginStateModel::kNumBars
                ? (int) absoluteStartBar : -1, std::memory_order_relaxed);
        }
        if (absoluteStartBar < PluginStateModel::kNumBars)
            effectiveSlots[(size_t) absoluteStartBar] = latchedOverlaySlot;
    }
    else
    {
        latchedOverlayAbsoluteBar = -1;
        latchedOverlayVisibleBarForUi.store (-1, std::memory_order_relaxed);
    }
    if (absoluteSchedule.enabled())
    {
        absoluteSchedule.visibleSlots = effectiveSlots.data();
        absoluteSchedule.visibleSlotCount = PluginStateModel::kNumBars;
    }
    if (hostDiagnostic.isEnabled())
    {
        RealHostDiagnostic::Block block;
        block.frames = buffer.getNumSamples(); block.sampleRate = preparedSampleRate;
        block.bpm = effectiveBpm; block.numerator = numerator; block.denominator = denominator;
        block.playing = playing; block.looping = hostIsLooping;
        block.ppqPresent = rawHostPpqPresent; block.ppq = rawHostPpq;
        block.samplesPresent = hasHostSamplePosition; block.hostSamples = hostSamplePosition;
        block.loopPointsPresent = hostLoopPoints.hasValue();
        if (hostLoopPoints.hasValue())
        {
            block.loopStart = hostLoopPoints->ppqStart;
            block.loopEnd = hostLoopPoints->ppqEnd;
        }
        block.originBefore = 0.0; block.originAfter = 0.0;
        block.hostSync = hostSyncEnabled.load (std::memory_order_relaxed);
        block.startBar = transport.startBar; block.startPhase = transport.startBarPhase;
        block.loopBoundarySample = transport.loopBoundarySample;
        block.resetRequested = transport.discontinuity; block.resetReason = transport.discontinuityReason;
        hostDiagnostic.beginBlock (block);
    }
    uint64_t timingHash = 1469598103934665603ull;
    const auto addTimingValue = [&timingHash] (uint64_t value)
    {
        timingHash = (timingHash ^ value) * 1099511628211ull;
    };
    addTimingValue (static_cast<uint64_t> (std::llround (effectiveBpm * 1000.0)));
    addTimingValue (static_cast<uint64_t> (numerator));
    addTimingValue (static_cast<uint64_t> (denominator));
    addTimingValue (static_cast<uint64_t> (std::llround (preparedSampleRate)));
    const auto timingKey = static_cast<int64_t> (timingHash);
    if (timingKey != xyTimingKey)
    {
        xyTimingKey = timingKey;
        ++xyTimingGeneration;
        if (xyTimingGeneration == 0) ++xyTimingGeneration;
    }
    xyTransport.playing = transport.playing && syncEnabled ? (playing && hasHostPpq) : transport.playing;
    xyTransport.startBar = transport.startBar;
    xyTransport.startPhase = transport.startBarPhase;
    xyTransport.phasePerSample = transport.barPhasePerSample;
    xyTransport.loopBoundarySample = transport.loopBoundarySample;
    xyTransport.loopStartBar = transport.loopStartBar;
    xyTransport.loopStartPhase = transport.loopStartPhase;
    xyTransport.quartersPerBar = quartersPerBar;
    xyTransport.secondsPerQuarter = 60.0 / effectiveBpm;
    xyTransport.timingGeneration = xyTimingGeneration;
    xyTransport.resetHistory = transport.discontinuity
        && transport.discontinuityReason != TimelineScratchEngine::DiscontinuityReason::loopWrap;

    const auto canCopyDry = buffer.getNumSamples() <= xyDryBuffer.getNumSamples();
    const auto canRunXY = xyEngine.isEnabled() && canCopyDry;
    if (canCopyDry)
    {
        for (int channel = 0; channel < juce::jmin (2, buffer.getNumChannels()); ++channel)
            xyDryBuffer.copyFrom (channel, 0, buffer, channel, 0, buffer.getNumSamples());
        if (buffer.getNumChannels() == 1)
            xyDryBuffer.copyFrom (1, 0, buffer, 0, 0, buffer.getNumSamples());
    }
    if (canRunXY)
    {
        xyEngine.processLive (xyDryBuffer, xyRenderedBuffer, xyReadyMask, xyTransport, buffer.getNumSamples());
    }

    scratchEngine.process (buffer, transport, effectiveSlots, absoluteSchedule);
    const auto channels = juce::jmin (2, buffer.getNumChannels());
    const auto hasXyBlock = canRunXY && xyReadyMask.getNumSamples() >= buffer.getNumSamples()
                         && xyRenderedBuffer.getNumSamples() >= buffer.getNumSamples();
    const auto currentXyBypass = xyBypass.load (std::memory_order_relaxed);
    const auto boundaryFadeFrames = juce::jmax (1, juce::roundToInt (preparedSampleRate * 0.003));
    for (int i = 0; i < buffer.getNumSamples(); ++i)
    {
        int bar = transport.startBar;
        double phase = transport.startBarPhase + transport.barPhasePerSample * i;
        if (transport.loopBoundarySample >= 0 && i >= transport.loopBoundarySample)
        {
            phase = transport.loopStartPhase + transport.barPhasePerSample * (i - transport.loopBoundarySample);
            bar = transport.loopStartBar;
        }
        const auto crossed = static_cast<int> (std::floor (phase));
        bar = (bar + crossed) % PluginStateModel::kNumBars;
        if (bar < 0) bar += PluginStateModel::kNumBars;
        const auto hasCurrentBar = bar >= 0 && bar < PluginStateModel::kNumBars
            && transport.playing;
        const auto absoluteBar = hasCurrentBar
            ? (int64_t) std::floor (TimelineScratchEngine::absoluteBarAtSample (transport, i)) : -1;
        const auto slot = ! hasCurrentBar ? TimelineScratchEngine::Slot {}
            : (absoluteBar == latchedOverlayAbsoluteBar ? latchedOverlaySlot
                : (absoluteSchedule.enabled() ? absoluteSchedule.slotAt (absoluteBar)
                                               : effectiveSlots[(size_t) bar]));
        const auto currentDepth = hasCurrentBar ? juce::jlimit (0.0f, 1.0f, slot.depth) : 0.0f;
        const auto currentPresetActive = hasCurrentBar
            && slot.preset != TimelineScratchEngine::Preset::off;
        const auto currentXyBlend = hasXyBlock ? juce::jlimit (0.0f, 1.0f,
            xyReadyMask.getSample (0, i)) : 0.0f;
        const auto readIndex = static_cast<size_t> (outputDelayWriteIndex);
        const auto delayedDepthValue = delayedDepth[readIndex];
        const auto delayedPresetValue = delayedPresetActive[readIndex] != 0;
        const auto delayedBypassValue = delayedXyBypass[readIndex] != 0;
        const auto delayedBarValue = delayedXyBar[readIndex];
        delayedDepth[readIndex] = currentDepth;
        delayedPresetActive[readIndex] = currentPresetActive ? 1u : 0u;
        delayedXyBypass[readIndex] = currentXyBypass ? 1u : 0u;
        delayedXyBar[readIndex] = hasCurrentBar ? static_cast<uint8_t> (bar) : 255u;
        const auto phaseInBar = phase - static_cast<double> (crossed);
        const auto fadePhase = transport.barPhasePerSample * boundaryFadeFrames;
        const auto boundaryGain = fadePhase > 0.0
            ? static_cast<float> (juce::jlimit (0.0, 1.0, (1.0 - phaseInBar) / fadePhase)) : 1.0f;
        // PCM and mask are delayed together, but a prior BAR's XY must not
        // override the next BAR's Preset or its unprocessed output.
        const auto blend = delayedBypassValue || ! hasCurrentBar || delayedBarValue != bar
            ? 0.0f : currentXyBlend * boundaryGain;
        for (int channel = 0; channel < channels; ++channel)
        {
            const auto inputDry = canCopyDry ? xyDryBuffer.getSample (channel, i) : 0.0f;
            const auto inputPreset = buffer.getSample (channel, i);
            const auto dry = delayedDry[static_cast<size_t> (channel)][readIndex];
            const auto preset = delayedPreset[static_cast<size_t> (channel)][readIndex];
            const auto xy = hasXyBlock ? xyRenderedBuffer.getSample (channel, i) : 0.0f;
            delayedDry[static_cast<size_t> (channel)][readIndex] = inputDry;
            delayedPreset[static_cast<size_t> (channel)][readIndex] = inputPreset;
            // XY's ready mask is already delayed by its 1024-sample pitch
            // pipeline. Delaying it again here would misalign it with XY PCM.
            buffer.setSample (channel, i, XYPadEngine::mixLayers (dry, preset, xy,
                delayedDepthValue, delayedPresetValue, blend));
        }
        outputDelayWriteIndex = (outputDelayWriteIndex + 1) % xyReportedLatencySamples;
    }
    if (buffer.getNumChannels() > 0) publishPeak (outputPeakLeft, buffer.getMagnitude (0, 0, buffer.getNumSamples()));
    if (buffer.getNumChannels() > 1) publishPeak (outputPeakRight, buffer.getMagnitude (1, 0, buffer.getNumSamples()));
    hostPlaying.store (playing, std::memory_order_relaxed);
    currentTimelineSlot.store (timelineSlot, std::memory_order_relaxed);
    hostSyncAvailable.store (readPosition, std::memory_order_relaxed);
}
double ToyotomiHideyoshiAudioProcessor::getEffectiveBpm() const noexcept
{
    return isHostSyncEnabled() ? getHostBpm() : internalBpmForDsp.load (std::memory_order_relaxed);
}
int ToyotomiHideyoshiAudioProcessor::getEffectiveTimeSignatureNumerator() const noexcept
{
    return isHostSyncEnabled() ? getTimeSignatureNumerator() : internalTimeSigNumeratorForDsp.load (std::memory_order_relaxed);
}
int ToyotomiHideyoshiAudioProcessor::getEffectiveTimeSignatureDenominator() const noexcept
{
    return isHostSyncEnabled() ? getTimeSignatureDenominator() : internalTimeSigDenominatorForDsp.load (std::memory_order_relaxed);
}
void ToyotomiHideyoshiAudioProcessor::setHostSyncEnabled (bool enabled) noexcept
{
    stateModel.setHostSync (enabled);
    hostSyncEnabled.store (enabled, std::memory_order_relaxed);
}
float ToyotomiHideyoshiAudioProcessor::consumeOutputPeak(int c)noexcept{return(c==0?outputPeakLeft:outputPeakRight).exchange(0.0f);}
juce::AudioProcessorEditor* ToyotomiHideyoshiAudioProcessor::createEditor(){return new ToyotomiHideyoshiAudioProcessorEditorV2(*this);} juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter(){return new ToyotomiHideyoshiAudioProcessor();}
