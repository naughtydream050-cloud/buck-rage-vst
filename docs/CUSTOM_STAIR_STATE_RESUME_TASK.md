# Worker task: resume CUSTOM stair state persistence

Task ID: `toyotomi-custom-stair-state-resume-001`
Task class/risk: CRITICAL / realtime-dsp (state-only bounded checkpoint).
Plan: `docs/CUSTOM_STAIR_PLAN.md`; AC manifest: `docs/CUSTOM_STAIR_AC.json`.
Read only the selected bundle refs and these two task specs as named context:
`docs/CUSTOM_STAIR_CONTEXT.md`, `docs/CUSTOM_STAIR_STATE_TASK.md`, plus the
state-model source and test files.

## Verified checkpoint

The previous task `toyotomi-custom-stair-state-001` was WORKER_INCOMPLETE.
It added only `int customEffectId = -1` to `PluginStateModel::BarState` in
`Source/PluginStateModel.h`. No verification ran. Preserve this partial change.

## One remaining deliverable

Finish serialization/deserialization for per-BAR `customEffectId`, with absent
values defaulting to legacy CUSTOM. Add focused StateModel tests covering legacy
load, independent effect IDs across BARs after round-trip, and preservation of
existing motion/XY data. Do not change existing preset/parameter IDs.

## Jev Context Router packet

- Mode `observe`; selected ID `toyotomi-custom-stair-state`.
- `MINIMAL_FALLBACK`, null confidence, abstain true; not a semantic high-confidence choice.
- Read isolation false; actual reads `UNOBSERVED` unless measured by runtime.
- Selected refs and pre-dispatch SHA-256:
  - `AGENTS.md`: `e0155d886722676958b60a27e5f0a010d89d5a6c1faf423724072765f7402afc`
  - `docs/CUSTOM_STAIR_CONTEXT.md`: `44389ceb1ce9551a03b2a8ed09606367cfc877a0ff20c0055d86d2bc749afea0`
  - `Source/PluginStateModel.h`: `1680de4f09af2a26d65f5158134414911547e9b6483d292a36f034a6f9ae4770`
  - `Source/PluginStateModel.cpp`: `5a43def88c6ad0915c1feb6a490ec47d3c3b4d063d33118540036f754a9160ff`
  - `tests/StateModelTests.cpp`: `e68904b77d4e2fcb269a0e57ac2daed65a6670520fac4e0bcd79286c47fceb67`
- Writes allowed only to `Source/PluginStateModel.h`, `Source/PluginStateModel.cpp`,
  `tests/StateModelTests.cpp`. No Editor, processor, DSP engine, CMake, packaging,
  CI wait, commit, or promotion.
- Run exactly `git -C D:\Development\RAZOR_FACE_COMPANY\01_PLUGINS\worktrees\toyotomi-xy-preset-priority diff --check`.
- Return changed paths, concise diff summary, verification status, and remaining
  steps. This step is not overall task completion. Reads are `UNOBSERVED` unless
  runtime telemetry proves otherwise.
