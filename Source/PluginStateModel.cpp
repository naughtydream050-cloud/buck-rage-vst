#include "PluginStateModel.h"
#include <cmath>

namespace
{
constexpr int kStateVersion = 4;
const juce::Identifier rootId { "ToyotomiHideyoshiState" }, globalId { "Global" }, barsId { "Bars" },
                       barId { "Bar" }, slotId { "Slot" }, countId { "Count" }, pointId { "Point" }, xyPointId { "XYPoint" };

void writeSlot (juce::ValueTree& node, const PluginStateModel::TimelineSlot& slot)
{
    node.setProperty ("preset", static_cast<int> (slot.preset), nullptr);
    node.setProperty ("length", static_cast<int> (slot.length), nullptr);
    node.setProperty ("speed", slot.speed, nullptr);
    node.setProperty ("pitch", slot.pitch, nullptr);
    node.setProperty ("depth", slot.depth, nullptr);
    node.setProperty ("customMotion", slot.customMotion, nullptr);
    node.setProperty ("currentX", slot.currentX, nullptr);
    node.setProperty ("currentY", slot.currentY, nullptr);
    node.setProperty ("xyMotionExists", slot.xyMotionExists, nullptr);
    node.setProperty ("xyMotionDurationSeconds", slot.xyMotionDurationSeconds, nullptr);
    node.setProperty ("customEffectId", slot.customEffectId, nullptr);
    for (const auto point : slot.motion)
    {
        juce::ValueTree child (pointId);
        child.setProperty ("x", point.x, nullptr);
        child.setProperty ("y", point.y, nullptr);
        node.addChild (child, -1, nullptr);
    }
    for (const auto point : slot.xyMotion)
    {
        juce::ValueTree child (xyPointId);
        child.setProperty ("x", point.x, nullptr);
        child.setProperty ("y", point.y, nullptr);
        child.setProperty ("t", point.timeSeconds, nullptr);
        node.addChild (child, -1, nullptr);
    }
}
}

