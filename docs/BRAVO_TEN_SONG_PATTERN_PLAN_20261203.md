# BRAVO-inspired sparse pattern: analysis and implementation gate

Status: APPROVED FOR BOUNDED LOCAL PROTOTYPE by user reply `どうぞ` on 2026-12-03; release and D placement remain gated.

## Evidence

- Ten local originals: 4 tracks from What If I Dropped This Vol. 3, 3 from CRASH THE SYSTEM, 3 from Greenlight The Chaos. Exact filenames, SHA-256, duration and candidate times are in `reports/bravodomo-preset-analysis/bravo-ten-song-pattern-20261203.json`.
- Offline four-onset acceleration detector returned 115 **unverified signal candidates**. Each eighth of song duration had candidates in 5 to 8 of 10 tracks; no reliable recurring exact time or BAR position was established. One track had zero candidates.
- Candidate median inter-onset gaps: 0.21, 0.13, 0.07 seconds. These are not a measured pitch curve or proof of FX.
- The only two user-audition-positive locations in this sample are original BRAVO 1 at 155.976/162.83 = 95.8% and original BRAVO 2 at 153.192/252.59 = 60.6%. They are separate from the 115 unconfirmed detections.
- No human or model listening to all ten full tracks was performed. The proposed pattern is BRAVO-inspired, not a transcription of those songs.

## One-preset prototype design, not measured original positions

- New selector item: `BRAVO PATTERN`, separate from Init, BRAVO 1 and BRAVO 2. Existing 64 manual BARs and XY data remain stored unchanged.
- Use a fixed 100-host-BAR template, beginning at Host BAR 1. This is a *composition template*, not automatic song-length fitting. Beyond BAR 100 is dry.
- Place short accelerating-stair events around BAR 61 and BAR 96 (two user-positive relative positions projected onto this 100-BAR template). Add one low-depth event around BAR 81 as an explicitly designed bridge, motivated only by broad late-quarter candidate coverage. All other BARs remain dry. Never repeat modulo 4, 8 or 64.
- Each event aims for four related cut/retrigger attacks with decreasing spacing, approximate starting reference 0.21→0.13→0.07 seconds, and read-speed rise causing natural pitch rise. Adapt timing to host BPM and constrain playback to available history. These numbers are a *design target*, not measured BRAVO processing parameters.
- Existing `TimelineScratchEngine` presets do not directly implement this accelerating-stair behavior. A new realtime DSP path and project-state/UI integration are therefore CRITICAL work; do not represent a static schedule of existing presets as equivalent.

## Required approval and AC before product code

The earlier user choice `1` authorized approximate signal analysis and a one-preset direction. The subsequent user reply `どうぞ` approved the proposed fixed 100-BAR schedule and new realtime algorithm for a local prototype. This does not approve untested builds or release promotion.

1. AC-01: Init, BRAVO 1/2, manual 64 BAR, XY precedence, save/restore, bypass and 1024-sample latency are bitwise or otherwise justified-regression-equivalent.
2. AC-02: At 44.1/48/96 kHz and variable blocks, only template BARs 61, 81 and 96 produce the new event; first sample outside each duration and BAR 101+ are dry after delay alignment.
3. AC-03: Four cut/retrigger attacks have strictly decreasing host-tempo-relative gaps; diagnostic read-rate and pitch direction rise across each event. Stereo channels share the same read timeline.
4. AC-04: Seek, stop, loop wrap, history starvation, BAR transitions, DEPTH 0 and bypass stay finite, bounded and click-safe; audio thread adds no allocation, lock, ValueTree, file I/O or logging.
5. AC-05: Synthetic-reference tests, old/new comparison WAV, native regression, 18-condition performance gate, Windows CI, Jev per-AC judgement and Codex review all pass on one source SHA before a new D manual-test bundle. FL audition remains NOT TESTED until the user tests it.
