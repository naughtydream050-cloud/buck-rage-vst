# Worker packet: bounded performance evidence validator

One deliverable: implement a deterministic validator for the two overlay
performance-run manifests required by AC-15. This is evidence tooling only; do
not modify product DSP or relax any threshold.

Allowed writes: `scripts/bravo-profile-overlay-performance.mjs` and
`tests/bravo-profile-overlay-performance-validator.test.mjs` only.

The validator accepts exactly two `--run <json>` inputs. Require distinct run
IDs, the same source HEAD, exactly 18 unique conditions per run (44.1/48/96 kHz
× fixed/variable blocks), existing p99 <= 0.50 and maximum <= 0.80 limits, and
each raw benchmark log's SHA-256. Preserve/report every measured row;
malformed, missing, stale, or source-mismatched evidence fails closed. Reuse
the existing XY benchmark evidence contract where possible.

Verification: `node --test tests/bravo-profile-overlay-performance-validator.test.mjs`.
Include passing and mutation cases for wrong SHA, duplicate run, missing row,
duplicate condition, malformed metric, and each threshold boundary. Run
`git diff --check`. No CI waiting, benchmark execution, artifact placement, or
changes to the existing XY performance contract.
