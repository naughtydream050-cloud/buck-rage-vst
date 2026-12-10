# BRAVO project-preset per-BAR editability

One outcome: implement the approved `BRAVO_PROFILE_EDIT_OVERLAY_PLAN.md` ACs so
BAR edits remain audible while a BRAVO project profile stays selected.

Required sequence: (1) versioned profile override state and tests; (2) one
effective absolute-BAR slot resolver shared by scheduler and final mix metadata;
(3) bind Editor V2 values/previews to effective slots and add per-BAR revert;
(4) add the bounded two-run performance evidence validator in
`BRAVO_PROFILE_EDIT_OVERLAY_PERF_TASK.md`.
Keep each Hermes/GLM packet bounded to one deliverable, a few explicit files, and
one focused verification command. Do not modify unrelated existing diffs.

Allowed paths, after exact Sol receipt: `Source/PluginStateModel.h/.cpp`,
`Source/PluginProcessor.h/.cpp`, `Source/TimelineScratchEngine.h/.cpp`,
`Source/PluginEditorV2.h/.cpp`, `tests/StateModelTests.cpp`,
`tests/TimelineScratchEngineTests.cpp`, `tests/RuntimeSmokeTests.cpp`.
The performance validator task additionally allows only its two explicitly
listed script/test files.

Do not alter audio semantics outside the approved overlay behavior or change the
existing CUSTOM stair SPEED/PITCH contract. No CI waiting in a GLM packet.

