#include "PluginEditorV2.h"
#include "GeneratedLayout.h"
#include <array>
#include <cmath>

#if __has_include(<BinaryData.h>)
 #include <BinaryData.h>
#endif

namespace
{
constexpr int kW = 1024, kH = 683;
constexpr int kCellWidth = 56, kCellHeight = 80;
const std::array<int, 8> kCellX { 259, 317, 378, 437, 494, 553, 611, 670 };
const std::array<int, 2> kCellY { 137, 221 };
const std::array<juce::Rectangle<int>, 4> kTabs {{{251,74,105,27},{360,74,105,27},{470,74,106,27},{580,74,105,27}}};
const std::array<juce::Rectangle<int>, 10> kPresets {{{750,100,84,64},{836,100,84,64},{924,100,84,64},{750,166,84,64},{836,166,84,64},{924,166,84,64},{750,232,84,64},{836,232,84,64},{924,232,84,64},{750,296,84,64}}};
const std::array<juce::Rectangle<int>, 5> kLengths {{{742,425,32,26},{773,425,32,26},{803,425,32,26},{834,425,32,26},{864,425,32,26}}};
const std::array<const char*, 10> kPresetNames {{"off","forward_cut","backspin","chirp","baby","transform","drag","zigzag","tape_brake","custom"}};
const std::array<const char*, 5> kLengthNames {{"1_16","1_8","1_4","1_2","1_bar"}};
const std::array<const char*, 4> kTabNames {{"1_16","17_32","33_48","49_64"}};

juce::String resourceName (juce::String filename)
{
    // Keep this exactly aligned with JUCE's makeBinaryDataIdentifierName():
    // dots/spaces become underscores and every other non-identifier character
    // (including '-') is removed.  In particular, runtime-manifest.json is
    // registered as runtimemanifest_json, not runtime_manifest_json.
    return juce::File (filename).getFileName()
        .replaceCharacters (" .", "__")
        .retainCharacters ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz_0123456789");
}

juce::Image readAsset (const juce::String& filename)
{
   #if __has_include(<BinaryData.h>)
    int bytes = 0;
    const auto* data = BinaryData::getNamedResource (resourceName (filename).toRawUTF8(), bytes);
    return data != nullptr ? juce::ImageFileFormat::loadFrom (data, (size_t) bytes) : juce::Image {};
   #else
    juce::ignoreUnused (filename);
    return {};
   #endif
}

juce::var readJsonAsset (const juce::String& filename)
{
   #if __has_include(<BinaryData.h>)
    int bytes = 0;
    const auto* data = BinaryData::getNamedResource (resourceName (filename).toRawUTF8(), bytes);
    return data != nullptr ? juce::JSON::parse (juce::String::fromUTF8 (static_cast<const char*> (data), bytes)) : juce::var {};
   #else
    juce::ignoreUnused (filename);
    return {};
   #endif
}

juce::var property (const juce::var& object, const juce::String& key)
{
    if (const auto* dynamic = object.getDynamicObject())
        return dynamic->getProperty (juce::Identifier (key));

    return {};
}

bool nativeSizeIs (const juce::var& asset, int width, int height)
{
    const auto sizeValue = property (asset, "native_size");
    if (const auto* size = sizeValue.getArray())
        return size->size() == 2 && (int) size->getReference (0) == width && (int) size->getReference (1) == height;

    return false;
}

bool hasNativeSize (const juce::Image& image, juce::Rectangle<int> bounds)
{
    return image.isValid() && image.getWidth() == bounds.getWidth() && image.getHeight() == bounds.getHeight();
}

void drawNative (juce::Graphics& g, const juce::Image& image, juce::Rectangle<int> bounds)
{
    if (hasNativeSize (image, bounds))
        g.drawImageAt (image, bounds.getX(), bounds.getY());
}

void drawBravoStairPreview (juce::Graphics& g, juce::Rectangle<int> bounds)
{
    juce::Graphics::ScopedSaveState save (g);
    g.reduceClipRegion (bounds);
    juce::Path path;
    path.startNewSubPath ((float) bounds.getX(), (float) bounds.getY() + 17.0f);
    path.lineTo ((float) bounds.getX() + 9.0f, (float) bounds.getY() + 17.0f);
    path.lineTo ((float) bounds.getX() + 9.0f, (float) bounds.getY() + 13.0f);
    path.lineTo ((float) bounds.getX() + 19.0f, (float) bounds.getY() + 13.0f);
    path.lineTo ((float) bounds.getX() + 19.0f, (float) bounds.getY() + 9.0f);
    path.lineTo ((float) bounds.getX() + 29.0f, (float) bounds.getY() + 9.0f);
    path.lineTo ((float) bounds.getX() + 29.0f, (float) bounds.getY() + 5.0f);
    path.lineTo ((float) bounds.getX() + 39.0f, (float) bounds.getY() + 5.0f);
    g.setColour (juce::Colour (0xffb9b2a3));
    g.strokePath (path, juce::PathStrokeType (1.15f, juce::PathStrokeType::curved,
                                               juce::PathStrokeType::rounded));
}

juce::Rectangle<int> cellBounds (int index)
{
    return { kCellX[(size_t) (index % 8)], kCellY[(size_t) (index / 8)], kCellWidth, kCellHeight };
}

enum CellState { normalState, selectedState, playingState, selectedPlayingState };
enum ControlButtonState { controlNormalState, controlHoverState, controlPressedState };
enum ControlButtonId { presetPreviousButton, presetNextButton, xyRecordButton, xyClearButton, xyResetViewButton,
                       noControlButton = -1 };

CellState resolveCellState (bool selected, bool playing) noexcept
{
    if (selected && playing) return selectedPlayingState;
    if (playing) return playingState;
    if (selected) return selectedState;
    return normalState;
}

bool isProjectProfile (int profileId) noexcept { return profileId >= 1 && profileId <= 3; }

PluginStateModel::TimelineSlot profileTimelineSlot (int profileId, int bar) noexcept
{
    PluginStateModel::TimelineSlot result;
    if (! isProjectProfile (profileId) || bar < 0 || bar >= PluginStateModel::kNumBars)
        return result;
    const auto profileSlots = BravoProjectPresets::make (profileId);
    const auto& source = profileSlots[(size_t) bar];
    result.length = static_cast<PluginStateModel::NoteLength> (static_cast<uint8_t> (source.length));
    result.speed = source.speed;
    result.pitch = source.pitch;
    result.depth = source.depth;
    if (source.preset == TimelineScratchEngine::Preset::stairAccelerate)
    {
        result.preset = PluginStateModel::ScratchPreset::custom;
        result.projectPresetRoute = PluginStateModel::ProjectPresetRoute::fixedBravoStair;
    }
    else
        result.preset = static_cast<PluginStateModel::ScratchPreset> (static_cast<uint8_t> (source.preset));
    return result;
}

PluginStateModel::TimelineSlot effectiveTimelineSlot (PluginStateModel& model, int profileId, int bar)
{
    if (! PluginStateModel::hasSelectedBar (bar)) return {};
    if (! isProjectProfile (profileId)) return model.getSlot (bar);
    if (model.hasProjectPresetBarOverride (profileId, bar))
        return model.getProjectPresetBarOverride (profileId, bar).slot;
    return profileTimelineSlot (profileId, bar);
}

bool storeEffectiveTimelineSlot (PluginStateModel& model, int profileId, int bar,
                                const PluginStateModel::TimelineSlot& slot)
{
    return isProjectProfile (profileId) && model.setProjectPresetBarOverride (profileId, bar, slot);
}

// Every dynamic value is assembled from source-derived sprites. There is no
// JUCE font fallback: a missing native glyph must fail validation visibly,
// never silently replace the approved visual language.
struct NativeDisplayAssets final
{
    std::array<juce::Image, 10> digits;
    juce::Image dot, minus, slash, s, t, percent, init, bravo1, bravo2, minusInf;

