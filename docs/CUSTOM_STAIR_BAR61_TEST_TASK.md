# Actual BAR 61 parity test

Task ID: toyotomi-custom-stair-bar61-tests-20261206
Class: CRITICAL; risk: realtime-dsp. One deliverable: repair actual BAR61 comparison in tests/RuntimeSmokeTests.cpp only.
Read only docs/CUSTOM_STAIR_PLAN.md, docs/CUSTOM_STAIR_AC.json, Source/BravoProjectPresets.h, Source/PluginProcessor.cpp, Source/PluginStateModel.cpp and the affected test function.
Retain all existing diffs. Do not edit production code, documentation, thresholds, or other tests.
Compare CUSTOM quarter-note selection with actual projectPresetId 3 at absolute BAR61. Feed identical stereo input through at least one preceding BAR to prime history; begin before PPQ240, then render BAR61 and its following empty BAR. Confirm nonzero wet output, not merely equal Dry. Preserve fixed 1024-sample output alignment. Assert reference equality with existing quantization tolerance (1e-3), and print maximum error plus wet-vs-dry difference. Keep the comparison source actual schedule, not synthetic direct packed slot. No CI, commit, packaging or promotion.
Verification: git diff --check -- tests/RuntimeSmokeTests.cpp
Return concrete changed function, verification exit, remaining native test requirement, and WORKER STATUS: COMPLETE only for this bounded edit. Never claim native tests ran if unavailable.
