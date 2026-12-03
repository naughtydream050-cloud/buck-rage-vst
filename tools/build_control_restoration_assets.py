"""Create native control states by transforming only approved faceplate crops."""
from __future__ import annotations

import hashlib
import json
from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
FACEPLATE = ROOT / "Resources/ui-v2/runtime-1024/static/static_faceplate_1024x683.png"
DEST = ROOT / "Resources/ui-v2/runtime-1024/control-restoration"
REPORT = ROOT / "reports/ui-control-restoration"

# Measured from the supplied 1024x683 faceplate.  The XY dimensions also match
# the direct RAW-crop manifest; no 1280 coordinate is used.
CONTROLS = {
    "prev": (862, 20, 29, 31),
    "next": (894, 20, 29, 31),
    "rec": (27, 600, 59, 23),
    "clear": (95, 600, 59, 23),
    "reset_view": (159, 600, 82, 23),
}


def sha256(path: Path) -> str:
    return hashlib.sha256(path.read_bytes()).hexdigest()


def warm_hover(image: Image.Image) -> Image.Image:
    """Slightly lift the supplied pixels; never replace their geometry."""
    result = image.copy().convert("RGBA")
    pixels = result.load()
    for y in range(1, max(1, result.height - 1)):
        for x in range(1, max(1, result.width - 1)):
            r, g, b, a = pixels[x, y]
            pixels[x, y] = (min(255, int(r * 1.07) + 1), min(255, int(g * 1.05) + 1),
                               min(255, int(b * 1.02)), a)
    return result


def recessed(image: Image.Image) -> Image.Image:
    """Darken only the existing interior; the original outer edge is unchanged."""
    result = image.copy().convert("RGBA")
    pixels = result.load()
    for y in range(3, max(3, result.height - 3)):
        for x in range(2, max(2, result.width - 2)):
            r, g, b, a = pixels[x, y]
            pixels[x, y] = (min(255, int(r * 0.84) + 4), min(255, int(g * 0.84) + 2),
                               int(b * 0.82), a)
    return result


def active_rec(image: Image.Image) -> Image.Image:
    """Raise the existing REC lamp only, retaining the original red glyph pixels."""
    result = image.copy().convert("RGBA")
    pixels = result.load()
    for y in range(min(4, result.height), min(20, result.height)):
        for x in range(min(4, result.width), min(24, result.width)):
            r, g, b, a = pixels[x, y]
            if a and r > g * 1.25 and r > b * 1.25:
                pixels[x, y] = (min(255, int(r * 1.30) + 18), min(255, int(g * 1.05) + 4), b, a)
    return result


def idle_rec(image: Image.Image) -> Image.Image:
    """Extinguish only the existing red lamp, not the REC label or button."""
    result = image.copy().convert("RGBA")
    pixels = result.load()
    for y in range(4, min(20, result.height)):
        for x in range(4, min(24, result.width)):
            r, g, b, a = pixels[x, y]
            if a and r > g * 1.25 and r > b * 1.25:
                dark = int((r * 0.2126 + g * 0.7152 + b * 0.0722) * 0.45)
                pixels[x, y] = (dark, dark, dark, a)
    return result


def opaque(image: Image.Image) -> bool:
    return image.getchannel("A").getextrema() == (255, 255)


def edge_bytes(image: Image.Image) -> bytes:
    px = image.convert("RGBA").load()
    rows = [bytes(sum((list(px[x, 0]) for x in range(image.width)), [])),
            bytes(sum((list(px[x, image.height - 1]) for x in range(image.width)), []))]
    for y in range(1, image.height - 1):
        rows.append(bytes(px[0, y]) + bytes(px[image.width - 1, y]))
    return b"".join(rows)


def save(image: Image.Image, name: str) -> dict:
    path = DEST / name
    image.save(path, "PNG", optimize=False)
    return {"file": path.name, "sha256": sha256(path), "rgba_size": [image.width, image.height],
            "opaque": opaque(image), "outer_edge_sha256": hashlib.sha256(edge_bytes(image)).hexdigest()}


def paste(canvas: Image.Image, image: Image.Image, bounds: tuple[int, int, int, int]) -> None:
    canvas.paste(image, bounds[:2])


def main() -> None:
    DEST.mkdir(parents=True, exist_ok=True)
    REPORT.mkdir(parents=True, exist_ok=True)
    faceplate = Image.open(FACEPLATE).convert("RGBA")
    ledger = {"schema_version": 1, "canvas": [1024, 683], "faceplate": {"file": str(FACEPLATE.relative_to(ROOT)), "sha256": sha256(FACEPLATE)}, "controls": {}}
    rendered: dict[str, dict[str, Image.Image]] = {}

    for control, bounds in CONTROLS.items():
        x, y, width, height = bounds
        normal = faceplate.crop((x, y, x + width, y + height)).convert("RGBA")
        states = {"normal": normal, "hover": warm_hover(normal), "pressed": recessed(normal)}
        if control == "rec":
            idle = idle_rec(normal)
            states = {"idle_normal": idle, "idle_hover": warm_hover(idle), "idle_pressed": recessed(idle)}
            active = active_rec(normal)
            states.update({"active_normal": active, "active_hover": warm_hover(active), "active_pressed": recessed(active)})
        records = {}
        normal_edge = hashlib.sha256(edge_bytes(normal)).hexdigest()
        for state, image in states.items():
            record = save(image, f"control_restoration_{control}_{state}.png")
            record["outer_edge_matches_normal"] = record["outer_edge_sha256"] == normal_edge
            records[state] = record
        ledger["controls"][control] = {
            "bounds": list(bounds), "draw_bounds": list(bounds), "hit_bounds": list(bounds),
            "state_source": "xyRecording" if control == "rec" else "hovered/pressed control",
            "coverage": "opaque faceplate crop replaces the same mutable rectangle", "states": records,
        }
        rendered[control] = states

    (DEST / "asset-ledger.json").write_text(json.dumps(ledger, indent=2) + "\n", encoding="utf-8")

    panels = []
    for mode in ("normal", "hover", "pressed", "rec_active"):
        panel = faceplate.copy()
        for control, bounds in CONTROLS.items():
            if control != "rec":
                state = mode if mode != "rec_active" else "normal"
            else:
                state = "active_normal" if mode == "rec_active" else f"idle_{mode}"
            paste(panel, rendered[control][state], bounds)
        panels.append(panel)
    comparison = Image.new("RGBA", (2048, 1366), (0, 0, 0, 255))
    for index, panel in enumerate(panels):
        comparison.paste(panel, ((index % 2) * 1024, (index // 2) * 683))
    comparison.save(REPORT / "native-control-comparison.png", "PNG", optimize=False)

    crop_sheet = Image.new("RGBA", (1024, 440), (0, 0, 0, 255))
    for index, panel in enumerate(panels):
        top = panel.crop((840, 8, 925, 60)).resize((170, 104), Image.Resampling.NEAREST)
        bottom = panel.crop((14, 590, 246, 630)).resize((800, 104), Image.Resampling.NEAREST)
        y = index * 110
        crop_sheet.paste(top, (0, y)); crop_sheet.paste(bottom, (190, y))
    crop_sheet.save(REPORT / "native-control-crops.png", "PNG", optimize=False)


if __name__ == "__main__":
    main()
