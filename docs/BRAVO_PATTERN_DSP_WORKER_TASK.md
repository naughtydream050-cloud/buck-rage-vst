# TOYOTOMI-BRAVO-PATTERN-DSP-001

Task class CRITICAL, risk realtime-dsp. Follow the approved Plan and AC. One bounded outcome: implement and test only the new `stairAccelerate` sound algorithm, without connecting any project selector or changing the existing presets.

Read only `AGENTS.md`, `docs/BRAVO_TEN_SONG_PATTERN_PLAN_20261203.md`, `docs/BRAVO_TEN_SONG_PATTERN_AC.json`, `Source/TimelineScratchEngine.h`, `Source/TimelineScratchEngine.cpp`, `tests/TimelineScratchEngineTests.cpp`, and `Source/BravoProjectPresets.h` as context. Edit only `Source/TimelineScratchEngine.h`, `Source/TimelineScratchEngine.cpp`, `tests/TimelineScratchEngineTests.cpp`. Do not edit state, UI, processor, schedule, assets, policies, reports, CI or other DSP.

Add the new enum value after `custom` to preserve existing numeric IDs. Implement one-beat four-attack retrigger at phases 0, .42, .68, .82 with increasing read speed .8/1/1.25/1.6 and 3ms seam fade. Use the common stereo read position, bounded history and no per-sample allocation/lock. Do not reuse the delayed 125ms motion-capture path if it prevents the first attack. If the current history design cannot safely support this, return INCOMPLETE and explain the precise dependency; do not improvise a different DSP.

Add deterministic test of timing, read-rate direction, bounds and dry exit. Verification command: `git diff --check`. Do not run CI or benchmark in this Worker. Report changed paths, tests run, unfinished items and `WORKER STATUS: COMPLETE` only when the artifact is real.
