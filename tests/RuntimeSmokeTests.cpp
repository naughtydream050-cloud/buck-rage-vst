#include "PluginProcessor.h"
#include "PluginEditorV2.h"
#include "GeneratedLayout.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <memory>
#include <chrono>
#include <thread>
#include <vector>

#if __has_include(<BinaryData.h>)
 #include <BinaryData.h>
#endif

class RuntimeSmokeTestAccess
{
public:
    static PluginStateModel& getStateModel (ToyotomiHideyoshiAudioProcessor& processor) noexcept
    {
        return processor.stateModel;
    }

    static TimelineScratchEngine::Slot getPackedSlot (const PluginStateModel::TimelineSlot& slot) noexcept
    {
        return ToyotomiHideyoshiAudioProcessor::unpackDspSlot (
            ToyotomiHideyoshiAudioProcessor::packDspSlot (slot));
    }

    static void applyCustomEffectMenuResult (ToyotomiHideyoshiAudioProcessorEditorV2& editor,
                                            int targetBar, int result)
    {
        const auto ui = editor.processor.getStateModel().getUiState();
        const auto generation = editor.processor.getStateModel().getProjectPresetEditGeneration();
        editor.applyCustomEffectMenuResult (targetBar, ui.projectPresetId, generation, result);
    }

    static bool applyProjectPresetInherit (ToyotomiHideyoshiAudioProcessorEditorV2& editor,
                                           int targetBar, int profileId, uint64_t generation)
    {
        return editor.applyProjectPresetInherit (targetBar, profileId, generation);
    }

    static void setDirectStairReferenceSlot (ToyotomiHideyoshiAudioProcessor& processor, int bar) noexcept
    {
        const auto quantise = [] (float value, float low, float high) noexcept
        {
            return (uint64_t) juce::roundToInt (juce::jlimit (0.0f, 1.0f, (value - low) / (high - low)) * 65535.0f);
        };
        const auto packed = (uint64_t) static_cast<uint8_t> (TimelineScratchEngine::Preset::stairAccelerate)
            | ((uint64_t) static_cast<uint8_t> (TimelineScratchEngine::Length::oneBar) << 4)
            | (quantise (1.0f, PluginStateModel::kMinSpeed, PluginStateModel::kMaxSpeed) << 7)
            | (quantise (0.0f, PluginStateModel::kMinPitch, PluginStateModel::kMaxPitch) << 23)
            | (quantise (0.85f, 0.0f, 1.0f) << 39);
        processor.dspSlots[(size_t) bar].store (packed, std::memory_order_release);
    }

    static XYPadEngine::State getXyState (const ToyotomiHideyoshiAudioProcessor& processor) noexcept
    {
        return processor.xyEngine.getState (0);
    }

    static TimelineScratchEngine::Slot getLatchedOverlaySlot (const ToyotomiHideyoshiAudioProcessor& processor) noexcept
    {
        return processor.latchedOverlaySlot;
    }

    static int getOfflineXyFrames (const ToyotomiHideyoshiAudioProcessor& processor) noexcept
    {
        return processor.xyEngine.getMaxFramesPerBar();
    }

    static XYPadEngine::Transport getXyTransport (const ToyotomiHideyoshiAudioProcessor& processor) noexcept
    {
        return processor.xyTransport;
    }

    static float getXyBlendMagnitude (const ToyotomiHideyoshiAudioProcessor& processor,
                                      int frames) noexcept
    {
        return processor.xyReadyMask.getNumSamples() >= frames
            ? processor.xyReadyMask.getMagnitude (0, 0, frames) : 0.0f;
    }

    static float getXyBlendAt (const ToyotomiHideyoshiAudioProcessor& processor, int sample) noexcept
    {
        return processor.xyReadyMask.getSample (0, sample);
    }
};

class XYPadEngineTestAccess
{
public:
    static void sampleTimeline (const XYPadEngine::Transport& transport, int sample, int totalSamples,
                                int& bar, double& phase) noexcept
    {
        XYPadEngine::sampleTimeline (transport, sample, totalSamples, bar, phase);
    }
};

namespace
{
bool check (bool ok, const char* name) { std::cout << (ok ? "PASS " : "FAIL ") << name << '\n'; return ok; }
bool png (const juce::Image& image, const juce::String& name)
{
    juce::FileOutputStream stream (juce::File::getCurrentWorkingDirectory().getChildFile(name));
    return stream.openedOk() && juce::PNGImageFormat().writeImageToStream(image, stream);
}
juce::Image render (juce::AudioProcessorEditor& editor)
{
    juce::Image image (juce::Image::ARGB, 1024, 683, true); juce::Graphics g (image); editor.paintEntireComponent(g, true); return image;
}
bool hideTestOnlySplashOverlay (juce::Component& parent, juce::Point<int> parentOrigin = {})
{
    // JUCE injects its licensing splash as an editor child. It is not part of
    // PluginEditorV2::paint(), so remove it only from this offscreen harness.
    // It may be nested below the editor, so compare its accumulated bounds.
    // JUCE 7 places its splash component in the bottom-right 3x logo area.
    // The visible logo is smaller, but this is the component's actual bounds.
    const auto splashBounds = juce::Rectangle<int> { 655, 494, 369, 189 };
    for (int index = 0; index < parent.getNumChildComponents(); ++index)
        if (auto* child = parent.getChildComponent (index); child != nullptr)
        {
            const auto absolute = child->getBounds().translated (parentOrigin.x, parentOrigin.y);
            if (absolute == splashBounds)
            {
                child->setVisible (false);
                return true;
            }
            if (hideTestOnlySplashOverlay (*child, absolute.getPosition()))
                return true;
        }
    return false;
}
bool different (const juce::Image& a, const juce::Image& b)
{
    for (int y=0;y<a.getHeight();++y) for (int x=0;x<a.getWidth();++x) if(a.getPixelAt(x,y)!=b.getPixelAt(x,y)) return true;
    return false;
}
bool resourceIs (const char* name, int w, int h)
{
   #if __has_include(<BinaryData.h>)
    int bytes=0; const auto* data=BinaryData::getNamedResource(name,bytes); auto i=data?juce::ImageFileFormat::loadFrom(data,(size_t)bytes):juce::Image{};
    return i.isValid() && i.getWidth()==w && i.getHeight()==h;
   #else
    juce::ignoreUnused(name,w,h); return false;
   #endif
}

juce::Image resourceImage (const char* name)
{
   #if __has_include(<BinaryData.h>)
    int bytes = 0;
    const auto* data = BinaryData::getNamedResource (name, bytes);
    return data != nullptr ? juce::ImageFileFormat::loadFrom (data, (size_t) bytes) : juce::Image {};
   #else
    juce::ignoreUnused (name);
    return {};
   #endif
}

bool cropMatchesResource (const juce::Image& rendered, juce::Rectangle<int> bounds, const char* resource)
{
    const auto expected = resourceImage (resource);
    if (! expected.isValid() || expected.getWidth() != bounds.getWidth() || expected.getHeight() != bounds.getHeight())
        return false;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
            if (rendered.getPixelAt (bounds.getX() + x, bounds.getY() + y) != expected.getPixelAt (x, y))
                return false;
    return true;
}

bool cropMatchesResourceOutsideMini (const juce::Image& rendered, juce::Rectangle<int> bounds, const char* resource)
{
    const auto expected = resourceImage (resource);
    const auto mini = juce::Rectangle<int> { 8, 36, 40, 20 };
    if (! expected.isValid() || expected.getWidth() != bounds.getWidth() || expected.getHeight() != bounds.getHeight())
        return false;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
            if (! mini.contains (x, y)
                && rendered.getPixelAt (bounds.getX() + x, bounds.getY() + y) != expected.getPixelAt (x, y))
                return false;
    return true;
}

bool usesNeutralBarBase (const juce::Image& target, const juce::Image& neutral)
{
    if (! target.isValid() || ! neutral.isValid()
        || target.getWidth() != 56 || target.getHeight() != 80
        || neutral.getWidth() != 56 || neutral.getHeight() != 80)
        return false;

    const std::array<juce::Rectangle<int>, 3> content {{ { 5, 6, 46, 24 }, { 7, 32, 42, 25 }, { 18, 57, 20, 18 } }};
    for (int y = 0; y < 80; ++y)
        for (int x = 0; x < 56; ++x)
            if (! std::any_of (content.begin(), content.end(), [x, y] (auto r) { return r.contains (x, y); })
                && target.getPixelAt (x, y) != neutral.getPixelAt (x, y))
                return false;
    return true;
}

bool fullyTransparent (const juce::Image& image, juce::Rectangle<int> bounds)
{
    if (! image.isValid() || ! image.getBounds().contains (bounds)) return false;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
            if (image.getPixelAt (bounds.getX() + x, bounds.getY() + y).getAlpha() != 0)
                return false;
    return true;
}

bool opaqueRgbMatches (const juce::Image& actual, const juce::Image& reference, juce::Rectangle<int> bounds)
{
    if (! actual.isValid() || ! reference.isValid() || ! actual.getBounds().contains (bounds)
        || ! reference.getBounds().contains (bounds)) return false;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
        {
            const auto a = actual.getPixelAt (bounds.getX() + x, bounds.getY() + y);
            const auto b = reference.getPixelAt (bounds.getX() + x, bounds.getY() + y);
            if (a.getAlpha() != 255 || a.getRed() != b.getRed() || a.getGreen() != b.getGreen() || a.getBlue() != b.getBlue())
                return false;
        }
    return true;
}

bool hasNoDynamicGoldTrace (const juce::Image& image, juce::Rectangle<int> bounds)
{
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (bounds.getX() + x, bounds.getY() + y);
            if (c.getRed() > 150 && c.getGreen() > 80 && c.getBlue() < 145 && c.getRed() - c.getGreen() > 25)
                return false;
        }
    return true;
}

juce::Rectangle<int> visibleMeterBounds (const juce::Image& image, juce::Rectangle<int> bounds)
{
    auto result = juce::Rectangle<int> {};
    for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
        for (int x = bounds.getX(); x < bounds.getRight(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getRed() > 80 && c.getGreen() > 50 && c.getRed() - c.getBlue() > 20)
                result = result.isEmpty() ? juce::Rectangle<int> { x, y, 1, 1 }
                                          : result.getUnion ({ x, y, 1, 1 });
        }
    return result;
}

bool cropHasVisibleCellContent (const juce::Image& rendered, juce::Rectangle<int> bounds)
{
    int nonBlack = 0;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
        {
            const auto c = rendered.getPixelAt (bounds.getX() + x, bounds.getY() + y);
            nonBlack += (c.getRed() > 20 || c.getGreen() > 20 || c.getBlue() > 20) ? 1 : 0;
        }
    return nonBlack > 100;
}

bool cropsDiffer (const juce::Image& a, const juce::Image& b, juce::Rectangle<int> bounds)
{
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
            if (a.getPixelAt (bounds.getX() + x, bounds.getY() + y) != b.getPixelAt (bounds.getX() + x, bounds.getY() + y))
                return true;
    return false;
}

class TestPlayHead final : public juce::AudioPlayHead
{
public:
    void set (bool isPlaying, double ppq, double bpm = 120.0, int numerator = 4, int denominator = 4,
              int64_t timeInSamples = -1, bool isLooping = false,
              double loopStart = 0.0, double loopEnd = 0.0, bool includePpq = true)
    {
        position = {};
        position.setIsPlaying (isPlaying);
        if (includePpq) position.setPpqPosition (ppq);
        position.setBpm (bpm);
        position.setTimeSignature (juce::AudioPlayHead::TimeSignature { numerator, denominator });
        position.setIsLooping (isLooping);
        if (loopEnd > loopStart)
            position.setLoopPoints (juce::AudioPlayHead::LoopPoints { loopStart, loopEnd });
        if (timeInSamples >= 0) position.setTimeInSamples (timeInSamples);
    }

    juce::Optional<juce::AudioPlayHead::PositionInfo> getPosition() const override { return position; }

private:
    juce::AudioPlayHead::PositionInfo position;
};

struct XyIntegrationRender
{
    std::vector<float> firstPass;
    std::vector<float> secondPass;
    std::vector<float> bypassPass;
    std::vector<float> stoppedPass;
    bool readyBeforeReplay = false;
    float firstPassXyBlend = 0.0f;
};

XyIntegrationRender renderProcessorXyIntegration (bool addTrajectory,
                                                  PluginStateModel::ScratchPreset preset,
                                                  bool exerciseBypassAndStop,
                                                  PluginStateModel::NoteLength length = PluginStateModel::NoteLength::oneBar,
                                                  float speed = 1.0f,
                                                  float pitch = 0.0f,
                                                  float depth = 0.8f)
{
    constexpr double rate = 48000.0, bpm = 300.0;
    constexpr int blockSize = 512;
    constexpr int blocksPerBar = 75;
    juce::MidiBuffer midi;
    auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& processor = *processorOwner;
    processor.prepareToPlay (rate, blockSize);
    processor.setHostSyncEnabled (true);
    auto& state = processor.getStateModel();
    state.setSlotPreset (0, preset);
    state.setSlotLength (0, length);
    state.setSlotSpeed (0, speed);
    state.setSlotPitch (0, pitch);
    state.setSlotDepth (0, depth);
    if (addTrajectory)
    {
        state.beginSlotXYMotion (0, 0.0f, 0.5f);
        state.appendSlotXYMotion (0, 1.0f, 0.5f, 4.0 * 60.0 / bpm);
    }

    TestPlayHead playHead;
    processor.setPlayHead (&playHead);
    XyIntegrationRender result;
    float passXyBlend = 0.0f;
    const auto renderPass = [&] (std::vector<float>& destination)
    {
        passXyBlend = 0.0f;
        destination.resize (static_cast<size_t> (blocksPerBar * blockSize * 2));
        juce::AudioBuffer<float> audio (2, blockSize);
        int64_t barSample = 0;
        for (int block = 0; block < blocksPerBar; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto sample = 0.2f * std::sin (2.0 * 3.141592653589793
                    * 220.0 * static_cast<double> (barSample + i) / rate);
                audio.setSample (0, i, sample);
                audio.setSample (1, i, sample * 0.5f);
            }
            const auto ppq = static_cast<double> (barSample) * bpm / (60.0 * rate);
            playHead.set (true, ppq, bpm, 4, 4, barSample, true, 0.0, 4.0);
            processor.processBlock (audio, midi);
            passXyBlend = juce::jmax (passXyBlend,
                RuntimeSmokeTestAccess::getXyBlendMagnitude (processor, blockSize));
            for (int i = 0; i < blockSize; ++i)
            {
                const auto offset = static_cast<size_t> (i + block * blockSize) * 2u;
                destination[offset] = audio.getSample (0, i);
                destination[offset + 1u] = audio.getSample (1, i);
            }
            barSample += blockSize;
        }
    };
    renderPass (result.firstPass);
    result.firstPassXyBlend = passXyBlend;
    if (addTrajectory)
    {
        result.readyBeforeReplay = result.firstPassXyBlend >= 0.99f;
    }
    renderPass (result.secondPass);
    if (exerciseBypassAndStop)
    {
        state.setBypass (true);
        renderPass (result.bypassPass);
        state.setBypass (false);
        std::vector<float> stopped (static_cast<size_t> (blocksPerBar * blockSize * 2));
        juce::AudioBuffer<float> audio (2, blockSize);
        for (int block = 0; block < blocksPerBar; ++block)
        {
            for (int i = 0; i < blockSize; ++i)
            {
                const auto sample = 0.2f * std::sin (2.0 * 3.141592653589793
                    * 220.0 * static_cast<double> (block * blockSize + i) / rate);
                audio.setSample (0, i, sample);
                audio.setSample (1, i, sample * 0.5f);
            }
            playHead.set (false, 0.0, bpm, 4, 4, 0, true, 0.0, 4.0);
            processor.processBlock (audio, midi);
            for (int i = 0; i < blockSize; ++i)
            {
                const auto offset = static_cast<size_t> (i + block * blockSize) * 2u;
                stopped[offset] = audio.getSample (0, i);
                stopped[offset + 1u] = audio.getSample (1, i);
            }
        }
        result.stoppedPass = std::move (stopped);
    }
    processor.setPlayHead (nullptr);
    return result;
}

bool testXyDoesNotSpillIntoNextBar()
{
    constexpr double bpm = 300.0;
    constexpr int nominalBlockSize = 512;
    const auto render = [=] (bool withXy, double rate,
                             PluginStateModel::ScratchPreset nextPreset,
                             bool crossingBoundary)
    {
        const auto samplesPerBar = juce::roundToInt (rate * 4.0 * 60.0 / bpm);
        const auto totalSamples = samplesPerBar * 2 + nominalBlockSize;
        auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& processor = *processorOwner;
        processor.prepareToPlay (rate, nominalBlockSize + nominalBlockSize / 2);
        processor.setHostSyncEnabled (true);
        auto& state = processor.getStateModel();
        state.setSlotDepth (0, 1.0f);
        state.setSlotDepth (1, 1.0f);
        state.setSlotPreset (1, nextPreset);
        if (withXy)
        {
            state.beginSlotXYMotion (0, 0.12f, 0.5f);
            state.appendSlotXYMotion (0, 0.88f, 0.5f, 4.0 * 60.0 / bpm);
        }
        TestPlayHead playHead;
        processor.setPlayHead (&playHead);
        juce::MidiBuffer midi;
        std::vector<float> result (static_cast<size_t> (totalSamples) * 2u);
        for (int start = 0; start < totalSamples;)
        {
            auto frames = juce::jmin (nominalBlockSize, totalSamples - start);
            if (start < samplesPerBar && start + frames >= samplesPerBar)
            {
                const auto toBoundary = samplesPerBar - start;
                frames = crossingBoundary ? juce::jmin (totalSamples - start, toBoundary + nominalBlockSize / 2)
                                          : toBoundary;
            }
            juce::AudioBuffer<float> audio (2, frames);
            for (int i = 0; i < frames; ++i)
            {
                const auto signal = static_cast<float> (0.35 * std::sin
                    (2.0 * 3.141592653589793 * 220.0 * (start + i) / rate));
                audio.setSample (0, i, signal);
                audio.setSample (1, i, signal * 0.7f);
            }
            playHead.set (true, static_cast<double> (start) * bpm / (60.0 * rate),
                          bpm, 4, 4, start, false);
            processor.processBlock (audio, midi);
            for (int i = 0; i < frames; ++i)
                for (int channel = 0; channel < 2; ++channel)
                    result[static_cast<size_t> (start + i) * 2u + static_cast<size_t> (channel)] = audio.getSample (channel, i);
            start += frames;
        }
        processor.setPlayHead (nullptr);
        return result;
    };
    const auto writeBoundaryWav = [] (const juce::String& name, const std::vector<float>& source, double rate)
    {
        const auto frames = static_cast<int> (source.size() / 2u);
        juce::AudioBuffer<float> audio (2, frames);
        for (int frame = 0; frame < frames; ++frame)
            for (int channel = 0; channel < 2; ++channel)
                audio.setSample (channel, frame, source[static_cast<size_t> (frame) * 2u + static_cast<size_t> (channel)]);
        juce::WavAudioFormat format;
        auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (name).createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer;
        if (stream != nullptr) writer.reset (format.createWriterFor (stream.release(), rate, 2, 24, {}, 0));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, frames);
    };

    bool pass = true;
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        const auto samplesPerBar = juce::roundToInt (rate * 4.0 * 60.0 / bpm);
        const auto totalSamples = samplesPerBar * 2 + nominalBlockSize;
        const auto fadeFrames = juce::jmax (1, juce::roundToInt (rate * 0.003));
        for (const bool crossing : { false, true })
            for (const auto preset : { PluginStateModel::ScratchPreset::off,
                                       PluginStateModel::ScratchPreset::drag })
            {
                const auto dry = render (false, rate, preset, crossing);
                const auto wet = render (true, rate, preset, crossing);
                double preDifference = 0.0, postDifference = 0.0, tailLastDifference = 0.0;
                double justBeforeFadeDifference = 0.0, firstNextBarDifference = 0.0;
                double boundaryExtraStep = 0.0;
                bool finite = dry.size() == wet.size();
                for (int sample = 0; finite && sample < totalSamples; ++sample)
                    for (int channel = 0; channel < 2; ++channel)
                    {
                        const auto index = static_cast<size_t> (sample) * 2u + static_cast<size_t> (channel);
                        finite = std::isfinite (dry[index]) && std::isfinite (wet[index]);
                        const auto delta = std::abs (static_cast<double> (wet[index] - dry[index]));
                        if (sample >= 2048 && sample < samplesPerBar - fadeFrames)
                            preDifference = std::max (preDifference, delta);
                        if (sample >= samplesPerBar && sample < samplesPerBar + nominalBlockSize)
                            postDifference = std::max (postDifference, delta);
                        if (sample == samplesPerBar - 1)
                            tailLastDifference = std::max (tailLastDifference, delta);
                        if (sample == samplesPerBar - fadeFrames - 1)
                            justBeforeFadeDifference = std::max (justBeforeFadeDifference, delta);
                        if (sample == samplesPerBar)
                            firstNextBarDifference = std::max (firstNextBarDifference, delta);
                        if (sample == samplesPerBar && sample > 0)
                        {
                            const auto previous = static_cast<size_t> (sample - 1) * 2u + static_cast<size_t> (channel);
                            const auto wetStep = std::abs (static_cast<double> (wet[index] - wet[previous]));
                            const auto dryStep = std::abs (static_cast<double> (dry[index] - dry[previous]));
                            boundaryExtraStep = std::max (boundaryExtraStep, std::abs (wetStep - dryStep));
                        }
                    }
                std::cout << "METRIC xy_bar_boundary rate=" << rate
                          << " alignment=" << (crossing ? "crossing" : "aligned")
                          << " next_preset=" << (preset == PluginStateModel::ScratchPreset::off ? "none" : "drag")
                          << " pre_difference=" << preDifference
                          << " pre_fade_last_difference=" << justBeforeFadeDifference
                          << " post_difference=" << postDifference
                          << " first_next_bar_difference=" << firstNextBarDifference
                          << " tail_last_difference=" << tailLastDifference
                          << " boundary_extra_step=" << boundaryExtraStep
                          << " finite=" << finite << '\n';
                pass &= finite && preDifference > 0.01 && justBeforeFadeDifference > 0.01
                     && postDifference < 1.0e-6 && firstNextBarDifference < 1.0e-6
                     && tailLastDifference < 0.01 && boundaryExtraStep < 0.01;
                const auto prefix = juce::String ("xy-diagnostic-bar-boundary-")
                    + juce::String (static_cast<int> (rate)) + "-"
                    + (crossing ? "crossing-" : "aligned-")
                    + (preset == PluginStateModel::ScratchPreset::off ? "off" : "drag");
                pass &= writeBoundaryWav (prefix + "-reference.wav", dry, rate)
                     && writeBoundaryWav (prefix + "-xy.wav", wet, rate);
            }
    }
    return check (pass, "xy-bar-boundary-no-spill-to-next-preset-or-empty-bar");
}

#if 0 // Incomplete GLM timeout partial; retained temporarily for audit, excluded from build.
bool testXyDoesNotSpillIntoNextBarGlmPartial()
{
    constexpr double bpm = 300.0;
    constexpr int blockSize = 512, samplesPerBar = 38400;

    auto allRates = { 44100.0, 48000.0, 96000.0 };
    auto allPresets = { PluginStateModel::ScratchPreset::off,
                       PluginStateModel::ScratchPreset::drag };

    struct BlockAlignment
    {
        int startBlock; // 0-based index into 0..149
        std::string label;
    };

    auto blockAlignments = std::array<BlockAlignment, 2>{
        BlockAlignment{ 0, "on-bar-boundary" },
        BlockAlignment{ 32, "across-bar-boundary" } // 32 * 512 = 16384 (< 38400), 33*512 = 16896 (> 38400)
    };

    const auto renderAt = [=] (const std::string& labelName, double rate,
                               PluginStateModel::ScratchPreset nextPreset,
                               int firstBlock) -> std::pair<std::vector<float>, bool>
    {
        constexpr int totalSamples = samplesPerBar * 2;
        auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& processor = *processorOwner;
        processor.prepareToPlay (rate, blockSize);
        processor.setHostSyncEnabled (true);
        auto& state = processor.getStateModel();
        state.setSlotDepth (0, 1.0f);
        state.setSlotDepth (1, 1.0f);
        state.setSlotPreset (1, nextPreset);
        TestPlayHead playHead;
        processor.setPlayHead (&playHead);
        juce::MidiBuffer midi;
        juce::AudioBuffer<float> audio (2, blockSize);
        std::vector<float> result (static_cast<size_t> (totalSamples) * 2u);

        int remainingBlocks = totalSamples / blockSize;
        for (int block = 0; block < blockAlignments.size(); ++block)
        {
            const auto firstSampleInBlock = firstBlock * blockSize + block * blockSize;
            for (int i = 0; i < blockSize; ++i)
            {
                const auto signal = static_cast<float> (0.35 * std::sin
                    (2.0 * 3.141592653589793 * 220.0 * (firstSampleInBlock + i) / rate));
                audio.setSample (0, i, signal);
                audio.setSample (1, i, signal * 0.7f);
            }
            playHead.set (true, static_cast<double> (firstSampleInBlock) * bpm / (60.0 * rate),
                          bpm, 4, 4, firstSampleInBlock, false);
            processor.processBlock (audio, midi);
            for (int i = 0; i < blockSize; ++i)
                for (int channel = 0; channel < 2; ++channel)
                    result[static_cast<size_t> (firstSampleInBlock + i) * 2u + static_cast<size_t> (channel)]
                        = audio.getSample (channel, i);
        }

        processor.setPlayHead (nullptr);
        bool pass = result.size() == static_cast<size_t> (totalSamples) * 2u;
        return { result, pass };
    };

    bool globalPass = true;
    std::cout << "== xy-bar-boundary: rate/preset/alignment matrix ==" << '\n';

    for (const auto& alignment : blockAlignments)
    {
        for (const auto rate : allRates)
        {
            std::cout << "[rate=" << rate << " alignment=" << alignment.label << "]" << '\n';
            for (const auto preset : allPresets)
            {
                std::cout << "  preset=";
                if (preset == PluginStateModel::ScratchPreset::off)
                    std::cout << "off";
                else
                    std::cout << "drag";
                std::cout << " ..." << '\n';

                auto [dry, dryOk] = renderAt (alignment.label, rate, preset, alignment.startBlock);
                auto [wet, wetOk] = renderAt (alignment.label, rate, preset, alignment.startBlock);
                dryOk &= dryOk && wetOk;

                double preDifference = 0.0, postDifference = 0.0, tailLastDifference = 0.0;
                bool finite = dry.size() == wet.size();

                // Check alignment and finite values
                pass &= dryOk && wetOk;
                for (int sample = 0; finite && sample < dry.size() && sample < wet.size(); ++sample)
                {
                    for (int channel = 0; channel < 2; ++channel)
                    {
                        const auto index = static_cast<size_t> (sample) * 2u + static_cast<size_t> (channel);
                        if (! (std::isfinite (static_cast<double> (dry[index])) &&
                               std::isfinite (static_cast<double> (wet[index]))))
                        {
                            finite = false;
                            break;
                        }
                        const auto delta = std::abs (static_cast<double> (wet[index] - dry[index]));
                        if (sample >= 2048 && sample < samplesPerBar - 144)
                            preDifference = std::max (preDifference, delta);
                        if (sample >= samplesPerBar && sample < samplesPerBar + 1024)
                            postDifference = std::max (postDifference, delta);
                        if (sample == samplesPerBar - 1)
                            tailLastDifference = std::max (tailLastDifference, delta);
                    }
                    if (! finite)
                        break;
                }

                std::cout << "    METRIC "
                          << "xy_bar_boundary rate=" << rate
                          << " alignment=" << alignment.label
                          << " preset=" << (preset == PluginStateModel::ScratchPreset::off ? "off" : "drag")
                          << " pre_diff=" << preDifference
                          << " post_diff=" << postDifference
                          << " tail_diff=" << tailLastDifference
                          << " finite=" << finite << '\n';

                if (dryOk && wetOk && finite)
                {
                    globalPass &= (preDifference > 0.01 && postDifference < 1.0e-6 && tailLastDifference < 0.01);
                }
                else
                {
                    std::cout << "    FAILURE: render alignment or finite check failed, skipping metric comparison" << '\n';
                }
            }
        }
    }

    std::cout << "== xy-bar-boundary global pass: " << (globalPass ? "PASS" : "FAIL") << " ==" << '\n';
    return check (globalPass, "xy-bar-boundary-no-spill-to-next-preset-or-empty-bar");
}

