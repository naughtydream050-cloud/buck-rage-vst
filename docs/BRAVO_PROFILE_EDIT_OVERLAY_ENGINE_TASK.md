# Worker packet: shared effective audio slot

One deliverable: resolve the effective profile override consistently for audio
scheduling and final mix metadata, under the approved overlay Plan/AC.

Allowed writes: `Source/PluginProcessor.h`, `Source/PluginProcessor.cpp`,
`Source/TimelineScratchEngine.h`, `Source/TimelineScratchEngine.cpp`,
`tests/TimelineScratchEngineTests.cpp`, `tests/RuntimeSmokeTests.cpp` only.
Depend on the approved profile-state API. Keep BRAVO baseline, absolute BAR 65+,
XY priority, latency and CUSTOM-stair semantics unchanged. Audio-thread work remains
bounded, allocation/lock/UI/I/O/log free.

Use exactly the approved active-profile effective snapshot API.

Verification: build and run `ToyotomiHideyoshiScratchEngineTests` and
`ToyotomiHideyoshiRuntimeSmoke` for BRAVO baseline/effective slot, BAR 64/65,
BAR 70/99 legacy behavior, override dry/inherit, and coherent mix metadata. Also
run `git diff --check`. If toolchain unavailable, report NOT_RUN, not PASS. Do not
modify state serialization or UI.
