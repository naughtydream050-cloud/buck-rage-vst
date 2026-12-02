# GLM task: native control-restoration asset package

Create one asset package only.  Do not edit C++ or headers, existing runtime
assets, DSP, state, tests, CMake, or any file outside the explicitly permitted
paths.

Read only the packet references.  From the approved 1024x683 static faceplate,
measure the actual exterior bounds of preset previous/next and XY REC/CLEAR/
RESET VIEW.  Create complete opaque RGBA sprites for normal, hover, pressed;
REC requires both idle and active variants for all three interaction states.
Normal must be the exact original faceplate crop.  Derive hover/pressed only
from that crop without drawing replacement text, arrows, borders, fonts, or
new geometry.  Do not resize a source.  Preserve all outer-edge pixels.

Deliverable package:
`Resources/ui-v2/runtime-1024/control-restoration/`
containing the PNGs and `asset-ledger.json`.  The ledger must record each source
and output SHA-256, RGBA dimensions, integer draw/hit bounds, source state, and
coverage decision.  Also create only
`reports/ui-control-restoration/native-control-comparison.png`, a 1024x683
normal/hover/pressed comparison based on the faceplate; no full editor build.

Verification command: `python tools/verify_control_restoration_assets.py`.
If the verifier does not exist, create it only under `tools/` and keep it limited
to the package ledger, image dimensions, opacity, and edge-position checks.
