"""Offline ten-track acceleration pattern triage; not an FX classifier."""
import argparse
import json
from pathlib import Path

from detect_bravo_acceleration import analyze


TRACKS = (
    ("bravodomo_-_What_If_I_Dropped_This_Vol._3", (3, 4, 6, 8)),
    ("bravodomo_-_CRASH_THE_SYSTEM", (3, 6, 9)),
    ("bravodomo_-_Greenlight_The_Chaos", (3, 6, 9)),
)


def collect(root):
    songs = []
    for album, numbers in TRACKS:
        for number in numbers:
            matches = sorted((root / album).glob(f"* - {number:02d} *.mp3"))
            if len(matches) != 1:
                raise ValueError(f"Expected one track {album}/{number:02d}, got {len(matches)}")
            path = matches[0]
            result = analyze(path)
            duration = result["duration_seconds"]
            events = result["candidates"]
            songs.append({
                "album": album,
                "track_number": number,
                "filename": path.name,
                "sha256": result["source_sha256"],
                "duration_seconds": duration,
                "candidates": events,
                "candidate_count": len(events),
                "occupied_eighths": sorted({min(7, int(8 * e["start_seconds"] / duration)) for e in events}),
            })
    coverage = [sum(i in song["occupied_eighths"] for song in songs) for i in range(8)]
    counts = [sum(min(7, int(8 * e["start_seconds"] / song["duration_seconds"])) == i
                  for song in songs for e in song["candidates"]) for i in range(8)]
    return {
        "schema": "toyotomi.bravo.ten-song-pattern.v1",
        "status": "UNVERIFIED_SIGNAL_CANDIDATES",
        "method": "four related spectral onsets with decreasing intervals; 8 equal song-duration bins",
        "limitations": "No listening, FX identity, musical downbeat, pitch contour, or exact BAR position established; ordinary drum fills may match.",
        "song_count": len(songs),
        "candidate_counts_by_eighth": counts,
        "songs_with_candidates_by_eighth": coverage,
        "songs": songs,
    }


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("--input-root", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    report = collect(args.input_root)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"songs": report["song_count"], "counts": report["candidate_counts_by_eighth"],
                      "coverage": report["songs_with_candidates_by_eighth"]}))
