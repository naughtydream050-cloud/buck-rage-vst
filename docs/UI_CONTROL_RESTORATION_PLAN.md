# UI Control Restoration Plan

## Scope

Restore only project-preset previous/next, XY REC, CLEAR, and RESET VIEW at
the 1024 x 683 native canvas.  The approved source is the current static
faceplate and its original standalone XY button art.  Replace the generated
`control_polish_*` artwork; do not alter the project-preset menu, BYPASS,
DSP, XY processing, serialized state, parameter IDs, or latency.

## Asset contract

Each state is a complete opaque native-pixel sprite.  It is cropped from the
approved 1024 faceplate at the final control bounds, then modified only by a
restrained pixel-preserving brightness/shadow treatment: normal is unchanged,
hover is subtly brighter, and pressed has an internal recessed shadow with a
weak amber lift.  No new glyph, border, font, shape, gradient, scaling, or
coordinate system is permitted.  REC has idle and active variants for each
normal, hover, and pressed state, and the active lamp stays visible.

The asset ledger records input hashes, output hashes, RGBA dimensions, final
draw/hit bounds, state source, and the stale-faceplate coverage decision.
Every sprite dimension equals its draw and hit rectangle exactly.

## Execution order

1. Build the native sprite package and a full-size comparison image.  Reject it
   if it shifts an original edge, exposes old artwork, clips a label, or adds
   a bright-yellow rectangular treatment.
2. After visual approval, switch the Editor to exactly one sprite per state and
   align `GeneratedLayout` and transparent hit regions to the ledger.
3. Add deterministic asset, geometry, lifecycle, and mouse-state regression.
   A press activates once only on an inside release; outside release, focus loss,
   and editor destruction cancel the visual press.

## Delivery gates

Use the project-scoped Jev Context Router in `observe` mode before each bounded
GLM task.  Packets record selected bundle IDs, input hashes, allowed/write paths,
verification command, changed paths, diff hash, duration, failure stage, and
remaining work.  `observe` is not read isolation.  GLM gets one package at a
time; DeepSeek may receive the identical packet once only after a qualifying
GLM failure.  Native visual acceptance precedes Editor connection.  Same-SHA
Runtime Smoke, StateModel, DSP regression, Windows CI, Jev scope/evidence review,
and Codex review precede manual-test placement.  FL validation remains NOT TESTED.
