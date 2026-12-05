# CUSTOM stair: bounded intermediate context

## Active baseline
- Worktree: `01_PLUGINS/worktrees/toyotomi-xy-preset-priority`.
- Branch: `codex/xy-preset-priority-switch`.
- Source baseline: `b685eab3378a60e86c68d87d8c4728467c271569`.
- Preserve all existing dirty/untracked files. Historical STATE/CURRENT_TASK and
  the old XY context-pack describe other tasks; they are not current completion evidence.

## Approved goal
CUSTOM offers an existing CUSTOM option and Stair acceleration (BRAVO).
Reuse stairAccelerate: phases 0/.42/.68/.82, rates .8/1/1.25/1.6,
depth .85, length 1 BAR, speed 1, pitch 0. Do not invent DSP or generate XY.
Add a per-BAR customEffectId with a legacy default; retain existing preset IDs,
motion and XY data. Other preset selection clears the effect ID. Existing XY
priority remains. Cancel, changed BAR and closed Editor must not apply selection.
BAR MAP must identify the chosen effect, not mislabel it ZIGZAG.

## Three bounded packets
1. `custom-stair-state`: PluginStateModel.h/.cpp; preserve old state and motion;
   add focused StateModel round-trip/independent-BAR coverage.
2. `custom-stair-connect`: PluginProcessor.cpp and PluginEditorV2.h/.cpp;
   route the saved per-BAR ID to existing `stairAccelerate`; no engine
   algorithm changes, no new visual skin or coordinates. The state setter
   applies the approved LENGTH/SPEED/PITCH/DEPTH and preserves motion/XY.
3. `custom-stair-tests`: StateModelTests.cpp, RuntimeSmokeTests.cpp,
   TimelineScratchEngineTests.cpp and CMakeLists.txt; test matching BAR61 output,
   menu lifecycle, adjacent Dry BAR, XY priority, bypass and 1024-sample latency.

Only the current packet's explicit write paths may be changed. UI helper source
may be added to a packet after a targeted include check, not repository-wide reading.
Excluded from Worker input: other worktrees, old CI dumps, track-analysis logs,
source audio, artifacts, unrelated UI work, all credentials. Exclusion is not deletion.

## Execution contract
Router observe; no read-isolation claim. Register sources before dispatch.
Codex must freeze numbered AC and a current CRITICAL receipt before audio wiring;
this context document is not that receipt. Each GLM task has one bounded outcome
and one real verification command; CI waits and promotion are separate.
On timeout inspect partial diff and verification, retain verified progress only.
Use DeepSeek only once and only under the current task-class fallback policy.
Record input SHA, bundle IDs, changed paths, verification, failure stage, remaining
work and actual model telemetry. Cost/baseline/savings are UNKNOWN if unmeasured.
No tests have run for this feature; no implementation or new D build exists yet.
FL validation: NOT TESTED. Do not touch candidate/final/Program Files.
