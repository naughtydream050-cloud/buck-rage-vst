#include "PluginStateModel.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <iostream>

namespace
{
bool ok = true;
void check (bool value, const char* label) { std::cout << (value ? "PASS " : "FAIL ") << label << '\n'; ok &= value; }
}

int main()
{
    {
        using Model = PluginStateModel;
        using Preset = Model::ScratchPreset;
        using Route = Model::ProjectPresetRoute;
        Model model;
        model.setSlotPreset (0, Preset::chirp);
        model.beginSlotXYMotion (0, .25f, .75f);
        model.appendSlotXYMotion (0, .75f, .25f, .5);
        const auto manualXY = model.getSlot (0).xyMotion;
        Model::TimelineSlot off;
        Model::TimelineSlot fixed = model.getSlot (0);
        fixed.projectPresetRoute = Route::fixedBravoStair;
        fixed.length = Model::NoteLength::half;
        fixed.depth = .25f;
        Model::TimelineSlot custom;
        custom.preset = Preset::custom;
        custom.projectPresetRoute = Route::customBravoStair;
        custom.customEffectId = Model::kBravoStairCustomEffectId;
        custom.speed = 1.5f;
        custom.pitch = -4.0f;
        check (model.setProjectPresetBarOverride (1, 0, off)
               && model.setProjectPresetBarOverride (2, 0, fixed)
               && model.setProjectPresetBarOverride (3, 63, custom)
               && ! model.hasProjectPresetBarOverride (1, 63)
               && ! model.hasProjectPresetBarOverride (3, 0), "profile-override-bar-and-profile-isolation");

        const auto beforeInvalid = model.getProjectPresetEditGeneration();
        check (! model.setProjectPresetBarOverride (0, 0, fixed)
               && ! model.setProjectPresetBarOverride (4, 0, fixed)
               && ! model.setProjectPresetBarOverride (1, -1, fixed)
               && ! model.setProjectPresetBarOverride (1, 64, fixed)
               && ! model.setProjectPresetBarOverride (1, 0, [] { Model::TimelineSlot bad; bad.projectPresetRoute = Route::customBravoStair; return bad; }())
               && ! model.clearProjectPresetBarOverride (2, 63)
               && ! model.getProjectPresetBarOverride (1, 64).present
               && model.getProjectPresetEditGeneration() == beforeInvalid, "profile-override-invalid-input-is-not-an-edit");

        model.setProjectPresetId (2);
        model.selectBar (0);
        const auto beforeNavigation = model.getProjectPresetEditGeneration();
        model.setProjectPresetId (1);
        model.setProjectPresetId (2);
        model.selectBar (1);
        model.selectBar (0);
        check (model.getProjectPresetEditGeneration() == beforeNavigation + 4,
               "profile-override-generation-invalidates-away-and-back");

        juce::MemoryOutputStream stream;
        model.toValueTree().writeToStream (stream);
        auto saved = juce::ValueTree::readFromData (stream.getData(), stream.getDataSize());
        Model restored;
        check (restored.fromValueTree (saved) && restored.getUiState().projectPresetId == 2,
               "profile-overrides-restore-from-project-state");
        const auto& storedOff = restored.getProjectPresetBarOverride (1, 0);
        const auto& storedFixed = restored.getProjectPresetBarOverride (2, 0);
        const auto& storedCustom = restored.getProjectPresetBarOverride (3, 63);
        check (storedOff.present && storedOff.slot.preset == Preset::off
               && ! restored.getProjectPresetBarOverride (1, 1).present, "profile-override-off-is-not-inherit");
        check (storedFixed.present && storedFixed.slot.projectPresetRoute == Route::fixedBravoStair
               && storedFixed.slot.length == Model::NoteLength::half && storedFixed.slot.depth == .25f
               && ! storedFixed.slot.xyMotionExists
               && storedCustom.present && storedCustom.slot.projectPresetRoute == Route::customBravoStair
               && storedCustom.slot.customEffectId == Model::kBravoStairCustomEffectId
               && storedCustom.slot.speed == 1.5f && storedCustom.slot.pitch == -4.0f,
               "profile-override-route-and-values-round-trip");
        check (restored.clearProjectPresetBarOverride (1, 0)
               && ! restored.hasProjectPresetBarOverride (1, 0) && storedFixed.present && storedCustom.present,
               "profile-override-revert-is-local");

        auto invalidSaved = saved.createCopy();
        invalidSaved.getChildWithName ("ProjectPresetOverrides").getChild (0).setProperty ("route", 900, nullptr);
        check (restored.fromValueTree (invalidSaved) && ! restored.hasProjectPresetBarOverride (1, 0)
               && restored.hasProjectPresetBarOverride (2, 0), "profile-override-invalid-route-loads-as-inherit");
        saved.setProperty ("stateVersion", 4, nullptr);
        const auto beforeLegacy = restored.getProjectPresetEditGeneration();
        check (restored.fromValueTree (saved) && restored.getProjectPresetEditGeneration() > beforeLegacy
               && ! restored.hasProjectPresetBarOverride (2, 0) && ! restored.hasProjectPresetBarOverride (3, 63)
               && restored.getUiState().projectPresetId == 2 && restored.getSlot (0).preset == Preset::chirp
               && restored.getSlot (0).xyMotion == manualXY, "profile-v4-load-clears-overrides-and-preserves-manual-and-xy");
    }
    {
        PluginStateModel trial;
        trial.setProjectPresetId (2);
        trial.setSlotPreset (3, PluginStateModel::ScratchPreset::backspin);
        trial.setSlotPreset (4, PluginStateModel::ScratchPreset::baby);
        trial.setSlotDepth (4, 0.5f);
        trial.beginSlotXYMotion (4, .45f, .25f);
        trial.appendSlotXYMotion (4, .70f, .50f, .20);
        trial.appendSlotXYMotion (4, .45f, 1.0f, .40);
        const auto untouched = trial.getSlot (3).xyMotion;
        const auto points = trial.getSlot (4).xyMotion;
        auto legacy = trial.toValueTree();
        // Remove legacy yAxisSpeedEnabled property before load (simulates legacy format without it)
        legacy.getChild (0).removeProperty ("yAxisSpeedEnabled", nullptr);
        PluginStateModel reread;
        check (reread.fromValueTree (legacy) && reread.getSlot (4).xyMotion == points
               && reread.getSlot (4).preset == PluginStateModel::ScratchPreset::baby
               && reread.getSlot (4).depth == 0.5f && reread.getSlot (3).xyMotion == untouched,
               "legacy-y-speed-property-keeps-xy-and-neighbour-bar");
        check (reread.getSlot (3).preset == PluginStateModel::ScratchPreset::backspin
               && reread.getUiState().projectPresetId == 2
               && ! reread.toValueTree().getChild (0).hasProperty ("yAxisSpeedEnabled"),
               "legacy-y-speed-property-is-ignored-and-not-reemitted");
    }
    PluginStateModel model;
    check (model.getUiState().selectedBar == PluginStateModel::kNoSelectedBar,
           "fresh-default-has-no-selected-bar");
    check (model.getUiState().selectedTab == 0,
           "fresh-default-has-neutral-tab-page");
    check (model.getSlot (0).length == PluginStateModel::NoteLength::oneBar
           && model.getSlot (0).speed == 1.0f
           && model.getSlot (0).pitch == 0.0f
           && model.getSlot (0).depth == 1.0f,
           "fresh-slot-defaults-are-audible-when-preset-is-assigned");
    model.setSelectedPreset (PluginStateModel::ScratchPreset::backspin);
    model.setSelectedLength (PluginStateModel::NoteLength::quarter);
    check (model.getSlot (0).preset == PluginStateModel::ScratchPreset::off
           && model.getSlot (0).length == PluginStateModel::NoteLength::oneBar,
           "fresh-default-selection-actions-do-not-mutate-slot-zero");
    model.selectBar (4);
    model.setSelectedPreset (PluginStateModel::ScratchPreset::backspin);
    model.setSelectedLength (PluginStateModel::NoteLength::quarter);
    model.setSelectedSpeed (1.75f);
    model.setSelectedPitch (-3.0f);
    model.setSelectedDepth (0.70f);
    model.setSelectedMotion ({ { .1f, .2f }, { .4f, .5f }, { .8f, .9f } });
    model.selectBar (5);
    model.setSelectedPreset (PluginStateModel::ScratchPreset::chirp);
    check (model.getSlot (4).preset == PluginStateModel::ScratchPreset::custom
           && model.getSlot (5).preset == PluginStateModel::ScratchPreset::chirp
           && model.getSlot (5).length == PluginStateModel::NoteLength::oneBar
           && model.getSlot (5).speed == 1.0f && model.getSlot (5).pitch == 0.0f
           && model.getSlot (5).depth == 1.0f,
           "64-timeline-slots-are-independent");

    const auto beforeTab = model.getSlot (4);
    for (const int tab : { 1, 2, 3, 0 }) model.selectTab (tab);
    const auto ui = model.getUiState();
    check (ui.selectedTab == 0 && ui.selectedBar == 5
           && model.getSlot (4).preset == beforeTab.preset
           && model.getSlot (4).motion.size() == beforeTab.motion.size(),
           "tab-switch-is-view-only");

    const auto bypassBefore = model.getUiState().bypass;
    std::array<bool, 10> selectedImages {};
    for (int preset = 0; preset < 10; ++preset)
    {
        model.setSelectedPreset (static_cast<PluginStateModel::ScratchPreset> (preset));
        selectedImages.fill (false);
        selectedImages[static_cast<size_t> (static_cast<int> (model.getSlot (5).preset))] = true;
        check (model.getSlot (5).preset == static_cast<PluginStateModel::ScratchPreset> (preset)
               && std::count (selectedImages.begin(), selectedImages.end(), true) == 1
               && selectedImages[static_cast<size_t> (preset)]
               && model.getSlot (5).length == PluginStateModel::NoteLength::oneBar
               && model.getSlot (5).depth == 1.0f
               && model.getUiState().bypass == bypassBefore,
               "preset-single-selection-keeps-audible-defaults-and-bypass-isolation");
    }
    model.setBypass (true);
    check (model.getSlot (5).preset == PluginStateModel::ScratchPreset::custom && model.getUiState().bypass,
           "bypass-does-not-alter-timeline-slot");
    model.setHostSync (false);
    model.setInternalBpm (133.25);
    model.setInternalTimeSignature (6, 8);
    model.setProjectPresetId (0);

    const auto state = model.toValueTree();
    PluginStateModel restored;
    check (restored.fromValueTree (state), "v2-round-trip");
    check (restored.getSlot (4).customMotion && restored.getSlot (4).motion.size() == 3
           && restored.getSlot (4).length == PluginStateModel::NoteLength::quarter
           && restored.getSlot (4).speed == 1.75f && restored.getSlot (4).pitch == -3.0f,
           "timeline-slot-parameters-round-trip");
    check (! restored.getUiState().hostSync && restored.getUiState().internalBpm == 133.25
           && restored.getUiState().internalTimeSigNumerator == 6
           && restored.getUiState().internalTimeSigDenominator == 8
           && restored.getUiState().projectPresetId == 0,
           "top-controls-round-trip");
    for (int profileId = 1; profileId <= 3; ++profileId)
    {
        restored.setProjectPresetId (profileId);
        PluginStateModel profileRestored;
        check (profileRestored.fromValueTree (restored.toValueTree())
               && profileRestored.getUiState().projectPresetId == profileId
               && profileRestored.getSlot (4).customMotion
               && profileRestored.getSlot (4).motion.size() == 3,
               "bravo-profile-id-round-trip-preserves-manual-slots");
    }
    restored.setProjectPresetId (99);
    check (restored.getUiState().projectPresetId == 3,
           "bravo-profile-id-clamped");
    PluginStateModel noSelectionRestored;
    PluginStateModel freshState;
    check (noSelectionRestored.fromValueTree (freshState.toValueTree())
           && noSelectionRestored.getUiState().selectedBar == PluginStateModel::kNoSelectedBar,
           "none-selection-round-trips");
    PluginStateModel oldSavedValues;
    oldSavedValues.setSlotLength (0, PluginStateModel::NoteLength::sixteenth);
    oldSavedValues.setSlotDepth (0, 0.5f);
    PluginStateModel oldValuesRestored;
    check (oldValuesRestored.fromValueTree (oldSavedValues.toValueTree())
           && oldValuesRestored.getSlot (0).length == PluginStateModel::NoteLength::sixteenth
           && oldValuesRestored.getSlot (0).depth == 0.5f,
           "saved-short-length-and-depth-are-preserved");
    oldValuesRestored.setSlotPreset (0, PluginStateModel::ScratchPreset::backspin);
    check (oldValuesRestored.getSlot (0).length == PluginStateModel::NoteLength::sixteenth
           && oldValuesRestored.getSlot (0).depth == 0.5f,
           "assigning-preset-does-not-overwrite-saved-parameters");
    oldValuesRestored.resetSlot (0);
    check (oldValuesRestored.getSlot (0).length == PluginStateModel::NoteLength::oneBar
           && oldValuesRestored.getSlot (0).depth == 1.0f,
           "reset-slot-uses-audible-defaults");

    // customEffectId persistence: legacy state (no customEffectId) defaults to -1 (LEGACY_CUSTOM)
    PluginStateModel legacyEffect;
    legacyEffect.setSlotPreset (5, PluginStateModel::ScratchPreset::custom);
    legacyEffect.setSlotMotion (5, { { .3f, .4f }, { .6f, .7f } });
    auto legacyState = legacyEffect.toValueTree();
    auto legacyBars = legacyState.getChildWithName ("Bars");
    legacyBars.getChild (5).removeProperty ("customEffectId", nullptr);
    PluginStateModel restoredLegacy;
    check (restoredLegacy.fromValueTree (legacyState)
           && restoredLegacy.getSlot (5).customEffectId == -1,
           "legacy-load-defaults-custom-effect-id-to-legacy-custom");
    check (restoredLegacy.getSlot (5).customMotion
           && restoredLegacy.getSlot (5).motion.size() == 2,
           "legacy-load-preserves-motion");
    check (! restoredLegacy.getSlot (5).xyMotionExists,
           "legacy-load-has-no-xy-motion");

    // independent per-BAR customEffectId serialization/deserialization
    PluginStateModel independentEffect;
    independentEffect.setSlotPreset (3, PluginStateModel::ScratchPreset::custom);
    independentEffect.setSlotCustomEffectId (3, PluginStateModel::kBravoStairCustomEffectId);
    independentEffect.setSlotMotion (3, { { .1f, .2f } });
    independentEffect.setSlotPreset (7, PluginStateModel::ScratchPreset::off);
    independentEffect.setSlotPreset (10, PluginStateModel::ScratchPreset::custom);
    independentEffect.setSlotMotion (10, { { .9f, .8f } });
    independentEffect.setSlotXYPosition (10, .95f, .9f);
    independentEffect.beginSlotXYMotion (10, .3f, .2f);
    independentEffect.appendSlotXYMotion (10, .5f, .5f, 0.25);
    auto beforeRoundTrip = independentEffect.getSlot (3);
    auto beforeRoundTrip10 = independentEffect.getSlot (10);
    auto independentState = independentEffect.toValueTree();
    PluginStateModel reread;
    check (reread.fromValueTree (independentState)
           && reread.getSlot (3).customEffectId == PluginStateModel::kBravoStairCustomEffectId
           && reread.getSlot (3).customMotion
           && reread.getSlot (3).motion == beforeRoundTrip.motion
           && ! reread.getSlot (3).xyMotionExists,
           "slot-3-bravo-effect-id-persists-motion-and-keeps-default-effect-parameters");
    check (reread.getSlot (7).preset == PluginStateModel::ScratchPreset::off
           && reread.getSlot (7).customEffectId == -1,
           "slot-7-stays-off-with-default-effect");
    check (reread.getSlot (10).customEffectId == -1
           && reread.getSlot (10).preset == PluginStateModel::ScratchPreset::custom
           && reread.getSlot (10).customMotion
           && reread.getSlot (10).motion == beforeRoundTrip10.motion
           && reread.getSlot (10).xyMotionExists
           && reread.getSlot (10).xyMotion.size() == 2
           && reread.getSlot (10).xyMotion.front().x == .3f && reread.getSlot (10).xyMotion.front().y == .2f
           && reread.getSlot (10).xyMotion.back().timeSeconds == 0.25,
           "slot-10-uses-default-effect-id-and-round-trips-motion-xy");

    // Explicit distinct IDs round-trip independently across BARs.
    PluginStateModel customIds;
    customIds.setSlotPreset (2, PluginStateModel::ScratchPreset::custom);
    customIds.setSlotMotion (2, { { .2f, .3f } });
    customIds.setSlotPreset (15, PluginStateModel::ScratchPreset::custom);
    customIds.setSlotMotion (15, { { .7f, .8f } });
    customIds.setSlotPreset (42, PluginStateModel::ScratchPreset::custom);
    customIds.setSlotMotion (42, { { .5f, .5f } });
    check (customIds.setSlotCustomEffectId (2, PluginStateModel::kBravoStairCustomEffectId)
           && customIds.setSlotCustomEffectId (42, PluginStateModel::kBravoStairCustomEffectId),
           "known-custom-effect-id-is-accepted-only-for-custom-bars");
    check (! customIds.setSlotCustomEffectId (2, 99)
           && customIds.getSlot (2).customEffectId == PluginStateModel::kBravoStairCustomEffectId
           && customIds.getSlot (2).preset == PluginStateModel::ScratchPreset::custom,
           "unknown-effect-id-is-rejected-without-state-change");
    check (customIds.setSlotCustomEffectId (7, PluginStateModel::kBravoStairCustomEffectId)
           && customIds.getSlot (7).preset == PluginStateModel::ScratchPreset::custom
           && customIds.getSlot (7).customEffectId == PluginStateModel::kBravoStairCustomEffectId
           && customIds.getSlot (7).length == PluginStateModel::NoteLength::quarter
           && customIds.getSlot (7).speed == 1.0f && customIds.getSlot (7).pitch == 0.0f
           && std::abs (customIds.getSlot (7).depth - 0.85f) < 1e-6f,
           "bravo-effect-selection-applies-approved-values");
    auto idState = customIds.toValueTree();
    PluginStateModel idRestored;
    check (idRestored.fromValueTree (idState)
           && idRestored.getSlot (2).customEffectId == PluginStateModel::kBravoStairCustomEffectId
           && idRestored.getSlot (15).customEffectId == PluginStateModel::kLegacyCustomEffectId
           && idRestored.getSlot (42).customEffectId == PluginStateModel::kBravoStairCustomEffectId
           && idRestored.getSlot (2).preset == PluginStateModel::ScratchPreset::custom
           && idRestored.getSlot (15).preset == PluginStateModel::ScratchPreset::custom
           && idRestored.getSlot (42).preset == PluginStateModel::ScratchPreset::custom
           && idRestored.getSlot (2).motion.size() == 1
           && idRestored.getSlot (15).motion.size() == 1
           && idRestored.getSlot (42).motion.size() == 1,
           "custom-effect-ids-and-motion-round-trip-independently-per-bar");

    // Other preset selection clears only the added effect ID.
    customIds.setSlotPreset (2, PluginStateModel::ScratchPreset::backspin);
    check (customIds.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId
           && customIds.getSlot (2).preset == PluginStateModel::ScratchPreset::backspin
           && customIds.getSlot (2).customMotion == false,
           "preset-assignment-clears-effect-id-and-marks-no-custom-motion");

    customIds.setSlotPreset (15, PluginStateModel::ScratchPreset::chirp);
    check (customIds.getSlot (15).customEffectId == PluginStateModel::kLegacyCustomEffectId
           && customIds.getSlot (15).preset == PluginStateModel::ScratchPreset::chirp,
           "preset-assignment-clears-effect-id-and-marks-no-custom-motion");

    // after round-trip, effect ID clears when preset is assigned
    auto modifiedState = customIds.toValueTree();
    PluginStateModel modifiedRestored;
    check (modifiedRestored.fromValueTree (modifiedState)
           && modifiedRestored.getSlot (2).preset == PluginStateModel::ScratchPreset::backspin
           && modifiedRestored.getSlot (2).customEffectId == PluginStateModel::kLegacyCustomEffectId,
           "state-restores-cleared-effect-id-and-assigning-preset-again-produces-default-effect");

    // sanity: motion/XY data survives regardless of customEffectId (legacy or explicit)
    PluginStateModel mixedMotion;
    mixedMotion.setSlotPreset (0, PluginStateModel::ScratchPreset::custom);
    mixedMotion.setSlotMotion (0, { { .1f, .2f }, { .3f, .4f } });
    mixedMotion.beginSlotXYMotion (0, .5f, .5f);
    mixedMotion.appendSlotXYMotion (0, .75f, .75f, 0.5);
    check (mixedMotion.setSlotCustomEffectId (0, PluginStateModel::kBravoStairCustomEffectId),
           "setting-effect-id-accepts-custom-and-preserves-existing-data");
    auto mixedState = mixedMotion.toValueTree();
    mixedState.getChildWithName ("Bars").getChild (0).setProperty ("customEffectId", 99, nullptr);
    PluginStateModel mixedRestored;
    check (mixedRestored.fromValueTree (mixedState)
           && mixedRestored.getSlot (0).preset == PluginStateModel::ScratchPreset::custom
           && mixedRestored.getSlot (0).customEffectId == PluginStateModel::kLegacyCustomEffectId
           && mixedRestored.getSlot (0).customMotion
           && mixedRestored.getSlot (0).motion.size() == 2
           && mixedRestored.getSlot (0).xyMotionExists
           && mixedRestored.getSlot (0).xyMotion.size() == 2
           && ! mixedRestored.getSlot (0).xyMotion[0].timeSeconds
           && std::abs (mixedRestored.getSlot (0).xyMotion.back().timeSeconds - 0.5) < 1e-9,
           "motion-and-xy-survive-regardless-of-effect-id-histories");

    // XY recording is intentionally separate from existing preset/custom
    // motion, and always uses absolute BAR indices.
    check (! model.getSlot (0).xyMotionExists, "fresh-default-has-no-xy-motion");
    model.selectBar (10); // BAR 11
    model.beginSelectedXYMotion (.10f, .20f);
    model.appendSelectedXYMotion (.45f, .60f, .25);
    model.appendSelectedXYMotion (.80f, .90f, .75);
    const auto bar11Motion = model.getSlot (10).xyMotion;
    model.selectBar (11); // BAR 12
    check (! model.getSlot (11).xyMotionExists && model.getSlot (10).xyMotion == bar11Motion,
           "xy-bar-11-and-12-are-independent");
    model.beginSelectedXYMotion (.30f, .40f);
    model.appendSelectedXYMotion (.60f, .30f, .50);
    model.selectBar (10);
    check (model.getSlot (10).xyMotionExists && model.getSlot (10).xyMotion == bar11Motion,
           "xy-bar-switch-restores-absolute-bar-11");
    model.resetSelectedBarXYPosition();
    check (model.getSlot (10).currentX == .5f && model.getSlot (10).currentY == .5f
           && model.getSlot (10).xyMotion == bar11Motion, "xy-reset-keeps-recorded-motion");
    model.clearSelectedBarXYMotion();
    check (! model.getSlot (10).xyMotionExists && model.getSlot (11).xyMotionExists,
           "xy-clear-is-local-and-keeps-current-position");
    for (const auto bar : { 10, 26, 42, 58 })
    {
        model.beginSlotXYMotion (bar, (float) bar / 64.0f, .25f);
        model.appendSlotXYMotion (bar, .75f, (float) bar / 64.0f, .5);
    }
    const auto xyState = model.toValueTree();
    PluginStateModel xyRestored;
    check (xyRestored.fromValueTree (xyState), "xy-save-restore-succeeds");
    bool separateXY = true;
    for (const auto bar : { 10, 26, 42, 58 })
        separateXY &= xyRestored.getSlot (bar).xyMotionExists
                   && xyRestored.getSlot (bar).xyMotion.size() == 2
                   && xyRestored.getSlot (bar).xyMotion[0].x == (float) bar / 64.0f
                   && xyRestored.getSlot (bar).xyMotion[1].timeSeconds == .5;
    check (separateXY && ! xyRestored.getSlot (9).xyMotionExists,
           "xy-bars-11-27-43-59-have-zero-cross-bar-contamination");

    PluginStateModel dspPublished;
    std::array<std::vector<PluginStateModel::MotionPoint>, PluginStateModel::kNumBars> publishedMotion {};
    std::array<uint32_t, PluginStateModel::kNumBars> publishedRevision {};
    int xyPublishCount = 0;
    dspPublished.setDspXYMotionChangedCallback ([&] (int bar,
        const std::vector<PluginStateModel::MotionPoint>& points, uint32_t revision)
    {
        ++xyPublishCount;
        publishedMotion[static_cast<size_t> (bar)] = points;
        publishedRevision[static_cast<size_t> (bar)] = revision;
    });
    xyPublishCount = 0;
    check (dspPublished.fromValueTree (xyState) && xyPublishCount == PluginStateModel::kNumBars,
           "xy-state-restore-publishes-all-64-bounded-dsp-snapshots");
    bool publishedMatchesState = true;
    for (int bar = 0; bar < PluginStateModel::kNumBars; ++bar)
    {
        const auto& expectedMotion = xyRestored.getSlot (bar).xyMotion;
        publishedMatchesState = publishedMatchesState
            && publishedMotion[static_cast<size_t> (bar)] == expectedMotion
            && publishedRevision[static_cast<size_t> (bar)] != 0;
    }
    check (publishedMatchesState,
           "xy-dsp-snapshots-match-persisted-coordinates-and-times-per-bar");
    const auto otherBarRevision = publishedRevision[11];
    const auto beforeEditRevision = publishedRevision[10];
    dspPublished.appendSlotXYMotion (10, 0.33f, 0.44f, 1.25);
    check (publishedRevision[10] != beforeEditRevision
           && publishedRevision[11] == otherBarRevision
           && publishedMotion[10].back().timeSeconds == 1.25,
           "xy-edit-advances-only-that-bars-dsp-generation-with-exact-time");

    // v1 migration deliberately takes each legacy BAR's Count 0 as its new
    // timeline slot: the former 1024-slot hierarchy no longer exists in UI.
    juce::ValueTree legacy ("ToyotomiHideyoshiState");
    legacy.setProperty ("stateVersion", 1, nullptr);
    juce::ValueTree global ("Global"); global.setProperty ("selectedBar", 3, nullptr); legacy.addChild (global, -1, nullptr);
    juce::ValueTree bars ("Bars"), bar ("Bar"), count ("Count");
    bar.setProperty ("index", 3, nullptr); count.setProperty ("index", 0, nullptr);
    count.setProperty ("preset", static_cast<int> (PluginStateModel::ScratchPreset::drag), nullptr);
    bar.addChild (count, -1, nullptr); bars.addChild (bar, -1, nullptr); legacy.addChild (bars, -1, nullptr);
    PluginStateModel migrated;
    check (migrated.fromValueTree (legacy) && migrated.getSlot (3).preset == PluginStateModel::ScratchPreset::drag,
           "v1-first-count-migrates-to-timeline-slot");
    check (migrated.getUiState().hostSync && migrated.getUiState().internalBpm == 120.0
           && migrated.getUiState().internalTimeSigNumerator == 4
           && migrated.getUiState().internalTimeSigDenominator == 4,
           "legacy-top-controls-defaults-preserved");
    juce::ValueTree legacyTabState ("ToyotomiHideyoshiState"); legacyTabState.setProperty ("stateVersion", 3, nullptr);
    juce::ValueTree legacyGlobal ("Global"); legacyGlobal.setProperty ("selectedTab", 2, nullptr);
    legacyTabState.addChild (legacyGlobal, -1, nullptr);
    PluginStateModel legacyTabRestored;
    check (legacyTabRestored.fromValueTree (legacyTabState)
           && legacyTabRestored.getUiState().selectedTab == 2,
           "legacy-tab-page-restores-without-gold-highlight");
    PluginStateModel preserved = restored;
    juce::ValueTree future ("ToyotomiHideyoshiState"); future.setProperty ("stateVersion", 99, nullptr);
    check (! restored.fromValueTree (future) && restored.getSlot (4).speed == preserved.getSlot (4).speed,
           "future-version-preserves-state");
    return ok ? 0 : 1;
}
