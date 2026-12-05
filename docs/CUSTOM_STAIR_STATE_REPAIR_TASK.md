# CUSTOM effect state checkpoint repair

Task ID: `toyotomi-custom-stair-state-repair-001`; CRITICAL / realtime-dsp.
Plan/AC: `docs/CUSTOM_STAIR_PLAN.md`, `docs/CUSTOM_STAIR_AC.json`.
Selected Jev bundle: `toyotomi-custom-stair-state` (`observe`, `MINIMAL_FALLBACK`,
confidence null, abstain true; no read isolation; actual reads `UNOBSERVED`).

Preserve the partial checkpoint: `customEffectId=-1` field and ValueTree write/read
already exist. Complete only state model + StateModel tests.

Required corrections:
1. Add a setter for a BAR's custom effect ID. Accept only legacy `-1` and BRAVO
   stair ID `1`; reject unknown values without changing any state. Assigning a
   non-CUSTOM preset clears the effect ID; assigning an effect must not rewrite
   motion or XY.
2. Fix tests so legacy format is created by removing the property before load,
   and two BARs round-trip distinct effect IDs (1 and -1). Verify motion and XY
   are unchanged. Revert unrelated edits to pre-existing assertions.
3. Sanitize unknown serialized IDs to -1; do not accept arbitrary 0..100 IDs.

Selected refs / pre-dispatch SHA-256:
- `AGENTS.md`: `e0155d886722676958b60a27e5f0a010d89d5a6c1faf423724072765f7402afc`
- `docs/CUSTOM_STAIR_CONTEXT.md`: `44389ceb1ce9551a03b2a8ed09606367cfc877a0ff20c0055d86d2bc749afea0`
- `Source/PluginStateModel.h`: `1680de4f09af2a26d65f5158134414911547e9b6483d292a36f034a6f9ae4770`
- `Source/PluginStateModel.cpp`: `150f3a34aab41074d039882a5d7e52abf35950ca32d7f9314ee73e8aff86d927`
- `tests/StateModelTests.cpp`: `cea979b3b19f7f2c130a2d0eb8ba788cb75d97e4f99a216d4445e4818a1adc13`

Allowed writes only: `Source/PluginStateModel.h`, `Source/PluginStateModel.cpp`,
`tests/StateModelTests.cpp`. Run exactly `git -C D:\Development\RAZOR_FACE_COMPANY\01_PLUGINS\worktrees\toyotomi-xy-preset-priority diff --check`.
No Editor/Processor/DSP/CMake/CI/package/copy/commit. Report changed paths,
summary, verification and remaining gates. Not overall completion. Reads remain
`UNOBSERVED` unless runtime telemetry proves otherwise.
