# BRAVO Project Preset: Editable Per-BAR Overrides

Status: PENDING Sol CRITICAL review. This expands beyond the approved CUSTOM
SPEED/PITCH plan; that receipt does not authorize this work.

## Behavior

- While BRAVO 1, BRAVO 2, or BRAVO PATTERN is selected, edits to a selected BAR
  create an override for that profile and BAR. Unedited BARs continue inheriting
  the original immutable profile. BRAVO's no-override audio must remain identical.
- Override presence is explicit: an OFF override is dry; absence inherits. Preset,
  LENGTH, SPEED, PITCH, and DEPTH controls show/edit the effective slot, not the
  hidden Init slot. On inherited fixed BRAVO stair slots, SPEED/PITCH are not
  editable; explicitly choosing CUSTOM Stair creates a CUSTOM route that uses
  the separately approved CUSTOM SPEED/PITCH behavior. Editing LENGTH/DEPTH on a
  fixed BRAVO stair preserves its fixed route identity; never infer CUSTOM from
  the shared stair engine enum. Revert-to-profile clears only the selected BAR.
- Overrides are separate per profile, BAR 1-64 only, and never alias absolute
  BAR 65+. Init remains the existing non-destructive manual map. Switching
  profiles preserves each profile's overrides. XY data and XY priority stay
  separate and unchanged.
- Freeze the state API before dependent packets: an override value carries an
  explicit `present` bit plus the complete slot and route identity; model methods
  are `hasProjectPresetBarOverride(profileId, bar)`,
  `getProjectPresetBarOverride(profileId, bar)`,
  `setProjectPresetBarOverride(profileId, bar, slot)`,
  `clearProjectPresetBarOverride(profileId, bar)`, and a monotonic
  `getProjectPresetEditGeneration()`. Valid profile IDs are 1-3 and BAR indices
  0-63. The processor publishes one bounded lock-free snapshot of the active
  profile's effective 64 slots and override mask. No task may invent a second
  source of truth.
- Add a versioned state extension. Legacy state loads with zero profile overrides
  while preserving its manual map, XY data, IDs, and current profile behavior.
  Document that older binaries may reject state files written by the new version.
- For BAR 1-64, audio scheduling and final mix-depth/active metadata use the same
  effective override slot. Preserve the current BRAVO behavior outside that range:
  engine events at BAR 65+ remain on the existing absolute schedule, and their
  final mix metadata keeps the existing modulo-64 base-profile lookup. Overrides
  never leak to BAR 65+ (including a bar with the same modulo index). This avoids
  silently changing the existing BAR 70/99 output while implementing visible-map
  edits. No audio-thread allocation, lock, ValueTree/UI access, I/O, or logging.
- Publish a coherent profile/BAR slot+mix snapshot at the next BAR boundary. The
  current BAR keeps its old slot and mix together; stopped playback, start, seek,
  loop, profile switch, and revert latch the new snapshot at the destination BAR
  boundary. Editor previews show the stored effective values for the selected BAR
  and mark edits pending until that BAR next begins. Async results validate a
  captured edit-generation as well as profile and BAR, so switching away and back
  still invalidates an old popup.
- Editor values show the effective slot that will sound on the selected BAR's next
  entry. If that same BAR is currently sounding and an edit is queued, draw a small
  amber pending marker inside its existing BAR mini cell; do not move controls or
  add image assets.
- Add a small BAR-cell context action “Inherit BRAVO preset” only when a BRAVO
  profile override exists. Do not change visual assets/layout or overload XY CLEAR.
- Existing CUSTOM stair SPEED/PITCH semantics remain exactly as separately
  approved; fixed BRAVO profile stairs do not gain those multipliers.

## Verification and release

See `BRAVO_PROFILE_EDIT_OVERLAY_AC.json`. Verify before/after renders for no
overrides including BAR 70/99, profile/BAR isolation, OFF versus inherit,
save/restore, Init and profile switching, effective UI values, BAR 64/65 boundary,
seek/loop, XY, bypass, stereo, 1024-sample alignment, real Wet, and audio-thread
constraints. Each staged packet runs its focused existing test executable; missing
local toolchain is NOT_RUN, never PASS. Run all existing StateModel, ScratchEngine,
Runtime Smoke and XY Engine tests, same-SHA Windows CI, comparison renders and the
two-run 18-condition performance gate. Jev judges each AC; Codex reviews diff and
evidence. D delivery remains blocked until every release gate passes.

Performance evidence is generated after the final implementation commit and
stored in `D:/Development/CI_RELAY/Toyotomi-profile-overlay`, outside the
source worktree. The bounded validator named in AC-15 checks
two distinct run manifests against that exact source commit, all 18 condition
rows per run, retained raw measurement-log hashes, and the existing p99/max
limits. It fails closed on missing, duplicate, stale, mismatched, or over-limit
evidence. Validator mutation tests are a separate deterministic test.

