# HOST SYNC / REC lamp correction

Approved user scope: remove rectangular black surround at HOST SYNC and make
REC idle visibly unlit versus red while recording. Native geometry, font,
button texture, hit areas, DSP, state, parameters and all unrelated UI stay fixed.
Use existing BYPASS opaque native-state asset replacement as canonical approach,
not generated generic controls. Preserve all unrelated dirty files.

One deliverable: a bounded lamp-only repair patch, including a reproducible asset
generator, focused verification, and native on/off comparison PNGs. Only edit
Source/PluginEditorV2.cpp (lamp selection/painting only), relevant lamp sprites,
tools/build_control_restoration_assets.py (REC lamp only), and new
tools/verify_lamp_repair.py plus tools/build_lamp_repair_assets.py if needed.
Do not rewrite faceplate, coordinates, input logic or other buttons.

First inspect native-display host lamp usage and faceplate pixels. HOST SYNC
rectangle must preserve underlying faceplate texture around the circular lamp
in BOTH states; no flat black rectangular backing. REC OFF must use a dark
neutral lamp, not the red pixels baked into the faceplate; ON clear red in all
normal/hover/pressed states. Preserve original text and outer button edges.

Acceptance: verify original BYPASS unchanged, native dimensions and coords,
off/on luminance/color separation, HOST SYNC surround equal to faceplate at the
matching coordinates, REC lamp-only changes, and save native comparison images
under reports/ui-lamp-repair. Verify with python tools/verify_lamp_repair.py.
No CI waiting, artifact download, budget changes or third model in this task.
Report exact edits and checks. No claims of FL verification or read isolation.