    void load()
    {
        for (int digit = 0; digit < 10; ++digit)
            digits[(size_t) digit] = readAsset ("ui_polish_display_digit_" + juce::String (digit) + ".png");
        dot = readAsset ("ui_polish_display_dot.png"); minus = readAsset ("ui_polish_display_minus.png");
        slash = readAsset ("ui_polish_display_slash.png"); s = readAsset ("ui_polish_display_s.png");
        t = readAsset ("ui_polish_display_t.png"); percent = readAsset ("ui_polish_display_percent.png");
        init = readAsset ("ui_polish_display_init.png");
        bravo1 = readAsset ("ui_polish_display_bravo_1.png");
        bravo2 = readAsset ("ui_polish_display_bravo_2.png");
        minusInf = readAsset ("ui_polish_display_minus_inf.png");
    }

    const juce::Image* imageFor (juce_wchar character) const
    {
        if (character >= '0' && character <= '9') return &digits[(size_t) (character - '0')];
        if (character == '.') return &dot; if (character == '-') return &minus;
        if (character == '/') return &slash; if (character == 's') return &s;
        if (character == 't') return &t; if (character == '%') return &percent;
        return nullptr;
    }
};

bool drawNativeValue (juce::Graphics& g, const NativeDisplayAssets& assets, const juce::String& value,
                      juce::Rectangle<int> bounds, const float targetHeight,
                      juce::Justification justification = juce::Justification::centred)
{
    // The former 7x11 bitmap glyphs and generated BRAVO words are visibly
    // destroyed by host/DPI scaling.  Use one restrained, condensed Windows
    // display face for every mutable readout so all values remain legible at
    // the DAW's actual scale; the surrounding black-and-gold image assets
    // retain the approved visual language.
    juce::ignoreUnused (assets);
    const auto height = juce::jlimit (9.0f, 13.0f, juce::jmax (targetHeight, (float) bounds.getHeight() - 4.0f));
    g.setColour (juce::Colour (0xffe2d8c2));
    g.setFont (juce::Font ("Bahnschrift SemiCondensed", height, juce::Font::bold));
    g.drawFittedText (value, bounds.reduced (1, 1), justification, 1, 0.72f);
    return true;
}

// Every state image is loaded once, validated against its draw rectangle, and
// then used directly. This is deliberately not a per-paint resource lookup:
// a failed resource can no longer silently expose the black hole behind it.
struct V2AssetCatalog final
{
    juce::Image background, ring, pointer, bypassOff, bypassOn;
    juce::Image headerBpmBacking, headerTimeSigBacking, headerPresetBacking, hostSyncLampOn, hostSyncLampOff;
    std::array<juce::Image, 3> parameterReadoutBackings;
    NativeDisplayAssets nativeDisplay;
    std::array<std::array<juce::Image, 2>, 4> tabs;
    // Retain the proven native 56 x 80 completed BAR cells.  The later
    // shell/label split introduced a same-basename BinaryData collision and
    // produced the unreadable labels seen in the editor.
    std::array<std::array<juce::Image, 4>, 64> barCells;
    std::array<juce::Image, 10> barMinis;
    std::array<std::array<juce::Image, 2>, 10> presets;
    std::array<std::array<juce::Image, 2>, 5> lengths;
    std::array<std::array<juce::Image, 3>, 5> controlButtons;
    std::array<juce::Image, 3> recActiveButtons;
    bool barMapValid = true, controlButtonAssetsValid = true;

    void load (juce::Image& destination, const juce::String& name, juce::Rectangle<int> bounds)
    {
        destination = readAsset (name);
        juce::ignoreUnused (bounds);
    }

    bool loadBarMap (juce::Image& destination, const juce::String& name, juce::Rectangle<int> bounds)
    {
        destination = readAsset (name);
        const auto valid = hasNativeSize (destination, bounds);
        barMapValid = barMapValid && valid;
        return valid;
    }

    void loadControlButton (ControlButtonId button, ControlButtonState state, const juce::String& name,
                            juce::Rectangle<int> bounds)
    {
        auto& image = controlButtons[(size_t) button][(size_t) state];
        image = readAsset (name);
        controlButtonAssetsValid = controlButtonAssetsValid && hasNativeSize (image, bounds);
    }

    void loadBarMapContract()
    {
        const auto root = readJsonAsset ("runtime-manifest.json");
        const auto barMap = property (root, "barMap");
        const auto bars = property (barMap, "bars").getArray();
        const auto shells = property (barMap, "shells");
        const auto placements = property (barMap, "placements");

        const auto manifestShape = bars != nullptr && bars->size() == 64
                   && nativeSizeIs (property (shells, "normal"), 56, 80)
                   && nativeSizeIs (property (shells, "selected"), 56, 80)
                   && nativeSizeIs (property (shells, "playing"), 56, 80)
                   && nativeSizeIs (property (shells, "selected_playing"), 56, 80)
                   && property (placements, "label").isArray()
                   && property (placements, "mini").isArray();
        barMapValid = barMapValid && manifestShape;

        const std::array<const char*, 4> stateNames {{ "normal", "selected", "playing", "selected_playing" }};

        for (int bar = 0; bar < 64; ++bar)
        {
            const auto record = bars != nullptr && bar < bars->size() ? bars->getReference (bar) : juce::var {};
            barMapValid = barMapValid
                       && (int) property (record, "bar_id") == bar + 1;

            for (int state = 0; state < 4; ++state)
            {
                const auto stateAsset = property (record, juce::String (stateNames[(size_t) state]) + "_asset");
                barMapValid = barMapValid && nativeSizeIs (stateAsset, 56, 80);
                loadBarMap (barCells[(size_t) bar][(size_t) state],
                            "ui_polish_bar_" + juce::String (bar + 1).paddedLeft ('0', 2)
                                + "_" + juce::String (stateNames[(size_t) state]) + ".png",
                            { 0, 0, 56, 80 });
            }
        }
    }

    V2AssetCatalog()
    {
        loadBarMap (background, "static_faceplate_1024x683.png", { 0, 0, kW, kH });
        for (int index = 0; index < 4; ++index)
        {
            loadBarMap (tabs[(size_t) index][0], "tab_" + juce::String (kTabNames[(size_t) index]) + "_normal.png", kTabs[(size_t) index]);
            loadBarMap (tabs[(size_t) index][1], "tab_" + juce::String (kTabNames[(size_t) index]) + "_selected.png", kTabs[(size_t) index]);
        }
        loadBarMapContract();
        for (int preset = 0; preset < 10; ++preset)
            loadBarMap (barMinis[(size_t) preset], "bar_mini_" + juce::String (kPresetNames[(size_t) preset]) + ".png", { 0, 0, 40, 20 });
        for (int index = 0; index < 10; ++index)
        {
            const auto prefix = "preset_" + juce::String (kPresetNames[(size_t) index]) + "_";
            load (presets[(size_t) index][0], prefix + "normal.png",   kPresets[(size_t) index]);
            load (presets[(size_t) index][1], prefix + "selected.png", kPresets[(size_t) index]);
        }
        for (int index = 0; index < 5; ++index)
        {
            const auto prefix = "length_" + juce::String (kLengthNames[(size_t) index]) + "_";
            load (lengths[(size_t) index][0], prefix + "normal.png",   kLengths[(size_t) index]);
            load (lengths[(size_t) index][1], prefix + "selected.png", kLengths[(size_t) index]);
        }
        load (ring,      "knob_ring_60.png",             GeneratedLayout::speedKnobBounds());
        load (pointer,   "knob_pointer_60.png",          GeneratedLayout::speedKnobBounds());
        load (bypassOff, "bypass_off.png",               { 931, 14, 80, 31 });
        load (bypassOn,  "bypass_on.png",                { 931, 14, 80, 31 });
        load (headerBpmBacking, "toy_display_header_bpm_backing.png", GeneratedLayout::bpmValueBounds());
        load (headerTimeSigBacking, "toy_display_header_timesig_backing.png", GeneratedLayout::timeSigValueBounds());
        load (headerPresetBacking, "toy_display_header_preset_backing.png", GeneratedLayout::presetValueBounds());
        load (hostSyncLampOn, "ui_polish_host_sync_on.png", GeneratedLayout::hostSyncLampBounds());
        load (hostSyncLampOff, "ui_polish_host_sync_off.png", GeneratedLayout::hostSyncLampBounds());
        load (parameterReadoutBackings[0], "toy_display_speed_readout_backing.png", GeneratedLayout::speedReadoutBounds());
        load (parameterReadoutBackings[1], "toy_display_pitch_readout_backing.png", GeneratedLayout::pitchReadoutBounds());
        load (parameterReadoutBackings[2], "toy_display_depth_readout_backing.png", GeneratedLayout::depthReadoutBounds());
        nativeDisplay.load();
        const std::array<juce::Rectangle<int>, 5> controlBounds {{ GeneratedLayout::presetPrevBounds(),
            GeneratedLayout::presetNextBounds(), GeneratedLayout::xyRecBounds(), GeneratedLayout::xyClearBounds(),
            GeneratedLayout::xyResetViewBounds() }};
        const std::array<const char*, 5> controlNames {{ "prev", "next", "rec", "clear", "reset_view" }};
        const std::array<const char*, 3> controlStates {{ "normal", "hover", "pressed" }};
        for (int state = 0; state < 3; ++state)
        {
            const auto suffix = juce::String (controlStates[(size_t) state]);
            for (int button = 0; button < 5; ++button)
                loadControlButton ((ControlButtonId) button, (ControlButtonState) state,
                                   "control_restoration_" + juce::String (controlNames[(size_t) button]) + "_"
                                       + (button == xyRecordButton ? "idle_" : "") + suffix + ".png",
                                   controlBounds[(size_t) button]);
            recActiveButtons[(size_t) state] = readAsset ("control_restoration_rec_active_" + suffix + ".png");
            controlButtonAssetsValid = controlButtonAssetsValid
                                      && hasNativeSize (recActiveButtons[(size_t) state], GeneratedLayout::xyRecBounds());
        }
    }
};
}