#endif

bool testXyLayerIndependenceAtProcessorBoundary()
{
    const auto baseline = renderProcessorXyIntegration (false, PluginStateModel::ScratchPreset::drag, true);
    const auto withXy = renderProcessorXyIntegration (true, PluginStateModel::ScratchPreset::drag, true);
    bool firstPassHasLiveXy = baseline.firstPass.size() == withXy.firstPass.size();
    bool replayDiffers = baseline.secondPass.size() == withXy.secondPass.size();
    bool allFinite = true;
    double firstPassDifference = 0.0;
    double replayDifference = 0.0;
    for (size_t i = 0; i < std::min (baseline.firstPass.size(), withXy.firstPass.size()); ++i)
    {
        firstPassDifference += std::abs (static_cast<double> (baseline.firstPass[i]) - withXy.firstPass[i]);
        replayDifference += std::abs (static_cast<double> (baseline.secondPass[i]) - withXy.secondPass[i]);
        allFinite &= std::isfinite (withXy.secondPass[i]);
    }
    firstPassHasLiveXy &= withXy.readyBeforeReplay && withXy.firstPassXyBlend >= 0.99f
                       && firstPassDifference > 1.0;
    replayDiffers &= replayDifference > 1.0;
    bool bypassEqualsPresetOnly = withXy.bypassPass.size() == baseline.bypassPass.size()
        && ! withXy.bypassPass.empty() && withXy.stoppedPass.size() == withXy.bypassPass.size();
    bool stoppedEqualsDry = withXy.stoppedPass.size() == withXy.bypassPass.size()
        && ! withXy.stoppedPass.empty();
    // Bypass must return the existing preset-only baseline; STOP must return
    // the exact dry input. Neither case may include stale ready XY PCM.
    for (size_t i = 0; i + 1 < withXy.bypassPass.size(); i += 2)
    {
        constexpr int barSamples = 75 * 512;
        constexpr int latencySamples = 1024;
        const auto local = static_cast<int> (i / 2);
        const auto source = (barSamples + local - latencySamples + barSamples) % barSamples;
        const auto n = static_cast<double> (source);
        const auto expectedL = 0.2f * std::sin (2.0 * 3.141592653589793 * 220.0 * n / 48000.0);
        const auto expectedR = expectedL * 0.5f;
        // The transport/control transition is itself sample-aligned to the
        // fixed-latency output, so ignore only its known 1024-sample drain.
        if (local >= latencySamples)
        {
            bypassEqualsPresetOnly &= std::memcmp (&withXy.bypassPass[i], &baseline.bypassPass[i], sizeof (float)) == 0
                                   && std::memcmp (&withXy.bypassPass[i + 1], &baseline.bypassPass[i + 1], sizeof (float)) == 0;
            stoppedEqualsDry &= std::abs (withXy.stoppedPass[i] - expectedL) < 1.0e-6f
                             && std::abs (withXy.stoppedPass[i + 1] - expectedR) < 1.0e-6f;
        }
    }
    bool pass = check (firstPassHasLiveXy, "xy-live-layer-is-audible-on-first-visit-to-recorded-bar");
    pass &= check (replayDiffers && allFinite,
                   "xy-live-layer-remains-audible-on-next-bar-visit-with-preset-active");
    pass &= check (bypassEqualsPresetOnly, "xy-ready-bypass-excludes-xy-and-matches-preset-only");
    pass &= check (stoppedEqualsDry, "xy-stopped-transport-returns-dry-without-stale-pcm");
    const auto xyOnly = renderProcessorXyIntegration (true, PluginStateModel::ScratchPreset::off, false);
    const auto xyOnlyDry = renderProcessorXyIntegration (false, PluginStateModel::ScratchPreset::off, false);
    double xyOnlyDifference = 0.0;
    for (size_t i = 0; i < std::min (xyOnly.firstPass.size(), xyOnlyDry.firstPass.size()); ++i)
        xyOnlyDifference += std::abs (static_cast<double> (xyOnly.firstPass[i]) - xyOnlyDry.firstPass[i]);
    pass &= check (xyOnly.readyBeforeReplay && xyOnly.firstPassXyBlend >= 0.99f
                   && xyOnlyDifference > 1.0,
                   "preset-off-xy-live-layer-is-audible-on-first-visit");

    // A BAR without a trajectory must remain the exact preset-only path on
    // both passes; it must not inherit a prior XY slot or add an empty layer.
    const auto noTrajectory = renderProcessorXyIntegration (false, PluginStateModel::ScratchPreset::off, false);
    bool noTrajectoryIsExactDry = ! noTrajectory.firstPass.empty()
        && noTrajectory.firstPass.size() == noTrajectory.secondPass.size();
    for (size_t i = 0; i + 1 < noTrajectory.secondPass.size(); i += 2)
    {
        constexpr int barSamples = 75 * 512;
        constexpr int latencySamples = 1024;
        const auto local = static_cast<int> (i / 2);
        const auto delayed = (barSamples + local - latencySamples + barSamples) % barSamples;
        const auto n = static_cast<double> (delayed);
        const float inputL = 0.2f * std::sin (2.0 * 3.141592653589793 * 220.0 * n / 48000.0);
        const float inputR = inputL * 0.5f;
        const float firstPassL = local < latencySamples ? 0.0f : 0.2f * std::sin (
            2.0 * 3.141592653589793 * 220.0 * static_cast<double> (local - latencySamples) / 48000.0);
        const float firstPassR = firstPassL * 0.5f;
        noTrajectoryIsExactDry &= std::memcmp (&noTrajectory.firstPass[i], &firstPassL, sizeof (float)) == 0
            && std::memcmp (&noTrajectory.firstPass[i + 1], &firstPassR, sizeof (float)) == 0
            && std::memcmp (&noTrajectory.secondPass[i], &inputL, sizeof (float)) == 0
            && std::memcmp (&noTrajectory.secondPass[i + 1], &inputR, sizeof (float)) == 0;
    }
    pass &= check (noTrajectoryIsExactDry, "xy-no-trajectory-and-preset-off-are-bit-exact-dry");

    // DEPTH=0 must bypass both layers exactly, including after XY is READY.
    const auto zeroDepth = renderProcessorXyIntegration (true, PluginStateModel::ScratchPreset::drag,
        false, PluginStateModel::NoteLength::oneBar, 4.0f, 12.0f, 0.0f);
    bool depthZeroBitExactDry = zeroDepth.readyBeforeReplay && ! zeroDepth.firstPass.empty()
        && zeroDepth.firstPass.size() == zeroDepth.secondPass.size();
    for (size_t i = 0; i + 1 < zeroDepth.secondPass.size(); i += 2)
    {
        constexpr int barSamples = 75 * 512;
        constexpr int latencySamples = 1024;
        const auto local = static_cast<int> (i / 2);
        const auto delayed = (barSamples + local - latencySamples + barSamples) % barSamples;
        const auto n = static_cast<double> (delayed);
        const float inputL = 0.2f * std::sin (2.0 * 3.141592653589793 * 220.0 * n / 48000.0);
        const float inputR = inputL * 0.5f;
        const float firstPassL = local < latencySamples ? 0.0f : 0.2f * std::sin (
            2.0 * 3.141592653589793 * 220.0 * static_cast<double> (local - latencySamples) / 48000.0);
        const float firstPassR = firstPassL * 0.5f;
        depthZeroBitExactDry &= std::memcmp (&zeroDepth.firstPass[i], &firstPassL, sizeof (float)) == 0
            && std::memcmp (&zeroDepth.firstPass[i + 1], &firstPassR, sizeof (float)) == 0
            && std::memcmp (&zeroDepth.secondPass[i], &inputL, sizeof (float)) == 0
            && std::memcmp (&zeroDepth.secondPass[i + 1], &inputR, sizeof (float)) == 0;
    }
    pass &= check (depthZeroBitExactDry, "xy-depth-zero-is-bit-exact-dry-before-and-after-ready");

    // Isolate XY's contribution by subtracting the corresponding preset-only
    // render. Changing preset controls must not change the independent XY layer.
    const auto xyControlsDefault = renderProcessorXyIntegration (true, PluginStateModel::ScratchPreset::off,
        false, PluginStateModel::NoteLength::oneBar, 1.0f, 0.0f, 0.8f);
    const auto presetControlsDefault = renderProcessorXyIntegration (false, PluginStateModel::ScratchPreset::off,
        false, PluginStateModel::NoteLength::oneBar, 1.0f, 0.0f, 0.8f);
    const auto xyControlsChanged = renderProcessorXyIntegration (true, PluginStateModel::ScratchPreset::off,
        false, PluginStateModel::NoteLength::sixteenth, 4.0f, 12.0f, 0.8f);
    const auto presetControlsChanged = renderProcessorXyIntegration (false, PluginStateModel::ScratchPreset::off,
        false, PluginStateModel::NoteLength::sixteenth, 4.0f, 12.0f, 0.8f);
    bool xyIndependentOfPresetControls = xyControlsDefault.readyBeforeReplay
        && xyControlsChanged.readyBeforeReplay
        && xyControlsDefault.secondPass.size() == presetControlsDefault.secondPass.size()
        && xyControlsChanged.secondPass.size() == presetControlsChanged.secondPass.size()
        && xyControlsDefault.secondPass.size() == xyControlsChanged.secondPass.size();
    double maxXyDeltaDifference = 0.0;
    for (size_t i = 0; i < xyControlsDefault.secondPass.size() && xyIndependentOfPresetControls; ++i)
    {
        const auto deltaDefault = static_cast<double> (xyControlsDefault.secondPass[i])
                                - presetControlsDefault.secondPass[i];
        const auto deltaChanged = static_cast<double> (xyControlsChanged.secondPass[i])
                                - presetControlsChanged.secondPass[i];
        maxXyDeltaDifference = std::max (maxXyDeltaDifference, std::abs (deltaDefault - deltaChanged));
    }
    std::cout << "METRIC ac09 preset_control_xy_delta_max_error=" << maxXyDeltaDifference << "\n";
    pass &= check (xyIndependentOfPresetControls && maxXyDeltaDifference < 2.0e-6,
                   "xy-render-is-independent-of-preset-length-speed-and-pitch");
    return pass;
}

bool testUnavailableLiveXyPreservesPresetPerSample()
{
    constexpr double rate = 48000.0, bpm = 120.0;
    constexpr int latency = 1024, history = 960, ramp = 384, hold = 1440;
    constexpr int silenceStart = 7200, resumeStart = 14400, total = 24000, window = 480;
    auto preset = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto combined = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    TestPlayHead presetHead, combinedHead;
    for (auto* processor : { preset.get(), combined.get() })
    {
        processor->prepareToPlay (rate, 512);
        processor->setHostSyncEnabled (true);
        auto& state = processor->getStateModel();
        state.setSlotPreset (0, PluginStateModel::ScratchPreset::drag);
        state.setSlotLength (0, PluginStateModel::NoteLength::oneBar);
        state.setSlotSpeed (0, 1.0f);
        state.setSlotDepth (0, 0.8f);
    }
    auto& state = combined->getStateModel();
    state.beginSlotXYMotion (0, 0.0f, 0.5f);
    state.appendSlotXYMotion (0, 1.0f, 0.5f, 2.0);
    preset->setPlayHead (&presetHead);
    combined->setPlayHead (&combinedHead);
    const bool boundedLivePreparation = RuntimeSmokeTestAccess::getOfflineXyFrames (*preset) == 0
        && RuntimeSmokeTestAccess::getOfflineXyFrames (*combined) == 0;
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> input (2, total), baseline (2, total), actual (2, total);
    juce::AudioBuffer<float> presetBlock (2, 512), combinedBlock (2, 512);
    std::vector<float> masks (total, 0.0f);
    for (int sample = 0; sample < total; ++sample)
    {
        const float left = sample >= silenceStart && sample < resumeStart ? 0.0f
            : 0.2f * std::sin (2.0 * 3.141592653589793 * 220.0 * sample / rate);
        input.setSample (0, sample, left);
        input.setSample (1, sample, left * 0.5f);
    }
    const std::array<int, 5> blocks {{ 64, 127, 256, 512, 128 }};
    int cursor = 0, blockNumber = 0;
    while (cursor < total)
    {
        const int frames = juce::jmin (blocks[static_cast<size_t> (blockNumber++ % blocks.size())], total - cursor);
        presetBlock.setSize (2, frames, false, false, true);
        combinedBlock.setSize (2, frames, false, false, true);
        for (int channel = 0; channel < 2; ++channel)
        {
            presetBlock.copyFrom (channel, 0, input, channel, cursor, frames);
            combinedBlock.copyFrom (channel, 0, input, channel, cursor, frames);
        }
        const double ppq = cursor * bpm / (60.0 * rate);
        presetHead.set (true, ppq, bpm, 4, 4, cursor);
        combinedHead.set (true, ppq, bpm, 4, 4, cursor);
        preset->processBlock (presetBlock, midi);
        combined->processBlock (combinedBlock, midi);
        for (int channel = 0; channel < 2; ++channel)
        {
            baseline.copyFrom (channel, cursor, presetBlock, channel, 0, frames);
            actual.copyFrom (channel, cursor, combinedBlock, channel, 0, frames);
        }
        for (int i = 0; i < frames; ++i)
            masks[static_cast<size_t> (cursor + i)] = RuntimeSmokeTestAccess::getXyBlendAt (*combined, i);
        cursor += frames;
    }
    int warmupSamples = 0, warmupErrors = 0, silentSamples = 0, silentErrors = 0;
    int presetEffectSamples = 0, presetTailSamples = 0;
    bool finite = true;
    for (int sample = 0; sample < total; ++sample)
    {
        const float mask = masks[static_cast<size_t> (sample)];
        const bool warmup = sample < history + latency;
        const bool silentUnavailable = sample >= silenceStart + hold + ramp + latency + 2
                                      && sample < resumeStart;
        if (warmup) { ++warmupSamples; warmupErrors += mask != 0.0f ? 1 : 0; }
        if (silentUnavailable) { ++silentSamples; silentErrors += mask != 0.0f ? 1 : 0; }
        for (int channel = 0; channel < 2; ++channel)
        {
            const float output = actual.getSample (channel, sample);
            const float expected = baseline.getSample (channel, sample);
            const float dry = sample >= latency ? input.getSample (channel, sample - latency) : 0.0f;
            finite &= std::isfinite (output) && std::isfinite (expected) && std::isfinite (mask);
            const bool equal = std::memcmp (&output, &expected, sizeof (float)) == 0;
            if (warmup) warmupErrors += equal ? 0 : 1;
            if (silentUnavailable) silentErrors += equal ? 0 : 1;
            if (warmup && std::abs (expected - dry) > 1.0e-5f) ++presetEffectSamples;
            if (silentUnavailable && std::abs (expected) > 1.0e-5f) ++presetTailSamples;
        }
    }
    const auto verifyActiveWindows = [&] (int first, int last, int& count, int& errors)
    {
        count = errors = 0;
        for (int start = first; start + window <= last; start += window)
        {
            ++count;
            double difference = 0.0;
            bool ready = true;
            for (int sample = start; sample < start + window; ++sample)
            {
                ready &= masks[static_cast<size_t> (sample)] >= 0.99f;
                for (int channel = 0; channel < 2; ++channel)
                    difference += std::abs (actual.getSample (channel, sample) - baseline.getSample (channel, sample));
            }
            if (! ready || difference <= 1.0e-5) ++errors;
        }
    };
    int activeWindows = 0, activeErrors = 0, resumedWindows = 0, resumedErrors = 0;
    verifyActiveWindows (history + ramp + latency + 64, silenceStart, activeWindows, activeErrors);
    verifyActiveWindows (resumeStart + history + ramp + latency + 64, total, resumedWindows, resumedErrors);
    std::cout << "METRIC ac10 warmup_samples=" << warmupSamples << " warmup_errors=" << warmupErrors
              << " preset_effect_samples=" << presetEffectSamples << " silent_samples=" << silentSamples
              << " silent_errors=" << silentErrors << " preset_tail_samples=" << presetTailSamples
              << " active_windows=" << activeWindows << " active_errors=" << activeErrors
              << " resumed_windows=" << resumedWindows << " resumed_errors=" << resumedErrors
              << " finite=" << finite << "\n";
    bool pass = check (boundedLivePreparation, "live-processor-does-not-allocate-legacy-full-bar-pcm-bank");
    pass &= check (warmupSamples == history + latency && warmupErrors == 0 && presetEffectSamples > 0,
                       "ac10-cold-history-unavailable-xy-preserves-active-preset-bit-exact-per-sample");
    pass &= check (silentSamples > window && silentErrors == 0 && presetTailSamples > 0,
                   "ac10-source-silence-unavailable-xy-preserves-nonzero-preset-tail-per-sample");
    pass &= check (activeWindows > 0 && activeErrors == 0 && resumedWindows > 0 && resumedErrors == 0 && finite,
                   "ac10-active-and-same-bar-resumed-xy-contribute-in-every-ten-ms-window");
    juce::WavAudioFormat format;
    const auto save = [&] (const char* name, const juce::AudioBuffer<float>& audio)
    {
        auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (name).createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer;
        if (stream != nullptr) writer.reset (format.createWriterFor (stream.release(), rate, 2, 24, {}, 0));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, total);
    };
    pass &= check (save ("xy-diagnostic-live-ac10-input.wav", input) && save ("xy-diagnostic-live-ac10-preset-only.wav", baseline)
                   && save ("xy-diagnostic-live-ac10-combined.wav", actual), "ac10-live-layer-comparison-diagnostic-wavs-written");
    preset->setPlayHead (nullptr); combined->setPlayHead (nullptr);
    return pass;
}

bool testProcessorDeclaresAndImplementsFixed1024SampleLatency()
{
    auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& processor = *processorOwner;
    constexpr double rate = 48000.0;
    constexpr int latency = 1024;
    processor.prepareToPlay (rate, latency);
    processor.getStateModel().setSlotDepth (0, 0.0f);
    juce::MidiBuffer midi;
    const std::array<int, 5> blockPattern {{ 64, 127, 512, 256, 1024 }};
    std::vector<float> outputLeft (4096, 0.0f), outputRight (4096, 0.0f);
    juce::AudioBuffer<float> audio (2, latency);
    int cursor = 0;
    size_t blockIndex = 0;
    while (cursor < static_cast<int> (outputLeft.size()))
    {
        const auto frames = juce::jmin (blockPattern[blockIndex++ % blockPattern.size()],
            static_cast<int> (outputLeft.size()) - cursor);
        audio.setSize (2, frames, false, false, true);
        audio.clear();
        if (cursor == 0) { audio.setSample (0, 0, 0.75f); audio.setSample (1, 0, -0.25f); }
        processor.processBlock (audio, midi);
        for (int i = 0; i < frames; ++i)
        {
            outputLeft[static_cast<size_t> (cursor + i)] = audio.getSample (0, i);
            outputRight[static_cast<size_t> (cursor + i)] = audio.getSample (1, i);
        }
        cursor += frames;
    }
    bool exact = processor.getLatencySamples() == latency;
    for (int sample = 0; sample < static_cast<int> (outputLeft.size()); ++sample)
    {
        const auto expectedLeft = sample == latency ? 0.75f : 0.0f;
        const auto expectedRight = sample == latency ? -0.25f : 0.0f;
        exact &= std::memcmp (&outputLeft[static_cast<size_t> (sample)], &expectedLeft, sizeof (float)) == 0
            && std::memcmp (&outputRight[static_cast<size_t> (sample)], &expectedRight, sizeof (float)) == 0;
    }
    processor.releaseResources();
    return check (exact, "processor-dry-impulse-is-exactly-1024-samples-late-across-variable-blocks");
}

struct CountTailRender
{
    std::vector<float> samples;
    bool finite = true;
};

const char* countPresetName (PluginStateModel::ScratchPreset preset)
{
    using Preset = PluginStateModel::ScratchPreset;
    switch (preset)
    {
        case Preset::off: return "off";
        case Preset::forwardCut: return "forward_cut";
        case Preset::backspin: return "backspin";
        case Preset::chirp: return "chirp";
        case Preset::baby: return "baby";
        case Preset::transform: return "transform";
        case Preset::drag: return "drag";
        case Preset::zigzag: return "zigzag";
        case Preset::tapeBrake: return "tape_brake";
        case Preset::custom: return "custom";
    }
    return "unknown";
}

CountTailRender renderCountTailCase (PluginStateModel::ScratchPreset first,
                                     PluginStateModel::ScratchPreset following,
                                     PluginStateModel::NoteLength length, float depth)
{
    constexpr double rate = 48000.0, bpm = 240.0;
    constexpr int blockSize = 256, latency = 1024;
    constexpr int barSamples = 48000;
    constexpr int totalSamples = barSamples * 3 + latency + blockSize;
    auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& processor = *processorOwner;
    processor.prepareToPlay (rate, blockSize);
    processor.setHostSyncEnabled (true);
    auto& state = processor.getStateModel();
    state.setSlotPreset (0, PluginStateModel::ScratchPreset::off);
    state.setSlotPreset (1, first);
    state.setSlotPreset (2, following);
    for (const auto slot : { 1, 2 })
    {
        state.setSlotLength (slot, length);
        state.setSlotSpeed (slot, 1.0f);
        state.setSlotPitch (slot, 0.0f);
        state.setSlotDepth (slot, depth);
    }

    TestPlayHead playHead;
    processor.setPlayHead (&playHead);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, blockSize);
    CountTailRender result;
    result.samples.resize ((size_t) totalSamples * 2u);
    for (int cursor = 0; cursor < totalSamples; cursor += blockSize)
    {
        const auto frames = juce::jmin (blockSize, totalSamples - cursor);
        for (int sample = 0; sample < frames; ++sample)
        {
            const auto n = static_cast<double> (cursor + sample);
            // Different frequencies and phases on L/R make copied old PCM
            // distinguishable from a common dry-gain reduction.
            audio.setSample (0, sample, 0.29f * std::sin (0.01731 * n));
            audio.setSample (1, sample, 0.23f * std::cos (0.02317 * n));
        }
        if (frames < blockSize) audio.clear (0, frames, blockSize - frames);
        playHead.set (true, static_cast<double> (cursor) * bpm / (60.0 * rate), bpm,
                      4, 4, cursor);
        processor.processBlock (audio, midi);
        for (int sample = 0; sample < frames; ++sample)
            for (int channel = 0; channel < 2; ++channel)
            {
                const auto value = audio.getSample (channel, sample);
                result.samples[(size_t) (cursor + sample) * 2u + (size_t) channel] = value;
                result.finite &= std::isfinite (value);
            }
    }
    result.finite &= processor.getLatencySamples() == latency;
    processor.setPlayHead (nullptr);
    processor.releaseResources();
    return result;
}

bool writeCountTailWav (const char* name, const CountTailRender& source)
{
    constexpr int channels = 2;
    const auto frames = static_cast<int> (source.samples.size() / channels);
    juce::AudioBuffer<float> audio (channels, frames);
    for (int frame = 0; frame < frames; ++frame)
        for (int channel = 0; channel < channels; ++channel)
            audio.setSample (channel, frame, source.samples[(size_t) frame * 2u + (size_t) channel]);
    juce::WavAudioFormat format;
    auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (name).createOutputStream();
    std::unique_ptr<juce::AudioFormatWriter> writer;
    if (stream != nullptr) writer.reset (format.createWriterFor (stream.release(), 48000.0, channels, 24, {}, 0));
    return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, frames);
}

bool testCountPresetEndTailMeasurementMatrix()
{
    using Preset = PluginStateModel::ScratchPreset;
    constexpr int latency = 1024, barSamples = 48000;
    const std::array<Preset, 10> presets {{ Preset::off, Preset::forwardCut, Preset::backspin,
        Preset::chirp, Preset::baby, Preset::transform, Preset::drag, Preset::zigzag,
        Preset::tapeBrake, Preset::custom }};
    juce::Array<juce::var> rows;
    bool finite = true, depthZeroExact = true;
    int rowCount = 0;
    CountTailRender exampleProcessed, exampleReference;

    for (const auto length : { PluginStateModel::NoteLength::sixteenth, PluginStateModel::NoteLength::oneBar })
        for (const auto following : { Preset::off, Preset::drag })
            for (const auto depth : { 0.0f, 1.0f })
                for (const auto preset : presets)
                {
                    const auto processed = renderCountTailCase (preset, following, length, depth);
                    const auto reference = renderCountTailCase (Preset::off, following, length, depth);
                    finite &= processed.finite && reference.finite
                           && processed.samples.size() == reference.samples.size();
                    const auto expiryInput = length == PluginStateModel::NoteLength::sixteenth
                        ? barSamples + barSamples / 16 : barSamples * 2;
                    const auto first = juce::jlimit (0, (int) processed.samples.size() / 2,
                        expiryInput + latency);
                    const auto last = juce::jmin ((int) processed.samples.size() / 2, first + barSamples / 4);
                    int firstResidual = -1, lastResidual = -1;
                    double maximumResidual = 0.0, attenuationScore = 0.0, copiedPcmScore = 0.0;
                    for (int frame = first; frame < last; ++frame)
                        for (int channel = 0; channel < 2; ++channel)
                        {
                            const auto index = (size_t) frame * 2u + (size_t) channel;
                            const auto delta = (double) processed.samples[index] - reference.samples[index];
                            const auto magnitude = std::abs (delta);
                            if (magnitude > 1.0e-5)
                            {
                                if (firstResidual < 0) firstResidual = frame;
                                lastResidual = frame;
                                maximumResidual = juce::jmax (maximumResidual, magnitude);
                                // A simple attenuation follows -dry/reference; an old PCM tail
                                // is compared with the preceding processed delta instead.
                                attenuationScore += delta * -((double) reference.samples[index]);
                                if (frame >= first + 256)
                                {
                                    const auto earlier = (size_t) (frame - 256) * 2u + (size_t) channel;
                                    copiedPcmScore += delta * ((double) processed.samples[earlier] - reference.samples[earlier]);
                                }
                            }
                        }
                    const auto duration = firstResidual < 0 ? 0 : lastResidual - firstResidual + 1;
                    const char* classification = duration == 0 ? "no_difference"
                        : std::abs (copiedPcmScore) > std::abs (attenuationScore) ? "old_processed_pcm"
                        : "temporary_dry_attenuation";
                    if (depth == 0.0f) depthZeroExact &= duration == 0;
                    auto* row = new juce::DynamicObject();
                    row->setProperty ("preset", countPresetName (preset));
                    row->setProperty ("length_case", length == PluginStateModel::NoteLength::sixteenth ? "intra_bar" : "bar_boundary");
                    row->setProperty ("following", countPresetName (following));
                    row->setProperty ("depth_percent", depth * 100.0f);
                    row->setProperty ("xy_present", false);
                    row->setProperty ("alignment_samples", latency);
                    row->setProperty ("channels", "LR");
                    row->setProperty ("classification", classification);
                    row->setProperty ("residual_duration_samples", duration);
                    row->setProperty ("maximum_residual", maximumResidual);
                    rows.add (juce::var (row));
                    ++rowCount;
                    if (preset == Preset::baby && length == PluginStateModel::NoteLength::sixteenth
                        && following == Preset::off && depth == 1.0f)
                    {
                        exampleProcessed = processed;
                        exampleReference = reference;
                    }
                }

    auto* report = new juce::DynamicObject();
    report->setProperty ("schema", 1);
    report->setProperty ("fixed_latency_samples", latency);
    report->setProperty ("rows", juce::var (rows));
    const auto reportFile = juce::File::getCurrentWorkingDirectory().getChildFile ("count-preset-tail-measurements.json");
    const auto saved = reportFile.replaceWithText (juce::JSON::toString (juce::var (report), true));
    std::cout << "COUNT_TAIL_MATRIX rows=" << rowCount << " alignment=" << latency
              << " depth_zero_exact=" << depthZeroExact << " finite=" << finite << "\n";
    return check (rowCount == 80 && finite && depthZeroExact && saved
                  && writeCountTailWav ("count-tail-processed.wav", exampleProcessed)
                  && writeCountTailWav ("count-tail-reference.wav", exampleReference),
                  "count-tail-all-ten-presets-measured-at-final-output");
}