PluginStateModel::PluginStateModel() { reset(); }
int PluginStateModel::barIndex (int value) noexcept { return juce::jlimit (0, kNumBars - 1, value); }
float PluginStateModel::finiteClamp (float value, float low, float high, float fallbackValue) noexcept
{
    return std::isfinite (value) ? juce::jlimit (low, high, value) : fallbackValue;
}
std::vector<PluginStateModel::MotionPoint> PluginStateModel::sanitiseMotion (const std::vector<MotionPoint>& input)
{
    std::vector<MotionPoint> output;
    output.reserve (juce::jmin (static_cast<int> (input.size()), kMaxMotionPoints));
    for (const auto point : input)
    {
        if (! std::isfinite (point.x) || ! std::isfinite (point.y)) continue;
        const MotionPoint clamped { juce::jlimit (0.0f, 1.0f, point.x), juce::jlimit (0.0f, 1.0f, point.y), 0.0 };
        if (output.empty() || std::hypot (clamped.x - output.back().x, clamped.y - output.back().y) >= 0.004f)
            output.push_back (clamped);
        if (static_cast<int> (output.size()) == kMaxMotionPoints) break;
    }
    return output;
}
std::vector<PluginStateModel::MotionPoint> PluginStateModel::sanitiseXYMotion (const std::vector<MotionPoint>& input)
{
    std::vector<MotionPoint> output;
    output.reserve (juce::jmin (static_cast<int> (input.size()), kMaxMotionPoints));
    for (const auto point : input)
    {
        if (! std::isfinite (point.x) || ! std::isfinite (point.y) || ! std::isfinite (point.timeSeconds)) continue;
        MotionPoint clamped { juce::jlimit (0.0f, 1.0f, point.x), juce::jlimit (0.0f, 1.0f, point.y),
                               juce::jlimit (0.0, 86400.0, point.timeSeconds) };
        if (! output.empty()) clamped.timeSeconds = juce::jmax (clamped.timeSeconds, output.back().timeSeconds);
        if (output.empty() || std::hypot (clamped.x - output.back().x, clamped.y - output.back().y) >= 0.004f)
            output.push_back (clamped);
        if (static_cast<int> (output.size()) == kMaxMotionPoints) break;
    }
    return output;
}
std::vector<PluginStateModel::MotionPoint> PluginStateModel::presetMotion (ScratchPreset preset)
{
    if (preset == ScratchPreset::off) return {};
    if (preset == ScratchPreset::zigzag) return {{ 0,.75f },{ .25f,.25f },{ .5f,.75f },{ .75f,.25f },{ 1,.75f }};
    if (preset == ScratchPreset::backspin) return {{ 1,.3f },{ .72f,.45f },{ .42f,.65f },{ .12f,.8f }};
    return {{ 0,.65f },{ .35f,.45f },{ .7f,.3f },{ 1,.5f }};
}
void PluginStateModel::reset() { slots = {}; ui = UiState {}; notifyAllDspSlotsChanged(); notifyAllDspXYMotionsChanged(); notifyDspTimingChanged(); }
const PluginStateModel::TimelineSlot& PluginStateModel::getSlot (int bar) const noexcept { return slots[static_cast<size_t> (barIndex (bar))]; }
PluginStateModel::TimelineSlot& PluginStateModel::mutableSlot (int bar) noexcept { return slots[static_cast<size_t> (barIndex (bar))]; }
void PluginStateModel::setDspSlotChangedCallback (std::function<void (int, const TimelineSlot&)> callback)
{
    dspSlotChanged = std::move (callback);
    notifyAllDspSlotsChanged();
}
void PluginStateModel::setDspXYMotionChangedCallback (
    std::function<void (int, const std::vector<MotionPoint>&, uint32_t)> callback)
{
    dspXYMotionChanged = std::move (callback);
    notifyAllDspXYMotionsChanged();
}
void PluginStateModel::setDspTimingChangedCallback (std::function<void (const UiState&)> callback)
{
    dspTimingChanged = std::move (callback);
    notifyDspTimingChanged();
}
void PluginStateModel::notifyDspSlotChanged (int bar)
{
    if (dspSlotChanged) dspSlotChanged (barIndex (bar), slots[(size_t) barIndex (bar)]);
}
void PluginStateModel::notifyDspXYMotionChanged (int bar)
{
    if (! dspXYMotionChanged) return;
    const auto index = barIndex (bar);
    static const std::vector<MotionPoint> noMotion;
    const auto& slot = slots[static_cast<size_t> (index)];
    const auto& motion = slot.xyMotionExists ? slot.xyMotion : noMotion;
    auto& revision = xyDspRevisions[static_cast<size_t> (index)];
    ++revision;
    if (revision == 0) ++revision;
    dspXYMotionChanged (index, motion, revision);
}
void PluginStateModel::notifyAllDspSlotsChanged()
{
    for (int bar = 0; bar < kNumBars; ++bar) notifyDspSlotChanged (bar);
}
void PluginStateModel::notifyAllDspXYMotionsChanged()
{
    for (int bar = 0; bar < kNumBars; ++bar) notifyDspXYMotionChanged (bar);
}
void PluginStateModel::notifyDspTimingChanged()
{
    if (dspTimingChanged) dspTimingChanged (ui);
}
void PluginStateModel::selectTab (int tab)
{
    ui.selectedTab = juce::jlimit (0, 3, tab);
}
void PluginStateModel::selectBar (int bar) { ui.selectedBar = bar == kNoSelectedBar ? kNoSelectedBar : barIndex (bar); }
void PluginStateModel::setBypass (bool enabled) { ui.bypass = enabled; notifyDspTimingChanged(); }
void PluginStateModel::setHostSync (bool enabled) { ui.hostSync = enabled; notifyDspTimingChanged(); }
void PluginStateModel::setInternalBpm (double value)
{
    ui.internalBpm = std::isfinite (value) ? juce::jlimit (kMinInternalBpm, kMaxInternalBpm, value) : 120.0;
    notifyDspTimingChanged();
}
void PluginStateModel::setInternalTimeSignature (int numerator, int denominator)
{
    ui.internalTimeSigNumerator = juce::jlimit (1, 32, numerator);
    static constexpr int validDenominators[] { 1, 2, 4, 8, 16, 32 };
    ui.internalTimeSigDenominator = 4;
    for (const auto value : validDenominators)
        if (denominator == value) { ui.internalTimeSigDenominator = value; break; }
    notifyDspTimingChanged();
}
void PluginStateModel::setProjectPresetId (int id)
{
    ui.projectPresetId = juce::jlimit (0, 3, id);
    notifyDspTimingChanged();
}
juce::String PluginStateModel::projectPresetText (int presetId) noexcept
{
    switch (presetId)
    {
        case 0:  return "Init";
        case 1:  return "BRAVO 1";
        case 2:  return "BRAVO 2";
        case 3:  return "BRAVO PATTERN";
        default: return "Init";
    }
}
void PluginStateModel::setSlotPreset (int bar, ScratchPreset preset)
{
    auto& slot = mutableSlot (bar);
    slot.preset = preset;
    slot.customMotion = false;
    slot.motion = presetMotion (preset);
    slot.customEffectId = kLegacyCustomEffectId;
    notifyDspSlotChanged (bar);
}
bool PluginStateModel::setSlotCustomEffectId (int bar, int customEffectId)
{
    if (customEffectId != kLegacyCustomEffectId && customEffectId != kBravoStairCustomEffectId)
        return false;
    auto& slot = mutableSlot (bar);
    slot.preset = ScratchPreset::custom;
    slot.customEffectId = customEffectId;
    if (customEffectId == kBravoStairCustomEffectId)
    {
        slot.length = NoteLength::quarter;
        slot.speed = 1.0f;
        slot.pitch = 0.0f;
        slot.depth = 0.85f;
    }
    notifyDspSlotChanged (bar);
    return true;
}
void PluginStateModel::setSlotLength (int bar, NoteLength value) { mutableSlot (bar).length = static_cast<NoteLength> (juce::jlimit (0, 4, static_cast<int> (value))); notifyDspSlotChanged (bar); }
void PluginStateModel::setSlotSpeed (int bar, float value) { mutableSlot (bar).speed = finiteClamp (value, kMinSpeed, kMaxSpeed, 1.0f); notifyDspSlotChanged (bar); }
void PluginStateModel::setSlotPitch (int bar, float value) { mutableSlot (bar).pitch = finiteClamp (value, kMinPitch, kMaxPitch, 0.0f); notifyDspSlotChanged (bar); }
void PluginStateModel::setSlotDepth (int bar, float value) { mutableSlot (bar).depth = finiteClamp (value, 0.0f, 1.0f, 0.5f); notifyDspSlotChanged (bar); }
void PluginStateModel::setSlotMotion (int bar, const std::vector<MotionPoint>& motion) { auto& slot = mutableSlot (bar); slot.motion = sanitiseMotion (motion); slot.customMotion = true; slot.preset = ScratchPreset::custom; notifyDspSlotChanged (bar); }
void PluginStateModel::clearSlotMotion (int bar) { auto& slot = mutableSlot (bar); slot.motion.clear(); slot.customMotion = false; if (slot.preset == ScratchPreset::custom) slot.preset = ScratchPreset::off; notifyDspSlotChanged (bar); }
void PluginStateModel::resetSlot (int bar) { mutableSlot (bar) = TimelineSlot {}; notifyDspSlotChanged (bar); notifyDspXYMotionChanged (bar); }
void PluginStateModel::setSelectedPreset (ScratchPreset preset) { if (hasSelectedBar (ui.selectedBar)) setSlotPreset (ui.selectedBar, preset); }
void PluginStateModel::setSelectedLength (NoteLength value) { if (hasSelectedBar (ui.selectedBar)) setSlotLength (ui.selectedBar, value); }
void PluginStateModel::setSelectedSpeed (float value) { if (hasSelectedBar (ui.selectedBar)) setSlotSpeed (ui.selectedBar, value); }
void PluginStateModel::setSelectedPitch (float value) { if (hasSelectedBar (ui.selectedBar)) setSlotPitch (ui.selectedBar, value); }
void PluginStateModel::setSelectedDepth (float value) { if (hasSelectedBar (ui.selectedBar)) setSlotDepth (ui.selectedBar, value); }
void PluginStateModel::setSelectedMotion (const std::vector<MotionPoint>& motion) { if (hasSelectedBar (ui.selectedBar)) setSlotMotion (ui.selectedBar, motion); }
void PluginStateModel::clearSelectedMotion() { if (hasSelectedBar (ui.selectedBar)) clearSlotMotion (ui.selectedBar); }
void PluginStateModel::resetSelectedSlot() { if (hasSelectedBar (ui.selectedBar)) resetSlot (ui.selectedBar); }
void PluginStateModel::setSlotXYPosition (int bar, float x, float y)
{
    auto& slot = mutableSlot (bar);
    slot.currentX = finiteClamp (x, 0.0f, 1.0f, 0.5f);
    slot.currentY = finiteClamp (y, 0.0f, 1.0f, 0.5f);
}
void PluginStateModel::beginSlotXYMotion (int bar, float x, float y)
{
    auto& slot = mutableSlot (bar);
    slot.xyMotion.clear(); slot.xyMotionExists = false; slot.xyMotionDurationSeconds = 0.0;
    appendSlotXYMotion (bar, x, y, 0.0);
}
void PluginStateModel::appendSlotXYMotion (int bar, float x, float y, double elapsedSeconds)
{
    auto& slot = mutableSlot (bar);
    setSlotXYPosition (bar, x, y);
    if (slot.xyMotion.size() < static_cast<size_t> (kMaxMotionPoints))
        slot.xyMotion.push_back ({ slot.currentX, slot.currentY, elapsedSeconds });
    slot.xyMotion = sanitiseXYMotion (slot.xyMotion);
    slot.xyMotionExists = ! slot.xyMotion.empty();
    slot.xyMotionDurationSeconds = slot.xyMotionExists ? slot.xyMotion.back().timeSeconds : 0.0;
    notifyDspXYMotionChanged (bar);
}
void PluginStateModel::clearSlotXYMotion (int bar) { auto& slot = mutableSlot (bar); slot.xyMotion.clear(); slot.xyMotionExists = false; slot.xyMotionDurationSeconds = 0.0; notifyDspXYMotionChanged (bar); }
void PluginStateModel::resetSlotXYPosition (int bar) { setSlotXYPosition (bar, 0.5f, 0.5f); }
void PluginStateModel::setSelectedXYPosition (float x, float y) { if (hasSelectedBar (ui.selectedBar)) setSlotXYPosition (ui.selectedBar, x, y); }
void PluginStateModel::beginSelectedXYMotion (float x, float y) { if (hasSelectedBar (ui.selectedBar)) beginSlotXYMotion (ui.selectedBar, x, y); }
void PluginStateModel::appendSelectedXYMotion (float x, float y, double elapsedSeconds) { if (hasSelectedBar (ui.selectedBar)) appendSlotXYMotion (ui.selectedBar, x, y, elapsedSeconds); }
void PluginStateModel::clearSelectedBarXYMotion() { if (hasSelectedBar (ui.selectedBar)) clearSlotXYMotion (ui.selectedBar); }
void PluginStateModel::resetSelectedBarXYPosition() { if (hasSelectedBar (ui.selectedBar)) resetSlotXYPosition (ui.selectedBar); }