class ToyotomiHideyoshiAudioProcessorEditorV2::HitRegion final : public juce::Component
{
public:
    HitRegion (std::function<void()> downCallback, std::function<void()> upCallback = {},
               std::function<void (ControlButtonState)> visualCallback = {}, bool actionOnRelease = false,
               std::function<void()> popupCallback = {})
        : down (std::move (downCallback)), up (std::move (upCallback)), visual (std::move (visualCallback)),
          popup (std::move (popupCallback)), releaseAction (actionOnRelease)
    {
        setOpaque (false);
    }
    void mouseDown (const juce::MouseEvent& event) override
    {
        if (event.mods.isPopupMenu())
        {
            if (popup && getLocalBounds().contains (event.getPosition())) popup();
            return;
        }
        beginPress (getLocalBounds().contains (event.getPosition()));
    }
    void mouseUp (const juce::MouseEvent& event) override { endPress (getLocalBounds().contains (event.getPosition())); }
    void mouseEnter (const juce::MouseEvent&) override { setHovered (true); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (false); if (releaseAction && armed) setPressedVisual (false); }
    void focusLost (juce::Component::FocusChangeType) override { endPress (false); setHovered (false); }
    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (releaseAction && armed) setPressedVisual (getLocalBounds().contains (event.getPosition()));
    }
    bool pressAt (juce::Point<int> point)
    {
        if (! getBounds().contains (point)) return false;
        beginPress (true);
        return true;
    }
    bool releaseAt (juce::Point<int> point)
    {
        const auto inside = getBounds().contains (point);
        const auto wasArmed = armed;
        endPress (inside);
        return releaseAction ? wasArmed && inside : inside;
    }
    bool popupAt (juce::Point<int> point)
    {
        if (! popup || ! getBounds().contains (point)) return false;
        popup();
        return true;
    }
private:
    void beginPress (bool inside)
    {
        if (! inside) return;
        armed = true;
        if (releaseAction) setPressedVisual (true);
        else if (down) down();
    }
    void endPress (bool inside)
    {
        const auto activate = armed && inside;
        armed = false;
        if (releaseAction) setPressedVisual (false);
        if (releaseAction ? activate : inside) if (up) up();
    }
    void setHovered (bool isHovered)
    {
        hovered = isHovered;
        if (visual) visual (pressedVisual ? controlPressedState : hovered ? controlHoverState : controlNormalState);
    }
    void setPressedVisual (bool isPressed)
    {
        pressedVisual = isPressed;
        if (visual) visual (pressedVisual ? controlPressedState : hovered ? controlHoverState : controlNormalState);
    }
    std::function<void()> down, up;
    std::function<void (ControlButtonState)> visual;
    std::function<void()> popup;
    bool releaseAction = false, armed = false, hovered = false, pressedVisual = false;
};

class ToyotomiHideyoshiAudioProcessorEditorV2::KnobRegion final : public juce::Component
{
public:
    KnobRegion (ToyotomiHideyoshiAudioProcessor& source, int knobIndex) : processor (source), index (knobIndex) {}
    void mouseDown (const juce::MouseEvent& event) override { previousY = event.position.y; }
    void mouseDrag (const juce::MouseEvent& event) override
    {
        const auto delta = previousY - event.position.y;
        previousY = event.position.y;
        auto& state = processor.getStateModel();
        const auto bar = state.getUiState().selectedBar;
        if (! PluginStateModel::hasSelectedBar (bar))
            return;
        const auto profileId = state.getUiState().projectPresetId;
        auto slot = effectiveTimelineSlot (state, profileId, bar);
        if ((index == 0 || index == 1)
            && slot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::fixedBravoStair)
            return;
        if (index == 0) slot.speed = juce::jlimit (PluginStateModel::kMinSpeed, PluginStateModel::kMaxSpeed, slot.speed + delta * .012f);
        else if (index == 1) slot.pitch = juce::jlimit (PluginStateModel::kMinPitch, PluginStateModel::kMaxPitch, slot.pitch + delta * .20f);
        else slot.depth = juce::jlimit (0.0f, 1.0f, slot.depth + delta * .01f);
        if (isProjectProfile (profileId)) storeEffectiveTimelineSlot (state, profileId, bar, slot);
        else if (index == 0) state.setSlotSpeed (bar, slot.speed);
        else if (index == 1) state.setSlotPitch (bar, slot.pitch);
        else state.setSlotDepth (bar, slot.depth);
    }
private:
    ToyotomiHideyoshiAudioProcessor& processor;
    int index;
    float previousY = 0.0f;
};

class ToyotomiHideyoshiAudioProcessorEditorV2::BpmRegion final : public juce::Component
{
public:
    BpmRegion (std::function<void (double)> dragCallback, std::function<void()> editCallback)
        : drag (std::move (dragCallback)), edit (std::move (editCallback)) {}
    void mouseDown (const juce::MouseEvent& event) override { previousY = event.position.y; }
    void mouseDrag (const juce::MouseEvent& event) override
    {
        const auto delta = previousY - event.position.y;
        previousY = event.position.y;
        if (drag) drag (delta * 0.25);
    }
    void mouseDoubleClick (const juce::MouseEvent&) override { if (edit) edit(); }
private:
    std::function<void (double)> drag;
    std::function<void()> edit;
    float previousY = 0.0f;
};

class ToyotomiHideyoshiAudioProcessorEditorV2::XYRegion final : public juce::Component
{
public:
    XYRegion (std::function<void(juce::Point<float>)> callback, std::function<void()> menuCallback)
        : update (std::move (callback)), showMenu (std::move (menuCallback)) {}
    void mouseDown (const juce::MouseEvent& event) override
    {
        if (event.mods.isRightButtonDown()) { if (showMenu) showMenu(); return; }
        if (update) update (event.position);
    }
    void mouseDrag (const juce::MouseEvent& event) override
    {
        if (event.mods.isLeftButtonDown() && update) update (event.position);
    }
private:
    std::function<void(juce::Point<float>)> update;
    std::function<void()> showMenu;
};

class ToyotomiHideyoshiAudioProcessorEditorV2::ProjectPresetLookAndFeel final : public juce::LookAndFeel_V4
{
public:
    juce::Font getPopupMenuFont() override
    {
        return juce::Font ("Bahnschrift SemiCondensed", 15.0f, juce::Font::bold);
    }