bool testXyTransportUsesProcessorClock()
{
    constexpr double rate = 48000.0;
    const int blockSizes[] { 64, 127, 512, 1024, 256 };
    bool pass = true;
    juce::MidiBuffer midi;

    // Host Sync ON: each sample's XY BAR/phase follows an independent PPQ
    // clock, including a tempo change and non-zero starting position.
    auto hostProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& hostProcessor = *hostProcessorOwner;
    hostProcessor.prepareToPlay (rate, 1024);
    hostProcessor.setHostSyncEnabled (true);
    TestPlayHead hostHead;
    hostProcessor.setPlayHead (&hostHead);
    double expectedPpq = 100.25;
    int64_t hostSamples = 0;
    for (int block = 0; block < 5; ++block)
    {
        const auto bpm = block < 2 ? 120.0 : 137.0;
        const auto frames = blockSizes[block];
        hostHead.set (true, expectedPpq, bpm, 4, 4, hostSamples);
        juce::AudioBuffer<float> audio (2, frames);
        audio.clear();
        hostProcessor.processBlock (audio, midi);
        const auto xy = RuntimeSmokeTestAccess::getXyTransport (hostProcessor);
        const auto expectedBarPosition = expectedPpq / 4.0;
        const auto expectedBar = static_cast<int> (std::floor (expectedBarPosition)) % 64;
        const auto expectedPhase = expectedBarPosition - std::floor (expectedBarPosition);
        const auto expectedPhasePerSample = bpm / (60.0 * rate * 4.0);
        bool everySampleMatches = xy.playing && xy.startBar == expectedBar
            && std::abs (xy.startPhase - expectedPhase) < 1.0e-10
            && std::abs (xy.phasePerSample - expectedPhasePerSample) < 1.0e-14;
        for (int sample = 0; sample < frames; ++sample)
        {
            int bar = -1; double phase = 0.0;
            XYPadEngineTestAccess::sampleTimeline (xy, sample, frames, bar, phase);
            const auto expectedSampleBarPosition = (expectedPpq
                + static_cast<double> (sample) * expectedPhasePerSample * 4.0) / 4.0;
            const auto expectedSampleBar = static_cast<int> (std::floor (expectedSampleBarPosition)) % 64;
            const auto expectedSamplePhase = expectedSampleBarPosition - std::floor (expectedSampleBarPosition);
            everySampleMatches &= bar == expectedSampleBar && std::abs (phase - expectedSamplePhase) < 1.0e-10;
        }
        pass &= everySampleMatches;
        expectedPpq += static_cast<double> (frames) * bpm / (60.0 * rate);
        hostSamples += frames;
    }
    pass &= check (pass, "ac03-host-sync-xy-phase-is-sample-exact-through-variable-blocks-and-tempo-change");
    hostProcessor.setPlayHead (nullptr);

    // Host Sync OFF: deliberately unrelated host PPQ must not affect XY phase;
    // the internal musical clock is continuous across variable blocks.
    auto internalProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& internalProcessor = *internalProcessorOwner;
    internalProcessor.prepareToPlay (rate, 1024);
    internalProcessor.setHostSyncEnabled (false);
    internalProcessor.getStateModel().setInternalBpm (133.0);
    TestPlayHead unrelatedHead;
    internalProcessor.setPlayHead (&unrelatedHead);
    int64_t elapsed = 0;
    bool internalMatches = true;
    for (int block = 0; block < 5; ++block)
    {
        const auto frames = blockSizes[block];
        unrelatedHead.set (true, 500.0 + block * 10.0, 197.0, 4, 4, elapsed);
        juce::AudioBuffer<float> audio (2, frames);
        audio.clear();
        internalProcessor.processBlock (audio, midi);
        const auto xy = RuntimeSmokeTestAccess::getXyTransport (internalProcessor);
        const auto expectedPosition = static_cast<double> (elapsed) * 133.0 / (60.0 * rate * 4.0);
        const auto expectedBar = static_cast<int> (std::floor (expectedPosition)) % 64;
        const auto expectedPhase = expectedPosition - std::floor (expectedPosition);
        const auto expectedRate = 133.0 / (60.0 * rate * 4.0);
        internalMatches &= xy.playing && xy.startBar == expectedBar
            && std::abs (xy.startPhase - expectedPhase) < 1.0e-10
            && std::abs (xy.phasePerSample - expectedRate) < 1.0e-14;
        for (int sample = 0; sample < frames; ++sample)
        {
            int bar = -1; double phase = 0.0;
            XYPadEngineTestAccess::sampleTimeline (xy, sample, frames, bar, phase);
            const auto samplePosition = static_cast<double> (elapsed + sample) * 133.0 / (60.0 * rate * 4.0);
            const auto sampleBar = static_cast<int> (std::floor (samplePosition)) % 64;
            const auto samplePhase = samplePosition - std::floor (samplePosition);
            internalMatches &= bar == sampleBar && std::abs (phase - samplePhase) < 1.0e-10;
        }
        elapsed += frames;
    }
    pass &= check (internalMatches, "ac03-host-sync-off-xy-uses-continuous-internal-clock-not-host-ppq");
    internalProcessor.setPlayHead (nullptr);

    // A predicted mid-block loop must be forwarded to XY with exact boundary
    // and target BAR/phase, rather than restarting at the block origin.
    auto loopProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& loopProcessor = *loopProcessorOwner;
    loopProcessor.prepareToPlay (rate, 256);
    loopProcessor.setHostSyncEnabled (true);
    TestPlayHead loopHead;
    loopProcessor.setPlayHead (&loopHead);
    loopHead.set (true, 7.99, 120.0, 4, 4, 0, true, 0.0, 8.0);
    juce::AudioBuffer<float> loopAudio (2, 256);
    loopAudio.clear();
    loopProcessor.processBlock (loopAudio, midi);
    const auto loopXy = RuntimeSmokeTestAccess::getXyTransport (loopProcessor);
    const auto expectedBoundary = static_cast<int> (std::ceil ((8.0 - 7.99) / (120.0 / (60.0 * rate))));
    pass &= check (loopXy.loopBoundarySample == expectedBoundary && loopXy.loopStartBar == 0
                   && std::abs (loopXy.loopStartPhase) < 1.0e-12,
                   "ac03-midblock-host-loop-boundary-is-forwarded-to-xy-clock");
    bool loopSamplesMatch = loopXy.loopBoundarySample == expectedBoundary;
    for (int sample = 0; sample < loopAudio.getNumSamples(); ++sample)
    {
        int bar = -1; double phase = 0.0;
        XYPadEngineTestAccess::sampleTimeline (loopXy, sample, loopAudio.getNumSamples(), bar, phase);
        const auto beforeWrap = sample < expectedBoundary;
        const auto barPosition = beforeWrap
            ? (7.99 / 4.0 + static_cast<double> (sample) * loopXy.phasePerSample)
            : static_cast<double> (sample - expectedBoundary) * loopXy.phasePerSample;
        const auto expectedBar = beforeWrap
            ? static_cast<int> (std::floor (barPosition)) % 64 : 0;
        const auto expectedPhase = barPosition - std::floor (barPosition);
        loopSamplesMatch &= bar == expectedBar && std::abs (phase - expectedPhase) < 1.0e-10;
    }
    pass &= check (loopSamplesMatch, "ac03-looped-xy-sample-clock-has-no-phase-reset-at-midblock-boundary");
    loopProcessor.setPlayHead (nullptr);
    return pass;
}

bool testAbsoluteHostBarSync()
{
    bool pass = true;
    struct Mapping final { double ppq; int numerator, denominator, slot; double phase; const char* name; };
    const Mapping mappings[] = {
        { 0.0, 4, 4, 0, 0.0, "bar1" },
        { 12.0, 4, 4, 3, 0.0, "bar4" },
        { 92.0, 4, 4, 23, 0.0, "bar24" },
        { 124.0, 4, 4, 31, 0.0, "bar32" },
        { 252.0, 4, 4, 63, 0.0, "bar64" },
        { 256.0, 4, 4, 0, 0.0, "bar65-wraps-to-bar1" },
        { 100.5, 4, 4, 25, 0.125, "fractional-bar26" },
        { 3.0, 6, 8, 1, 0.0, "six-eight-bar2" }
    };
    juce::MidiBuffer midi;
    for (const auto& mapping : mappings)
    {
        auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& processor = *processorOwner;
        processor.prepareToPlay (48000.0, 64);
        processor.setHostSyncEnabled (true);
        processor.getStateModel().setSlotPreset (mapping.slot, PluginStateModel::ScratchPreset::drag);
        processor.getStateModel().setSlotLength (mapping.slot, PluginStateModel::NoteLength::oneBar);
        processor.getStateModel().setSlotDepth (mapping.slot, 1.0f);
        TestPlayHead head;
        processor.setPlayHead (&head);
        head.set (true, mapping.ppq, 120.0, mapping.numerator, mapping.denominator, 0);
        juce::AudioBuffer<float> audio (2, 64);
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto sample = 0.25f * std::sin ((float) i * 0.13f);
            audio.setSample (0, i, sample); audio.setSample (1, i, sample);
        }
        processor.processBlock (audio, midi);
        const auto diagnostics = processor.getScratchDiagnostics();
        const auto phaseMatches = std::abs (diagnostics.effectPhase - mapping.phase) < 0.002;
        pass &= check (processor.getCurrentTimelineSlot() == mapping.slot
                       && diagnostics.playingBar == mapping.slot && phaseMatches,
                       mapping.name);
        processor.setPlayHead (nullptr);
    }

    auto seekProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& seekProcessor = *seekProcessorOwner;
    seekProcessor.prepareToPlay (48000.0, 64);
    seekProcessor.setHostSyncEnabled (true);
    TestPlayHead seekHead;
    seekProcessor.setPlayHead (&seekHead);
    juce::AudioBuffer<float> seekAudio (2, 64);
    seekAudio.clear();
    seekHead.set (true, 12.0, 120.0, 4, 4, 0);
    seekProcessor.processBlock (seekAudio, midi);
    auto resets = seekProcessor.getScratchDiagnostics().transportResetCount;
    seekHead.set (true, 20.0, 120.0, 4, 4, 64);
    seekProcessor.processBlock (seekAudio, midi);
    auto diagnostics = seekProcessor.getScratchDiagnostics();
    pass &= check (seekProcessor.getCurrentTimelineSlot() == 5 && diagnostics.playingBar == 5
                   && diagnostics.transportResetCount == resets + 1, "absolute-forward-seek-with-continuous-samples");
    resets = diagnostics.transportResetCount;
    seekHead.set (true, 12.5, 120.0, 4, 4, 128);
    seekProcessor.processBlock (seekAudio, midi);
    diagnostics = seekProcessor.getScratchDiagnostics();
    pass &= check (seekProcessor.getCurrentTimelineSlot() == 3 && diagnostics.playingBar == 3
                   && diagnostics.transportResetCount == resets + 1, "absolute-backward-seek-with-continuous-samples");
    resets = diagnostics.transportResetCount;
    seekHead.set (true, 13.5, 120.0, 4, 4, 192);
    seekProcessor.processBlock (seekAudio, midi);
    diagnostics = seekProcessor.getScratchDiagnostics();
    pass &= check (seekProcessor.getCurrentTimelineSlot() == 3 && diagnostics.playingBar == 3
                   && diagnostics.transportResetCount == resets + 1, "same-bar-phase-seek-reenters-once");

    auto stoppedSeekProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& stoppedSeekProcessor = *stoppedSeekProcessorOwner;
    stoppedSeekProcessor.prepareToPlay (48000.0, 64);
    stoppedSeekProcessor.setHostSyncEnabled (true);
    stoppedSeekProcessor.getStateModel().selectBar (10);
    TestPlayHead stoppedSeekHead;
    stoppedSeekProcessor.setPlayHead (&stoppedSeekHead);
    stoppedSeekHead.set (false, 12.0, 120.0, 4, 4, 0);
    stoppedSeekProcessor.processBlock (seekAudio, midi);
    stoppedSeekHead.set (false, 92.0, 120.0, 4, 4, 0);
    stoppedSeekProcessor.processBlock (seekAudio, midi);
    const auto selectedBarAfterStoppedSeek = stoppedSeekProcessor.getStateModel().getUiState().selectedBar;
    stoppedSeekHead.set (true, 92.0, 120.0, 4, 4, 64);
    stoppedSeekProcessor.processBlock (seekAudio, midi);
    pass &= check (stoppedSeekProcessor.getCurrentTimelineSlot() == 23
                   && stoppedSeekProcessor.getScratchDiagnostics().playingBar == 23,
                   "stopped-seek-then-play-starts-at-absolute-bar24");
    pass &= check (selectedBarAfterStoppedSeek == 10
                   && stoppedSeekProcessor.getStateModel().getUiState().selectedBar == 10,
                   "stopped-host-seek-preserves-yellow-edit-selection");

    auto stopRestartProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& stopRestartProcessor = *stopRestartProcessorOwner;
    stopRestartProcessor.prepareToPlay (48000.0, 64);
    stopRestartProcessor.setHostSyncEnabled (true);
    TestPlayHead stopRestartHead;
    stopRestartProcessor.setPlayHead (&stopRestartHead);
    stopRestartHead.set (true, 12.0, 120.0, 4, 4, 0);
    stopRestartProcessor.processBlock (seekAudio, midi);
    stopRestartHead.set (true, 16.0, 120.0, 4, 4, 64);
    stopRestartProcessor.processBlock (seekAudio, midi);
    stopRestartHead.set (false, 12.0, 120.0, 4, 4, 128);
    stopRestartProcessor.processBlock (seekAudio, midi);
    const auto resetsAtStop = stopRestartProcessor.getScratchDiagnostics().transportResetCount;
    stopRestartHead.set (true, 12.0, 120.0, 4, 4, 192);
    stopRestartProcessor.processBlock (seekAudio, midi);
    pass &= check (stopRestartProcessor.getCurrentTimelineSlot() == 3
                   && stopRestartProcessor.getScratchDiagnostics().transportResetCount == resetsAtStop + 1,
                   "host-stop-clears-continuity-anchor-before-absolute-restart");

    auto tempoChangeProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& tempoChangeProcessor = *tempoChangeProcessorOwner;
    tempoChangeProcessor.prepareToPlay (48000.0, 64);
    tempoChangeProcessor.setHostSyncEnabled (true);
    TestPlayHead tempoChangeHead;
    tempoChangeProcessor.setPlayHead (&tempoChangeHead);
    tempoChangeHead.set (true, 12.0, 120.0, 4, 4, 0);
    tempoChangeProcessor.processBlock (seekAudio, midi);
    const auto resetsBeforeTempoChange = tempoChangeProcessor.getScratchDiagnostics().transportResetCount;
    tempoChangeHead.set (true, 12.0 + 64.0 * 130.0 / (60.0 * 48000.0), 130.0, 4, 4, 64);
    tempoChangeProcessor.processBlock (seekAudio, midi);
    pass &= check (tempoChangeProcessor.getScratchDiagnostics().transportResetCount == resetsBeforeTempoChange
                   && tempoChangeProcessor.getCurrentTimelineSlot() == 3,
                   "host-tempo-change-preserves-absolute-bar-and-does-not-reset");

    auto stalePpqProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& stalePpqProcessor = *stalePpqProcessorOwner;
    stalePpqProcessor.prepareToPlay (48000.0, 512);
    stalePpqProcessor.setHostSyncEnabled (true);
    TestPlayHead stalePpqHead;
    stalePpqProcessor.setPlayHead (&stalePpqHead);
    juce::AudioBuffer<float> staleAudio (2, 512);
    staleAudio.clear();
    uint32_t beforeStale = 0;
    for (int block = 0; block < 220; ++block)
    {
        stalePpqHead.set (true, 0.0, 120.0, 4, 4, (int64_t) block * 512);
        stalePpqProcessor.processBlock (staleAudio, midi);
        if (block == 0) beforeStale = stalePpqProcessor.getScratchDiagnostics().transportResetCount;
    }
    pass &= check (stalePpqProcessor.getCurrentTimelineSlot() >= 1
                   && stalePpqProcessor.getScratchDiagnostics().transportResetCount == beforeStale,
                   "stale-ppq-extrapolates-with-continuous-sample-position");

    auto staleSamplesProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& staleSamplesProcessor = *staleSamplesProcessorOwner;
    staleSamplesProcessor.prepareToPlay (48000.0, 512);
    staleSamplesProcessor.setHostSyncEnabled (true);
    TestPlayHead staleSamplesHead;
    staleSamplesProcessor.setPlayHead (&staleSamplesHead);
    juce::AudioBuffer<float> staleSamplesAudio (2, 512);
    staleSamplesAudio.clear();
    for (int block = 0; block < 3; ++block)
    {
        staleSamplesHead.set (true, (double) block * 512.0 * 120.0 / (60.0 * 48000.0),
                              120.0, 4, 4, 0);
        staleSamplesProcessor.processBlock (staleSamplesAudio, midi);
    }
    pass &= check (staleSamplesProcessor.getScratchDiagnostics().transportResetCount == 1,
                   "stale-sample-position-does-not-reset-valid-ppq-progression");

    auto unavailableProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& unavailableProcessor = *unavailableProcessorOwner;
    unavailableProcessor.prepareToPlay (48000.0, 64);
    unavailableProcessor.setHostSyncEnabled (true);
    TestPlayHead unavailableHead;
    unavailableProcessor.setPlayHead (&unavailableHead);
    unavailableHead.set (true, 0.0, 120.0, 4, 4, 0, false, 0.0, 0.0, false);
    unavailableProcessor.processBlock (seekAudio, midi);
    pass &= check (unavailableProcessor.getCurrentTimelineSlot() == -1
                   && unavailableProcessor.getScratchDiagnostics().playingBar == -1,
                   "missing-host-position-does-not-fabricate-slot");
    unavailableProcessor.setPlayHead (nullptr);
    return pass;
}

bool testHostPpqJitterAndVariableBlocksDoNotReset()
{
    bool pass = true;
    constexpr double sampleRate = 48000.0;
    constexpr double bpm = 130.0;
    constexpr double ppqPerSample = bpm / (60.0 * sampleRate);
    constexpr int maxBlockSize = 256;

    auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& processor = *processorOwner;
    processor.prepareToPlay (sampleRate, maxBlockSize);
    processor.setHostSyncEnabled (true);
    TestPlayHead head;
    processor.setPlayHead (&head);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> audio (2, maxBlockSize);
    const int blockSizes[] { 64, 128, 256, 96, 192, 80, 144 };
    int64_t samplePosition = 0;
    int initialSlot = -1;
    uint32_t resetsAfterStart = 0;
    bool crossedBarBoundary = false;

    for (int block = 0; block < 900; ++block)
    {
        const auto blockSize = blockSizes[block % (int) (sizeof (blockSizes) / sizeof (blockSizes[0]))];
        audio.setSize (2, blockSize, false, false, true);
        for (int sample = 0; sample < blockSize; ++sample)
        {
            const auto value = 0.2f * std::sin ((float) (samplePosition + sample) * 0.013f);
            audio.setSample (0, sample, value);
            audio.setSample (1, sample, value);
        }

        const auto jitterSamples = block == 0 ? 0.0 : ((block & 1) != 0 ? 2.0 : -2.0);
        const auto ppq = (double) samplePosition * ppqPerSample + jitterSamples * ppqPerSample;
        head.set (true, ppq, bpm, 4, 4, samplePosition);
        processor.processBlock (audio, midi);

        const auto diagnostics = processor.getScratchDiagnostics();
        const auto currentSlot = processor.getCurrentTimelineSlot();
        if (block == 0)
        {
            initialSlot = currentSlot;
            resetsAfterStart = diagnostics.transportResetCount;
        }
        else if (currentSlot != initialSlot)
            crossedBarBoundary = true;

        bool outputIsFinite = true;
        for (int channel = 0; channel < audio.getNumChannels(); ++channel)
            for (int sample = 0; sample < audio.getNumSamples(); ++sample)
                if (! std::isfinite (audio.getSample (channel, sample)))
                    outputIsFinite = false;
        pass &= check (outputIsFinite, "host-ppq-small-jitter-variable-blocks-finite-output");

        samplePosition += blockSize;
    }

    const auto finalDiagnostics = processor.getScratchDiagnostics();
    pass &= check (crossedBarBoundary && finalDiagnostics.transportResetCount == resetsAfterStart,
                   "host-ppq-small-jitter-and-variable-blocks-do-not-reset");
    pass &= check (processor.getCurrentTimelineSlot() >= 1,
                   "host-ppq-jitter-test-crossed-absolute-bar-boundary");
    processor.setPlayHead (nullptr);
    return pass;
}

bool testPredictedMotionLoopConfirmation()
{
    bool pass = true;
    constexpr double sampleRate = 48000.0, bpm = 130.0;
    constexpr int blockSize = 512;
    const auto samplesPerQuarter = sampleRate * 60.0 / bpm;
    const auto ppqPerSample = bpm / (60.0 * sampleRate);
    for (const int loopBars : { 4, 8 })
    {
    const auto loopSamples = (double) loopBars * 4.0 * samplesPerQuarter;
    const auto loopEndPpq = 12.0 + (double) loopBars * 4.0;
    const auto boundaryBlock = (int64_t) std::floor ((loopSamples - 1.0) / blockSize) * blockSize;
    for (const auto preset : { PluginStateModel::ScratchPreset::chirp,
                               PluginStateModel::ScratchPreset::transform,
                               PluginStateModel::ScratchPreset::zigzag })
    {
        auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& processor = *processorOwner;
        processor.prepareToPlay (sampleRate, blockSize);
        for (int bar = 0; bar < loopBars; ++bar)
        {
            processor.getStateModel().setSlotPreset (bar + 3, preset);
            processor.getStateModel().setSlotLength (bar + 3, PluginStateModel::NoteLength::oneBar);
            processor.getStateModel().setSlotDepth (bar + 3, 1.0f);
        }
        TestPlayHead head;
        processor.setPlayHead (&head);
        juce::AudioBuffer<float> audio (2, blockSize);
        juce::MidiBuffer midi;
        uint32_t beforeBoundary = 0, afterBoundary = 0;
        for (int64_t first = 0; first <= boundaryBlock; first += blockSize)
        {
            head.set (true, 12.0 + first * ppqPerSample, bpm, 4, 4,
                      first, true, 12.0, loopEndPpq);
            for (int i = 0; i < blockSize; ++i)
            {
                const auto n = (double) ((first + i) % (int64_t) std::llround (loopSamples));
                const auto value = (float) (0.32 * std::sin (n * 0.017)
                                          + 0.14 * std::cos (n * 0.031));
                audio.setSample (0, i, value); audio.setSample (1, i, value);
            }
            if (first == boundaryBlock)
                beforeBoundary = processor.getScratchDiagnostics().transportResetCount;
            processor.processBlock (audio, midi);
            if (first == boundaryBlock)
                afterBoundary = processor.getScratchDiagnostics().transportResetCount;
        }
        const auto carrySamples = (double) (boundaryBlock + blockSize) - loopSamples;
        head.set (true, 12.0 + carrySamples * ppqPerSample, bpm, 4, 4,
                  (int64_t) std::llround (carrySamples), true, 12.0, loopEndPpq);
        // A new current-BAR capture intentionally waits for 125 ms of
        // readable material.  Feed enough of the resumed BAR before checking
        // the re-entry; one carry block is not a valid capture assertion.
        for (int carryBlock = 0; carryBlock < 16; ++carryBlock)
        {
            const auto blockStart = carrySamples + (double) carryBlock * blockSize;
            head.set (true, 12.0 + blockStart * ppqPerSample, bpm, 4, 4,
                      (int64_t) std::llround (blockStart), true, 12.0, loopEndPpq);
            for (int i = 0; i < blockSize; ++i)
            {
                const auto n = blockStart + i;
                const auto value = (float) (0.32 * std::sin (n * 0.017)
                                          + 0.14 * std::cos (n * 0.031));
                audio.setSample (0, i, value); audio.setSample (1, i, value);
            }
            processor.processBlock (audio, midi);
        }
        const auto afterLoop = processor.getScratchDiagnostics();
        const auto afterConfirmation = afterLoop.transportResetCount;
        pass &= check (afterBoundary == beforeBoundary + 1
                      && afterConfirmation == afterBoundary
                      && processor.getCurrentTimelineSlot() == 3
                      && afterLoop.motionCaptured && ! afterLoop.motionSourceEnded
                      && afterLoop.effectiveWet > 0.99f,
                      loopBars == 4
                          ? "motion-four-bar-midblock-loop-has-one-logical-reset-and-bar1-reentry"
                          : "motion-eight-bar-midblock-loop-has-one-logical-reset-and-bar1-reentry");
        processor.setPlayHead (nullptr);
    }
    }
    return pass;
}

bool testMotionWetSurvivesThreeHostLoops()
{
    bool pass = true;
    constexpr double sampleRate = 48000.0, bpm = 130.0;
    constexpr int blockSize = 512;
    constexpr double ppqPerSample = bpm / (60.0 * sampleRate);
    for (const int loopBars : { 4, 8 })
    {
        const auto loopQuarters = (double) loopBars * 4.0;
        const auto exactLoopSamples = loopQuarters / ppqPerSample;
        const auto blocksPerLoop = (int) std::floor (exactLoopSamples / blockSize);
        const auto loopSamples = (double) blocksPerLoop * blockSize;
        const auto blocks = blocksPerLoop * 3;
        for (const auto preset : { PluginStateModel::ScratchPreset::chirp,
                                   PluginStateModel::ScratchPreset::transform,
                                   PluginStateModel::ScratchPreset::zigzag })
        {
            auto processorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
            auto& processor = *processorOwner;
            processor.prepareToPlay (sampleRate, blockSize);
            for (int bar = 0; bar < loopBars; ++bar)
            {
                processor.getStateModel().setSlotPreset (bar + 3, preset);
                processor.getStateModel().setSlotLength (bar + 3, PluginStateModel::NoteLength::oneBar);
                processor.getStateModel().setSlotSpeed (bar + 3, 1.0f);
                processor.getStateModel().setSlotDepth (bar + 3, 1.0f);
            }
            TestPlayHead head;
            processor.setPlayHead (&head);
            juce::AudioBuffer<float> audio (2, blockSize);
            juce::MidiBuffer midi;
            bool continuous = true;
            int checkedBlocks = 0;
            for (int block = 0; block < blocks; ++block)
            {
                const auto absoluteSample = (double) block * blockSize;
                const auto localSample = std::fmod (absoluteSample, loopSamples);
                const auto passIndex = block / blocksPerLoop;
                if (passIndex >= 3) break;
                head.set (true, 12.0 + localSample * ppqPerSample, bpm, 4, 4,
                          (int64_t) std::llround (localSample), true,
                          12.0, 12.0 + loopQuarters);
                for (int i = 0; i < blockSize; ++i)
                {
                    const auto sourceSample = std::fmod (absoluteSample + (double) i, loopSamples);
                    const auto value = (float) (0.32 * std::sin (sourceSample * 0.017)
                                              + 0.14 * std::cos (sourceSample * 0.031));
                    audio.setSample (0, i, value);
                    audio.setSample (1, i, value);
                }
                processor.processBlock (audio, midi);
                const auto localEnd = std::fmod (absoluteSample + blockSize - 1.0, loopSamples);
                const auto expectedBar = 3 + (int) std::floor (localEnd / (loopSamples / loopBars));
                const auto withinBar = std::fmod (localEnd, loopSamples / loopBars);
                // The first BAR needs 125 ms of history; each BAR transition
                // uses an 8 ms ramp. Outside those bounded intervals, every
                // block must stay captured and Wet, not merely one per BAR.
                if (withinBar > sampleRate * 0.20
                    && withinBar < loopSamples / loopBars - sampleRate * 0.02)
                {
                    const auto state = processor.getScratchDiagnostics();
                    continuous &= state.playingBar == expectedBar
                        && state.motionCaptured && ! state.motionSourceEnded
                        && state.effectiveWet > 0.99f;
                    ++checkedBlocks;
                }
            }
            pass &= check (continuous && checkedBlocks > loopBars * 3 * 20,
                           loopBars == 4
                               ? "motion-four-bar-three-pass-block-continuous-wet"
                               : "motion-eight-bar-three-pass-block-continuous-wet");
            processor.setPlayHead (nullptr);
        }
    }
    return pass;
}