juce::ValueTree PluginStateModel::toValueTree() const
{
    juce::ValueTree root (rootId);
    root.setProperty ("stateVersion", kStateVersion, nullptr);
    juce::ValueTree global (globalId);
    global.setProperty ("selectedTab", ui.selectedTab, nullptr);
    global.setProperty ("selectedBar", ui.selectedBar, nullptr);
    global.setProperty ("bypass", ui.bypass, nullptr);
    global.setProperty ("hostSync", ui.hostSync, nullptr);
    global.setProperty ("internalBpm", ui.internalBpm, nullptr);
    global.setProperty ("internalTimeSigNumerator", ui.internalTimeSigNumerator, nullptr);
    global.setProperty ("internalTimeSigDenominator", ui.internalTimeSigDenominator, nullptr);
    global.setProperty ("projectPresetId", ui.projectPresetId, nullptr);
    root.addChild (global, -1, nullptr);
    juce::ValueTree timeline (barsId);
    for (int bar = 0; bar < kNumBars; ++bar)
    {
        juce::ValueTree node (slotId);
        node.setProperty ("index", bar, nullptr);
        writeSlot (node, slots[static_cast<size_t> (bar)]);
        timeline.addChild (node, -1, nullptr);
    }
    root.addChild (timeline, -1, nullptr);
    return root;
}

