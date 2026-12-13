# Bounded AC-12 regression test task

At source HEAD `55e46ae03f6dc58d5507ebe3faadc41f06d8e579`, add one assertion to `tests/RuntimeSmokeTests.cpp` near the existing `bravo-profile-edit-overrides-bar-and-inherit-preserves-init-state` scenario. Demonstrate that clearing selected-bar XY and clicking RESET VIEW do not erase an explicit BRAVO profile override, while the manual XY trajectory changes only as intended. Use the existing test helpers and preserve all prior assertions. Do not edit production code, any other test, Plan, AC, receipts, assets or configuration. One artifact: this test-file diff.

Run `git diff --check`. If a local C++ build is unavailable, report the native test as NOT_RUN; do not claim PASS. The orchestrator will run Windows CI on the resulting exact source. This is AC-12 evidence only, not a release judgment.