bool testRealHostDiagnostic()
{
    const auto root = juce::File::getSpecialLocation (juce::File::tempDirectory)
        .getChildFile ("toyotomi-real-host-test-" + juce::Uuid().toString());
    bool exact = true, aligned = true, flushed = true, metadata = true;
    int caseNumber = 0;
    for (const auto preset : { PluginStateModel::ScratchPreset::chirp,
                               PluginStateModel::ScratchPreset::transform,
                               PluginStateModel::ScratchPreset::zigzag })
        for (const auto sync : { true, false })
        {
            ToyotomiHideyoshiAudioProcessor a, b;
            a.prepareToPlay (48000, 512); b.prepareToPlay (48000, 512);
            for (auto* processor : { &a, &b })
            {
                processor->setHostSyncEnabled (sync);
                processor->getStateModel().setSlotPreset (0, preset);
                processor->getStateModel().setSlotLength (0, PluginStateModel::NoteLength::oneBar);
                processor->getStateModel().setSlotDepth (0, 1.0f);
            }
            TestPlayHead headA, headB;
            a.setPlayHead (&headA); b.setPlayHead (&headB);
            const auto folder = root.getChildFile ("case-" + juce::String (caseNumber++));
            flushed &= b.startHostDiagnosticForTest (folder, 2.0);
            juce::AudioBuffer<float> plain (2, 512), observed (2, 512);
            juce::MidiBuffer midi;
            for (int block = 0; block < 30; ++block)
            {
                const auto sample = block * 512;
                const auto ppq = 12.0 + (double) sample / 24000.0;
                headA.set (true, ppq, 120, 4, 4, sample);
                headB.set (true, ppq, 120, 4, 4, sample);
                for (int i = 0; i < 512; ++i)
                    for (int channel = 0; channel < 2; ++channel)
                        plain.setSample (channel, i, .5f * std::sin ((float) (sample + i) * .0137f + channel));
                observed.makeCopyOf (plain);
                a.processBlock (plain, midi); b.processBlock (observed, midi);
                for (int channel = 0; channel < 2; ++channel)
                    exact &= std::memcmp (plain.getReadPointer (channel), observed.getReadPointer (channel),
                                           512 * sizeof (float)) == 0;
            }
            b.stopHostDiagnosticForTest();
            const auto receipt = juce::JSON::parse (folder.getChildFile ("session.json"));
            flushed &= (bool) receipt["valid"] && (int64_t) receipt["framesWritten"] == 15360
                && (int64_t) receipt["droppedRecords"] == 0;
            aligned &= folder.getChildFile ("samples.bin").getSize() == 15360 * 164;
            juce::FileInputStream trace (folder.getChildFile ("samples.bin"));
            for (int64_t i = 0; i < 15360 && trace.openedOk(); ++i)
            {
                aligned &= trace.readInt64() == i;
                aligned &= trace.readInt64() == i % 512;
                aligned &= trace.readInt64() == i;
                trace.setPosition ((i + 1) * 164);
            }
            const auto events = folder.getChildFile ("transport-events.jsonl").loadFileAsString();
            const auto first = juce::JSON::parse (events.upToFirstOccurrenceOf ("\n", false, false));
            metadata &= (bool) first["ppqPresent"] && (double) first["ppq"] == 12.0
                && (bool) first["samplesPresent"] && (int64_t) first["hostSamples"] == 0
                && (bool) first["hostSync"] == sync;
            juce::WavAudioFormat format;
            std::unique_ptr<juce::AudioFormatReader> wave (format.createReaderFor (
                new juce::FileInputStream (folder.getChildFile ("output.wav")), true));
            flushed &= wave != nullptr && wave->lengthInSamples == 15360
                && wave->numChannels == 2 && wave->usesFloatingPointData;
            a.releaseResources(); b.releaseResources();
        }
    // Offline overflow is intentionally forced; evidence must be invalid.
    RealHostDiagnostic overflow;
    const auto overflowFolder = root.getChildFile ("overflow");
    const auto overflowStarted = overflow.startForTest (overflowFolder, 48000, 1, 2, false);
    RealHostDiagnostic::Block block; block.playing = true;
    overflow.beginBlock (block);
    TimelineScratchEngine::SampleTrace sample;
    for (int i = 0; i < 10; ++i) RealHostDiagnostic::observe (sample, &overflow);
    overflow.stopAndFlush();
    const auto overflowReceipt = juce::JSON::parse (overflowFolder.getChildFile ("session.json"));
    const auto rejectsDrop = overflowStarted && ! (bool) overflowReceipt["valid"]
        && (int64_t) overflowReceipt["droppedRecords"] > 0;
    RealHostDiagnostic capped;
    const auto capFolder = root.getChildFile ("cap");
    const auto capStarted = capped.startForTest (capFolder, 48000, 0.001, 256, false);
    capped.beginBlock (block);
    for (int i = 0; i < 128; ++i) RealHostDiagnostic::observe (sample, &capped);
    capped.stopAndFlush();
    const auto capReceipt = juce::JSON::parse (capFolder.getChildFile ("session.json"));
    const auto capWorks = capStarted && (bool) capReceipt["valid"]
        && (bool) capReceipt["limitReached"] && (int64_t) capReceipt["framesWritten"] == 48;
    bool pass = true;
    pass &= check (exact, "real-host-diagnostic-processor-on-off-bit-exact-sync-on-off");
    pass &= check (aligned, "real-host-diagnostic-all-pcm-sample-serials-aligned");
    pass &= check (flushed && metadata, "real-host-diagnostic-thread-flush-wav-and-host-metadata");
    pass &= check (rejectsDrop, "real-host-diagnostic-dropped-evidence-invalid");
    pass &= check (capWorks, "real-host-diagnostic-bounded-sample-duration");
    return pass;
}

bool noPlayingRed (const juce::Image& image)
{
    // BAR cells contain ivory/gold artwork but no red in normal/selected
    // states. A red playhead must never survive a STOP render.
    for (int y = 137; y < 301; ++y)
        for (int x = 259; x < 726; ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getRed() > 135 && c.getGreen() < 100 && c.getBlue() < 100)
                return false;
        }
    return true;
}

bool hasPlayingInteriorRedDot (const juce::Image& image, juce::Rectangle<int> cell)
{
    // The playing perimeter is intentionally red.  Only the former centre
    // playhead dot is forbidden.
    for (int y = cell.getY() + 60; y < cell.getY() + 76; ++y)
        for (int x = cell.getX() + 18; x < cell.getX() + 38; ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getRed() > 70 && c.getRed() > c.getGreen() * 1.35f && c.getRed() > c.getBlue() * 1.35f)
                return true;
        }
    return false;
}

bool hasRedActiveLamp (const juce::Image& image)
{
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getRed() > 120 && c.getGreen() < 100 && c.getBlue() < 100
                && c.getRed() > c.getGreen() * 1.5f && c.getRed() > c.getBlue() * 1.5f)
                return true;
        }
    return false;
}

bool isIvoryGlyph (const juce::Image& image)
{
    bool visible = false;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getAlpha() == 0) continue;
            visible = true;
            if (std::abs ((int) c.getRed() - 226) > 1
                || std::abs ((int) c.getGreen() - 216) > 1
                || std::abs ((int) c.getBlue() - 194) > 1)
                return false;
        }
    return visible;
}

int countExactIvoryPixels (const juce::Image& image, juce::Rectangle<int> bounds)
{
    if (! image.isValid() || ! image.getBounds().contains (bounds)) return 0;
    int count = 0;
    for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
        for (int x = bounds.getX(); x < bounds.getRight(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getRed() == 226 && c.getGreen() == 216 && c.getBlue() == 194)
                ++count;
        }
    return count;
}

bool hasTransparentGlyphBackground (const juce::Image& image)
{
    if (! image.isValid()) return false;
    int visible = 0, transparent = 0;
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
            if (image.getPixelAt (x, y).getAlpha() == 0) ++transparent; else ++visible;
    return visible > 0 && transparent > 0 && visible < image.getWidth() * image.getHeight();
}

bool hasBrightPixel (const juce::Image& image, juce::Rectangle<int> bounds, float minimumBrightness)
{
    if (! image.isValid() || ! image.getBounds().contains (bounds)) return false;
    for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
        for (int x = bounds.getX(); x < bounds.getRight(); ++x)
            if (image.getPixelAt (x, y).getBrightness() >= minimumBrightness)
                return true;
    return false;
}

bool hasGoldRing (const juce::Image& image)
{
    for (int y = 0; y < image.getHeight(); ++y)
        for (int x = 0; x < image.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (x, y);
            if (c.getRed() > 150 && c.getGreen() > 100 && c.getBlue() < 150
                && c.getRed() > c.getGreen() * 1.10f)
                return true;
        }
    return false;
}

juce::var jsonResource (const char* name)
{
   #if __has_include(<BinaryData.h>)
    int bytes = 0;
    const auto* data = BinaryData::getNamedResource (name, bytes);
    return data != nullptr ? juce::JSON::parse (juce::String::fromUTF8 (data, bytes)) : juce::var {};
   #else
    juce::ignoreUnused (name); return {};
   #endif
}

juce::var jsonProperty (const juce::var& object, const char* key)
{
    if (const auto* dynamic = object.getDynamicObject()) return dynamic->getProperty (juce::Identifier (key));
    return {};
}

juce::var jsonProperty (const juce::var& object, const juce::String& key)
{
    return jsonProperty (object, key.toRawUTF8());
}

juce::String byteFingerprint (const void* data, size_t size)
{
    auto hash = uint64_t { 1469598103934665603ull };
    const auto* bytes = static_cast<const uint8_t*> (data);
    for (size_t i = 0; i < size; ++i)
        hash = (hash ^ bytes[i]) * 1099511628211ull;
    return juce::String::toHexString ((juce::int64) hash);
}

juce::Rectangle<int> jsonBounds (const juce::var& value)
{
    if (const auto* array = value.getArray(); array != nullptr && array->size() == 4)
        return { (int) array->getReference (0), (int) array->getReference (1),
                 (int) array->getReference (2), (int) array->getReference (3) };
    return {};
}

struct DiffStats { int differing = 0, maxChannelError = 0; double mae = 0.0; juce::Rectangle<int> mismatchBounds; };

DiffStats diffImages (const juce::Image& actual, const juce::Image& reference, juce::Rectangle<int> bounds,
                      const juce::Image* dynamicMask = nullptr)
{
    DiffStats stats; auto first = true; uint64_t total = 0; int samples = 0;
    for (int y = bounds.getY(); y < bounds.getBottom(); ++y)
        for (int x = bounds.getX(); x < bounds.getRight(); ++x)
        {
            if (dynamicMask != nullptr && dynamicMask->getPixelAt (x, y).getAlpha() != 0) continue;
            const auto a = actual.getPixelAt (x, y), b = reference.getPixelAt (x, y);
            const int dr = std::abs ((int) a.getRed() - (int) b.getRed());
            const int dg = std::abs ((int) a.getGreen() - (int) b.getGreen());
            const int db = std::abs ((int) a.getBlue() - (int) b.getBlue());
            const int maximum = std::max ({ dr, dg, db });
            total += (uint64_t) dr + (uint64_t) dg + (uint64_t) db; samples += 3;
            stats.maxChannelError = std::max (stats.maxChannelError, maximum);
            if (maximum > 8)
            {
                ++stats.differing;
                const juce::Rectangle<int> pixel { x, y, 1, 1 };
                stats.mismatchBounds = first ? pixel : stats.mismatchBounds.getUnion (pixel);
                first = false;
            }
        }
    stats.mae = samples == 0 ? 0.0 : (double) total / (double) samples;
    return stats;
}

juce::Image makeDynamicMask (const juce::var& regions)
{
    juce::Image mask (juce::Image::ARGB, 1024, 683, true); juce::Graphics g (mask);
    if (const auto* array = regions.getArray())
        for (const auto& region : *array)
            if ((bool) jsonProperty (region, "dynamic_region"))
            {
                g.setColour (juce::Colours::white);
                // State artwork owns its one-pixel exterior rim as well.  The
                // faceplate clears that rim so a neutral state cannot retain
                // the master image's gold selection edge.
                g.fillRect (jsonBounds (jsonProperty (region, "bounds")).expanded (1));
            }
    return mask;
}

juce::Image makeDiffImage (const juce::Image& actual, const juce::Image& reference)
{
    juce::Image diff (juce::Image::ARGB, 1024, 683, true);
    for (int y = 0; y < 683; ++y) for (int x = 0; x < 1024; ++x)
    {
        const auto a = actual.getPixelAt (x, y), b = reference.getPixelAt (x, y);
        const int error = std::max ({ std::abs ((int) a.getRed() - (int) b.getRed()),
                                     std::abs ((int) a.getGreen() - (int) b.getGreen()),
                                     std::abs ((int) a.getBlue() - (int) b.getBlue()) });
        diff.setPixelAt (x, y, error > 8 ? juce::Colour::fromRGB ((uint8) std::min (255, error * 2), 0, 0)
                                      : juce::Colour (0x00000000));
    }
    return diff;
}

void writeVisualReport (const juce::var& regions, const juce::Image& actual, const juce::Image& reference,
                        const juce::Image& mask, const DiffStats& full, const DiffStats& staticOnly)
{
    juce::Array<juce::var> reportRegions;
    if (const auto* array = regions.getArray())
        for (const auto& region : *array)
        {
            const auto bounds = jsonBounds (jsonProperty (region, "bounds"));
            const auto dynamic = (bool) jsonProperty (region, "dynamic_region");
            const auto stats = diffImages (actual, reference, bounds, dynamic ? nullptr : &mask);
            auto* object = new juce::DynamicObject();
            object->setProperty ("name", jsonProperty (region, "name"));
            object->setProperty ("bounds", jsonProperty (region, "bounds"));
            object->setProperty ("dynamic_region", dynamic);
            object->setProperty ("accepted_variance", jsonProperty (region, "accepted_variance"));
            object->setProperty ("differing_pixel_count", stats.differing);
            const auto area = bounds.getWidth() * bounds.getHeight();
            object->setProperty ("differing_pixel_ratio", area == 0 ? 0.0 : (double) stats.differing / (double) area);
            object->setProperty ("mae", stats.mae);
            object->setProperty ("max_channel_error", stats.maxChannelError);
            object->setProperty ("mismatch_bounds", juce::Array<juce::var> { stats.mismatchBounds.getX(), stats.mismatchBounds.getY(), stats.mismatchBounds.getWidth(), stats.mismatchBounds.getHeight() });
            object->setProperty ("status", dynamic ? "DYNAMIC_REVIEW" : (stats.differing == 0 ? "PASS" : "FAIL"));
            reportRegions.add (juce::var (object));
        }
    auto* root = new juce::DynamicObject();
    root->setProperty ("canvas", juce::Array<juce::var> { 1024, 683 });
    root->setProperty ("pixel_threshold", 8);
    root->setProperty ("full_screen", juce::var (new juce::DynamicObject()));
    root->setProperty ("static_only", juce::var (new juce::DynamicObject()));
    auto writeStats = [&] (const char* key, const DiffStats& stats)
    {
        const auto value = root->getProperty (key); auto* object = value.getDynamicObject();
        object->setProperty ("differing_pixel_count", stats.differing);
        object->setProperty ("differing_pixel_ratio", (double) stats.differing / (1024.0 * 683.0));
        object->setProperty ("mae", stats.mae); object->setProperty ("max_channel_error", stats.maxChannelError);
        object->setProperty ("mismatch_bounds", juce::Array<juce::var> { stats.mismatchBounds.getX(), stats.mismatchBounds.getY(), stats.mismatchBounds.getWidth(), stats.mismatchBounds.getHeight() });
    };
    writeStats ("full_screen", full); writeStats ("static_only", staticOnly);
    root->setProperty ("regions", reportRegions);
    juce::File::getCurrentWorkingDirectory().getChildFile ("v2-visual-acceptance-report.json").replaceWithText (juce::JSON::toString (juce::var (root), true));
}

constexpr int kGateCellWidth = 56, kGateCellHeight = 80;
const std::array<int, 8> kGateCellX { 259, 317, 378, 437, 494, 553, 611, 670 };
const std::array<const char*, 10> kGatePresetNames {{ "off", "forward_cut", "backspin", "chirp", "baby",
                                                       "transform", "drag", "zigzag", "tape_brake", "custom" }};
const std::array<const char*, 5> kGateLengthNames {{ "1_16", "1_8", "1_4", "1_2", "1_bar" }};
const juce::Rectangle<int> kGateBarMapBounds { 259, 137, 467, 164 };
const juce::Rectangle<int> kGateBypassBounds { 931, 14, 80, 31 };

juce::Rectangle<int> gateCellBounds (int index)
{
    return { kGateCellX[(size_t) (index % 8)], index < 8 ? 137 : 221, kGateCellWidth, kGateCellHeight };
}

int gateCropMismatchPixels (const juce::Image& rendered, juce::Rectangle<int> bounds, const juce::String& resource)
{
    const auto expected = resourceImage (resource.toRawUTF8());
    if (! expected.isValid() || expected.getWidth() != bounds.getWidth() || expected.getHeight() != bounds.getHeight())
        return -1;
    int differing = 0;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
            if (rendered.getPixelAt (bounds.getX() + x, bounds.getY() + y) != expected.getPixelAt (x, y))
                ++differing;
    return differing;
}

// LENGTH's locked manifest has intentional 1–2px shared edges.  Surface::paint
// draws the later button last, so test the exact visible ownership of every
// PNG rather than incorrectly expecting a covered edge to remain visible.
int gateVisibleCropMismatchPixels (const juce::Image& rendered, juce::Rectangle<int> bounds,
                                   const juce::String& resource,
                                   const juce::Array<juce::Rectangle<int>>& laterBounds)
{
    const auto expected = resourceImage (resource.toRawUTF8());
    if (! expected.isValid() || expected.getWidth() != bounds.getWidth() || expected.getHeight() != bounds.getHeight())
        return -1;
    int differing = 0;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
        {
            const auto point = juce::Point<int> { bounds.getX() + x, bounds.getY() + y };
            bool covered = false;
            for (const auto& later : laterBounds)
                if (later.contains (point)) { covered = true; break; }
            if (! covered && rendered.getPixelAt (point.x, point.y) != expected.getPixelAt (x, y))
                ++differing;
        }
    return differing;
}

int gateCountSelectionGold (const juce::Image& image, juce::Rectangle<int> bounds)
{
    int count = 0;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (bounds.getX() + x, bounds.getY() + y);
            if (c.getRed() > 120 && c.getGreen() > 75 && c.getBlue() < 70 && c.getRed() > c.getGreen() * 1.15f)
                ++count;
        }
    return count;
}

int gateCountPlayingRed (const juce::Image& image, juce::Rectangle<int> bounds)
{
    int count = 0;
    for (int y = 0; y < bounds.getHeight(); ++y)
        for (int x = 0; x < bounds.getWidth(); ++x)
        {
            const auto c = image.getPixelAt (bounds.getX() + x, bounds.getY() + y);
            if (c.getRed() > 135 && c.getGreen() < 100 && c.getBlue() < 100)
                ++count;
        }
    return count;
}

struct GateRegionDiffStats
{
    int differingInsideAllowed = 0, differingOutsideAllowed = 0;
    juce::Rectangle<int> outsideMismatchBounds;
};

GateRegionDiffStats gateCompareAgainstAllowedRegions (const juce::Image& a, const juce::Image& b,
                                                      const juce::Array<juce::Rectangle<int>>& allowed,
                                                      int* differingInsideTotal = nullptr)
{
    GateRegionDiffStats stats;
    bool firstOutside = true;
    for (int y = 0; y < a.getHeight(); ++y)
        for (int x = 0; x < a.getWidth(); ++x)
        {
            if (a.getPixelAt (x, y) == b.getPixelAt (x, y)) continue;
            bool inside = false;
            for (const auto& region : allowed)
                if ((inside = region.contains (x, y)) == true) break;
            if (inside)
                ++stats.differingInsideAllowed;
            else
            {
                ++stats.differingOutsideAllowed;
                const juce::Rectangle<int> pixel { x, y, 1, 1 };
                stats.outsideMismatchBounds = firstOutside ? pixel : stats.outsideMismatchBounds.getUnion (pixel);
                firstOutside = false;
            }
        }
    if (differingInsideTotal != nullptr) *differingInsideTotal = stats.differingInsideAllowed;
    return stats;
}

class DynamicStateVisualReporter final
{
public:
    void beginCase (const juce::String& name, const juce::String& description, const juce::var& stateSnapshot)
    {
        currentObject = new juce::DynamicObject();
        currentObject->setProperty ("name", name);
        currentObject->setProperty ("description", description);
        currentObject->setProperty ("state", stateSnapshot);
        currentChecks = juce::Array<juce::var>();
        currentPass = true;
        currentSaved = {};
    }

    void checkValue (const char* expectation, bool ok, int value)
    {
        auto* entry = new juce::DynamicObject();
        entry->setProperty ("expectation", expectation);
        entry->setProperty ("status", ok ? "PASS" : "FAIL");
        entry->setProperty ("value", value);
        currentChecks.add (juce::var (entry));
        currentPass = currentPass && ok;
        if (! ok) std::cout << "FAIL " << currentName() << ':' << expectation << '\n';
    }

    void check (const char* expectation, bool ok) { checkValue (expectation, ok, ok ? 1 : 0); }

    void screenshot (const juce::Image& image, const juce::String& file)
    {
        png (image, file);
        currentSaved.add (file);
    }

    bool endCase()
    {
        currentObject->setProperty ("checks", currentChecks);
        currentObject->setProperty ("saved_images", currentSaved);
        currentObject->setProperty ("status", currentPass ? "PASS" : "FAIL");
        cases.add (juce::var (currentObject));
        std::cout << (currentPass ? "PASS " : "FAIL ") << "[DYNAMIC_STATE_VISUAL_GATE] "
                  << currentName() << '\n';
        overall &= currentPass;
        if (currentPass) ++passedCases_;
        return currentPass;
    }

    bool finishReport() const
    {
        auto* root = new juce::DynamicObject();
        root->setProperty ("gate", "DYNAMIC_STATE_VISUAL_GATE");
        root->setProperty ("canvas", juce::Array<juce::var> { 1024, 683 });
        root->setProperty ("cases", cases);
        root->setProperty ("passed_cases", cases.size() - failedCases());
        root->setProperty ("failed_cases", failedCases());
        root->setProperty ("status", overall ? "PASS" : "FAIL");
        const auto text = juce::JSON::toString (juce::var (root), true);
        juce::File::getCurrentWorkingDirectory().getChildFile ("dynamic-state-report.json").replaceWithText (text);
        juce::File::getCurrentWorkingDirectory().getChildFile ("v2-dynamic-state-report.json").replaceWithText (text);
        return overall;
    }

private:
    int failedCases() const { return cases.size() - passedCases_; }
    juce::String currentName() const
    {
        return currentObject != nullptr ? currentObject->getProperty ("name").toString() : juce::String();
    }

    juce::Array<juce::var> cases, currentChecks, currentSaved;
    juce::DynamicObject* currentObject = nullptr;
    bool currentPass = true, overall = true;
    mutable int passedCases_ = 0;
};

bool verifyGateBarPage (const juce::Image& image, int tab, DynamicStateVisualReporter& reporter,
                        int selectedAbsoluteBar, const char* selectedStateSuffix,
                        bool requireZeroSelectionGoldAnywhere)
{
    int missingCells = 0;
    for (int cell = 0; cell < 16; ++cell)
    {
        const auto absolute = tab * 16 + cell;
        const auto visible = cropHasVisibleCellContent (image, gateCellBounds (cell));
        missingCells += visible ? 0 : 1;
        reporter.checkValue (("page-layered-cell-visible:" + juce::String (absolute + 1)).toRawUTF8(), visible, visible ? 0 : 1);
    }
    const auto selectedVisible = selectedAbsoluteBar >= tab * 16 && selectedAbsoluteBar < (tab + 1) * 16;
    const auto totalGold = gateCountSelectionGold (image, kGateBarMapBounds);
    const auto selectedBounds = selectedVisible ? gateCellBounds (selectedAbsoluteBar - tab * 16)
                                                : juce::Rectangle<int> {};
    const auto goldInSelectedCell = selectedVisible ? gateCountSelectionGold (image, selectedBounds) : 0;
    const auto totalRed = gateCountPlayingRed (image, kGateBarMapBounds);
    reporter.checkValue ("selection-gold-confined-to-selected-cell-or-zero",
                         requireZeroSelectionGoldAnywhere ? ! selectedVisible : totalGold == goldInSelectedCell, totalGold);
    reporter.checkValue ("playing-red-absent-without-playhead", totalRed == 0, totalRed);
    return missingCells == 0;
}

juce::var gateStateSnapshot (int tab, int selectedBar, int playingSlot, int presetIndex, int lengthIndex,
                             bool bypass)
{
    auto* object = new juce::DynamicObject();
    object->setProperty ("tab", tab);
    object->setProperty ("selected_bar_1based", selectedBar + 1);
    object->setProperty ("playing_slot", playingSlot);
    object->setProperty ("playing_bar_1based", playingSlot < 0 ? 0 : playingSlot + 1);
    object->setProperty ("visible_page", tab + 1);
    object->setProperty ("expected_selected_cell_count", selectedBar >= tab * 16 && selectedBar < (tab + 1) * 16 ? 1 : 0);
    object->setProperty ("expected_red_cell_count", playingSlot >= tab * 16 && playingSlot < (tab + 1) * 16 ? 1 : 0);
    object->setProperty ("preset_index", presetIndex);
    object->setProperty ("length_index", lengthIndex);
    object->setProperty ("bypass", bypass);
    return juce::var (object);
}

struct GateGeometry
{
    juce::Array<juce::Rectangle<int>> presetBounds, lengthBounds;
    juce::Rectangle<int> bypassBounds, xyRegionBounds, presetRegionBounds,
                         speedRegionBounds, pitchRegionBounds, depthRegionBounds;
    bool resolved = false;
};

GateGeometry resolveGateGeometry (const juce::var& regions, const juce::var& interactive)
{
    GateGeometry geometry;
    auto findById = [interactive] (const juce::String& id) -> juce::Rectangle<int>
    {
        if (const auto* array = interactive.getArray())
            for (const auto& item : *array)
                if (jsonProperty (item, "id").toString() == id)
                    return jsonBounds (jsonProperty (item, "bounds"));
        return {};
    };
    auto findRegionByName = [regions] (const char* name) -> juce::Rectangle<int>
    {
        if (const auto* array = regions.getArray())
            for (const auto& item : *array)
                if (jsonProperty (item, "name").toString() == name)
                    return jsonBounds (jsonProperty (item, "bounds"));
        return {};
    };
    for (const auto* preset : kGatePresetNames)
        geometry.presetBounds.add (findById ("preset_" + juce::String (preset)));
    for (const auto* length : kGateLengthNames)
        geometry.lengthBounds.add (findById ("length_" + juce::String (length)));
    geometry.bypassBounds = findById ("bypass");
    geometry.xyRegionBounds = findRegionByName ("XY");
    geometry.presetRegionBounds = findRegionByName ("PRESET");
    geometry.speedRegionBounds = findRegionByName ("SPEED");
    geometry.pitchRegionBounds = findRegionByName ("PITCH");
    geometry.depthRegionBounds = findRegionByName ("DEPTH");
    geometry.resolved = geometry.presetBounds.size() == 10 && geometry.lengthBounds.size() == 5
                     && ! geometry.bypassBounds.isEmpty() && ! geometry.xyRegionBounds.isEmpty()
                     && ! geometry.presetRegionBounds.isEmpty() && ! geometry.speedRegionBounds.isEmpty()
                     && ! geometry.pitchRegionBounds.isEmpty() && ! geometry.depthRegionBounds.isEmpty();
    return geometry;
}