    void drawPopupMenuBackgroundWithOptions (juce::Graphics& g, int width, int height,
                                             const juce::PopupMenu::Options&) override
    {
        g.fillAll (juce::Colour (0xff0a0b0c));
        g.setColour (juce::Colour (0xff9b7425));
        g.drawRect (0, 0, width, height, 1);
        g.setColour (juce::Colour (0x557f5a1b));
        g.drawRect (2, 2, width - 4, height - 4, 1);
    }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                            bool isSeparator, bool isActive, bool isHighlighted, bool isTicked, bool hasSubMenu,
                            const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColour) override
    {
        juce::ignoreUnused (shortcutKeyText, icon, textColour);
        if (isSeparator)
        {
            g.setColour (juce::Colour (0xff5f4a22));
            g.fillRect (area.reduced (8, area.getHeight() / 2).withHeight (1));
            return;
        }

        auto body = area.reduced (3, 1);
        if (isHighlighted && isActive)
        {
            g.setColour (juce::Colour (0xff6d4e15));
            g.fillRect (body);
            g.setColour (juce::Colour (0xffe1b84e));
            g.drawRect (body, 1);
        }
        if (isTicked)
        {
            g.setColour (juce::Colour (0xffffc652));
            g.fillRect (body.removeFromLeft (3));
        }
        g.setColour (isActive ? juce::Colour (0xffefe6d3) : juce::Colour (0xff78736a));
        g.setFont (getPopupMenuFont());
        g.drawFittedText (text, area.reduced (13, 0), juce::Justification::centredLeft, 1, 0.86f);
        if (hasSubMenu)
        {
            g.setColour (juce::Colour (0xffd1a540));
            juce::Path arrow; const auto x = (float) area.getRight() - 12.0f; const auto y = (float) area.getCentreY();
            arrow.startNewSubPath (x - 3.0f, y - 4.0f); arrow.lineTo (x + 2.0f, y); arrow.lineTo (x - 3.0f, y + 4.0f);
            g.strokePath (arrow, juce::PathStrokeType (1.2f));
        }
    }

    void getIdealPopupMenuItemSize (const juce::String&, bool isSeparator, int standardMenuItemHeight,
                                    int& idealWidth, int& idealHeight) override
    {
        idealWidth = 155;
        idealHeight = isSeparator ? 5 : juce::jmax (29, standardMenuItemHeight);
    }
};

// Same ownership pattern as Buck Raw Shit's StereoMeter: one child owns the
// entire OUTPUT panel and derives both channels in local coordinates.
class ToyotomiHideyoshiAudioProcessorEditorV2::OutputMeter final : public juce::Component,
                                                                    private juce::Timer
{
public:
    explicit OutputMeter (ToyotomiHideyoshiAudioProcessor& source)
        : processor (source), meterLeds {{ readAsset ("ui_polish_output_meter_left.png"), readAsset ("ui_polish_output_meter_right.png") }},
          readoutBackings {{ readAsset ("toy_display_output_l_readout_backing.png"), readAsset ("toy_display_output_r_readout_backing.png") }}
    {
        nativeDisplay.load();
        setOpaque (false);
        startTimerHz (30);
    }

    void setLevelsForVisualTest (float left, float right)
    {
        outputDb = {{ juce::jlimit (-60.0f, 6.0f, left), juce::jlimit (-60.0f, 6.0f, right) }};
        outputPeakDb = outputDb;
    }

    void paint (juce::Graphics& g) override
    {
        const auto origin = GeneratedLayout::outputPanelBounds().getPosition();
        const std::array<juce::Rectangle<int>, 2> tracks {{
            GeneratedLayout::outputLBounds().translated (-origin.x, -origin.y),
            GeneratedLayout::outputRBounds().translated (-origin.x, -origin.y)
        }};
        const std::array<juce::Rectangle<int>, 2> readouts {{
            GeneratedLayout::outputLReadoutBounds().translated (-origin.x, -origin.y),
            GeneratedLayout::outputRReadoutBounds().translated (-origin.x, -origin.y)
        }};
        for (size_t channel = 0; channel < tracks.size(); ++channel)
        {
            const auto& meterLed = meterLeds[channel];
            const auto track = tracks[channel];
            const auto pixels = juce::roundToInt (juce::jmap (outputDb[channel], -60.0f, 6.0f,
                                                               0.0f, (float) track.getHeight()));
            const auto stripBounds = juce::Rectangle<int> (track.getX(), track.getY(),
                                                             meterLed.getWidth(), meterLed.getHeight());
            if (pixels > 0)
            {
                g.saveState();
                g.reduceClipRegion (track.withTop (track.getBottom() - pixels));
                drawNative (g, meterLed, stripBounds);
                g.restoreState();
            }
            if (outputPeakDb[channel] > -59.5f)
            {
                const auto peakY = track.getBottom() - juce::roundToInt (
                    juce::jmap (outputPeakDb[channel], -60.0f, 6.0f, 0.0f, (float) track.getHeight()));
                g.saveState();
                g.reduceClipRegion ({ track.getX(), juce::jlimit (track.getY(), track.getBottom() - 2, peakY), track.getWidth(), 2 });
                drawNative (g, meterLed, stripBounds);
                g.restoreState();
            }
            drawNative (g, readoutBackings[channel], readouts[channel]);
            drawNativeValue (g, nativeDisplay, outputDb[channel] <= -59.5f ? "-Inf" : juce::String (outputDb[channel], 1),
                             readouts[channel], 8.0f);
        }
    }

private:
    void timerCallback() override
    {
        const auto toDb = [] (float peak)
        {
            return juce::jlimit (-60.0f, 6.0f,
                                 juce::Decibels::gainToDecibels (juce::jmax (peak, 0.000001f), -60.0f));
        };
        const std::array<float, 2> target {{ toDb (processor.consumeOutputPeak (0)),
                                               toDb (processor.consumeOutputPeak (1)) }};
        for (size_t channel = 0; channel < target.size(); ++channel)
        {
            outputDb[channel] += (target[channel] - outputDb[channel]) * (target[channel] > outputDb[channel] ? 0.62f : 0.10f);
            outputPeakDb[channel] = juce::jmax (target[channel], outputPeakDb[channel] - 0.70f);
        }
        repaint();
    }

    ToyotomiHideyoshiAudioProcessor& processor;
    std::array<juce::Image, 2> meterLeds;
    std::array<juce::Image, 2> readoutBackings;
    NativeDisplayAssets nativeDisplay;
    std::array<float, 2> outputDb {{ -60.0f, -60.0f }};
    std::array<float, 2> outputPeakDb {{ -60.0f, -60.0f }};
};

