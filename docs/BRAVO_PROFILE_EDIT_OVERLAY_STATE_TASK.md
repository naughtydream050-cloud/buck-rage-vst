# Worker packet: profile override state

One deliverable: add explicit profile-and-BAR override presence/value state with
versioned persistence and legacy loading, under the approved overlay Plan/AC.

Allowed writes: `Source/PluginStateModel.h`, `Source/PluginStateModel.cpp`,
`tests/StateModelTests.cpp` only. Preserve Init manual map, XY state, existing IDs,
and unrelated worktree changes. A stored OFF override must differ from no override.

Implement exactly the Plan's frozen override API and route identity.

Verification: build and run `ToyotomiHideyoshiStateTests` (legacy schema load,
profile-isolated override round-trip, OFF versus absent, route identity, invalid input). Also run
`git diff --check`. If the local toolchain is unavailable, report the test as
NOT_RUN, not PASS. Do not modify processor, engine, UI, DSP, or artifacts.