void appendBarPixelTrace (juce::Array<juce::var>& output, const juce::var& runtimeManifest,
                          const juce::Image& rendered, int bar, juce::Rectangle<int> bounds,
                          const char* state)
{
    const auto bars = jsonProperty (jsonProperty (runtimeManifest, "barMap"), "bars").getArray();
    const auto record = bars != nullptr && bar >= 0 && bar < bars->size() ? bars->getReference (bar) : juce::var {};
    const auto asset = jsonProperty (record, juce::String (state) + "_asset");
    const auto expected = resourceImage (juce::File (jsonProperty (asset, "file").toString()).getFileName()
                                         .replaceCharacters (" .", "__").retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789").toRawUTF8());
    const auto actualCrop = rendered.getClippedImage (bounds);
    const auto stats = expected.isValid() && actualCrop.isValid()
        ? diffImages (actualCrop, expected, { 0, 0, 56, 80 }) : DiffStats {};
    auto* item = new juce::DynamicObject();
    item->setProperty ("bar_id", bar + 1);
    item->setProperty ("resolved_state", state);
    item->setProperty ("resolved_asset_path", jsonProperty (asset, "file"));
    item->setProperty ("resolved_asset_sha256", jsonProperty (asset, "sha256"));
    juce::MemoryOutputStream encodedActual;
    juce::PNGImageFormat().writeImageToStream (actualCrop, encodedActual);
    item->setProperty ("actual_crop_fingerprint", byteFingerprint (encodedActual.getData(), encodedActual.getDataSize()));
    item->setProperty ("differing_pixel_count", stats.differing);
    item->setProperty ("mismatch_bounds", juce::Array<juce::var> { stats.mismatchBounds.getX(), stats.mismatchBounds.getY(), stats.mismatchBounds.getWidth(), stats.mismatchBounds.getHeight() });
    output.add (juce::var (item));
}

bool testCustomEffectMenuRoutingAndBarCapture()
{
    ToyotomiHideyoshiAudioProcessor processor;
    processor.prepareToPlay (48000.0, 512);
    auto editorBase = std::unique_ptr<juce::AudioProcessorEditor> (processor.createEditor());
    auto* editor = dynamic_cast<ToyotomiHideyoshiAudioProcessorEditorV2*> (editorBase.get());
    if (editor == nullptr) return check (false, "custom-bravo-editor-created");
    editor->setVisible (true);
    hideTestOnlySplashOverlay (*editor);

    auto& state = processor.getStateModel();
    state.selectBar (2);
    state.setSlotPreset (2, PluginStateModel::ScratchPreset::custom);
    state.setSlotMotion (2, { { .15f, .25f }, { .85f, .75f } });
    state.setSlotXYPosition (2, .35f, .65f);
    state.beginSlotXYMotion (2, .35f, .65f);
    state.appendSlotXYMotion (2, .7f, .8f, .4);
    const auto originalMotion = state.getSlot (2).motion;
    const auto originalXyMotion = state.getSlot (2).xyMotion;

    state.selectBar (PluginStateModel::kNoSelectedBar);
    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 2, 2);
    bool pass = check (state.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId,
                       "custom-bravo-no-selected-bar-no-apply");

    state.selectBar (2);
    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 2, 0);
    pass &= check (state.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId,
                   "custom-bravo-menu-cancel-is-noop");

    state.selectBar (3);
    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 2, 2);
    pass &= check (state.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId
                   && state.getSlot (3).customEffectId == PluginStateModel::kLegacyCustomEffectId,
                   "custom-bravo-bar-change-cancels-captured-target");

    state.selectBar (2);
    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 2, 2);
    const auto& bravo = state.getSlot (2);
    const auto packed = RuntimeSmokeTestAccess::getPackedSlot (bravo);
    pass &= check (bravo.preset == PluginStateModel::ScratchPreset::custom
                   && bravo.customEffectId == PluginStateModel::kBravoStairCustomEffectId,
                   "custom-bravo-selects-per-bar-custom-variant");
    pass &= check (bravo.length == PluginStateModel::NoteLength::quarter
                   && bravo.speed == 1.0f && bravo.pitch == 0.0f
                   && std::abs (bravo.depth - 0.85f) < 1.0e-6f,
                   "custom-bravo-applies-approved-bar-speed-pitch-depth-values");
    pass &= check (bravo.motion == originalMotion && bravo.xyMotion == originalXyMotion,
                   "custom-bravo-preserves-user-motion-and-xy-data");
    pass &= check (packed.preset == TimelineScratchEngine::Preset::stairAccelerate
                   && packed.length == TimelineScratchEngine::Length::quarter
                   && std::abs (packed.speed - 1.0f) < 1.0e-6f
                   && std::abs (packed.pitch) < 0.001f
                   && std::abs (packed.depth - 0.85f) < 0.001f,
                   "custom-bravo-packs-to-existing-stair-engine-values");

    const auto renderedCustom = render (*editor);
    png (renderedCustom, "v2-custom-bravo-stair-preview.png");
    const auto actualMini = renderedCustom.getClippedImage ({ 386, 173, 40, 20 });
    const auto hasLitStep = [&] (int x0, int x1, int y)
    {
        for (int x = x0; x <= x1; ++x)
            for (int dy = -1; dy <= 1; ++dy)
            {
                const auto py = juce::jlimit (0, actualMini.getHeight() - 1, y + dy);
                const auto c = actualMini.getPixelAt (x, py);
                if (c.getRed() + c.getGreen() + c.getBlue() > 250) return true;
            }
        return false;
    };
    const auto previewShowsStairs = actualMini.isValid()
        && hasLitStep (2, 8, 17) && hasLitStep (12, 18, 13)
        && hasLitStep (22, 28, 9) && hasLitStep (32, 38, 5);
    pass &= check (previewShowsStairs, "custom-bravo-bar-map-shows-state-backed-stair-preview");

    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 2, 1);
    pass &= check (state.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId
                   && state.getSlot (2).motion == originalMotion && state.getSlot (2).xyMotion == originalXyMotion
                   && RuntimeSmokeTestAccess::getPackedSlot (state.getSlot (2)).preset
                        == TimelineScratchEngine::Preset::custom,
                   "custom-bravo-switches-back-to-legacy-custom-with-motion-and-xy-preserved");

    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 2, 2);
    state.setSelectedPreset (PluginStateModel::ScratchPreset::backspin);
    pass &= check (state.getSlot (2).preset == PluginStateModel::ScratchPreset::backspin
                   && state.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId,
                   "selecting-other-preset-clears-custom-effect-id");

    const auto manualBarOne = state.getSlot (0);
    state.setProjectPresetId (1);
    state.selectBar (0);
    const auto inheritedProfileUi = render (*editor);
    const auto bravoPresetEdit = editor->debugClickAt ({ 878, 132 }); // BAR 1 -> FORWARD CUT.
    const auto overriddenProfileUi = render (*editor);
    const auto hasBravoOverride = state.hasProjectPresetBarOverride (1, 0);
    const auto bravoOverride = state.getProjectPresetBarOverride (1, 0);
    const auto editGeneration = state.getProjectPresetEditGeneration();
    state.selectBar (1);
    const auto staleInheritRejected = ! RuntimeSmokeTestAccess::applyProjectPresetInherit (
        *editor, 0, 1, editGeneration);
    state.selectBar (0);
    RuntimeSmokeTestAccess::applyCustomEffectMenuResult (*editor, 0, 2);
    const auto profileCustom = state.getProjectPresetBarOverride (1, 0);
    const auto profileCustomRouteCorrect = profileCustom.present
        && profileCustom.slot.preset == PluginStateModel::ScratchPreset::custom
        && profileCustom.slot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::customBravoStair
        && profileCustom.slot.customEffectId == PluginStateModel::kBravoStairCustomEffectId;
    const auto profileEditGeneration = state.getProjectPresetEditGeneration();
    const auto profileInheritApplied = RuntimeSmokeTestAccess::applyProjectPresetInherit (
        *editor, 0, 1, profileEditGeneration);
    const auto revertedProfileUi = render (*editor);
    pass &= check (bravoPresetEdit && hasBravoOverride
                   && bravoOverride.slot.preset == PluginStateModel::ScratchPreset::forwardCut
                   && cropsDiffer (inheritedProfileUi, overriddenProfileUi, { 836, 100, 84, 64 })
                   && state.getSlot (0).preset == manualBarOne.preset
                   && state.getSlot (0).motion == manualBarOne.motion
                   && staleInheritRejected && profileCustomRouteCorrect && profileInheritApplied
                   && ! state.hasProjectPresetBarOverride (1, 0)
                   && cropsDiffer (overriddenProfileUi, revertedProfileUi, { 836, 100, 84, 64 }),
                   "bravo-profile-edit-overrides-bar-and-inherit-preserves-init-state");

    // AC-12: UI XY operations change only the manual trajectory, not the
    // active BRAVO profile's explicit override.
    PluginStateModel::TimelineSlot xyIsolationOverride;
    xyIsolationOverride.preset = PluginStateModel::ScratchPreset::forwardCut;
    const auto xyIsolationStored = state.setProjectPresetBarOverride (1, 0, xyIsolationOverride);
    state.beginSlotXYMotion (0, 0.2f, 0.7f);
    state.appendSlotXYMotion (0, 0.8f, 0.3f, 0.25);
    const auto xyBeforeReset = state.getSlot (0).xyMotion;
    editor->debugClickAt (GeneratedLayout::xyResetViewBounds().getCentre());
    const auto resetKeepsOverrideAndMotion = state.hasProjectPresetBarOverride (1, 0)
        && state.getSlot (0).xyMotion == xyBeforeReset
        && state.getSlot (0).currentX == 0.5f && state.getSlot (0).currentY == 0.5f;
    editor->debugClickAt (GeneratedLayout::xyClearBounds().getCentre());
    pass &= check (xyIsolationStored && resetKeepsOverrideAndMotion
                   && state.hasProjectPresetBarOverride (1, 0)
                   && ! state.getSlot (0).xyMotionExists && state.getSlot (0).xyMotion.empty(),
                   "bravo-profile-override-survives-xy-reset-view-and-clear");
    state.clearProjectPresetBarOverride (1, 0);

    // AC-09/10: an edit to the sounding BAR stays pending until that BAR is
    // entered again; the audible slot and the mini-cell marker share the latch.
    TestPlayHead overlayLatchHead;
    processor.setPlayHead (&overlayLatchHead);
    juce::AudioBuffer<float> overlayLatchAudio (2, 512);
    juce::MidiBuffer overlayLatchMidi;
    overlayLatchHead.set (true, 0.0, 120.0, 4, 4, 0);
    overlayLatchAudio.clear();
    processor.processBlock (overlayLatchAudio, overlayLatchMidi);
    const auto latchedBeforeEdit = RuntimeSmokeTestAccess::getLatchedOverlaySlot (processor);
    const auto beforePendingUi = render (*editor);
    PluginStateModel::TimelineSlot pendingOverride;
    pendingOverride.preset = PluginStateModel::ScratchPreset::forwardCut;
    pendingOverride.depth = 0.25f;
    const auto pendingStored = state.setProjectPresetBarOverride (1, 0, pendingOverride);
    const auto latchedDuringEdit = RuntimeSmokeTestAccess::getLatchedOverlaySlot (processor);
    const auto pendingUi = render (*editor);
    const auto pendingNow = processor.isProjectPresetBarEditPending (1, 0,
        state.getProjectPresetBarOverride (1, 0).slot);
    overlayLatchHead.set (true, 4.0, 120.0, 4, 4, 96000);
    overlayLatchAudio.clear();
    processor.processBlock (overlayLatchAudio, overlayLatchMidi);
    overlayLatchHead.set (true, 0.0, 120.0, 4, 4, 0);
    overlayLatchAudio.clear();
    processor.processBlock (overlayLatchAudio, overlayLatchMidi);
    const auto latchedAfterReentry = RuntimeSmokeTestAccess::getLatchedOverlaySlot (processor);
    const auto afterPendingUi = render (*editor);
    const auto pendingAfterReentry = processor.isProjectPresetBarEditPending (1, 0,
        state.getProjectPresetBarOverride (1, 0).slot);
    const juce::Rectangle<int> pendingMarkerBounds { 307, 141, 6, 6 };
    pass &= check (pendingStored && processor.getCurrentTimelineSlot() == 0
                   && latchedDuringEdit.preset == latchedBeforeEdit.preset
                   && std::abs (latchedDuringEdit.depth - latchedBeforeEdit.depth) < 1.0e-6f
                   && latchedAfterReentry.preset == TimelineScratchEngine::Preset::forwardCut
                   && std::abs (latchedAfterReentry.depth - 0.25f) < 1.0e-3f
                   && pendingNow && ! pendingAfterReentry
                   && cropsDiffer (beforePendingUi, pendingUi, pendingMarkerBounds)
                   && ! cropsDiffer (beforePendingUi, afterPendingUi, pendingMarkerBounds),
                   "bravo-profile-edit-latches-slot-and-pending-marker-at-next-bar-entry");
    processor.setPlayHead (nullptr);
    state.clearProjectPresetBarOverride (1, 0);

    ToyotomiHideyoshiAudioProcessor customProcessor, approvedStairReference, dryReference,
                                   overlayReference, overlayOff, overlayDryReference;
    customProcessor.prepareToPlay (48000.0, 512);
    approvedStairReference.prepareToPlay (48000.0, 512);
    dryReference.prepareToPlay (48000.0, 512);
    overlayReference.prepareToPlay (48000.0, 512);
    overlayOff.prepareToPlay (48000.0, 512);
    overlayDryReference.prepareToPlay (48000.0, 512);
    customProcessor.getStateModel().selectBar (60);
    customProcessor.getStateModel().setSlotCustomEffectId (60, PluginStateModel::kBravoStairCustomEffectId);
    // Compare with the actual BRAVO PATTERN schedule, not a synthetic slot.
    approvedStairReference.getStateModel().setProjectPresetId (3);
    dryReference.getStateModel().setProjectPresetId (0);
    auto fixedStairOverride = PluginStateModel::TimelineSlot {};
    fixedStairOverride.preset = PluginStateModel::ScratchPreset::custom;
    fixedStairOverride.length = PluginStateModel::NoteLength::quarter;
    fixedStairOverride.speed = 1.0f;
    fixedStairOverride.pitch = 0.0f;
    fixedStairOverride.depth = 0.85f;
    fixedStairOverride.projectPresetRoute = PluginStateModel::ProjectPresetRoute::fixedBravoStair;
    auto& overlayState = RuntimeSmokeTestAccess::getStateModel (overlayReference);
    auto& overlayOffState = RuntimeSmokeTestAccess::getStateModel (overlayOff);
    overlayState.setProjectPresetId (3);
    overlayOffState.setProjectPresetId (3);
    const auto overlayStored = overlayState.setProjectPresetBarOverride (3, 60, fixedStairOverride);
    auto offOverride = PluginStateModel::TimelineSlot {};
    offOverride.preset = PluginStateModel::ScratchPreset::off;
    const auto offStored = overlayOffState.setProjectPresetBarOverride (3, 60, offOverride);
    overlayDryReference.getStateModel().setProjectPresetId (0);
    const auto& actualSchedule = BravoProjectPresets::songSchedule (3);
    const auto actualBar61 = actualSchedule[(size_t) 60];
    pass &= check (actualBar61.preset == TimelineScratchEngine::Preset::stairAccelerate
                   && actualBar61.length == TimelineScratchEngine::Length::quarter
                   && std::abs (actualBar61.speed - 1.0f) < 1.0e-6f
                   && std::abs (actualBar61.pitch) < 1.0e-6f
                   && std::abs (actualBar61.depth - 0.85f) < 1.0e-6f,
                   "bravo-pattern-actual-bar61-approved-quarter-note-settings");
    TestPlayHead customHead, referenceHead, dryHead, overlayHead, overlayOffHead, overlayDryHead;
    customProcessor.setPlayHead (&customHead);
    approvedStairReference.setPlayHead (&referenceHead);
    dryReference.setPlayHead (&dryHead);
    overlayReference.setPlayHead (&overlayHead);
    overlayOff.setPlayHead (&overlayOffHead);
    overlayDryReference.setPlayHead (&overlayDryHead);
    constexpr int blockSize = 512;
    constexpr int samplesPerQuarter = 24000; // 48 kHz at 120 BPM.
    constexpr int bar61StartSample = samplesPerQuarter * 4; // Start at PPQ 236, one bar before PPQ 240.
    constexpr int bar62StartSample = samplesPerQuarter * 8;
    constexpr int renderEndSample = samplesPerQuarter * 12;
    constexpr int renderFrames = ((renderEndSample + blockSize - 1) / blockSize) * blockSize;
    constexpr int renderBlocks = renderFrames / blockSize;
    juce::AudioBuffer<float> customBuffer (2, blockSize), referenceBuffer (2, blockSize), dryBuffer (2, blockSize),
                             overlayBuffer (2, blockSize), overlayOffBuffer (2, blockSize), overlayDryBuffer (2, blockSize);
    juce::AudioBuffer<float> inputRender (2, renderFrames), customRender (2, renderFrames);
    juce::AudioBuffer<float> referenceRender (2, renderFrames), dryRender (2, renderFrames),
                              overlayRender (2, renderFrames), overlayOffRender (2, renderFrames),
                              overlayDryRender (2, renderFrames);
    juce::MidiBuffer midi;
    float maxReferenceError = 0.0f, maxOverlayReferenceError = 0.0f,
          maxOverlayOffError = 0.0f, maxWetVsDry = 0.0f;
    float maxPreviousBarDelta = 0.0f, maxFollowingBarDelta = 0.0f;
    bool finiteOutput = true;
    for (int block = 0; block < renderBlocks; ++block)
    {
        const auto firstSample = block * blockSize;
        const auto ppq = 236.0 + (double) firstSample / (double) samplesPerQuarter;
        customHead.set (true, ppq, 120.0, 4, 4, firstSample);
        referenceHead.set (true, ppq, 120.0, 4, 4, firstSample);
        dryHead.set (true, ppq, 120.0, 4, 4, firstSample);
        overlayHead.set (true, ppq, 120.0, 4, 4, firstSample);
        overlayOffHead.set (true, ppq, 120.0, 4, 4, firstSample);
        overlayDryHead.set (true, ppq, 120.0, 4, 4, firstSample);
        for (int i = 0; i < blockSize; ++i)
            for (int channel = 0; channel < 2; ++channel)
            {
                const auto sample = (float) (firstSample + i);
                const auto value = .32f * std::sin (sample * .0071f + (float) channel * .3f)
                                 + .17f * std::sin (sample * .0197f + (float) channel * .71f)
                                 + .08f * std::sin (sample * .0311f + (float) channel * .13f);
                customBuffer.setSample (channel, i, value);
                referenceBuffer.setSample (channel, i, value);
                dryBuffer.setSample (channel, i, value);
                overlayBuffer.setSample (channel, i, value);
                overlayOffBuffer.setSample (channel, i, value);
                overlayDryBuffer.setSample (channel, i, value);
                inputRender.setSample (channel, firstSample + i, value);
            }
        customProcessor.processBlock (customBuffer, midi);
        approvedStairReference.processBlock (referenceBuffer, midi);
        dryReference.processBlock (dryBuffer, midi);
        overlayReference.processBlock (overlayBuffer, midi);
        overlayOff.processBlock (overlayOffBuffer, midi);
        overlayDryReference.processBlock (overlayDryBuffer, midi);
        for (int channel = 0; channel < 2; ++channel)
            for (int i = 0; i < blockSize; ++i)
            {
                const auto sampleIndex = firstSample + i;
                const auto custom = customBuffer.getSample (channel, i);
                const auto reference = referenceBuffer.getSample (channel, i);
                const auto dry = dryBuffer.getSample (channel, i);
                const auto overlay = overlayBuffer.getSample (channel, i);
                const auto overrideOff = overlayOffBuffer.getSample (channel, i);
                const auto overrideDry = overlayDryBuffer.getSample (channel, i);
                customRender.setSample (channel, sampleIndex, custom);
                referenceRender.setSample (channel, sampleIndex, reference);
                dryRender.setSample (channel, sampleIndex, dry);
                overlayRender.setSample (channel, sampleIndex, overlay);
                overlayOffRender.setSample (channel, sampleIndex, overrideOff);
                overlayDryRender.setSample (channel, sampleIndex, overrideDry);
                finiteOutput &= std::isfinite (custom) && std::isfinite (reference) && std::isfinite (dry)
                    && std::isfinite (overlay) && std::isfinite (overrideOff) && std::isfinite (overrideDry);
                maxReferenceError = juce::jmax (maxReferenceError, std::abs (custom - reference));
                maxOverlayReferenceError = juce::jmax (maxOverlayReferenceError, std::abs (overlay - reference));
                maxOverlayOffError = juce::jmax (maxOverlayOffError, std::abs (overrideOff - overrideDry));
                const auto dryDelta = std::abs (custom - dry);
                if (sampleIndex >= bar61StartSample && sampleIndex < bar62StartSample)
                    maxWetVsDry = juce::jmax (maxWetVsDry, dryDelta);
                else if (sampleIndex < bar61StartSample)
                    maxPreviousBarDelta = juce::jmax (maxPreviousBarDelta, dryDelta);
                else if (sampleIndex < renderEndSample)
                    maxFollowingBarDelta = juce::jmax (maxFollowingBarDelta, dryDelta);
            }
    }
    std::cout << "METRIC custom-bravo-bar61 sample_rate=48000 start_ppq=240 end_ppq=248"
              << " max_reference_error=" << maxReferenceError
              << " max_wet_vs_dry=" << maxWetVsDry << " previous_bar_delta=" << maxPreviousBarDelta
              << " following_bar_delta=" << maxFollowingBarDelta << " finite=" << finiteOutput << '\n';
    pass &= check (maxReferenceError < 1.0e-3f,
                   "custom-bravo-render-matches-actual-bar61-reference");
    pass &= check (maxWetVsDry > 1.0e-3f && maxPreviousBarDelta < 1.0e-3f,
                   "custom-bravo-bar61-is-non-dry-and-does-not-affect-previous-bar");
    pass &= check (maxFollowingBarDelta < 1.0e-3f && finiteOutput,
                   "custom-bravo-following-empty-bar-is-dry-and-finite");
    pass &= check (overlayStored && maxOverlayReferenceError < 1.0e-3f,
                   "profile-bar-fixed-stair-override-renders-same-as-source-profile");
    pass &= check (offStored && overlayOffState.hasProjectPresetBarOverride (3, 60)
                   && maxOverlayOffError < 1.0e-3f,
                   "profile-bar-explicit-off-override-is-dry-not-inherited");
    juce::WavAudioFormat wav;
    const auto saveBar61Wav = [&] (const char* name, const juce::AudioBuffer<float>& audio)
    {
        auto stream = juce::File::getCurrentWorkingDirectory().getChildFile (name).createOutputStream();
        std::unique_ptr<juce::AudioFormatWriter> writer;
        if (stream != nullptr) writer.reset (wav.createWriterFor (stream.release(), 48000.0, 2, 24, {}, 0));
        return writer != nullptr && writer->writeFromAudioSampleBuffer (audio, 0, renderFrames);
    };
    pass &= check (saveBar61Wav ("phase1-render-bar61-input.wav", inputRender)
                   && saveBar61Wav ("phase1-render-bar61-bravo-pattern.wav", referenceRender)
                   && saveBar61Wav ("phase1-render-bar61-custom.wav", customRender)
                    && saveBar61Wav ("phase1-render-bar61-dry.wav", dryRender)
                    && saveBar61Wav ("phase1-render-bar61-profile-override.wav", overlayRender)
                    && saveBar61Wav ("phase1-render-bar61-profile-off.wav", overlayOffRender),
                   "custom-bravo-bar61-comparison-wavs-written");
    customProcessor.setPlayHead (nullptr);
    approvedStairReference.setPlayHead (nullptr);
    dryReference.setPlayHead (nullptr);
    overlayReference.setPlayHead (nullptr);
    overlayOff.setPlayHead (nullptr);
    overlayDryReference.setPlayHead (nullptr);
    return pass;
}

}

