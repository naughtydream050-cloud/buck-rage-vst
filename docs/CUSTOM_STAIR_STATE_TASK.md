# Worker task: CUSTOM stair state persistence only

Task ID: `toyotomi-custom-stair-state-001`
Task class/risk: CRITICAL / realtime-dsp (shared gate; this packet itself edits state only).
Plan: `docs/CUSTOM_STAIR_PLAN.md`; AC manifest: `docs/CUSTOM_STAIR_AC.json`.
Read first: `docs/CUSTOM_STAIR_CONTEXT.md`, `Source/PluginStateModel.h`,
`Source/PluginStateModel.cpp`, `tests/StateModelTests.cpp`.

## Jev Context Router packet

- Mode: `observe`; selected bundle: `toyotomi-custom-stair-state`.
- Selection: `MINIMAL_FALLBACK`, `confidence=null`, `abstain=true`; not a high-confidence semantic choice.
- Read isolation: `false`; actual worker reads: `UNOBSERVED` unless runtime telemetry proves otherwise.
- Selected refs and pre-dispatch SHA-256:
  - `AGENTS.md`: `e0155d886722676958b60a27e5f0a010d89d5a6c1faf423724072765f7402afc`
  - `docs/CUSTOM_STAIR_CONTEXT.md`: `44389ceb1ce9551a03b2a8ed09606367cfc877a0ff20c0055d86d2bc749afea0`
  - `Source/PluginStateModel.h`: `08d35963d6503f749c5e73f768e36ed045112bc22393892c9c7b7f89bc3904e7`
  - `Source/PluginStateModel.cpp`: `5a43def88c6ad0915c1feb6a490ec47d3c3b4d063d33118540036f754a9160ff`
  - `tests/StateModelTests.cpp`: `e68904b77d4e2fcb269a0e57ac2daed65a6670520fac4e0bcd79286c47fceb67`
- Allowed tools: read these refs, edit only the three allowed write paths, run the one verification command below.

## One deliverable

Implement a backward-compatible per-BAR `customEffectId` in the state model,
with a legacy default when absent. Preserve existing CUSTOM motion and XY data;
do not alter existing preset IDs or parameter IDs. Add focused state tests for
legacy load, independent per-BAR round-trip, and preservation of motion/XY.

## Scope

Allowed writes only:
- `Source/PluginStateModel.h`
- `Source/PluginStateModel.cpp`
- `tests/StateModelTests.cpp`

No Editor, Processor, DSP engine, CMake, UI, report, or other files. Do not
implement routing or alter behavior beyond storing/loading the new ID. Do not
commit, build CI, package, copy, or promote artifacts.

## Verification

Run exactly `git -C D:\Development\RAZOR_FACE_COMPANY\01_PLUGINS\worktrees\toyotomi-xy-preset-priority diff --check`.
Return changed paths, concise diff summary, command exit/result, and remaining
steps. Do not claim the feature complete. Actual file reads are unobserved unless
the launcher records otherwise.
