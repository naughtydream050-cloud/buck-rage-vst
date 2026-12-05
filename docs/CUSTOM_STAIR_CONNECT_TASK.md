# Worker task: connect CUSTOM BRAVO choice to existing stair effect

Task ID: `toyotomi-custom-stair-connect-001`; CRITICAL / realtime-dsp.
Plan/AC: `docs/CUSTOM_STAIR_PLAN.md`, `docs/CUSTOM_STAIR_AC.json`.
Read first the selected bundle and `docs/CUSTOM_STAIR_CONTEXT.md`.

One deliverable: connect CUSTOM selection and per-BAR routing. State persistence
already exists; `setSlotCustomEffectId(bar, 1)` sets CUSTOM + the approved values
while preserving motion/XY, and `setSlotCustomEffectId(bar, -1)` selects legacy
CUSTOM without clearing motion/XY. Other preset selection clears the effect ID.

Implement only in these allowed files:
- `Source/PluginProcessor.cpp`
- `Source/PluginEditorV2.h`
- `Source/PluginEditorV2.cpp`

Requirements:
- Pack CUSTOM + effect ID 1 as existing `TimelineScratchEngine::Preset::stairAccelerate`;
  keep length/speed/pitch/depth from state. Do not alter engine DSP or audio-thread
  safety, IDs, latency, or project-level BRAVO schedules.
- Clicking the CUSTOM tile opens a two-item menu: legacy CUSTOM and
  Stair Acceleration (BRAVO). No selected BAR means no menu/no change. Cancel is
  a no-op. Async callback must use SafePointer and the BAR captured at menu-open;
  editor destruction or changed BAR cancels.
- If the captured BAR has XY motion, show a disabled menu note that XY has priority.
- The BAR MAP state remains CUSTOM for this effect; do not label it ZIGZAG or
  modify layout/assets. Existing preset UI behavior other than CUSTOM is unchanged.
- Use the active `PluginEditorV2`, not legacy `PluginEditor`.

Jev packet: mode `observe`; selected `toyotomi-custom-stair-connect`;
reason `MINIMAL_FALLBACK`, confidence null, abstain true; not a high-confidence
semantic selection. Read isolation false; actual reads `UNOBSERVED` unless
runtime telemetry proves otherwise.

Selected refs and pre-dispatch SHA-256:
- `AGENTS.md`: `e0155d886722676958b60a27e5f0a010d89d5a6c1faf423724072765f7402afc`
- `docs/CUSTOM_STAIR_CONTEXT.md`: `d45d2dfdd3837eeaada65039f17fd3e94d250a80b57b73d89d72d1c3c613886d`
- `Source/PluginStateModel.h`: `9ea6590f7694fc7705356c2fd94adc1b0364cd94d75f1f3b13fe8ada4b05088a`
- `Source/PluginStateModel.cpp`: `991d84de201a49afc9c343fe563ad54d51e935c8dd103f53a0feca794f465bea`
- `Source/PluginProcessor.h`: `730ad26a922bbf95f259516ce0130ed2cc9c91b6d1fcdd16cb635ae0beff91dd`
- `Source/PluginProcessor.cpp`: `523e6f02e00543b785d773ede0f6b838ce947c3bbc02dbb67f1adf19b86c253f`
- `Source/PluginEditorV2.h`: `c783a3279bef25c3bbe75c8f963e3131425e49a5437de2fa82d85e9816e8b98e`
- `Source/PluginEditorV2.cpp`: `9abd73cfff063be2b75de9c165c895ee9ad11bea07a7c61e4328047451d8489c`
- `Source/TimelineScratchEngine.h`: `d10cba2b3808e37bcc4e88f0168bd868c2a6921e22e9eee2393ebf672aada17e`
- `Source/BravoProjectPresets.h`: `b488e0a7f501b032cb7a6569f066c018e6d34d59c56db323f788afb70ad2e45b`

Run exactly `git -C D:\Development\RAZOR_FACE_COMPANY\01_PLUGINS\worktrees\toyotomi-xy-preset-priority diff --check`.
No CMake/CI wait, tests, packaging, commit, D copy, candidate/final/Program Files.
Return changed paths, verification, and remaining gates only. This is not complete.