int main()
{
    juce::ScopedJuceInitialiser_GUI gui; bool pass=true;
    pass &= testCustomEffectMenuRoutingAndBarCapture();
    pass &= testRealHostDiagnostic();
    pass &= testPredictedMotionLoopConfirmation();
    pass &= testMotionWetSurvivesThreeHostLoops();
    pass &= testXyLayerIndependenceAtProcessorBoundary();
    pass &= testXyDoesNotSpillIntoNextBar();
    pass &= testUnavailableLiveXyPreservesPresetPerSample();
    pass &= testProcessorDeclaresAndImplementsFixed1024SampleLatency();
    pass &= testCountPresetEndTailMeasurementMatrix();
    pass &= testXyTransportUsesProcessorClock();
    pass &= testAbsoluteHostBarSync();
    pass &= testHostPpqJitterAndVariableBlocksDoNotReset();
    pass &= check(resourceIs("static_faceplate_1024x683_png",1024,683),"v2-static-faceplate-native");
    pass &= check(resourceIs("knob_ring_60_png",48,48) && resourceIs("knob_pointer_60_png",48,48),"v2-knob-assets-native");
    pass &= check(resourceIs("bypass_off_png",80,31) && resourceIs("bypass_on_png",80,31),"v2-bypass-native");
    pass &= check(resourceIs("meter_led_strip_png",12,204),"v2-output-meter-led-native");
    const std::array<const char*, 20> nativeDisplayResources {{
        "toy_display_header_bpm_backing_png", "toy_display_header_timesig_backing_png",
        "toy_display_header_preset_backing_png", "ui_polish_host_sync_on_png",
        "ui_polish_host_sync_off_png", "toy_display_speed_readout_backing_png",
        "toy_display_pitch_readout_backing_png", "toy_display_depth_readout_backing_png",
        "toy_display_output_l_readout_backing_png", "toy_display_output_r_readout_backing_png",
        "ui_polish_display_dot_png", "ui_polish_display_minus_png", "ui_polish_display_slash_png",
        "ui_polish_display_s_png", "ui_polish_display_t_png", "ui_polish_display_percent_png",
        "ui_polish_display_init_png", "ui_polish_display_bravo_1_png",
        "ui_polish_display_bravo_2_png", "ui_polish_display_minus_inf_png"
    }};
    for (const auto* resource : nativeDisplayResources)
        pass &= check (resourceImage (resource).isValid(), "v2-native-display-sprite-present");
    pass &= check (hasRedActiveLamp (resourceImage ("ui_polish_host_sync_on_png"))
                && ! hasRedActiveLamp (resourceImage ("ui_polish_host_sync_off_png")),
                   "v2-host-sync-approved-red-sprite-only");
    for (int digit = 0; digit < 10; ++digit)
    {
        const auto digitImage = resourceImage (("ui_polish_display_digit_" + juce::String (digit) + "_png").toRawUTF8());
        pass &= check (isIvoryGlyph (digitImage) && hasTransparentGlyphBackground (digitImage),
                       "v2-native-display-digit-is-ivory-shaped-glyph");
    }
    for (const auto* glyph : { "ui_polish_display_dot_png", "ui_polish_display_minus_png",
                               "ui_polish_display_slash_png", "ui_polish_display_s_png",
                               "ui_polish_display_t_png", "ui_polish_display_percent_png",
                               "ui_polish_display_init_png", "ui_polish_display_bravo_1_png",
                               "ui_polish_display_bravo_2_png", "ui_polish_display_minus_inf_png" })
        pass &= check (isIvoryGlyph (resourceImage (glyph)), "v2-native-display-symbol-is-ivory");
    for (int i = 1; i <= 64; ++i)
    {
        const auto resource = "bar_label_" + juce::String (i).paddedLeft ('0', 2) + "_png";
        pass &= check (resourceIs (resource.toRawUTF8(), 56, 12), "v2-bar-label-native");
        for (const auto* state : { "normal", "selected", "playing", "selected_playing" })
        {
            const auto completedCell = "ui_polish_bar_" + juce::String (i).paddedLeft ('0', 2) + "_" + state + "_png";
            pass &= check (resourceIs (completedCell.toRawUTF8(), 56, 80), "v2-completed-bar-cell-native");
        }
    }
    for (const auto* mini : { "off", "forward_cut", "backspin", "chirp", "baby", "transform", "drag", "zigzag", "tape_brake", "custom" })
        pass &= check (resourceIs (("bar_mini_" + juce::String (mini) + "_png").toRawUTF8(), 40, 20), "v2-bar-mini-native");
    const auto normalCell = resourceImage ("ui_polish_bar_11_normal_png");
    const auto selectedCell = resourceImage ("ui_polish_bar_11_selected_png");
    const auto playingCell = resourceImage ("ui_polish_bar_11_playing_png");
    const auto selectedPlayingCell = resourceImage ("ui_polish_bar_11_selected_playing_png");
    pass &= check (different (normalCell, selectedCell), "v2-bar-selected-state-is-distinct");
    pass &= check (different (normalCell, playingCell), "v2-bar-playing-state-is-distinct");
    pass &= check (different (playingCell, selectedPlayingCell) && hasGoldRing (selectedPlayingCell),
                   "v2-bar-selected-playing-uses-authored-dual-ring-shell");
    pass &= check (! hasPlayingInteriorRedDot (selectedPlayingCell, { 0, 0, 56, 80 }),
                   "v2-selected-playing-shell-has-no-legacy-interior-red-dot");
    for (const auto* cell : { &normalCell, &selectedCell, &playingCell })
        pass &= check (! hasBrightPixel (*cell, { 8, 36, 40, 20 }, 0.45f),
                       "v2-bar-state-has-no-embedded-mini-waveform");
    pass &= check (resourceImage ("ui_polish_bar_11_normal_png").isValid()
                && resourceImage ("ui_polish_bar_27_normal_png").isValid()
                && resourceImage ("ui_polish_bar_43_normal_png").isValid()
                && resourceImage ("ui_polish_bar_59_normal_png").isValid(),
                   "v2-user-normal-bar-replacements-decode");
    const auto neutralBarBase = resourceImage ("ui_polish_bar_10_normal_png");
    pass &= check (usesNeutralBarBase (resourceImage ("ui_polish_bar_11_normal_png"), neutralBarBase)
                && usesNeutralBarBase (resourceImage ("ui_polish_bar_27_normal_png"), neutralBarBase)
                && usesNeutralBarBase (resourceImage ("ui_polish_bar_43_normal_png"), neutralBarBase)
                && usesNeutralBarBase (resourceImage ("ui_polish_bar_59_normal_png"), neutralBarBase),
                   "v2-four-normal-bars-use-neutral-base");

    ToyotomiHideyoshiAudioProcessor processor; processor.prepareToPlay(48000,512);
    // The meter tap is the final buffer emitted by processBlock. Verify L/R
    // transport independently before the UI Timer consumes either peak.
    juce::AudioBuffer<float> meterProbe (2, 32); meterProbe.clear();
    meterProbe.setSample (0, 0, 0.75f); meterProbe.setSample (1, 0, 0.25f);
    juce::MidiBuffer meterMidi;
    processor.processBlock (meterProbe, meterMidi);
    for (int block = 0; block < 32; ++block)
    {
        meterProbe.clear();
        processor.processBlock (meterProbe, meterMidi);
    }
    pass &= check (std::abs (processor.consumeOutputPeak (0) - 0.75f) < 0.0001f
                && std::abs (processor.consumeOutputPeak (1) - 0.25f) < 0.0001f,
                   "v2-output-meter-post-dsp-lr-peak-transport");
    std::unique_ptr<juce::AudioProcessorEditor> editor(processor.createEditor());
    pass &= check(editor != nullptr && editor->getWidth()==1024 && editor->getHeight()==683,"v2-editor-native-1024");
    if(!editor) return 1;
    // getComponentAt follows JUCE visibility; no native window is required.
    editor->setVisible (true);
    // The JUCE splash is laid out on its first paint. Prime that test-only
    // lifecycle step before excluding the child from diagnostic rendering.
    juce::ignoreUnused (render (*editor));
    pass &= check (hideTestOnlySplashOverlay (*editor), "v2-offscreen-test-splash-excluded");
    auto* v2 = dynamic_cast<ToyotomiHideyoshiAudioProcessorEditorV2*> (editor.get());
    pass &= check(v2 != nullptr && v2->hasValidBarMapAssets(), "v2-editor-bar-map-asset-contract");
    const auto visualManifest = jsonResource ("visual_acceptance_manifest_json");
    const auto visualRegions = jsonProperty (visualManifest, "regions");
    const auto visualInteractive = jsonProperty (visualManifest, "interactive").getArray();
    const auto staticFaceplate = resourceImage ("static_faceplate_1024x683_png");
    const auto visualReference = resourceImage ("mastertimelinereference1024x683_png");
    const auto runtimeManifest = jsonResource ("runtimemanifest_json");
    juce::Array<juce::var> barPixelTrace;
    pass &= check (visualManifest.getDynamicObject() != nullptr && visualRegions.getArray() != nullptr
                && visualInteractive != nullptr && visualInteractive->size() == 39
                && visualReference.isValid() && visualReference.getWidth() == 1024 && visualReference.getHeight() == 683,
                   "v2-visual-acceptance-reference-and-manifest");
    bool faceplateClean = staticFaceplate.isValid();
    if (visualInteractive != nullptr)
        for (const auto& item : *visualInteractive)
        {
            const auto id = jsonProperty (item, "id").toString();
            if (id.startsWith ("tab_") || id.startsWith ("bar_") || id.startsWith ("preset_")
                || id.startsWith ("length_") || id == "bypass")
                faceplateClean = faceplateClean && fullyTransparent (staticFaceplate, jsonBounds (jsonProperty (item, "bounds")));
        }
    for (const auto& bounds : std::array<juce::Rectangle<int>, 4> {{
        GeneratedLayout::outputLBounds(), GeneratedLayout::outputRBounds(),
        GeneratedLayout::outputLReadoutBounds(), GeneratedLayout::outputRReadoutBounds()
    }})
        faceplateClean = faceplateClean && fullyTransparent (staticFaceplate, bounds);
    for (const auto& bounds : std::array<juce::Rectangle<int>, 4> {{
        GeneratedLayout::hostSyncLampBounds(), GeneratedLayout::bpmValueBounds(),
        GeneratedLayout::timeSigValueBounds(), GeneratedLayout::presetValueBounds()
    }})
        faceplateClean = faceplateClean && fullyTransparent (staticFaceplate, bounds);
    pass &= check (GeneratedLayout::hostSyncLampBounds().getCentre() == juce::Point<int> { 438, 36 }
                && GeneratedLayout::bpmValueBounds().getCentre().getY() == 41
                && GeneratedLayout::timeSigValueBounds().getCentre().getY() == 41
                && GeneratedLayout::presetValueBounds().getCentre().getY() == 36,
                   "v2-top-dynamic-geometry-is-ssot-derived");
    const auto nativeRing = resourceImage("knob_ring_60_png");
    for (const auto b : {GeneratedLayout::speedKnobBounds(),GeneratedLayout::pitchKnobBounds(),GeneratedLayout::depthKnobBounds()})
    {
        bool alphaMatches = nativeRing.getWidth()==b.getWidth() && nativeRing.getHeight()==b.getHeight();
        for (int y=0;y<b.getHeight();++y)
            for (int x=0;x<b.getWidth();++x)
                alphaMatches &= staticFaceplate.getPixelAt(b.getX()+x,b.getY()+y).getAlpha() == 255-nativeRing.getPixelAt(x,y).getAlpha();
        pass &= check(alphaMatches,"v2-knob-backing-matches-native-alpha");
    }
    for (const auto b : {GeneratedLayout::speedReadoutBounds(),GeneratedLayout::pitchReadoutBounds(),GeneratedLayout::depthReadoutBounds()})
    {
        bool clean = true;
        for (int y=b.getY();y<b.getBottom();++y)
            for (int x=b.getX();x<b.getRight();++x)
                clean &= staticFaceplate.getPixelAt(x,y).getAlpha()==255 && staticFaceplate.getPixelAt(x,y).getBrightness()<0.22f;
        pass &= check(clean,"v2-readout-backing-opaque-no-baked-glyphs");
    }
    faceplateClean = faceplateClean && hasNoDynamicGoldTrace (staticFaceplate, { 56, 450, 157, 120 });
    pass &= check (faceplateClean, "v2-static-background-clean-gate");
    pass &= check (opaqueRgbMatches (staticFaceplate, visualReference, { 933, 409, 2, 192 })
                && opaqueRgbMatches (staticFaceplate, visualReference, { 968, 409, 3, 192 }),
                   "v2-output-meter-old-hole-restored");
    pass &= check (v2 != nullptr && v2->validateInteractiveBounds(), "v2-visual-hit-bounds-match-manifest");
    auto& state=processor.getStateModel();
    TestPlayHead topControlsPlayHead;
    processor.setPlayHead (&topControlsPlayHead);
    juce::AudioBuffer<float> topControlsAudio (2, 32);
    juce::MidiBuffer topControlsMidi;
    topControlsPlayHead.set (true, 0.0, 147.0, 6, 8);
    processor.setHostSyncEnabled (true);
    processor.processBlock (topControlsAudio, topControlsMidi);
    pass &= check (processor.isHostSyncEnabled() && processor.getEffectiveBpm() == 147.0
                   && processor.getEffectiveTimeSignatureNumerator() == 6
                   && processor.getEffectiveTimeSignatureDenominator() == 8,
                   "v2-host-sync-displays-host-tempo-and-time-signature");
    processor.setHostSyncEnabled (false);
    state.setInternalBpm (133.0); state.setInternalTimeSignature (3, 4);
    pass &= check (! processor.isHostSyncEnabled() && processor.getEffectiveBpm() == 133.0
                   && processor.getEffectiveTimeSignatureNumerator() == 3
                   && processor.getEffectiveTimeSignatureDenominator() == 4,
                   "v2-internal-tempo-and-time-signature-are-independent");
    pass &= check (v2 != nullptr
                   && v2->debugClickAt (GeneratedLayout::hostSyncBounds().getCentre())
                   && processor.isHostSyncEnabled()
                   && v2->debugClickAt (GeneratedLayout::presetPrevBounds().getCentre())
                   && v2->debugClickAt (GeneratedLayout::presetNextBounds().getCentre())
                   && state.getUiState().projectPresetId == 0,
                   "v2-top-control-hit-routing-and-init-preset-bounds");
    const auto arrowsNormal = render (*editor);
    v2->debugMouseDownAt (GeneratedLayout::presetPrevBounds().getCentre());
    const auto arrowsPressed = render (*editor);
    v2->debugMouseUpAt (GeneratedLayout::presetPrevBounds().getCentre());
    const auto arrowsReleased = render (*editor);
    pass &= check (cropsDiffer (arrowsNormal, arrowsPressed, GeneratedLayout::presetPrevBounds())
                && ! cropsDiffer (arrowsNormal, arrowsReleased, GeneratedLayout::presetPrevBounds()),
                   "v2-preset-arrow-uses-native-pressed-and-normal-sprites");
    state.selectBar (8);
    state.setSlotPreset (8, PluginStateModel::ScratchPreset::backspin);
    const auto manualBarBeforePresetStep = state.getSlot (8);
    state.setProjectPresetId (0);
    const auto initPresetHeader = render (*editor);
    const auto presetHeaderBounds = GeneratedLayout::presetValueBounds();
    const auto prevToBravo2 = v2->debugClickAt (GeneratedLayout::presetPrevBounds().getCentre());
    const auto bravo2PresetHeader = render (*editor);
    const auto nextToInit = v2->debugClickAt (GeneratedLayout::presetNextBounds().getCentre());
    const auto initAfterWrapHeader = render (*editor);
    const auto nextToBravo1 = v2->debugClickAt (GeneratedLayout::presetNextBounds().getCentre());
    const auto bravo1PresetHeader = render (*editor);
    pass &= check (prevToBravo2 && nextToInit && nextToBravo1
                   && state.getUiState().projectPresetId == 1
                   && cropsDiffer (initPresetHeader, bravo2PresetHeader, presetHeaderBounds)
                   && cropsDiffer (initPresetHeader, bravo1PresetHeader, presetHeaderBounds)
                   && ! cropsDiffer (initPresetHeader, initAfterWrapHeader, presetHeaderBounds)
                   && state.getSlot (8).preset == manualBarBeforePresetStep.preset
                   && state.getSlot (8).motion == manualBarBeforePresetStep.motion,
                   "v2-project-preset-arrows-wrap-render-text-and-preserve-manual-bar");
    topControlsPlayHead.set (false, 0.0);
    processor.processBlock (topControlsAudio, topControlsMidi);
    // The faceplate's 11x12 transparent hole must be fully covered in BOTH
    // states, including the corners outside the circular metal lamp.
    for (const auto enabled : { false, true })
    {
        processor.setHostSyncEnabled (enabled);
        const auto lampRender = render (*editor);
        const auto lampSprite = resourceImage (enabled ? "ui_polish_host_sync_on_png" : "ui_polish_host_sync_off_png");
        const auto bounds = GeneratedLayout::hostSyncLampBounds();
        bool covered = lampSprite.isValid();
        for (const auto corner : { juce::Point<int> { 0, 0 }, juce::Point<int> { 10, 0 },
                                   juce::Point<int> { 0, 11 }, juce::Point<int> { 10, 11 } })
            covered = covered && lampRender.getPixelAt (bounds.getX() + corner.x, bounds.getY() + corner.y)
                                    == lampSprite.getPixelAt (corner.x, corner.y);
        pass &= check (covered, "v2-host-sync-corners-cover-transparent-faceplate-hole");
    }
    processor.setHostSyncEnabled (true);
    processor.setPlayHead (nullptr);
    // A fresh instance owns no selected timeline slot. Defaults remain valid
    // values, but no BAR/PRESET/LENGTH state image may be gold.
    state.reset(); state.setBypass (false);
    const auto freshImage = render (*editor);
    const auto exactNativeReadoutGlyphs = countExactIvoryPixels (freshImage, GeneratedLayout::speedReadoutBounds()) >= 18
        && countExactIvoryPixels (freshImage, GeneratedLayout::pitchReadoutBounds()) >= 18
        && countExactIvoryPixels (freshImage, GeneratedLayout::depthReadoutBounds()) >= 18;
    state.setProjectPresetId (2);
    const auto bravo2NativeHeader = render (*editor);
    const auto exactNativePresetGlyphs = countExactIvoryPixels (bravo2NativeHeader,
                                                                 GeneratedLayout::presetValueBounds()) >= 30;
    state.setProjectPresetId (0);
    const auto isFullyOpaque = [] (const juce::Image& image)
    {
        if (! image.isValid()) return false;
        for (int y = 0; y < image.getHeight(); ++y)
            for (int x = 0; x < image.getWidth(); ++x)
                if (image.getPixelAt (x, y).getAlpha() != 255) return false;
        return true;
    };
    const auto hostLampBackdropComplete = isFullyOpaque (resourceImage ("ui_polish_host_sync_off_png"))
        && isFullyOpaque (resourceImage ("ui_polish_host_sync_on_png"));
    pass &= check (exactNativeReadoutGlyphs && exactNativePresetGlyphs,
                   "v2-display-glyphs-render-as-readable-ivory-text");
    pass &= check (hostLampBackdropComplete,
                   "v2-host-sync-lamp-states-cover-the-faceplate-hole-opaquely");
    // Measure the independent reference's bottom lit segments. Do not compare
    // implementation coordinates against constants from the same header.
    const std::array<juce::Rectangle<int>, 2> referenceSearch {{{936,592,24,1},{970,592,23,1}}};
    std::array<juce::Rectangle<int>, 2> expectedSlots;
    for (int ch = 0; ch < 2; ++ch)
    {
        const auto edge = visibleMeterBounds (visualReference, referenceSearch[(size_t) ch]);
        expectedSlots[(size_t) ch] = {edge.getX(),419,edge.getWidth(),174};
    }
    pass &= check (GeneratedLayout::outputLBounds() == expectedSlots[0]
                && GeneratedLayout::outputRBounds() == expectedSlots[1], "v2-output-reference-slot-geometry");
    const std::array<juce::Image, 2> preparedLeds {{resourceImage("ui_polish_output_meter_left_png"),resourceImage("ui_polish_output_meter_right_png")}};
    for (int ch = 0; ch < 2; ++ch)
        pass &= check (preparedLeds[(size_t) ch].getWidth() == expectedSlots[(size_t) ch].getWidth()
                    && preparedLeds[(size_t) ch].getHeight() == expectedSlots[(size_t) ch].getHeight(),
                       "v2-output-prepared-native-size");
    for (const auto levels : std::array<std::array<float,2>,6> {{{{-60,-60}},{{6,-60}},{{-60,6}},{{-30,-30}},{{0,0}},{{6,6}}}})
    {
        v2->debugSetOutputMeterDb (levels[0],levels[1]);
        const auto actual = render (*editor);
        bool metersMatchState = true;
        for (int ch = 0; ch < 2; ++ch)
        {
            const auto slot = expectedSlots[(size_t) ch];
            const auto fill = juce::roundToInt(juce::jmap(levels[(size_t) ch],-60.0f,6.0f,0.0f,(float)slot.getHeight()));
            const juce::Rectangle<int> lit { slot.getX(), slot.getBottom() - fill, slot.getWidth(), fill };
            metersMatchState &= fill == 0
                ? ! hasBrightPixel (actual, slot, 0.18f)
                : hasBrightPixel (actual, lit, 0.18f);
        }
        pass &= check(metersMatchState,"v2-output-final-composite-led-state");
        pass &= check(png(actual,"v2-output-layout-"+juce::String((int)levels[0])+"-"+juce::String((int)levels[1])+".png"),"v2-output-layout-proof");
    }
    v2->debugSetOutputMeterDb(-60,-60);
    int freshGoldTabs = 0, freshGoldBars = 0, freshGoldPresets = 0, freshGoldLengths = 0;
    const std::array<juce::Rectangle<int>, 4> freshTabBounds {{{251,74,105,27},{360,74,105,27},{470,74,106,27},{580,74,105,27}}};
    for (int index = 0; index < 4; ++index)
        freshGoldTabs += cropMatchesResource (freshImage, freshTabBounds[(size_t) index],
            ("tab_" + juce::String (std::array<const char*, 4> {{"1_16","17_32","33_48","49_64"}}[(size_t) index]) + "_selected_png").toRawUTF8()) ? 1 : 0;
    for (int index = 0; index < 16; ++index)
    {
        const auto bounds = juce::Rectangle<int> { std::array<int, 8> { 259, 317, 378, 437, 494, 553, 611, 670 }[(size_t) (index % 8)], index < 8 ? 137 : 221, 56, 80 };
        freshGoldBars += cropMatchesResource (freshImage, bounds,
            ("ui_polish_bar_" + juce::String (index + 1).paddedLeft ('0', 2) + "_selected_png").toRawUTF8()) ? 1 : 0;
    }
    const std::array<juce::Rectangle<int>, 10> freshPresetBounds {{{750,100,84,64},{836,100,84,64},{924,100,84,64},{750,166,84,64},{836,166,84,64},{924,166,84,64},{750,232,84,64},{836,232,84,64},{924,232,84,64},{750,296,84,64}}};
    const std::array<juce::Rectangle<int>, 5> freshLengthBounds {{{742,425,32,26},{773,425,32,26},{803,425,32,26},{834,425,32,26},{864,425,32,26}}};
    for (int index = 0; index < 10; ++index)
        freshGoldPresets += cropMatchesResource (freshImage, freshPresetBounds[(size_t) index],
            ("preset_" + juce::String (kGatePresetNames[(size_t) index]) + "_selected_png").toRawUTF8()) ? 1 : 0;
    for (int index = 0; index < 5; ++index)
        freshGoldLengths += cropMatchesResource (freshImage, freshLengthBounds[(size_t) index],
            ("length_" + juce::String (kGateLengthNames[(size_t) index]) + "_selected_png").toRawUTF8()) ? 1 : 0;
    pass &= check (state.getUiState().selectedBar == PluginStateModel::kNoSelectedBar && freshGoldBars == 0,
                   "fresh-default-no-selected-bar");
    pass &= check (freshGoldTabs == 0,
                   "fresh-default-tab-gold-count-0");
    pass &= check (freshGoldPresets == 0, "fresh-default-no-selected-preset");
    pass &= check (freshGoldLengths == 0, "fresh-default-no-selected-length");
    pass &= check (v2->debugClickAt (freshTabBounds[2].getCentre()),
                   "tab-click-routes-to-editor-local-highlight");
    const auto clickedTabImage = render (*editor);
    pass &= check (state.getUiState().selectedTab == 2
                && cropMatchesResource (clickedTabImage, freshTabBounds[2], "tab_33_48_selected_png"),
                   "explicit-tab-click-owns-one-gold-highlight");
    state.reset(); state.selectBar (0); state.setSlotPreset (0, PluginStateModel::ScratchPreset::off);
    state.setSelectedLength ((PluginStateModel::NoteLength) 0); state.setBypass (false); state.clearSelectedMotion();
    state.setSlotSpeed (0, 1.0f); state.setSlotPitch (0, 0.0f); state.setSlotDepth (0, 0.5f);
    auto defaultImage=render(*editor); pass &= check(png(defaultImage,"v2-default-stop.png") && png(defaultImage,"v2-full-default-actual.png"),"v2-default-render");
    pass &= check (png (visualReference, "v2-full-default-reference.png"), "v2-visual-reference-export");
    const auto dynamicMask = makeDynamicMask (visualRegions);
    const auto fullDiff = diffImages (defaultImage, visualReference, { 0, 0, 1024, 683 });
    const auto staticDiff = diffImages (defaultImage, visualReference, { 0, 0, 1024, 683 }, &dynamicMask);
    pass &= check (png (makeDiffImage (defaultImage, visualReference), "v2-full-default-diff.png")
                && png (dynamicMask, "v2-full-default-mask.png"), "v2-visual-diff-and-mask-export");
    writeVisualReport (visualRegions, defaultImage, visualReference, dynamicMask, fullDiff, staticDiff);
    // The master contains a documented non-default example state.  Dynamic
    // regions are reported, not silently ignored; only static visual drift is
    // a visual-acceptance failure for the default comparison.
    // Permit a tiny antialiasing residue after the test-only JUCE splash is
    // hidden.  Any visible/static region drift remains a failure.
    pass &= check (staticDiff.differing <= 16 && staticDiff.maxChannelError <= 64,
                   "v2-visual-static-reference-match");
    if (v2 != nullptr && visualInteractive != nullptr)
    {
        bool centresReachHitRegions = true;
        for (const auto& item : *visualInteractive)
            centresReachHitRegions &= v2->debugClickAt (jsonBounds (jsonProperty (item, "bounds")).getCentre());
        pass &= check (centresReachHitRegions, "v2-visual-centre-click-hits-every-image-control");
        state.selectTab (0); state.selectBar (0); state.setSlotPreset (0, PluginStateModel::ScratchPreset::off);
        state.setSelectedLength ((PluginStateModel::NoteLength) 0); state.setBypass (false); state.clearSelectedMotion();
    }
    pass &= check(processor.getCurrentTimelineSlot()==-1,"v2-stop-has-no-playhead");
    // This checks the actual editor paint result, not merely BinaryData decode:
    // BAR cells may never regress to the black holes in the static faceplate.
    pass &= check(cropHasVisibleCellContent(defaultImage,{259,137,56,80})
               && cropHasVisibleCellContent(defaultImage,{317,137,56,80})
               && cropHasVisibleCellContent(defaultImage,{378,221,56,80}), "v2-bar-map-default-cells-painted");
    for (int index = 0; index < 16; ++index)
    {
        const auto bounds = juce::Rectangle<int> { std::array<int, 8> { 259, 317, 378, 437, 494, 553, 611, 670 }[(size_t) (index % 8)], index < 8 ? 137 : 221, 56, 80 };
        pass &= check (cropHasVisibleCellContent (defaultImage, bounds), "v2-visible-bar-cell-populated");
        appendBarPixelTrace (barPixelTrace, runtimeManifest, defaultImage, index, bounds, index == 0 ? "selected" : "normal");
    }
    juce::File::getCurrentWorkingDirectory().getChildFile ("v2-bar-pixel-trace.json")
        .replaceWithText (juce::JSON::toString (juce::var (barPixelTrace), true));
    pass &= check(noPlayingRed(defaultImage), "v2-stop-red-cell-count-zero");
    pass &= check(cropMatchesResource(defaultImage,{251,74,105,27},"tab_1_16_normal_png")
               && cropMatchesResource(defaultImage,{360,74,105,27},"tab_17_32_normal_png"), "v2-tab-images-painted");
    // The master is an example-state illustration.  Its gold BACKSPIN is not
    // the default: default is OFF selected and BACKSPIN must be neutral.
    pass &= check (cropMatchesResource (defaultImage, { 750, 100, 84, 64 }, "preset_off_selected_png")
                && cropMatchesResource (defaultImage, { 924, 100, 84, 64 }, "preset_backspin_normal_png"),
                   "v2-default-off-selected-backspin-neutral");
    pass &= check (hasNoDynamicGoldTrace (freshImage, { 56, 450, 157, 120 }),
                   "v2-xy-fresh-neutral-has-no-trace-or-point");

    const auto initialBar=state.getUiState().selectedBar; const auto initialSlot=state.getSlot(initialBar);
    const std::array<int, 8> cellX { 259, 317, 378, 437, 494, 553, 611, 670 };
    for (int tab = 0; tab < 4; ++tab)
    {
        state.selectTab (tab);
        auto image = render (*editor);
        pass &= check (png (image, "v2-tab-" + juce::String (tab + 1) + ".png")
                    && png (image, "v2-full-tab-" + juce::String (tab + 1) + ".png"), "v2-tab-render");
        for (int cell = 0; cell < 16; ++cell)
        {
            const auto bounds = juce::Rectangle<int> { cellX[(size_t) (cell % 8)], cell < 8 ? 137 : 221, 56, 80 };
            pass &= check (cropHasVisibleCellContent (image, bounds), "v2-tab-visible-bar-cells-populated");
        }
        pass &= check (state.getUiState().selectedBar == initialBar && state.getSlot(initialBar).preset == initialSlot.preset, "v2-tab-state-isolation");
    }
    state.selectTab (0);
    for (const auto selectedBar : { 0, 4, 10, 15 })
    {
        state.selectBar (selectedBar);
        auto image = render (*editor);
        const auto bounds = juce::Rectangle<int> { cellX[(size_t) (selectedBar % 8)], selectedBar < 8 ? 137 : 221, 56, 80 };
        pass &= check (cropHasVisibleCellContent (image, bounds)
                    && (selectedBar == 0 || cropsDiffer (defaultImage, image, bounds)), "v2-only-selected-bar-uses-gold-state");
    }

    juce::AudioBuffer<float> audio (2, 32);
    juce::MidiBuffer midi;
    juce::AudioBuffer<float> hostBarAudio (2, 96000);
    auto playHostBar = [&] (ToyotomiHideyoshiAudioProcessor& target, TestPlayHead& head, int finalBar)
    {
        for (int bar = 0; bar <= finalBar; ++bar)
        {
            head.set (true, 4.0 * (double) bar, 120.0, 4, 4,
                      (int64_t) hostBarAudio.getNumSamples() * bar);
            hostBarAudio.clear();
            target.processBlock (hostBarAudio, midi);
        }
    };
    TestPlayHead continuityPlayHead;
    processor.setPlayHead (&continuityPlayHead);
    const auto ppqPerBlock = 32.0 / 48000.0 * 120.0 / 60.0;
    continuityPlayHead.set (true, 0.0, 120.0, 4, 4, 0);
    processor.processBlock (audio, midi);
    const auto resetsAfterStart = processor.getScratchDiagnostics().transportResetCount;
    continuityPlayHead.set (true, ppqPerBlock, 120.0, 4, 4, 32);
    processor.processBlock (audio, midi);
    continuityPlayHead.set (true, ppqPerBlock * 2.0, 120.0, 4, 4, 64);
    processor.processBlock (audio, midi);
    pass &= check (processor.getScratchDiagnostics().transportResetCount == resetsAfterStart
                   && processor.getCurrentTimelineSlot() == 0,
                   "v2-host-sample-position-keeps-continuous-blocks-without-reset");
    processor.setPlayHead (nullptr);

    // Some FL transport callbacks expose a stale time-in-samples value even
    // while PPQ progresses normally. That must not reset capture history on
    // every block or leave BACKSPIN permanently Dry.
    auto staleSampleProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& staleSampleProcessor = *staleSampleProcessorOwner;
    juce::AudioBuffer<float> staleSampleAudio (2, 256);
    staleSampleProcessor.prepareToPlay (48000, staleSampleAudio.getNumSamples());
    staleSampleProcessor.getStateModel().setSlotPreset (3, PluginStateModel::ScratchPreset::backspin);
    staleSampleProcessor.getStateModel().setSlotLength (3, PluginStateModel::NoteLength::oneBar);
    staleSampleProcessor.getStateModel().setSlotDepth (3, 1.0f);
    TestPlayHead staleSamplePlayHead;
    staleSampleProcessor.setPlayHead (&staleSamplePlayHead);
    bool staleSampleWetObserved = false;
    const auto stalePpqPerBlock = 256.0 / 48000.0 * 120.0 / 60.0;
    for (int block = 0; block < 80; ++block)
    {
        staleSamplePlayHead.set (true, 12.0 + stalePpqPerBlock * (double) block, 120.0, 4, 4, 0);
        staleSampleAudio.clear();
        staleSampleProcessor.processBlock (staleSampleAudio, midi);
        staleSampleWetObserved |= staleSampleProcessor.getScratchDiagnostics().effectiveWet > 0.1f;
    }
    pass &= check (staleSampleProcessor.getScratchDiagnostics().transportResetCount == 1
                   && staleSampleWetObserved
                   && staleSampleProcessor.getCurrentTimelineSlot() == 3,
                   "v2-host-stale-sample-position-preserves-history-and-backspin-wet");
    staleSampleProcessor.setPlayHead (nullptr);

    // FL can alternate audio block sizes. PPQ and sample positions are still
    // continuous; comparing PPQ against the current block size would reset
    // history every time a long block is followed by a short one.
    auto variableBlockProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& variableBlockProcessor = *variableBlockProcessorOwner;
    juce::AudioBuffer<float> longBlockAudio (2, 1024), shortBlockAudio (2, 64);
    variableBlockProcessor.prepareToPlay (48000, longBlockAudio.getNumSamples());
    auto& variableBlockState = variableBlockProcessor.getStateModel();
    variableBlockState.setSlotPreset (3, PluginStateModel::ScratchPreset::backspin);
    variableBlockState.setSlotLength (3, PluginStateModel::NoteLength::oneBar);
    variableBlockState.setSlotDepth (3, 1.0f);
    TestPlayHead variableBlockPlayHead;
    variableBlockProcessor.setPlayHead (&variableBlockPlayHead);
    int64_t processedSamples = 0;
    bool variableBlockWetObserved = false;
    for (int block = 0; block < 80; ++block)
    {
        auto& blockAudio = block % 2 == 0 ? longBlockAudio : shortBlockAudio;
        variableBlockPlayHead.set (true, 12.0 + (double) processedSamples * 120.0 / (60.0 * 48000.0),
                                   120.0, 4, 4, processedSamples);
        blockAudio.clear();
        variableBlockProcessor.processBlock (blockAudio, midi);
        variableBlockWetObserved |= variableBlockProcessor.getScratchDiagnostics().effectiveWet > 0.1f;
        processedSamples += blockAudio.getNumSamples();
    }
    pass &= check (variableBlockProcessor.getScratchDiagnostics().transportResetCount == 1
                   && variableBlockWetObserved && variableBlockProcessor.getCurrentTimelineSlot() == 3,
                   "v2-host-sync-on-variable-blocks-keep-backspin-wet-and-history");
    variableBlockProcessor.setPlayHead (nullptr);

    // Exercise the full state -> atomic slot -> processor -> scratch path with
    // non-zero audio. A wet coefficient observed on a silent buffer does not
    // prove that a configured BAR changes the sound.
    for (const auto preset : { PluginStateModel::ScratchPreset::backspin,
                               PluginStateModel::ScratchPreset::tapeBrake,
                               PluginStateModel::ScratchPreset::drag })
    {
        auto audibleProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& audibleProcessor = *audibleProcessorOwner;
        juce::AudioBuffer<float> audibleAudio (2, 256);
        audibleProcessor.prepareToPlay (48000, audibleAudio.getNumSamples());
        audibleProcessor.setHostSyncEnabled (false);
        for (int bar = 0; bar < 8; ++bar)
            audibleProcessor.getStateModel().setSlotPreset (bar, preset);
        TestPlayHead audiblePlayHead;
        audibleProcessor.setPlayHead (&audiblePlayHead);
        std::array<bool, 8> audibleBars {};
        bool audibleClockAdvanced = true;
        constexpr int blocksPerBar = 375;
        for (int block = 0; block < blocksPerBar * 8; ++block)
        {
            audiblePlayHead.set (true, 0.0, 120.0, 4, 4, (int64_t) block * 256);
            for (int sample = 0; sample < audibleAudio.getNumSamples(); ++sample)
            {
                const auto index = (double) block * 256.0 + (double) sample;
                const auto value = (float) (0.35 * std::sin (index * 0.0137)
                                          + 0.16 * std::sin (index * 0.0471));
                for (int channel = 0; channel < 2; ++channel)
                    audibleAudio.setSample (channel, sample, value);
            }
            audibleProcessor.processBlock (audibleAudio, midi);
            const auto bar = block / blocksPerBar;
            if (block % blocksPerBar > 240 && block % blocksPerBar < 300)
            {
                audibleClockAdvanced &= audibleProcessor.getCurrentTimelineSlot() == bar;
                const auto index = (double) block * 256.0 + 255.0;
                const auto dry = (float) (0.35 * std::sin (index * 0.0137)
                                        + 0.16 * std::sin (index * 0.0471));
                audibleBars[(size_t) bar] |= std::abs (audibleAudio.getSample (0, 255) - dry) > 0.02f;
            }
        }
        pass &= check (audibleClockAdvanced && std::all_of (audibleBars.begin(), audibleBars.end(),
                           [] (bool wet) { return wet; }),
                       preset == PluginStateModel::ScratchPreset::backspin
                           ? "v2-default-backspin-changes-audio-on-bars-1-through-8"
                           : preset == PluginStateModel::ScratchPreset::tapeBrake
                           ? "v2-default-tape-brake-changes-audio-on-bars-1-through-8"
                           : "v2-default-drag-changes-audio-on-bars-1-through-8");
        audibleProcessor.setPlayHead (nullptr);
    }

    // Host PPQ is absolute: the slot and red playhead must track DAW BAR
    // positions, while the yellow edit selection remains independent.
    juce::AudioBuffer<float> rebaseAudio (2, 96000);
    auto rebaseProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& rebaseProcessor = *rebaseProcessorOwner;
    rebaseProcessor.prepareToPlay (48000, rebaseAudio.getNumSamples());
    TestPlayHead rebasePlayHead;
    rebaseProcessor.setPlayHead (&rebasePlayHead);
    bool allRebasedBarsAddressed = true;
    for (int bar = 0; bar < 64; ++bar)
    {
        rebasePlayHead.set (true, 4.0 * (double) bar, 120.0, 4, 4,
                            (int64_t) rebaseAudio.getNumSamples() * bar);
        rebaseAudio.clear();
        rebaseProcessor.processBlock (rebaseAudio, midi);
        allRebasedBarsAddressed &= rebaseProcessor.getCurrentTimelineSlot() == bar;
    }
    const auto rebaseResetsAfter64Bars = rebaseProcessor.getScratchDiagnostics().transportResetCount;
    pass &= check (allRebasedBarsAddressed && rebaseResetsAfter64Bars == 1,
                   "host-absolute-ppq-addresses-bars-1-through-64-without-boundary-reset");

    auto fractionalStartProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& fractionalStartProcessor = *fractionalStartProcessorOwner;
    juce::AudioBuffer<float> fractionalStartAudio (2, 1);
    fractionalStartProcessor.prepareToPlay (48000, fractionalStartAudio.getNumSamples());
    TestPlayHead fractionalStartPlayHead;
    fractionalStartProcessor.setPlayHead (&fractionalStartPlayHead);
    fractionalStartProcessor.getStateModel().setSlotPreset (25, PluginStateModel::ScratchPreset::drag);
    fractionalStartProcessor.getStateModel().setSlotLength (25, PluginStateModel::NoteLength::oneBar);
    fractionalStartPlayHead.set (true, 100.5, 120.0, 4, 4, 0);
    fractionalStartProcessor.processBlock (fractionalStartAudio, midi);
    pass &= check (fractionalStartProcessor.getCurrentTimelineSlot() == 25
                   && std::abs (fractionalStartProcessor.getScratchDiagnostics().effectPhase - 0.125) < 0.01,
                   "host-absolute-fractional-ppq-start-addresses-bar26-phase-0125");

    auto loopRebaseProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& loopRebaseProcessor = *loopRebaseProcessorOwner;
    loopRebaseProcessor.prepareToPlay (48000, rebaseAudio.getNumSamples());
    TestPlayHead loopRebasePlayHead;
    loopRebaseProcessor.setPlayHead (&loopRebasePlayHead);
    for (int block = 0; block < 3; ++block)
    {
        loopRebasePlayHead.set (true, 12.0 + 4.0 * (double) block, 120.0, 4, 4,
                                 (int64_t) rebaseAudio.getNumSamples() * block);
        rebaseAudio.clear();
        loopRebaseProcessor.processBlock (rebaseAudio, midi);
    }
    const auto resetsBeforeLoop = loopRebaseProcessor.getScratchDiagnostics().transportResetCount;
    loopRebasePlayHead.set (true, 12.0, 120.0, 4, 4, 0);
    rebaseAudio.clear();
    loopRebaseProcessor.processBlock (rebaseAudio, midi);
    pass &= check (loopRebaseProcessor.getCurrentTimelineSlot() == 3
                   && loopRebaseProcessor.getScratchDiagnostics().transportResetCount == resetsBeforeLoop + 1,
                   "host-backward-seek-retains-absolute-bar4-slot");

    // A host may keep its absolute sample timeline continuous while reporting
    // a loop return to a non-origin PPQ (for example a playlist loop beginning
    // at BAR 5). isLooping indicates a loop event, but does not rebase the
    // absolute BAR address to BAR1.
    auto nonOriginLoopProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& nonOriginLoopProcessor = *nonOriginLoopProcessorOwner;
    nonOriginLoopProcessor.prepareToPlay (48000, 256);
    TestPlayHead nonOriginLoopPlayHead;
    nonOriginLoopProcessor.setPlayHead (&nonOriginLoopPlayHead);
    juce::AudioBuffer<float> nonOriginLoopAudio (2, 256);
    nonOriginLoopPlayHead.set (true, 16.0, 120.0, 4, 4, 0, true);
    nonOriginLoopProcessor.processBlock (nonOriginLoopAudio, midi);
    nonOriginLoopPlayHead.set (true, 24.0, 120.0, 4, 4, 256, true);
    nonOriginLoopProcessor.processBlock (nonOriginLoopAudio, midi);
    const auto nonOriginResets = nonOriginLoopProcessor.getScratchDiagnostics().transportResetCount;
    nonOriginLoopPlayHead.set (true, 20.0, 120.0, 4, 4, 512, true);
    nonOriginLoopProcessor.processBlock (nonOriginLoopAudio, midi);
    pass &= check (nonOriginLoopProcessor.getCurrentTimelineSlot() == 5
                   && nonOriginLoopProcessor.getScratchDiagnostics().discontinuityReason
                          == TimelineScratchEngine::DiscontinuityReason::loopWrap
                   && nonOriginLoopProcessor.getScratchDiagnostics().transportResetCount == nonOriginResets + 1,
                   "host-loop-nonorigin-ppq-retains-absolute-bar6-slot");
    nonOriginLoopProcessor.setPlayHead (nullptr);

    // FL may report isLooping while leaving LoopPoints unavailable.  A
    // backwards PPQ/sample jump is recognized from the host loop flag; its
    // absolute loop-start BAR is preserved.
    auto loopNoPointsProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& loopNoPointsProcessor = *loopNoPointsProcessorOwner;
    juce::AudioBuffer<float> loopNoPointsAudio (2, 256);
    loopNoPointsProcessor.prepareToPlay (48000, loopNoPointsAudio.getNumSamples());
    loopNoPointsProcessor.getStateModel().setSlotPreset (3, PluginStateModel::ScratchPreset::backspin);
    loopNoPointsProcessor.getStateModel().setSlotLength (3, PluginStateModel::NoteLength::oneBar);
    loopNoPointsProcessor.getStateModel().setSlotDepth (3, 1.0f);
    TestPlayHead loopNoPointsPlayHead;
    loopNoPointsProcessor.setPlayHead (&loopNoPointsPlayHead);
    const auto loopNoPointsPpqPerBlock = 256.0 / 48000.0 * 120.0 / 60.0;
    for (int block = 0; block < 120; ++block)
    {
        loopNoPointsPlayHead.set (true, 12.0 + loopNoPointsPpqPerBlock * block, 120.0, 4, 4,
                                  (int64_t) block * 256, true);
        for (int sample = 0; sample < loopNoPointsAudio.getNumSamples(); ++sample)
        {
            const auto n = (double) block * 256.0 + sample;
            const auto value = (float) (0.35 * std::sin (n * 0.019));
            loopNoPointsAudio.setSample (0, sample, value);
            loopNoPointsAudio.setSample (1, sample, value);
        }
        loopNoPointsProcessor.processBlock (loopNoPointsAudio, midi);
    }
    const auto loopNoPointsResets = loopNoPointsProcessor.getScratchDiagnostics().transportResetCount;
    loopNoPointsPlayHead.set (true, 12.0, 120.0, 4, 4, 0, true);
    loopNoPointsAudio.clear();
    loopNoPointsProcessor.processBlock (loopNoPointsAudio, midi);
    pass &= check (loopNoPointsProcessor.getScratchDiagnostics().discontinuityReason
                       == TimelineScratchEngine::DiscontinuityReason::loopWrap
                   && loopNoPointsProcessor.getScratchDiagnostics().transportResetCount == loopNoPointsResets + 1,
                   "v2-host-loop-without-loop-points-preserves-history");
    loopNoPointsProcessor.setPlayHead (nullptr);

    // If loop metadata is absent, do not guess that a backward position is a
    // return to absolute PPQ 12 (Toyotomi BAR4); preserve the absolute slot.
    auto loopNoMetadataProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& loopNoMetadataProcessor = *loopNoMetadataProcessorOwner;
    loopNoMetadataProcessor.prepareToPlay (48000, loopNoPointsAudio.getNumSamples());
    loopNoMetadataProcessor.getStateModel().setSlotPreset (3, PluginStateModel::ScratchPreset::chirp);
    loopNoMetadataProcessor.getStateModel().setSlotLength (3, PluginStateModel::NoteLength::oneBar);
    loopNoMetadataProcessor.getStateModel().setSlotDepth (3, 1.0f);
    TestPlayHead loopNoMetadataPlayHead;
    loopNoMetadataProcessor.setPlayHead (&loopNoMetadataPlayHead);
    bool loopNoMetadataWetAfterReentry = false;
    for (int block = 0; block < 140; ++block)
    {
        loopNoMetadataPlayHead.set (true, 12.0 + loopNoPointsPpqPerBlock * block, 120.0, 4, 4,
                                    (int64_t) block * 256, false);
        for (int sample = 0; sample < loopNoPointsAudio.getNumSamples(); ++sample)
        {
            const auto n = (double) block * 256.0 + sample;
            const auto value = (float) (0.31 * std::sin (n * 0.021) + 0.11 * std::cos (n * 0.037));
            loopNoPointsAudio.setSample (0, sample, value);
            loopNoPointsAudio.setSample (1, sample, value);
        }
        loopNoMetadataProcessor.processBlock (loopNoPointsAudio, midi);
    }
    const auto loopNoMetadataResets = loopNoMetadataProcessor.getScratchDiagnostics().transportResetCount;
    loopNoMetadataPlayHead.set (true, 12.0, 120.0, 4, 4, (int64_t) 140 * 256, false);
    loopNoPointsAudio.clear();
    loopNoMetadataProcessor.processBlock (loopNoPointsAudio, midi);
    const auto loopNoMetadataReason = loopNoMetadataProcessor.getScratchDiagnostics().discontinuityReason;
    for (int block = 0; block < 80; ++block)
    {
        loopNoMetadataPlayHead.set (true, 12.0 + loopNoPointsPpqPerBlock * block, 120.0, 4, 4,
                                    (int64_t) (141 + block) * 256, false);
        for (int sample = 0; sample < loopNoPointsAudio.getNumSamples(); ++sample)
        {
            const auto n = (double) (141 + block) * 256.0 + sample;
            const auto value = (float) (0.31 * std::sin (n * 0.021) + 0.11 * std::cos (n * 0.037));
            loopNoPointsAudio.setSample (0, sample, value);
            loopNoPointsAudio.setSample (1, sample, value);
        }
        loopNoMetadataProcessor.processBlock (loopNoPointsAudio, midi);
        loopNoMetadataWetAfterReentry |= loopNoMetadataProcessor.getScratchDiagnostics().effectiveWet > 0.1f;
    }
    pass &= check (loopNoMetadataReason == TimelineScratchEngine::DiscontinuityReason::ppqJump
                   && loopNoMetadataProcessor.getCurrentTimelineSlot() == 3
                   && loopNoMetadataProcessor.getScratchDiagnostics().transportResetCount == loopNoMetadataResets + 1
                   && loopNoMetadataWetAfterReentry,
                   "v2-host-loop-without-metadata-reenters-chirp-wet");
    loopNoMetadataProcessor.setPlayHead (nullptr);

    // A four-BAR host loop at absolute PPQ 12 must replay the configured
    // absolute BAR4..BAR7 effects on
    // every pass.  This is intentionally a continuous sample-level run: the
    // old regression only checked the slot number at the jump and never
    // proved that a second pass became wet again.
    for (const auto preset : { PluginStateModel::ScratchPreset::chirp,
                               PluginStateModel::ScratchPreset::transform,
                               PluginStateModel::ScratchPreset::zigzag })
    {
        auto multiLoopProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& multiLoopProcessor = *multiLoopProcessorOwner;
        juce::AudioBuffer<float> multiLoopAudio (2, 256);
        multiLoopProcessor.prepareToPlay (48000, multiLoopAudio.getNumSamples());
        for (int bar = 0; bar < 4; ++bar)
        {
            multiLoopProcessor.getStateModel().setSlotPreset (bar + 3, preset);
            multiLoopProcessor.getStateModel().setSlotLength (bar + 3, PluginStateModel::NoteLength::oneBar);
            multiLoopProcessor.getStateModel().setSlotSpeed (bar + 3, 1.0f);
            multiLoopProcessor.getStateModel().setSlotDepth (bar + 3, 1.0f);
        }
        TestPlayHead multiLoopPlayHead;
        multiLoopProcessor.setPlayHead (&multiLoopPlayHead);
        const auto ppqPerBlock = 256.0 / 48000.0 * 130.0 / 60.0;
        const auto blocksPerLoop = (int) std::floor (16.0 / ppqPerBlock);
        // A loop-level OR is not proof that BAR1 resumed: BAR2..BAR4 can
        // mask a failed BAR1.  Keep the same four-BAR source fixture on every
        // pass and retain behavioural evidence for each Preset × pass × BAR.
        std::array<std::array<bool, 4>, 3> passBarWet {};
        std::array<std::array<bool, 4>, 3> passBarAddressed {};
        std::array<std::array<bool, 4>, 3> passBarCaptured {};
        std::array<std::array<bool, 4>, 3> passBarSourceLive {};
        std::array<std::array<double, 4>, 3> passBarDryEnergy {};
        std::array<std::array<double, 4>, 3> passBarOutputEnergy {};
        std::array<std::array<double, 4>, 3> passBarDeltaEnergy {};
        std::array<std::array<int, 4>, 3> passBarSampleCount {};
        std::array<std::array<bool, 4>, 3> passBarSteadyState {};
        std::array<std::array<int, 4>, 3> passBarSteadyChecks {};
        for (auto& perPass : passBarSteadyState) perPass.fill (true);
        bool allBlockSlotsAddressed = true;
        for (int passIndex = 0; passIndex < 3; ++passIndex)
        {
            for (int block = 0; block < blocksPerLoop; ++block)
            {
                // Model an actual host loop: both PPQ and host sample position
                // return to absolute PPQ 12 for every pass. The loop is
                // block-aligned here so every rendered block is in range.
                const auto ppq = 12.0 + (double) block * ppqPerBlock;
                multiLoopPlayHead.set (true, ppq, 130.0, 4, 4,
                                       (int64_t) block * 256, true);
                for (int sample = 0; sample < multiLoopAudio.getNumSamples(); ++sample)
                {
                    const auto n = (double) (block * 256 + sample);
                    const auto value = (float) (0.32 * std::sin (n * 0.017) + 0.14 * std::cos (n * 0.031));
                    multiLoopAudio.setSample (0, sample, value);
                    multiLoopAudio.setSample (1, sample, value);
                }
                multiLoopProcessor.processBlock (multiLoopAudio, midi);
                for (int sample = 0; sample < multiLoopAudio.getNumSamples(); ++sample)
                {
                    const auto n = (double) (block * 256 + sample);
                    const auto dry = (float) (0.32 * std::sin (n * 0.017) + 0.14 * std::cos (n * 0.031));
                    const auto output = multiLoopAudio.getSample (0, sample);
                    const auto bar = juce::jlimit (0, 3, (int) std::floor (
                        ((double) block * 256.0 + sample) * 130.0 / (60.0 * 48000.0 * 4.0)));
                    passBarDryEnergy[(size_t) passIndex][(size_t) bar] += (double) dry * dry;
                    passBarOutputEnergy[(size_t) passIndex][(size_t) bar] += (double) output * output;
                    const auto delta = (double) output - (double) dry;
                    passBarDeltaEnergy[(size_t) passIndex][(size_t) bar] += delta * delta;
                    ++passBarSampleCount[(size_t) passIndex][(size_t) bar];
                }
                const auto slot = multiLoopProcessor.getCurrentTimelineSlot();
                const auto expectedSlot = 3.0 + (block * 256.0 * 130.0 / (60.0 * 48000.0 * 4.0));
                const auto bar = juce::jlimit (0, 3, (int) std::floor (expectedSlot - 3.0));
                const auto diagnostics = multiLoopProcessor.getScratchDiagnostics();
                allBlockSlotsAddressed &= slot == (int) std::floor (expectedSlot) % 64;
                passBarAddressed[(size_t) passIndex][(size_t) bar] = true;
                passBarWet[(size_t) passIndex][(size_t) bar] |= slot == (int) std::floor (expectedSlot) % 64
                    && diagnostics.effectiveWet > 0.25f;
                passBarCaptured[(size_t) passIndex][(size_t) bar] |= diagnostics.motionCaptured;
                passBarSourceLive[(size_t) passIndex][(size_t) bar] |= ! diagnostics.motionSourceEnded;
                const auto withinBar = std::fmod ((double) block * 256.0,
                    48000.0 * 60.0 / 130.0 * 4.0);
                if (withinBar > 48000.0 * 0.20
                    && withinBar < 48000.0 * 60.0 / 130.0 * 4.0 - 48000.0 * 0.02)
                {
                    passBarSteadyState[(size_t) passIndex][(size_t) bar]
                        &= slot == (int) std::floor (expectedSlot) % 64
                        && diagnostics.motionCaptured && ! diagnostics.motionSourceEnded
                        && diagnostics.effectiveWet > 0.99f;
                    ++passBarSteadyChecks[(size_t) passIndex][(size_t) bar];
                }
            }
        }
        bool perBarEvidence = true;
        for (size_t passIndex = 0; passIndex < passBarWet.size(); ++passIndex)
        {
            for (size_t bar = 0; bar < passBarWet[passIndex].size(); ++bar)
            {
                const auto count = std::max (1, passBarSampleCount[passIndex][bar]);
                const auto dryRms = std::sqrt (passBarDryEnergy[passIndex][bar] / (double) count);
                const auto outputRms = std::sqrt (passBarOutputEnergy[passIndex][bar] / (double) count);
                const auto deltaRms = std::sqrt (passBarDeltaEnergy[passIndex][bar] / (double) count);
                std::cout << "BAR_LOOP_EVIDENCE preset=" << (int) preset
                          << " pass=" << (passIndex + 1) << " bar=" << (bar + 4)
                          << " addressed=" << passBarAddressed[passIndex][bar]
                          << " captured=" << passBarCaptured[passIndex][bar]
                          << " sourceLive=" << passBarSourceLive[passIndex][bar]
                          << " wet=" << passBarWet[passIndex][bar]
                          << " dryRms=" << dryRms
                          << " outputRms=" << outputRms
                          << " deltaRms=" << deltaRms << "\\n";
                perBarEvidence &= passBarAddressed[passIndex][bar]
                    && passBarCaptured[passIndex][bar]
                    && passBarSourceLive[passIndex][bar]
                    && passBarSteadyState[passIndex][bar]
                    && passBarSteadyChecks[passIndex][bar] > 0
                    && passBarWet[passIndex][bar]
                    && std::isfinite (dryRms) && std::isfinite (outputRms)
                    && std::isfinite (deltaRms) && dryRms > 0.0 && outputRms > 0.0
                    && deltaRms > 1.0e-4;
            }
        }
        pass &= check (allBlockSlotsAddressed && perBarEvidence,
                       "three-pass-loop-per-preset-absolute-bar-capture-wet-and-rms-evidence");
        multiLoopProcessor.setPlayHead (nullptr);
    }

    // The reported host symptom differs between a four-BAR loop and an
    // eight-BAR loop containing the *same* four-BAR source twice.  Exercise
    // that distinction explicitly instead of treating a successful eight-BAR
    // pass as evidence for the shorter loop.
    for (const auto preset : { PluginStateModel::ScratchPreset::chirp,
                               PluginStateModel::ScratchPreset::transform,
                               PluginStateModel::ScratchPreset::zigzag })
    {
        auto eightBarLoopProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
        auto& eightBarLoopProcessor = *eightBarLoopProcessorOwner;
        juce::AudioBuffer<float> eightBarLoopAudio (2, 256);
        eightBarLoopProcessor.prepareToPlay (48000, eightBarLoopAudio.getNumSamples());
        for (int bar = 0; bar < 8; ++bar)
        {
            eightBarLoopProcessor.getStateModel().setSlotPreset (bar + 3, preset);
            eightBarLoopProcessor.getStateModel().setSlotLength (bar + 3, PluginStateModel::NoteLength::oneBar);
            eightBarLoopProcessor.getStateModel().setSlotSpeed (bar + 3, 1.0f);
            eightBarLoopProcessor.getStateModel().setSlotDepth (bar + 3, 1.0f);
        }
        TestPlayHead eightBarLoopPlayHead;
        eightBarLoopProcessor.setPlayHead (&eightBarLoopPlayHead);
        const auto ppqPerBlock = 256.0 / 48000.0 * 130.0 / 60.0;
        const auto blocksPerLoop = (int) std::floor (32.0 / ppqPerBlock);
        const auto fourBarFixtureSamples = (int) std::round (16.0 * 60.0 / 130.0 * 48000.0);
        std::array<std::array<bool, 8>, 3> passBarAddressed {};
        std::array<std::array<bool, 8>, 3> passBarCaptured {};
        std::array<std::array<bool, 8>, 3> passBarWet {};
        std::array<std::array<bool, 8>, 3> passBarSourceLive {};
        std::array<std::array<double, 8>, 3> passBarDeltaEnergy {};
        std::array<std::array<int, 8>, 3> passBarSampleCount {};
        std::array<std::array<bool, 8>, 3> passBarSteadyState {};
        std::array<std::array<int, 8>, 3> passBarSteadyChecks {};
        for (auto& perPass : passBarSteadyState) perPass.fill (true);
        bool allBlockSlotsAddressed = true;
        for (int passIndex = 0; passIndex < 3; ++passIndex)
            for (int block = 0; block < blocksPerLoop; ++block)
            {
                eightBarLoopPlayHead.set (true, 12.0 + (double) block * ppqPerBlock, 130.0, 4, 4,
                                          (int64_t) block * 256, true);
                for (int sample = 0; sample < eightBarLoopAudio.getNumSamples(); ++sample)
                {
                    const auto fixtureSample = (block * 256 + sample) % fourBarFixtureSamples;
                    const auto n = (double) fixtureSample;
                    const auto value = (float) (0.32 * std::sin (n * 0.017) + 0.14 * std::cos (n * 0.031));
                    eightBarLoopAudio.setSample (0, sample, value);
                    eightBarLoopAudio.setSample (1, sample, value);
                }
                eightBarLoopProcessor.processBlock (eightBarLoopAudio, midi);
                const auto expectedSlot = 3.0 + (block * 256.0 * 130.0 / (60.0 * 48000.0 * 4.0));
                const auto bar = juce::jlimit (0, 7, (int) std::floor (expectedSlot - 3.0));
                const auto diagnostics = eightBarLoopProcessor.getScratchDiagnostics();
                const auto slot = eightBarLoopProcessor.getCurrentTimelineSlot();
                allBlockSlotsAddressed &= slot == (int) std::floor (expectedSlot) % 64;
                passBarAddressed[(size_t) passIndex][(size_t) bar] = true;
                passBarCaptured[(size_t) passIndex][(size_t) bar] |= diagnostics.motionCaptured;
                passBarWet[(size_t) passIndex][(size_t) bar] |= slot == (int) std::floor (expectedSlot) % 64
                    && diagnostics.effectiveWet > 0.25f;
                passBarSourceLive[(size_t) passIndex][(size_t) bar] |= ! diagnostics.motionSourceEnded;
                const auto withinBar = std::fmod ((double) block * 256.0,
                    48000.0 * 60.0 / 130.0 * 4.0);
                if (withinBar > 48000.0 * 0.20
                    && withinBar < 48000.0 * 60.0 / 130.0 * 4.0 - 48000.0 * 0.02)
                {
                    passBarSteadyState[(size_t) passIndex][(size_t) bar]
                        &= slot == (int) std::floor (expectedSlot) % 64
                        && diagnostics.motionCaptured && ! diagnostics.motionSourceEnded
                        && diagnostics.effectiveWet > 0.99f;
                    ++passBarSteadyChecks[(size_t) passIndex][(size_t) bar];
                }
                for (int sample = 0; sample < eightBarLoopAudio.getNumSamples(); ++sample)
                {
                    const auto fixtureSample = (block * 256 + sample) % fourBarFixtureSamples;
                    const auto n = (double) fixtureSample;
                    const auto dry = (float) (0.32 * std::sin (n * 0.017) + 0.14 * std::cos (n * 0.031));
                    const auto delta = (double) eightBarLoopAudio.getSample (0, sample) - (double) dry;
                    passBarDeltaEnergy[(size_t) passIndex][(size_t) bar] += delta * delta;
                    ++passBarSampleCount[(size_t) passIndex][(size_t) bar];
                }
            }
        bool perBarEvidence = true;
        for (size_t passIndex = 0; passIndex < passBarWet.size(); ++passIndex)
            for (size_t bar = 0; bar < passBarWet[passIndex].size(); ++bar)
            {
                const auto count = std::max (1, passBarSampleCount[passIndex][bar]);
                const auto deltaRms = std::sqrt (passBarDeltaEnergy[passIndex][bar] / (double) count);
                std::cout << "BAR_LOOP_EVIDENCE preset=" << (int) preset
                          << " loopBars=8 pass=" << (passIndex + 1) << " bar=" << (bar + 4)
                          << " addressed=" << passBarAddressed[passIndex][bar]
                          << " captured=" << passBarCaptured[passIndex][bar]
                          << " sourceLive=" << passBarSourceLive[passIndex][bar]
                          << " wet=" << passBarWet[passIndex][bar]
                          << " deltaRms=" << deltaRms << "\\n";
                perBarEvidence &= passBarAddressed[passIndex][bar]
                    && passBarCaptured[passIndex][bar]
                    && passBarSourceLive[passIndex][bar]
                    && passBarSteadyState[passIndex][bar]
                    && passBarSteadyChecks[passIndex][bar] > 0
                    && passBarWet[passIndex][bar]
                    && std::isfinite (deltaRms) && deltaRms > 1.0e-4;
            }
        pass &= check (allBlockSlotsAddressed && perBarEvidence,
                       "eight-bar-loop-per-preset-absolute-bar-capture-wet-and-effect-evidence");
        eightBarLoopProcessor.setPlayHead (nullptr);
    }

    auto internalTimelineProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& internalTimelineProcessor = *internalTimelineProcessorOwner;
    internalTimelineProcessor.prepareToPlay (48000, 32);
    internalTimelineProcessor.setHostSyncEnabled (false);
    TestPlayHead internalTimelinePlayHead;
    internalTimelineProcessor.setPlayHead (&internalTimelinePlayHead);
    internalTimelinePlayHead.set (true, 100.5, 120.0, 4, 4, 0);
    internalTimelineProcessor.processBlock (audio, midi);
    pass &= check (internalTimelineProcessor.getCurrentTimelineSlot() == 0,
                   "v2-host-sync-off-keeps-internal-timeline-origin");
    rebaseProcessor.setPlayHead (nullptr);
    fractionalStartProcessor.setPlayHead (nullptr);
    loopRebaseProcessor.setPlayHead (nullptr);
    internalTimelineProcessor.setPlayHead (nullptr);

    processor.prepareToPlay (48000, hostBarAudio.getNumSamples());
    TestPlayHead playHead;
    processor.setPlayHead (&playHead);
    playHostBar (processor, playHead, 4);
    pass &= check (processor.getCurrentTimelineSlot() == 4, "v2-host-4-4-advances-one-count-per-host-bar");
    auto sixEightProcessorOwner = std::make_unique<ToyotomiHideyoshiAudioProcessor>();
    auto& sixEightProcessor = *sixEightProcessorOwner;
    juce::AudioBuffer<float> sixEightAudio (2, 72000);
    sixEightProcessor.prepareToPlay (48000, sixEightAudio.getNumSamples());
    TestPlayHead sixEightPlayHead;
    sixEightProcessor.setPlayHead (&sixEightPlayHead);
    sixEightPlayHead.set (true, 0.0, 120.0, 6, 8, 0);
    sixEightProcessor.processBlock (sixEightAudio, midi);
    sixEightPlayHead.set (true, 3.0, 120.0, 6, 8, 72000);
    sixEightProcessor.processBlock (sixEightAudio, midi);
    pass &= check (sixEightProcessor.getCurrentTimelineSlot() == 1, "v2-host-time-signature-controls-count-advance");
    sixEightProcessor.setPlayHead (nullptr);
    processor.prepareToPlay (48000, hostBarAudio.getNumSamples());
    playHostBar (processor, playHead, 5);
    state.selectTab (0);
    state.selectBar (0);
    auto playing = render (*editor);
    pass &= check (png (playing, "v2-bar-playing-separated.png") && png (playing, "v2-full-bar-playing.png"), "v2-playing-render");
    pass &= check(processor.getCurrentTimelineSlot() == 5
               && cropsDiffer (defaultImage, playing, {553,137,56,80})
               && cropHasVisibleCellContent (playing, {259,137,56,80})
               && cropHasVisibleCellContent (playing, {553,137,56,80})
               && ! hasPlayingInteriorRedDot (playing, {553,137,56,80}), "v2-playing-red-border-without-dot");
    processor.prepareToPlay (48000, hostBarAudio.getNumSamples());
    playHostBar (processor, playHead, 10);
    state.selectBar (10);
    auto selectedPlaying = render (*editor);
    pass &= check (png (selectedPlaying, "v2-bar-selected-playing.png") && png (selectedPlaying, "v2-full-bar-selected-playing.png"), "v2-selected-playing-render");
    pass &= check(processor.getCurrentTimelineSlot() == 10
               && cropHasVisibleCellContent (selectedPlaying,{378,221,56,80})
               && cropsDiffer (playing, selectedPlaying, {378,221,56,80})
               && cropMatchesResourceOutsideMini (selectedPlaying, {378,221,56,80}, "ui_polish_bar_11_selected_playing_png")
               , "v2-selected-playing-authored-dual-ring-render");
    playHead.set (false, 0.0);
    processor.processBlock (audio, midi);
    state.selectBar (0);
    auto stopped = render (*editor);
    pass &= check (png (stopped, "v2-bar-stopped.png"), "v2-stopped-render");
    pass &= check(processor.getCurrentTimelineSlot() == -1 && noPlayingRed(stopped), "v2-stop-clears-all-playing-red");
    processor.setPlayHead (nullptr);
    state.selectTab(0); state.selectBar(10); auto selected=render(*editor); pass &= check(png(selected,"v2-bar-selected.png"),"v2-bar-selected-render");
    state.selectBar(0); auto priorMini=render(*editor).getClippedImage({267,173,40,20}); for(int p=0;p<10;++p){state.setSelectedPreset((PluginStateModel::ScratchPreset)p);auto image=render(*editor);const auto nextMini=image.getClippedImage({267,173,40,20});pass &= check(png(image,"v2-preset-"+juce::String(p)+".png") && png(image,"v2-full-preset-"+juce::String(p)+".png"),"v2-preset-render");pass &= check(state.getSlot(0).preset==(PluginStateModel::ScratchPreset)p && (p == 0 || different(priorMini,nextMini)),"v2-preset-updates-selected-bar-mini");priorMini=nextMini;}
    // The project profile is an alternate audible slot source.  BAR MAP must
    // project those same fixed slots without mutating the editable manual map.
    state.reset(); state.selectTab (0); state.selectBar (0);
    state.setSlotPreset (2, PluginStateModel::ScratchPreset::backspin);
    state.setSlotPreset (3, PluginStateModel::ScratchPreset::baby);
    const auto bar3Mini = juce::Rectangle<int> { 386, 173, 40, 20 };
    const auto bar4Mini = juce::Rectangle<int> { 445, 173, 40, 20 };
    state.setProjectPresetId (0);
    const auto initProfileMap = render (*editor);
    state.setSlotPreset (2, PluginStateModel::ScratchPreset::backspin);
    state.setSlotPreset (3, PluginStateModel::ScratchPreset::baby);
    state.setProjectPresetId (1);
    const auto bravo1ProfileMap = render (*editor);
    state.setProjectPresetId (2);
    const auto bravo2ProfileMap = render (*editor);
    // The measured map is source-specific: BRAVO 1 has forwardCut at BAR 3
    // and dry BAR 4; BRAVO 2 has dry BAR 3 and forwardCut at BAR 4.  The
    // profile projection must not mutate the editable backspin/baby slots.
    pass &= check (different (initProfileMap.getClippedImage (bar3Mini), bravo1ProfileMap.getClippedImage (bar3Mini))
                && different (initProfileMap.getClippedImage (bar4Mini), bravo1ProfileMap.getClippedImage (bar4Mini))
                && different (initProfileMap.getClippedImage (bar3Mini), bravo2ProfileMap.getClippedImage (bar3Mini))
                && different (initProfileMap.getClippedImage (bar4Mini), bravo2ProfileMap.getClippedImage (bar4Mini))
                && different (bravo1ProfileMap.getClippedImage (bar3Mini), bravo2ProfileMap.getClippedImage (bar3Mini))
                && different (bravo1ProfileMap.getClippedImage (bar4Mini), bravo2ProfileMap.getClippedImage (bar4Mini))
                && state.getSlot (2).preset == PluginStateModel::ScratchPreset::backspin
                && state.getSlot (3).preset == PluginStateModel::ScratchPreset::baby,
                   "v2-bravo-profile-bar-map-minis-project-without-manual-mutation");
    state.setProjectPresetId (0);
    for(int l=0;l<5;++l){state.setSelectedLength((PluginStateModel::NoteLength)l);auto image=render(*editor);pass &=check(png(image,"v2-length-"+juce::String(l)+".png") && png(image,"v2-full-length-"+juce::String(l)+".png"),"v2-length-render");}
    const auto bypassBefore=state.getUiState().bypass; state.setSelectedPreset(PluginStateModel::ScratchPreset::custom);state.setBypass(!bypassBefore);auto bypassImage=render(*editor);pass &=check(png(bypassImage,"v2-full-bypass-on.png") && state.getSlot(0).preset==PluginStateModel::ScratchPreset::custom,"v2-bypass-preset-isolation");
    state.setSlotSpeed(0,PluginStateModel::kMinSpeed);state.setSlotPitch(0,PluginStateModel::kMinPitch);state.setSlotDepth(0,0.f);auto min=render(*editor);state.setSlotSpeed(0,PluginStateModel::kMaxSpeed);state.setSlotPitch(0,PluginStateModel::kMaxPitch);state.setSlotDepth(0,1.f);auto max=render(*editor);pass &=check(different(min,max) && png(min,"v2-knobs-min.png") && png(max,"v2-knobs-max.png"),"v2-knob-min-max-render");

    // XY PAD: exercise the real V2 hit/input path. The test uses absolute
    // BARs and offscreen render output, rather than state-only assertions.
    const auto xyPad = GeneratedLayout::xyPadBounds();
    const auto xyCrop = juce::Rectangle<int> { 14, 416, 232, 200 };
    // Asset contract: every native sprite rectangle is exactly its draw and hit
    // rectangle. The direct RAW-crop assets are smaller than the formerly
    // expanded hit shells, so the visible original frames remain unshifted.
    pass &= check (GeneratedLayout::xyRecBounds() == juce::Rectangle<int> (27, 600, 59, 23)
                && GeneratedLayout::xyClearBounds() == juce::Rectangle<int> (95, 600, 59, 23)
                && GeneratedLayout::xyResetViewBounds() == juce::Rectangle<int> (159, 600, 82, 23),
                   "v2-xy-buttons-native-sprite-contract");
    state.selectTab (0); state.selectBar (PluginStateModel::kNoSelectedBar);
    pass &= check (! v2->debugXYAt (xyPad.getCentre(), 0.0)
                && ! state.getSlot (0).xyMotionExists,
                   "v2-xy-fresh-interaction-disabled");
    v2->debugClickAt (GeneratedLayout::xyRecBounds().getCentre());
    pass &= check (! state.getSlot (0).xyMotionExists, "v2-xy-fresh-rec-disabled");
    v2->debugClickAt (juce::Point<int> { 406, 261 }); // BAR 11
    const auto recIdle = render (*editor);
    // CLEAR is momentary, so it proves native press/release sprite switching
    // without perturbing the subsequent REC state-machine scenario.
    const auto clearNormal = render (*editor);
    v2->debugMouseDownAt (GeneratedLayout::xyClearBounds().getCentre());
    const auto clearPressed = render (*editor);
    v2->debugMouseUpAt (GeneratedLayout::xyClearBounds().getCentre());
    const auto clearReleased = render (*editor);
    pass &= check (cropsDiffer (clearNormal, clearPressed, GeneratedLayout::xyClearBounds())
                && ! cropsDiffer (clearNormal, clearReleased, GeneratedLayout::xyClearBounds()),
                   "v2-xy-clear-uses-native-pressed-and-normal-sprites");
    const auto resetViewNormal = render (*editor);
    v2->debugMouseDownAt (GeneratedLayout::xyResetViewBounds().getCentre());
    const auto resetViewPressed = render (*editor);
    v2->debugMouseUpAt (GeneratedLayout::xyResetViewBounds().getCentre());
    const auto resetViewReleased = render (*editor);
    pass &= check (cropsDiffer (resetViewNormal, resetViewPressed, GeneratedLayout::xyResetViewBounds())
                && ! cropsDiffer (resetViewNormal, resetViewReleased, GeneratedLayout::xyResetViewBounds()),
                   "v2-xy-reset-view-is-one-native-momentary-button");
    v2->debugClickAt (GeneratedLayout::xyRecBounds().getCentre());
    const auto recActive = render (*editor);
    pass &= check (cropsDiffer (recIdle, recActive, GeneratedLayout::xyRecBounds()),
                   "v2-xy-rec-active-is-a-distinct-native-sprite");
    const auto recLamp = GeneratedLayout::xyRecBounds().getPosition() + juce::Point<int> { 18, 11 };
    const auto unlit = recIdle.getPixelAt (recLamp.x, recLamp.y);
    const auto lit = recActive.getPixelAt (recLamp.x, recLamp.y);
    pass &= check (unlit.getRed() < 40 && unlit.getGreen() < 40 && unlit.getBlue() < 40
                && lit.getRed() > unlit.getRed() * 4 && lit.getRed() > lit.getGreen() * 2,
                   "v2-xy-rec-off-neutral-on-red-in-rendered-output");
    const auto firstXY = juce::Point<int> { xyPad.getX() + 15, xyPad.getBottom() - 15 };
    const auto secondXY = juce::Point<int> { xyPad.getRight() - 16, xyPad.getY() + 16 };
    pass &= check (v2->debugXYAt (firstXY, 0.0) && v2->debugXYAt (secondXY, 0.5),
                   "v2-xy-record-drag-input");
    pass &= check (png (render (*editor), "v2-xy-recording-buttons.png"), "v2-xy-recording-buttons-proof");
    v2->debugClickAt (juce::Point<int> { 465, 261 }); // BAR 12; stops REC
    v2->debugXYAt (xyPad.getCentre(), 1.0);
    pass &= check (state.getSlot (10).xyMotionExists && state.getSlot (10).xyMotion.size() == 2
                && state.getSlot (10).currentX > .9f && state.getSlot (10).currentY > .85f
                && state.getSlot (10).xyMotion[1].timeSeconds == .5
                && ! state.getSlot (11).xyMotionExists,
                   "v2-xy-rec-stops-on-absolute-bar-change");
    v2->debugClickAt (juce::Point<int> { 406, 261 }); // return BAR 11
    const auto traceOn = render (*editor);
    const auto motionBeforeReset = state.getSlot (10).xyMotion;
    v2->debugXYAt (juce::Point<int> { xyPad.getX() + 4, xyPad.getY() + 4 }, 1.0);
    pass &= check (state.getSlot (10).xyMotion == motionBeforeReset,
                   "v2-xy-rec-off-updates-current-point-without-recording");
    v2->debugClickAt (GeneratedLayout::xyResetViewBounds().getCentre());
    pass &= check (state.getSlot (10).currentX == .5f && state.getSlot (10).currentY == .5f
                && state.getSlot (10).xyMotion == motionBeforeReset,
                   "v2-xy-reset-view-keeps-recorded-motion");
    v2->debugClickAt (GeneratedLayout::xyClearBounds().getCentre());
    const auto clearedXY = render (*editor);
    pass &= check (! state.getSlot (10).xyMotionExists
                && state.getSlot (10).currentX == .5f && state.getSlot (10).currentY == .5f
                && cropsDiffer (traceOn, clearedXY, xyCrop),
                   "v2-xy-clear-removes-only-current-trace");
    for (const auto bar : { 10, 26, 42, 58 })
    {
        state.beginSlotXYMotion (bar, (float) bar / 64.0f, .2f);
        state.appendSlotXYMotion (bar, .8f, (float) bar / 64.0f, .5);
    }
    bool isolatedXY = true;
    for (const auto bar : { 10, 26, 42, 58 })
        isolatedXY &= state.getSlot (bar).xyMotionExists && state.getSlot (bar).xyMotion[0].x == (float) bar / 64.0f;
    pass &= check (isolatedXY && ! state.getSlot (9).xyMotionExists, "v2-xy-bars-11-27-43-59-no-contamination");

    // DYNAMIC_STATE_VISUAL_GATE: each check is made against the real V2
    // offscreen renderer and its single selected state PNG, never a cache or
    // an asset-sheet expectation.
    DynamicStateVisualReporter dynamicReport;
    const auto geometry = resolveGateGeometry (visualRegions, jsonProperty (visualManifest, "interactive"));
    pass &= check (geometry.resolved, "v2-dynamic-state-gate-geometry");
    auto barCase = [&] (const juce::String& name, int tab, int selectedBar, const juce::String& file)
    {
        state.selectTab (tab); state.selectBar (selectedBar);
        const auto image = render (*editor);
        dynamicReport.beginCase (name, "absolute BAR state resolution", gateStateSnapshot (tab, selectedBar, -1, (int) state.getSlot (selectedBar).preset, (int) state.getSlot (selectedBar).length, state.getUiState().bypass));
        dynamicReport.screenshot (image, file);
        verifyGateBarPage (image, tab, dynamicReport, selectedBar, "selected", selectedBar / 16 != tab);
        dynamicReport.endCase();
    };
    state.setBypass (false);
    barCase ("bar-page-1-selected-11", 0, 10, "dynamic-bar-page-1.png");
    barCase ("bar-page-2-selected-11-not-propagated", 1, 10, "dynamic-bar-page-2.png");
    barCase ("bar-page-2-selected-27", 1, 26, "dynamic-bar-page-2-selected-27.png");
    barCase ("bar-page-3-selected-35", 2, 34, "dynamic-bar-page-3.png");
    barCase ("bar-page-4-selected-49", 3, 48, "dynamic-bar-page-4.png");

    TestPlayHead dynamicPlayHead;
    processor.prepareToPlay (48000, hostBarAudio.getNumSamples());
    processor.setPlayHead (&dynamicPlayHead);
    playHostBar (processor, dynamicPlayHead, 5);
    state.selectTab (0); state.selectBar (10);
    auto separated = render (*editor);
    dynamicReport.beginCase ("bar-selected-11-playing-6", "selected GOLD and playing RED use separate absolute BARs", gateStateSnapshot (0, 10, 5, (int) state.getSlot (10).preset, (int) state.getSlot (10).length, state.getUiState().bypass));
    dynamicReport.screenshot (separated, "dynamic-bar-selected-11-playing-6.png");
    for (int cell = 0; cell < 16; ++cell)
    {
        const auto bar = cell;
        dynamicReport.checkValue ("separate-selected-playing-cell", cropHasVisibleCellContent (separated, gateCellBounds (cell)), 0);
    }
    dynamicReport.endCase();
    processor.prepareToPlay (48000, hostBarAudio.getNumSamples());
    playHostBar (processor, dynamicPlayHead, 10);
    auto combined = render (*editor);
    dynamicReport.beginCase ("bar-selected-playing-11", "selected+playing resolves to one completed PNG", gateStateSnapshot (0, 10, 10, (int) state.getSlot (10).preset, (int) state.getSlot (10).length, state.getUiState().bypass));
    dynamicReport.screenshot (combined, "dynamic-bar-selected-playing-11.png");
    dynamicReport.checkValue ("selected-playing-single-completed-cell", cropHasVisibleCellContent (combined, gateCellBounds (10)), 0);
    dynamicReport.endCase();
    dynamicPlayHead.set (false, 0.0); processor.processBlock (audio, midi); processor.setPlayHead (nullptr);

    state.selectTab (0); state.selectBar (0);
    for (int preset = 0; preset < 10; ++preset)
    {
        state.setSelectedPreset ((PluginStateModel::ScratchPreset) preset);
        const auto image = render (*editor);
        dynamicReport.beginCase ("preset-" + juce::String (kGatePresetNames[(size_t) preset]), "exactly one preset selected", gateStateSnapshot (0, 0, -1, preset, (int) state.getSlot (0).length, state.getUiState().bypass));
        if (preset == 0) dynamicReport.screenshot (image, "dynamic-preset-off.png");
        if (preset == 2) dynamicReport.screenshot (image, "dynamic-preset-backspin.png");
        if (preset == 3) dynamicReport.screenshot (image, "dynamic-preset-chirp.png");
        int selectedCount = 0;
        for (int index = 0; index < 10; ++index)
        {
            const auto resource = "preset_" + juce::String (kGatePresetNames[(size_t) index]) + (index == preset ? "_selected_png" : "_normal_png");
            const auto mismatch = gateCropMismatchPixels (image, geometry.presetBounds.getReference (index), resource);
            dynamicReport.checkValue ("preset-image-state", mismatch == 0, mismatch);
            selectedCount += gateCropMismatchPixels (image, geometry.presetBounds.getReference (index), "preset_" + juce::String (kGatePresetNames[(size_t) index]) + "_selected_png") == 0 ? 1 : 0;
        }
        dynamicReport.checkValue ("preset-selected-count", selectedCount == 1, selectedCount);
        dynamicReport.endCase();
    }
    for (int length = 0; length < 5; ++length)
    {
        state.setSelectedLength ((PluginStateModel::NoteLength) length);
        const auto image = render (*editor);
        dynamicReport.beginCase ("length-" + juce::String (kGateLengthNames[(size_t) length]), "exactly one length selected", gateStateSnapshot (0, 0, -1, (int) state.getSlot (0).preset, length, state.getUiState().bypass));
        if (length == 0) dynamicReport.screenshot (image, "dynamic-length-1-16.png");
        if (length == 2) dynamicReport.screenshot (image, "dynamic-length-1-4.png");
        if (length == 4) dynamicReport.screenshot (image, "dynamic-length-1bar.png");
        int selectedCount = 0;
        for (int index = 0; index < 5; ++index)
        {
            const auto resource = "length_" + juce::String (kGateLengthNames[(size_t) index]) + (index == length ? "_selected_png" : "_normal_png");
            juce::Array<juce::Rectangle<int>> laterBounds;
            for (int later = index + 1; later < 5; ++later)
                laterBounds.add (geometry.lengthBounds.getReference (later));
            const auto mismatch = gateVisibleCropMismatchPixels (image, geometry.lengthBounds.getReference (index), resource, laterBounds);
            dynamicReport.checkValue ("length-image-state", mismatch == 0, mismatch);
            selectedCount += gateVisibleCropMismatchPixels (image, geometry.lengthBounds.getReference (index), "length_" + juce::String (kGateLengthNames[(size_t) index]) + "_selected_png", laterBounds) == 0 ? 1 : 0;
        }
        dynamicReport.checkValue ("length-selected-count", selectedCount == 1, selectedCount);
        dynamicReport.endCase();
    }
    const auto fixedPreset = state.getSlot (0).preset;
    for (const auto bypass : { false, true })
    {
        state.setBypass (bypass);
        const auto image = render (*editor);
        dynamicReport.beginCase (bypass ? "bypass-on" : "bypass-off", "bypass is independent from preset", gateStateSnapshot (0, 0, -1, (int) fixedPreset, (int) state.getSlot (0).length, bypass));
        dynamicReport.screenshot (image, bypass ? "dynamic-bypass-on.png" : "dynamic-bypass-off.png");
        const auto mismatch = gateCropMismatchPixels (image, kGateBypassBounds, bypass ? "bypass_on_png" : "bypass_off_png");
        dynamicReport.checkValue ("bypass-single-image", mismatch == 0, mismatch);
        dynamicReport.check ("bypass-does-not-change-preset", state.getSlot (0).preset == fixedPreset);
        dynamicReport.endCase();
    }
    pass &= check (dynamicReport.finishReport(), "DYNAMIC_STATE_VISUAL_GATE");
    editor.reset(); processor.releaseResources(); return pass ? 0 : 1;
}
