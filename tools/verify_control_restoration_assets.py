"""Deterministic checks for the native control-restoration asset contract."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
PACK = ROOT / "Resources/ui-v2/runtime-1024/control-restoration"


def digest(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def main() -> None:
    ledger = json.loads((PACK / "asset-ledger.json").read_text(encoding="utf-8"))
    assert ledger["canvas"] == [1024, 683]
    for control, entry in ledger["controls"].items():
        bounds = entry["bounds"]
        assert bounds == entry["draw_bounds"] == entry["hit_bounds"], control
        expected = bounds[2:]
        for state, asset in entry["states"].items():
            path = PACK / asset["file"]
            assert path.is_file() and digest(path) == asset["sha256"], f"{control}:{state}"
            image = Image.open(path).convert("RGBA")
            assert list(image.size) == expected, f"{control}:{state}:size"
            assert image.getchannel("A").getextrema() == (255, 255), f"{control}:{state}:alpha"
            assert asset["outer_edge_matches_normal"], f"{control}:{state}:edge"
    assert (ROOT / "reports/ui-control-restoration/native-control-comparison.png").is_file()
    assert (ROOT / "reports/ui-control-restoration/native-control-crops.png").is_file()
    print("CONTROL_RESTORATION_ASSETS_PASS")


if __name__ == "__main__":
    main()