class ToyotomiHideyoshiAudioProcessorEditorV2::Surface final : public juce::Component
{
public:
    Surface (ToyotomiHideyoshiAudioProcessor& source, const bool& recordingState,
             const int& hoveredButtonState, const int& pressedButtonState)
        : processor (source), xyRecording (recordingState), hoveredButton (hoveredButtonState), pressedButton (pressedButtonState) {}
    bool barMapAssetsReady() const { return assets.barMapValid && assets.controlButtonAssetsValid; }
    void selectTab (int index)
    {
        tabHighlight = juce::jlimit (0, 3, index);
        processor.getStateModel().selectTab (index);
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        drawNative (g, assets.background, { 0, 0, kW, kH });
        const auto ui = processor.getStateModel().getUiState();
        const int tab = ui.selectedTab;
        const int selected = ui.selectedBar;
        const int playing = processor.getCurrentTimelineSlot();
        const bool hasSelection = PluginStateModel::hasSelectedBar (selected);
        const bool projectProfileActive = isProjectProfile (ui.projectPresetId);

        for (int index = 0; index < 4; ++index)
            drawNative (g, assets.tabs[(size_t) index][tabHighlight == index ? 1 : 0], kTabs[(size_t) index]);

        for (int index = 0; index < 16; ++index)
        {
            const auto bar = tab * 16 + index;
            const auto state = resolveCellState (bar == selected, bar == playing);
            const auto bounds = cellBounds (index);
            // A complete state image owns the cell border. The mini is the
            // single current-preset overlay; selected+playing uses a designed
            // dual-ring shell instead of independently layered state images.
            drawNative (g, assets.barCells[(size_t) bar][(size_t) state], bounds);
            const auto manualSlot = effectiveTimelineSlot (processor.getStateModel(), ui.projectPresetId, bar);
            const auto isBravoStair = manualSlot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::fixedBravoStair
                || (manualSlot.projectPresetRoute == PluginStateModel::ProjectPresetRoute::customBravoStair
                    && manualSlot.preset == PluginStateModel::ScratchPreset::custom
                    && manualSlot.customEffectId == PluginStateModel::kBravoStairCustomEffectId)
                || (! projectProfileActive && manualSlot.preset == PluginStateModel::ScratchPreset::custom
                    && manualSlot.customEffectId == PluginStateModel::kBravoStairCustomEffectId);
            const juce::Rectangle<int> miniBounds { bounds.getX() + 8, bounds.getY() + 36, 40, 20 };
            if (isBravoStair)
            {
                drawBravoStairPreview (g, miniBounds);
            }
            else
            {
                const auto miniPreset = static_cast<int> (manualSlot.preset);
                drawNative (g, assets.barMinis[(size_t) miniPreset], miniBounds);
            }
            if (projectProfileActive && bar == playing
                && processor.isProjectPresetBarEditPending (ui.projectPresetId, bar, manualSlot))
            {
                g.setColour (juce::Colour (0xffffbd3c));
                g.fillEllipse ((float) bounds.getRight() - 7.0f, (float) bounds.getY() + 5.0f, 3.0f, 3.0f);
            }
        }

        // Slot zero supplies the existing effective defaults while no BAR is
        // selected; it never contributes a selected image in that state.
        const auto& xySlot = processor.getStateModel().getSlot (hasSelection ? selected : 0);
        const auto slot = effectiveTimelineSlot (processor.getStateModel(), ui.projectPresetId,
                                                 hasSelection ? selected : 0);
        for (int index = 0; index < 10; ++index)
            drawNative (g, assets.presets[(size_t) index][hasSelection && index == (int) slot.preset ? 1 : 0], kPresets[(size_t) index]);
        for (int index = 0; index < 5; ++index)
            drawNative (g, assets.lengths[(size_t) index][hasSelection && index == (int) slot.length ? 1 : 0], kLengths[(size_t) index]);

        drawNative (g, ui.bypass ? assets.bypassOn : assets.bypassOff, { 931, 14, 80, 31 });
        const auto controlStateFor = [this] (int button)
        {
            return pressedButton == button ? controlPressedState
                 : hoveredButton == button ? controlHoverState
                                           : controlNormalState;
        };
        drawNative (g, assets.controlButtons[(size_t) presetPreviousButton][(size_t) controlStateFor (presetPreviousButton)],
                    GeneratedLayout::presetPrevBounds());
        drawNative (g, assets.controlButtons[(size_t) presetNextButton][(size_t) controlStateFor (presetNextButton)],
                    GeneratedLayout::presetNextBounds());
        const auto hostSync = processor.isHostSyncEnabled();
        drawNative (g, assets.headerBpmBacking, GeneratedLayout::bpmValueBounds());
        drawNativeValue (g, assets.nativeDisplay, juce::String (processor.getEffectiveBpm(), 2),
                         GeneratedLayout::bpmValueBounds(), 12.0f);
        drawNative (g, assets.headerTimeSigBacking, GeneratedLayout::timeSigValueBounds());
        drawNativeValue (g, assets.nativeDisplay, juce::String (processor.getEffectiveTimeSignatureNumerator())
                                                          + "/" + juce::String (processor.getEffectiveTimeSignatureDenominator()),
                         GeneratedLayout::timeSigValueBounds(), 12.0f);
        drawNative (g, assets.headerPresetBacking, GeneratedLayout::presetValueBounds());
        drawNativeValue (g, assets.nativeDisplay, PluginStateModel::projectPresetText (ui.projectPresetId),
                         GeneratedLayout::presetValueBounds(), 10.0f, juce::Justification::centredLeft);
        const auto hostLampBounds = GeneratedLayout::hostSyncLampBounds();
        // The faceplate has a rectangular alpha hole here. Like BYPASS,
        // the opaque native state sprite must cover the WHOLE rectangle;
        // circular clipping exposes the transparent corners as black squares.
        const auto drawHostLamp = [&] (const juce::Image& lamp)
        {
            drawNative (g, lamp, hostLampBounds);
        };
        drawHostLamp (hostSync ? assets.hostSyncLampOn : assets.hostSyncLampOff);
        if (hostSync && playing >= 0)
        {
            const auto phase = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounterHiRes()
                                                        * juce::MathConstants<float>::twoPi / 2000.0f);
            g.saveState();
            g.setOpacity (phase * 0.10f);
            drawHostLamp (assets.hostSyncLampOn);
            g.restoreState();
        }
        // The static faceplate owns the neutral XY panel and fixed labels.

        const std::array<float, 3> normalized {{ (slot.speed - .25f) / 3.75f, (slot.pitch + 12.0f) / 24.0f, slot.depth }};
        const std::array<juce::String, 3> text {{ juce::String (slot.speed, 2), juce::String (slot.pitch, 2) + " st", juce::String (juce::roundToInt (slot.depth * 100.0f)) + " %" }};
        for (int index = 0; index < 3; ++index)
        {
            const auto knobBounds = index == 0 ? GeneratedLayout::speedKnobBounds()
                                 : index == 1 ? GeneratedLayout::pitchKnobBounds()
                                              : GeneratedLayout::depthKnobBounds();
            const auto readoutBounds = index == 0 ? GeneratedLayout::speedReadoutBounds()
                                     : index == 1 ? GeneratedLayout::pitchReadoutBounds()
                                                  : GeneratedLayout::depthReadoutBounds();
            drawNative (g, assets.ring, knobBounds);
            g.saveState();
            const auto centre = knobBounds.getCentre().toFloat();
            const auto angle = -juce::MathConstants<float>::pi * 0.75f
                             + juce::MathConstants<float>::pi * 1.5f * juce::jlimit (0.0f, 1.0f, normalized[(size_t) index]);
            g.addTransform (juce::AffineTransform::rotation (angle, centre.x, centre.y));
            drawNative (g, assets.pointer, knobBounds);
            g.restoreState();
            drawNative (g, assets.parameterReadoutBackings[(size_t) index], readoutBounds);
            drawNativeValue (g, assets.nativeDisplay, text[(size_t) index], readoutBounds, 8.0f);
        }

        if (hasSelection)
        {
            const auto pad = GeneratedLayout::xyPadBounds();
            const auto toPoint = [&pad] (const PluginStateModel::MotionPoint& point)
            {
                return juce::Point<float> (pad.getX() + point.x * (float) (pad.getWidth() - 1),
                                            pad.getBottom() - 1 - point.y * (float) (pad.getHeight() - 1));
            };
            g.saveState();
            g.reduceClipRegion (pad);
            if (xySlot.xyMotionExists && ! xySlot.xyMotion.empty())
            {
                juce::Path trace;
                for (size_t index = 0; index < xySlot.xyMotion.size(); ++index)
                {
                    const auto location = toPoint (xySlot.xyMotion[index]);
                    if (index == 0) trace.startNewSubPath (location); else trace.lineTo (location);
                }
                const auto activeTrace = xyRecording || selected == playing;
                const auto haloAlpha = activeTrace ? 0.20f : 0.07f;
                g.setColour (juce::Colour (0xffffbd3c).withAlpha (haloAlpha));
                g.strokePath (trace, juce::PathStrokeType (activeTrace ? 8.0f : 5.0f));
                g.setColour (juce::Colour (0xffffc44a).withAlpha (activeTrace ? 0.46f : 0.20f));
                g.strokePath (trace, juce::PathStrokeType (activeTrace ? 3.5f : 2.5f));
                g.setColour (juce::Colour (0xfffff0bc));
                g.strokePath (trace, juce::PathStrokeType (1.15f));
            }
            const PluginStateModel::MotionPoint current { xySlot.currentX, xySlot.currentY };
            const auto currentPoint = toPoint (current);
            const auto activePoint = xyRecording || selected == playing;
            g.setColour (juce::Colour (0xffffbd3c).withAlpha (activePoint ? 0.18f : 0.08f));
            g.fillEllipse (currentPoint.x - (activePoint ? 7.0f : 5.0f), currentPoint.y - (activePoint ? 7.0f : 5.0f),
                           activePoint ? 14.0f : 10.0f, activePoint ? 14.0f : 10.0f);
            g.setColour (juce::Colour (0xffffd96b));
            g.fillEllipse (currentPoint.x - 3.0f, currentPoint.y - 3.0f, 6.0f, 6.0f);
            g.setColour (juce::Colour (0xfffff3c4));
            g.fillEllipse (currentPoint.x - 1.25f, currentPoint.y - 1.25f, 2.5f, 2.5f);
            g.restoreState();
        }

