#pragma once

#include <JuceHeader.h>
#include <array>
#include <cstdint>
#include <functional>
#include <vector>

// Phase 1 timeline state. One BAR MAP cell is one independent timeline slot.
class PluginStateModel final
{
public:
    static constexpr int kNumBars = 64, kMaxMotionPoints = 256;
    static constexpr int kNoSelectedBar = -1;
    static constexpr int kLegacyCustomEffectId = -1;
    static constexpr int kBravoStairCustomEffectId = 1;
    enum class ScratchPreset { off, forwardCut, backspin, chirp, baby, transform, drag, zigzag, tapeBrake, custom };
    enum class NoteLength { sixteenth, eighth, quarter, half, oneBar };
    enum class ProjectPresetRoute { preset, fixedBravoStair, customBravoStair };

    struct MotionPoint
    {
        float x = 0.0f, y = 0.0f; double timeSeconds = 0.0;
        bool operator== (const MotionPoint& other) const noexcept
        {
            return x == other.x && y == other.y && timeSeconds == other.timeSeconds;
        }
    };
    struct TimelineSlot
    {
        ScratchPreset preset = ScratchPreset::off;
        // A freshly assigned preset should be audible without first adjusting
        // LENGTH or DEPTH. Restored projects retain their serialized values.
        NoteLength length = NoteLength::oneBar;
        float speed = 1.0f, pitch = 0.0f, depth = 1.0f;
        bool customMotion = false;
        std::vector<MotionPoint> motion;
        // XY PAD data is independent from the existing preset/custom motion.
        float currentX = 0.5f, currentY = 0.5f;
        bool xyMotionExists = false;
        double xyMotionDurationSeconds = 0.0;
        std::vector<MotionPoint> xyMotion;
        // Backward-compatible custom effect identifier. Menus use this to
        // distinguish LEGACY_CUSTOM (default, no ID) from newer variants.
        int customEffectId = kLegacyCustomEffectId;
        ProjectPresetRoute projectPresetRoute = ProjectPresetRoute::preset;
    };
    struct ProjectPresetBarOverride
    {
        bool present = false;
        TimelineSlot slot;
    };
    struct UiState
    {
        // selectedTab is only the visible 16-BAR page.  TAB highlight belongs
        // to the editor instance, never to project state.
        int selectedTab = 0, selectedBar = kNoSelectedBar;
        bool bypass = false, hostSync = true;
        double internalBpm = 120.0;
        int internalTimeSigNumerator = 4, internalTimeSigDenominator = 4;
        int projectPresetId = 0;
    };

    PluginStateModel();
    const TimelineSlot& getSlot (int bar) const noexcept;
    UiState getUiState() const noexcept { return ui; }
    static bool hasSelectedBar (int bar) noexcept { return bar >= 0 && bar < kNumBars; }
    // Called only by non-realtime state mutation/restore paths. The processor
    // converts this into an atomic fixed DSP snapshot; processBlock never
    // traverses TimelineSlot or its vectors.
    void setDspSlotChangedCallback (std::function<void (int, const TimelineSlot&)>);
    void setDspXYMotionChangedCallback (std::function<void (int, const std::vector<MotionPoint>&, uint32_t)>);
    void setDspTimingChangedCallback (std::function<void (const UiState&)>);

    void selectTab (int); // view page only
    void selectBar (int);
    void setBypass (bool);
    void setHostSync (bool);
    void setInternalBpm (double);
    void setInternalTimeSignature (int numerator, int denominator);
    void setProjectPresetId (int);
    static juce::String projectPresetText (int presetId) noexcept;
    bool hasProjectPresetBarOverride (int profileId, int bar) const noexcept;
    const ProjectPresetBarOverride& getProjectPresetBarOverride (int profileId, int bar) const noexcept;
    bool setProjectPresetBarOverride (int profileId, int bar, const TimelineSlot& slot);
    bool clearProjectPresetBarOverride (int profileId, int bar);
    uint64_t getProjectPresetEditGeneration() const noexcept { return projectPresetEditGeneration; }
    void setSlotPreset (int, ScratchPreset);
    // Set a per-BAR custom effect ID: only legacy -1 or BRAVO stair ID 1 accepted.
    // Non-CUSTOM preset assignment clears the ID; effect assignment preserves motion/XY.
    bool setSlotCustomEffectId (int bar, int customEffectId);
    void setSlotLength (int, NoteLength);
    void setSlotSpeed (int, float);
    void setSlotPitch (int, float);
    void setSlotDepth (int, float);
    void setSlotMotion (int, const std::vector<MotionPoint>&);
    void clearSlotMotion (int);
    void resetSlot (int);

    void setSelectedPreset (ScratchPreset);
    void setSelectedLength (NoteLength);
    void setSelectedSpeed (float);
    void setSelectedPitch (float);
    void setSelectedDepth (float);
    void setSelectedMotion (const std::vector<MotionPoint>&);
    void clearSelectedMotion();
    void resetSelectedSlot();

    void setSlotXYPosition (int, float x, float y);
    void beginSlotXYMotion (int, float x, float y);
    void appendSlotXYMotion (int, float x, float y, double elapsedSeconds);
    void clearSlotXYMotion (int);
    void resetSlotXYPosition (int);
    void setSelectedXYPosition (float x, float y);
    void beginSelectedXYMotion (float x, float y);
    void appendSelectedXYMotion (float x, float y, double elapsedSeconds);
    void clearSelectedBarXYMotion();
    void resetSelectedBarXYPosition();

    juce::ValueTree toValueTree() const;
    bool fromValueTree (const juce::ValueTree&);
    void reset();

    static constexpr float kMinSpeed = 0.25f, kMaxSpeed = 4.0f, kMinPitch = -12.0f, kMaxPitch = 12.0f;
    static constexpr double kMinInternalBpm = 20.0, kMaxInternalBpm = 300.0;

private:
    static int barIndex (int) noexcept;
    static float finiteClamp (float, float, float, float) noexcept;
    static std::vector<MotionPoint> sanitiseMotion (const std::vector<MotionPoint>&);
    static std::vector<MotionPoint> sanitiseXYMotion (const std::vector<MotionPoint>&);
    static std::vector<MotionPoint> presetMotion (ScratchPreset);
    static void readSlot (const juce::ValueTree&, TimelineSlot&);
    void notifyDspSlotChanged (int);
    void notifyDspXYMotionChanged (int);
    void notifyAllDspSlotsChanged();
    void notifyAllDspXYMotionsChanged();
    void notifyDspTimingChanged();
    TimelineSlot& mutableSlot (int) noexcept;

    std::array<TimelineSlot, kNumBars> slots {};
    std::array<std::array<ProjectPresetBarOverride, kNumBars>, 3> projectPresetOverrides {};
    uint64_t projectPresetEditGeneration = 0;
    UiState ui {};
    TimelineSlot fallback {};
    std::function<void (int, const TimelineSlot&)> dspSlotChanged;
    std::function<void (int, const std::vector<MotionPoint>&, uint32_t)> dspXYMotionChanged;
    std::function<void (const UiState&)> dspTimingChanged;
    std::array<uint32_t, kNumBars> xyDspRevisions {};
};