bool PluginStateModel::fromValueTree (const juce::ValueTree& root)
{
    if (! root.hasType (rootId)) return false;
    const auto version = static_cast<int> (root.getProperty ("stateVersion", 0));
    if (version < 1 || version > kStateVersion) return false;
    PluginStateModel parsed;
    const auto global = root.getChildWithName (globalId);
    if (global.isValid())
    {
        parsed.ui.selectedTab = juce::jlimit (0, 3, static_cast<int> (global.getProperty ("selectedTab", 0)));
        // A short-lived v4 build persisted a visual TAB highlight.  Deliberately
        // ignore that obsolete property: restored projects open neutral.
        const auto restoredBar = static_cast<int> (global.getProperty ("selectedBar", kNoSelectedBar));
        parsed.ui.selectedBar = restoredBar == kNoSelectedBar ? kNoSelectedBar : barIndex (restoredBar);
        parsed.ui.bypass = static_cast<bool> (global.getProperty ("bypass", false));
        parsed.setHostSync (static_cast<bool> (global.getProperty ("hostSync", true)));
        parsed.setInternalBpm (static_cast<double> (global.getProperty ("internalBpm", 120.0)));
        parsed.setInternalTimeSignature (static_cast<int> (global.getProperty ("internalTimeSigNumerator", 4)),
                                         static_cast<int> (global.getProperty ("internalTimeSigDenominator", 4)));
        parsed.setProjectPresetId (static_cast<int> (global.getProperty ("projectPresetId", 0)));
        // yAxisSpeedEnabled was an experimental opt-in.  Restore every other
        // legacy field but ignore it: vertical speed is now always active.
    }
    const auto timeline = root.getChildWithName (barsId);
    for (int i = 0; i < timeline.getNumChildren(); ++i)
    {
        const auto node = timeline.getChild (i);
        const auto bar = static_cast<int> (node.getProperty ("index", -1));
        if (bar < 0 || bar >= kNumBars) continue;
        // v1 stored 16 Counts beneath each Bar. Migrate its first Count into
        // the single v2 timeline slot, preserving a deterministic legacy value.
        const auto legacyCount = version == 1 ? node.getChildWithName (countId) : juce::ValueTree {};
        const auto source = version == 1 ? legacyCount : node;
        if (! source.isValid()) continue;
        auto& slot = parsed.mutableSlot (bar);
        slot.preset = static_cast<ScratchPreset> (juce::jlimit (0, 9, static_cast<int> (source.getProperty ("preset", 0))));
        slot.length = static_cast<NoteLength> (juce::jlimit (0, 4, static_cast<int> (source.getProperty ("length", 0))));
        slot.speed = finiteClamp (static_cast<float> (source.getProperty ("speed", 1.0)), kMinSpeed, kMaxSpeed, 1.0f);
        slot.pitch = finiteClamp (static_cast<float> (source.getProperty ("pitch", 0.0)), kMinPitch, kMaxPitch, 0.0f);
        slot.depth = finiteClamp (static_cast<float> (source.getProperty ("depth", 0.5)), 0.0f, 1.0f, 0.5f);
        slot.customMotion = static_cast<bool> (source.getProperty ("customMotion", false));
        slot.currentX = finiteClamp (static_cast<float> (source.getProperty ("currentX", 0.5)), 0.0f, 1.0f, 0.5f);
        slot.currentY = finiteClamp (static_cast<float> (source.getProperty ("currentY", 0.5)), 0.0f, 1.0f, 0.5f);
        std::vector<MotionPoint> motion;
        for (int p = 0; p < source.getNumChildren(); ++p)
        {
            const auto point = source.getChild (p);
            if (point.hasType (pointId)) motion.push_back ({ static_cast<float> (point.getProperty ("x", NAN)), static_cast<float> (point.getProperty ("y", NAN)) });
        }
        slot.motion = sanitiseMotion (motion);
        std::vector<MotionPoint> xyMotion;
        for (int p = 0; p < source.getNumChildren(); ++p)
        {
            const auto point = source.getChild (p);
            if (point.hasType (xyPointId)) xyMotion.push_back ({ static_cast<float> (point.getProperty ("x", NAN)), static_cast<float> (point.getProperty ("y", NAN)), static_cast<double> (point.getProperty ("t", NAN)) });
        }
        slot.xyMotion = sanitiseXYMotion (xyMotion);
        slot.xyMotionExists = static_cast<bool> (source.getProperty ("xyMotionExists", false)) && ! slot.xyMotion.empty();
        slot.xyMotionDurationSeconds = slot.xyMotionExists ? slot.xyMotion.back().timeSeconds : 0.0;
        const auto savedCustomEffectId = static_cast<int> (source.getProperty ("customEffectId", kLegacyCustomEffectId));
        slot.customEffectId = slot.preset == ScratchPreset::custom && savedCustomEffectId == kBravoStairCustomEffectId
                                  ? kBravoStairCustomEffectId : kLegacyCustomEffectId;
        if (slot.customMotion) slot.preset = ScratchPreset::custom;
    }
    slots = std::move (parsed.slots);
    ui = parsed.ui;
    notifyAllDspSlotsChanged();
    notifyAllDspXYMotionsChanged();
    notifyDspTimingChanged();
    return true;
}