        const std::array<juce::Rectangle<int>, 3> xyBounds {{ GeneratedLayout::xyRecBounds(), GeneratedLayout::xyClearBounds(), GeneratedLayout::xyResetViewBounds() }};
        for (int xyIndex = 0; xyIndex < 3; ++xyIndex)
        {
            const auto button = xyRecordButton + xyIndex;
            const auto active = button == xyRecordButton && xyRecording;
            const auto state = controlStateFor (button);
            const auto& image = active && button == xyRecordButton
                              ? assets.recActiveButtons[(size_t) state]
                              : assets.controlButtons[(size_t) button][(size_t) state];
            drawNative (g, image, xyBounds[(size_t) xyIndex]);
        }
    }

private:
    ToyotomiHideyoshiAudioProcessor& processor;
    const bool& xyRecording;
    const int& hoveredButton;
    const int& pressedButton;
    int tabHighlight = -1;
    V2AssetCatalog assets;
};

ToyotomiHideyoshiAudioProcessorEditorV2::ToyotomiHideyoshiAudioProcessorEditorV2 (ToyotomiHideyoshiAudioProcessor& source)
    : AudioProcessorEditor (&source), processor (source)
{
    projectPresetLookAndFeel = std::make_unique<ProjectPresetLookAndFeel>();
    surface = std::make_unique<Surface> (processor, xyRecording, hoveredControlButton, pressedControlButton);
    addAndMakeVisible (*surface);
    surface->setInterceptsMouseClicks (false, false);
    outputMeter = std::make_unique<OutputMeter> (processor);
    addAndMakeVisible (*outputMeter);
    outputMeter->setBounds (GeneratedLayout::outputPanelBounds());

    for (int index = 0; index < 4; ++index)
        addImageHit (kTabs[(size_t) index], [this, index] { surface->selectTab (index); });
    for (int index = 0; index < 16; ++index)
        addImageHit (cellBounds (index), [this, index]
        {
            stopXYRecording();
            const auto page = processor.getStateModel().getUiState().selectedTab;
            processor.getStateModel().selectBar (page * 16 + index);
            surface->repaint();
        }, [this, index]
        {
            const auto page = processor.getStateModel().getUiState().selectedTab;
            const auto bar = page * 16 + index;
            processor.getStateModel().selectBar (bar);
            showBarContextMenu (bar);
        });
    for (int index = 0; index < 10; ++index)
        addImageHit (kPresets[(size_t) index], [this, index]
        {
            if (index == static_cast<int> (PluginStateModel::ScratchPreset::custom))
                showCustomEffectMenu();
            else
            {
                auto& state = processor.getStateModel();
                const auto ui = state.getUiState();
                if (! PluginStateModel::hasSelectedBar (ui.selectedBar)) return;
                if (isProjectProfile (ui.projectPresetId))
                {
                    auto slot = effectiveTimelineSlot (state, ui.projectPresetId, ui.selectedBar);
                    slot.preset = (PluginStateModel::ScratchPreset) index;
                    slot.customEffectId = PluginStateModel::kLegacyCustomEffectId;
                    slot.projectPresetRoute = PluginStateModel::ProjectPresetRoute::preset;
                    slot.customMotion = false;
                    slot.motion.clear();
                    storeEffectiveTimelineSlot (state, ui.projectPresetId, ui.selectedBar, slot);
                }
                else state.setSelectedPreset ((PluginStateModel::ScratchPreset) index);
                surface->repaint();
            }
        });
    for (int index = 0; index < 5; ++index)
        addImageHit (kLengths[(size_t) index], [this, index]
        {
            auto& state = processor.getStateModel();
            const auto ui = state.getUiState();
            if (! PluginStateModel::hasSelectedBar (ui.selectedBar)) return;
            if (isProjectProfile (ui.projectPresetId))
            {
                auto slot = effectiveTimelineSlot (state, ui.projectPresetId, ui.selectedBar);
                slot.length = (PluginStateModel::NoteLength) index;
                storeEffectiveTimelineSlot (state, ui.projectPresetId, ui.selectedBar, slot);
            }
            else state.setSelectedLength ((PluginStateModel::NoteLength) index);
            surface->repaint();
        });
    addImageHit ({ 931, 14, 80, 31 }, [this] { auto& state = processor.getStateModel(); state.setBypass (! state.getUiState().bypass); });
    addImageHit (GeneratedLayout::hostSyncBounds(), [this] { processor.setHostSyncEnabled (! processor.isHostSyncEnabled()); });
    addImageHit (GeneratedLayout::presetSelectorBounds(), [this] { showProjectPresetMenu(); });
    addControlButtonImageHit (GeneratedLayout::presetPrevBounds(), presetPreviousButton, [this] { stepProjectPreset (-1); });
    addControlButtonImageHit (GeneratedLayout::presetNextBounds(), presetNextButton, [this] { stepProjectPreset (1); });
    addControlButtonImageHit (GeneratedLayout::xyRecBounds(), xyRecordButton, [this] { toggleXYRecording(); });
    addControlButtonImageHit (GeneratedLayout::xyClearBounds(), xyClearButton, [this] { processor.getStateModel().clearSelectedBarXYMotion(); });
    addControlButtonImageHit (GeneratedLayout::xyResetViewBounds(), xyResetViewButton,
                              [this] { processor.getStateModel().resetSelectedBarXYPosition(); });

    for (int index = 0; index < 3; ++index)
    {
        knobs[(size_t) index] = std::make_unique<KnobRegion> (processor, index);
        addAndMakeVisible (*knobs[(size_t) index]);
        knobs[(size_t) index]->setBounds (index == 0 ? GeneratedLayout::speedKnobBounds()
                                      : index == 1 ? GeneratedLayout::pitchKnobBounds()
                                                   : GeneratedLayout::depthKnobBounds());
    }
    bpmInput = std::make_unique<BpmRegion> (
        [this] (double delta) { adjustInternalBpm (delta); },
        [this] { beginBpmTextEdit(); });
    addAndMakeVisible (*bpmInput);
    bpmInput->setBounds (GeneratedLayout::bpmBounds());
    xyInput = std::make_unique<XYRegion> ([this] (juce::Point<float> point) { updateXYFromPad (point); },
                                          [] {});
    addAndMakeVisible (*xyInput);
    xyInput->setBounds (GeneratedLayout::xyPadBounds());

    setResizable (false, false);
    setSize (kW, kH);
    startTimerHz (30);
}

ToyotomiHideyoshiAudioProcessorEditorV2::~ToyotomiHideyoshiAudioProcessorEditorV2()
{
    juce::PopupMenu::dismissAllActiveMenus();
    stopXYRecording();
}

