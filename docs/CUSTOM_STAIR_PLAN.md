# CUSTOM Stair Effect — Critical Plan

Baseline: `b685eab3378a60e86c68d87d8c4728467c271569` in `codex/xy-preset-priority-switch`.
Preserve all pre-existing dirty and untracked data. No other worktree is in scope.

CUSTOM gains one selectable recipe, `Stair Acceleration (BRAVO)`, reusing the existing `stairAccelerate` engine behavior. Parameters: phases `0,.42,.68,.82`, rates `.8,1,1.25,1.6`, depth `.85`, length `1 BAR`, speed `1`, pitch `0`. It is not an XY trajectory and introduces no new DSP algorithm.

Persist a backward-compatible per-BAR `customEffectId`; absent means legacy CUSTOM. Preserve motion/XY and existing preset/parameter IDs. Selecting another preset clears the effect ID. XY remains higher priority. Menu cancel, BAR change or editor destruction applies nothing. BAR MAP must not render this effect as ZIGZAG. No global layout, unrelated UI, or candidate/final/Program Files changes.

## Acceptance criteria
- AC-01: A session without `customEffectId` loads with legacy CUSTOM behavior.
- AC-02: The new effect ID round-trips on its own BAR and does not leak to another BAR.
- AC-03: Serialization preserves existing motion and XY trajectory bytes/values.
- AC-04: Existing preset IDs and parameter IDs remain unchanged.
- AC-05: CUSTOM menu offers legacy CUSTOM and Stair Acceleration (BRAVO); cancel is a no-op.
- AC-06: No selected BAR means no application; a changed BAR or closed Editor cancels the pending choice.
- AC-07: Applying BRAVO sets phases `0/.42/.68/.82`, rates `.8/1/1.25/1.6`, depth `.85`, length `1 BAR`, speed `1`, pitch `0`.
- AC-08: Only the selected BAR routes to existing `stairAccelerate`; no new DSP algorithm is introduced.
- AC-09: Selecting another preset clears only the added effect ID and preserves legacy CUSTOM motion/XY data.
- AC-10: State-driven BAR MAP preview identifies BRAVO and never labels it ZIGZAG.
- AC-11: Existing XY priority is unchanged; where XY wins, the UI makes that priority clear.
- AC-12: Bypass semantics and existing preset behavior are unchanged.
- AC-13: At identical input/state, CUSTOM BRAVO output matches the existing `stairAccelerate` engine configured with the approved CUSTOM recipe (including `1 BAR`); phases, rates and depth are measured. Per the user's option 1 clarification on 2026-12-05, BAR 61 is the stair-effect behavior reference, not a promise of sample-identical duration: BRAVO PATTERN BAR 61 itself uses `quarter` length.
- AC-14: The adjacent empty BAR is dry; stereo, depth zero, seek/loop/stop and 1024-sample latency remain correct.
- AC-15: No audio-thread allocation, lock, UI/state access, I/O or logging is added; existing performance gates pass.
- AC-16: Same-source Windows CI and deterministic tests pass; Jev reviews every AC and Codex checks diff/provenance before any D manual-test copy. Candidate/final/Program Files stay untouched; FL Studio remains NOT TESTED until user testing.

The user's supplied seven completion categories are decomposed into AC-01..16 only to satisfy the shared critical gate manifest; behavior and release scope are unchanged.

Verification is deterministic tests plus an output comparison render. Any AC change requires updating and rehashing this Plan before implementation.

## User clarification — AC-13

The user selected option 1: retain the approved one-BAR CUSTOM duration. BAR 61's quarter-note duration is not copied; comparison is against the same existing stair engine with the approved one-BAR settings. This is an acceptance-criterion clarification only; production DSP parameters and behavior are unchanged.
