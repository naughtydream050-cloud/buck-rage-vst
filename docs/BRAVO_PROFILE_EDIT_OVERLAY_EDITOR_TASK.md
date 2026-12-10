# Worker packet: effective Editor V2 controls

One deliverable: bind BAR previews and controls to the selected BRAVO profile's
effective slot and add a per-BAR “Inherit BRAVO preset” action, under the approved
overlay Plan/AC.

Allowed writes: `Source/PluginEditorV2.h`, `Source/PluginEditorV2.cpp`,
`tests/RuntimeSmokeTests.cpp` only. Use the approved state and audio resolver APIs.
Preserve visual layout/assets. Reject async menu results if either the captured
BAR or project profile changed. Do not modify DSP or state serialization.

Use exactly the approved effective-slot and edit-generation APIs.

Verification: build and run `ToyotomiHideyoshiRuntimeSmoke` for effective preset,
length/depth values, pending-boundary state, per-BAR revert, and stale popup
generation/profile/BAR rejection. Also run `git diff --check`. If toolchain is
unavailable, report NOT_RUN, not PASS. No CI waiting, packaging or release work.