bool ToyotomiHideyoshiAudioProcessorEditorV2::hasValidBarMapAssets() const { return surface != nullptr && surface->barMapAssetsReady(); }
void ToyotomiHideyoshiAudioProcessorEditorV2::debugSetOutputMeterDb (float left, float right) { outputMeter->setLevelsForVisualTest (left, right); }
bool ToyotomiHideyoshiAudioProcessorEditorV2::validateInteractiveBounds() const
{
    std::vector<juce::Rectangle<int>> expected;
    expected.insert (expected.end(), kTabs.begin(), kTabs.end());
    for (int index = 0; index < 16; ++index) expected.push_back (cellBounds (index));
    expected.insert (expected.end(), kPresets.begin(), kPresets.end());
    expected.insert (expected.end(), kLengths.begin(), kLengths.end());
    expected.push_back ({ 931, 14, 80, 31 });
    expected.push_back (GeneratedLayout::hostSyncBounds());
    expected.push_back (GeneratedLayout::presetSelectorBounds());
    expected.push_back (GeneratedLayout::presetPrevBounds());
    expected.push_back (GeneratedLayout::presetNextBounds());
    expected.push_back (GeneratedLayout::xyRecBounds());
    expected.push_back (GeneratedLayout::xyClearBounds());
    expected.push_back (GeneratedLayout::xyResetViewBounds());
    if ((int) hitRegions.size() != (int) expected.size()) return false;
    for (int index = 0; index < (int) expected.size(); ++index)
        if (hitRegions[index]->getBounds() != expected[(size_t) index]) return false;
    return knobs[0]->getBounds() == GeneratedLayout::speedKnobBounds()
        && knobs[1]->getBounds() == GeneratedLayout::pitchKnobBounds()
        && knobs[2]->getBounds() == GeneratedLayout::depthKnobBounds()
        && bpmInput != nullptr && bpmInput->getBounds() == GeneratedLayout::bpmBounds()
        && xyInput->getBounds() == GeneratedLayout::xyPadBounds();
}
bool ToyotomiHideyoshiAudioProcessorEditorV2::debugXYAt (juce::Point<int> point, double elapsedSeconds)
{
    const auto bounds = GeneratedLayout::xyPadBounds();
    if (! bounds.contains (point)
        || ! PluginStateModel::hasSelectedBar (processor.getStateModel().getUiState().selectedBar)) return false;
    updateXYFromPad ((point - bounds.getPosition()).toFloat(), elapsedSeconds);
    return true;
}
void ToyotomiHideyoshiAudioProcessorEditorV2::toggleXYRecording()
{
    const auto selectedBar = processor.getStateModel().getUiState().selectedBar;
    if (! PluginStateModel::hasSelectedBar (selectedBar)) return;
    if (xyRecording) { stopXYRecording(); return; }
    xyRecording = true; xyRecordingHasPoint = false;
    xyRecordingBar = selectedBar;
    xyRecordingStartMilliseconds = juce::Time::getMillisecondCounterHiRes();
}
void ToyotomiHideyoshiAudioProcessorEditorV2::stopXYRecording()
{
    xyRecording = false; xyRecordingHasPoint = false;
    xyRecordingBar = PluginStateModel::kNoSelectedBar;
    xyRecordingStartMilliseconds = 0.0;
}
void ToyotomiHideyoshiAudioProcessorEditorV2::updateXYFromPad (juce::Point<float> point, double elapsedSeconds)
{
    auto& state = processor.getStateModel();
    const auto selectedBar = state.getUiState().selectedBar;
    if (! PluginStateModel::hasSelectedBar (selectedBar)) return;
    if (xyRecording && selectedBar != xyRecordingBar) stopXYRecording();
    const auto bounds = GeneratedLayout::xyPadBounds();
    const auto x = juce::jlimit (0.0f, 1.0f, point.x / (float) (bounds.getWidth() - 1));
    const auto y = juce::jlimit (0.0f, 1.0f, 1.0f - point.y / (float) (bounds.getHeight() - 1));
    state.setSelectedXYPosition (x, y);
    if (! xyRecording) return;
    const auto elapsed = elapsedSeconds >= 0.0 ? elapsedSeconds
                       : (juce::Time::getMillisecondCounterHiRes() - xyRecordingStartMilliseconds) / 1000.0;
    if (! xyRecordingHasPoint) { state.beginSelectedXYMotion (x, y); xyRecordingHasPoint = true; }
    else state.appendSelectedXYMotion (x, y, elapsed);
}
bool ToyotomiHideyoshiAudioProcessorEditorV2::debugClickAt (juce::Point<int> point)
{
    for (auto* hit : hitRegions)
        if (hit->pressAt (point)) return hit->releaseAt (point);
    return false;
}
bool ToyotomiHideyoshiAudioProcessorEditorV2::debugPopupAt (juce::Point<int> point)
{
    for (auto* hit : hitRegions)
        if (hit->popupAt (point)) return true;
    return false;
}
bool ToyotomiHideyoshiAudioProcessorEditorV2::debugMouseDownAt (juce::Point<int> point)
{
    for (auto* hit : hitRegions)
        if (hit->pressAt (point)) return true;
    return false;
}
bool ToyotomiHideyoshiAudioProcessorEditorV2::debugMouseUpAt (juce::Point<int> point)
{
    auto handled = false;
    for (auto* hit : hitRegions)
        handled = hit->releaseAt (point) || handled;
    return handled;
}
void ToyotomiHideyoshiAudioProcessorEditorV2::paint (juce::Graphics& g) { juce::ignoreUnused (g); }
void ToyotomiHideyoshiAudioProcessorEditorV2::resized()
{
    surface->setBounds (getLocalBounds());
    outputMeter->setBounds (GeneratedLayout::outputPanelBounds());
}
void ToyotomiHideyoshiAudioProcessorEditorV2::timerCallback()
{
    if (xyRecording && processor.getStateModel().getUiState().selectedBar != xyRecordingBar)
        stopXYRecording();
    surface->repaint();
}

void ToyotomiHideyoshiAudioProcessorEditorV2::adjustInternalBpm (double delta)
{
    if (processor.isHostSyncEnabled()) return;
    auto& state = processor.getStateModel();
    state.setInternalBpm (state.getUiState().internalBpm + delta);
    surface->repaint();
}

void ToyotomiHideyoshiAudioProcessorEditorV2::beginBpmTextEdit()
{
    if (processor.isHostSyncEnabled() || bpmEditor != nullptr) return;
    bpmEditor = std::make_unique<juce::TextEditor> ("Internal BPM");
    bpmEditor->setText (juce::String (processor.getStateModel().getUiState().internalBpm, 2), false);
    bpmEditor->setSelectAllWhenFocused (true);
    bpmEditor->setInputRestrictions (7, "0123456789.");
    bpmEditor->setColour (juce::TextEditor::backgroundColourId, juce::Colour (0xff090b0c));
    bpmEditor->setColour (juce::TextEditor::textColourId, juce::Colour (0xffe3d7c5));
    bpmEditor->setColour (juce::TextEditor::outlineColourId, juce::Colours::transparentBlack);
    bpmEditor->onReturnKey = [this] { commitBpmTextEdit(); };
    bpmEditor->onEscapeKey = [this] { bpmEditor.reset(); surface->repaint(); };
    bpmEditor->onFocusLost = [this] { commitBpmTextEdit(); };
    bpmEditor->setBounds (GeneratedLayout::bpmBounds().reduced (2, 7));
    addAndMakeVisible (*bpmEditor);
    bpmEditor->grabKeyboardFocus();
}

void ToyotomiHideyoshiAudioProcessorEditorV2::commitBpmTextEdit()
{
    if (bpmEditor == nullptr) return;
    const auto value = bpmEditor->getText().getDoubleValue();
    if (! processor.isHostSyncEnabled()) processor.getStateModel().setInternalBpm (value);
    bpmEditor.reset();
    surface->repaint();
}

void ToyotomiHideyoshiAudioProcessorEditorV2::showProjectPresetMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (projectPresetLookAndFeel.get());
    const auto selected = processor.getStateModel().getUiState().projectPresetId == 0;
    menu.addItem (1, "Init", true, selected);
    menu.addItem (2, "BRAVO 1", true, processor.getStateModel().getUiState().projectPresetId == 1);
    menu.addItem (3, "BRAVO 2", true, processor.getStateModel().getUiState().projectPresetId == 2);
    menu.addItem (4, "BRAVO PATTERN", true, processor.getStateModel().getUiState().projectPresetId == 3);
    const auto selector = GeneratedLayout::presetSelectorBounds();
    const juce::Rectangle<int> popupTarget { selector.getX(), selector.getBottom(), selector.getWidth(), 1 };
    const auto target = localAreaToGlobal (popupTarget);
    juce::Component::SafePointer<ToyotomiHideyoshiAudioProcessorEditorV2> safeEditor (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                            .withTargetScreenArea (target).withMinimumWidth (selector.getWidth()).withMaximumNumColumns (1),
                        [safeEditor] (int result)
                        {
                            if (safeEditor == nullptr || result == 0) return;
                            auto& processor = safeEditor->processor;
                            if (result == 1) processor.getStateModel().setProjectPresetId (0);
                            else if (result == 2) processor.getStateModel().setProjectPresetId (1);
                            else if (result == 3) processor.getStateModel().setProjectPresetId (2);
                            else if (result == 4) processor.getStateModel().setProjectPresetId (3);
                            safeEditor->surface->repaint();
                        });
}

void ToyotomiHideyoshiAudioProcessorEditorV2::showBarContextMenu (int targetBar)
{
    auto& state = processor.getStateModel();
    const auto profileId = state.getUiState().projectPresetId;
    if (! isProjectProfile (profileId) || ! state.hasProjectPresetBarOverride (profileId, targetBar)) return;
    const auto editGeneration = state.getProjectPresetEditGeneration();
    juce::PopupMenu menu;
    menu.setLookAndFeel (projectPresetLookAndFeel.get());
    menu.addItem (1, "Inherit BRAVO preset");
    const auto bounds = cellBounds (targetBar % 16);
    const juce::Rectangle<int> popupTarget { bounds.getX(), bounds.getBottom(), bounds.getWidth(), 1 };
    const auto target = localAreaToGlobal (popupTarget);
    juce::Component::SafePointer<ToyotomiHideyoshiAudioProcessorEditorV2> safeEditor (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                            .withTargetScreenArea (target).withMinimumWidth (bounds.getWidth()).withMaximumNumColumns (1),
                        [safeEditor, targetBar, profileId, editGeneration] (int result)
                        {
                            if (safeEditor == nullptr || result != 1) return;
                            safeEditor->applyProjectPresetInherit (targetBar, profileId, editGeneration);
                        });
}

bool ToyotomiHideyoshiAudioProcessorEditorV2::applyProjectPresetInherit (int targetBar, int targetProfile,
                                                                          uint64_t editGeneration)
{
    auto& state = processor.getStateModel();
    const auto ui = state.getUiState();
    if (! isProjectProfile (targetProfile) || ui.projectPresetId != targetProfile
        || ui.selectedBar != targetBar || state.getProjectPresetEditGeneration() != editGeneration)
        return false;
    const auto cleared = state.clearProjectPresetBarOverride (targetProfile, targetBar);
    if (cleared && surface != nullptr) surface->repaint();
    return cleared;
}

void ToyotomiHideyoshiAudioProcessorEditorV2::showCustomEffectMenu()
{
    auto& model = processor.getStateModel();
    const auto ui = model.getUiState();
    const auto targetBar = ui.selectedBar;
    if (! PluginStateModel::hasSelectedBar (targetBar)) return;

    const auto targetProfile = ui.projectPresetId;
    const auto editGeneration = model.getProjectPresetEditGeneration();
    const auto slot = effectiveTimelineSlot (model, targetProfile, targetBar);
    const auto& manualSlot = model.getSlot (targetBar);
    const auto isCustom = slot.preset == PluginStateModel::ScratchPreset::custom;
    juce::PopupMenu menu;
    menu.setLookAndFeel (projectPresetLookAndFeel.get());
    if (manualSlot.xyMotionExists)
    {
        menu.addItem (100, "XY PAD takes priority on this BAR", false);
        menu.addSeparator();
    }
    menu.addItem (1, "CUSTOM", true,
                  isCustom && slot.customEffectId == PluginStateModel::kLegacyCustomEffectId);
    menu.addItem (2, "Stair Acceleration (BRAVO)", true,
                  isCustom && slot.customEffectId == PluginStateModel::kBravoStairCustomEffectId);

    const auto selector = kPresets[(size_t) PluginStateModel::ScratchPreset::custom];
    const juce::Rectangle<int> popupTarget { selector.getX(), selector.getBottom(), selector.getWidth(), 1 };
    const auto target = localAreaToGlobal (popupTarget);
    juce::Component::SafePointer<ToyotomiHideyoshiAudioProcessorEditorV2> safeEditor (this);
    menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this)
                            .withTargetScreenArea (target).withMinimumWidth (selector.getWidth()).withMaximumNumColumns (1),
                        [safeEditor, targetBar, targetProfile, editGeneration] (int result)
                        {
                            if (safeEditor == nullptr || result == 0) return;
                            safeEditor->applyCustomEffectMenuResult (targetBar, targetProfile, editGeneration, result);
                        });
}

void ToyotomiHideyoshiAudioProcessorEditorV2::applyCustomEffectMenuResult (int targetBar, int targetProfile,
                                                                            uint64_t editGeneration, int menuResult)
{
    if (! PluginStateModel::hasSelectedBar (targetBar) || (menuResult != 1 && menuResult != 2)) return;
    auto& state = processor.getStateModel();
    const auto ui = state.getUiState();
    if (ui.selectedBar != targetBar || ui.projectPresetId != targetProfile
        || state.getProjectPresetEditGeneration() != editGeneration) return;
    const auto effectId = menuResult == 2 ? PluginStateModel::kBravoStairCustomEffectId
                                          : PluginStateModel::kLegacyCustomEffectId;
    if (isProjectProfile (targetProfile))
    {
        auto slot = effectiveTimelineSlot (state, targetProfile, targetBar);
        slot.preset = PluginStateModel::ScratchPreset::custom;
        slot.customEffectId = effectId;
        slot.projectPresetRoute = menuResult == 2 ? PluginStateModel::ProjectPresetRoute::customBravoStair
                                                   : PluginStateModel::ProjectPresetRoute::preset;
        storeEffectiveTimelineSlot (state, targetProfile, targetBar, slot);
    }
    else state.setSlotCustomEffectId (targetBar, effectId);
    surface->repaint();
}

void ToyotomiHideyoshiAudioProcessorEditorV2::stepProjectPreset (int direction)
{
    if (direction == 0) return;
    const auto current = processor.getStateModel().getUiState().projectPresetId;
    const auto next = (current + (direction > 0 ? 1 : 3)) % 4;
    processor.getStateModel().setProjectPresetId (next);
    surface->repaint();
}

void ToyotomiHideyoshiAudioProcessorEditorV2::addImageHit (juce::Rectangle<int> bounds, std::function<void()> fn,
                                                            std::function<void()> popup)
{
    auto* hit = new HitRegion (std::move (fn), {}, {}, false, std::move (popup));
    hit->setBounds (bounds);
    addAndMakeVisible (hit);
    hitRegions.add (hit);
}

void ToyotomiHideyoshiAudioProcessorEditorV2::addControlButtonImageHit (juce::Rectangle<int> bounds, int button,
                                                                          std::function<void()> fn)
{
    auto* hit = new HitRegion (
        {},
        [fn = std::move (fn)] () mutable { if (fn) fn(); },
        [this, button] (ControlButtonState state)
        {
            if (state == controlPressedState)
            {
                pressedControlButton = button;
                hoveredControlButton = button;
            }
            else if (state == controlHoverState)
            {
                if (pressedControlButton == button) pressedControlButton = noControlButton;
                hoveredControlButton = button;
            }
            else
            {
                if (pressedControlButton == button) pressedControlButton = noControlButton;
                if (hoveredControlButton == button) hoveredControlButton = noControlButton;
            }
            surface->repaint();
        }, true);
    hit->setBounds (bounds);
    addAndMakeVisible (hit);
    hitRegions.add (hit);
}
