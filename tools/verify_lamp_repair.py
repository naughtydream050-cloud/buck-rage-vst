"""Regression for rectangular faceplate alpha holes and a truly unlit REC."""
import hashlib
import json
from pathlib import Path
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
RES = ROOT / 'Resources/ui-v2/runtime-1024'

def main():
    precedent = json.loads((ROOT / '.ai-worker/ui-precedent.json').read_text())
    # Approved reference fingerprints are independent of generated lamp ledgers.
    expected = ['743a75545c039da5055b809369c1d1934508e5470fd748664fd5ec34a6559669',
                '75e556d149386a62323ad5def97edb234ed7af36868fd4c0363f76023868ddda']
    for ref, digest in zip(precedent['file_refs'], expected):
        assert hashlib.sha256((ROOT / ref).read_bytes()).hexdigest() == digest
    face = Image.open(RES / 'static/static_faceplate_1024x683.png').convert('RGBA')
    hole = face.crop((433, 30, 444, 42))
    assert hole.getchannel('A').getextrema() == (0, 0), 'fixture must expose original rectangular alpha hole'
    source = (ROOT / 'Source/PluginEditorV2.cpp').read_text(encoding='utf-8')
    paint = source.split('const auto drawHostLamp =', 1)[1].split('drawHostLamp (hostSync', 1)[0]
    assert 'drawNative (g, lamp, hostLampBounds)' in paint
    assert 'reduceClipRegion' not in paint and 'addEllipse' not in paint, 'do not reopen rectangular corners'
    report = ROOT / 'reports/ui-lamp-repair'
    report.mkdir(parents=True, exist_ok=True)
    comparison = Image.new('RGBA', (150, 90), '#090b0d')
    facts = {}
    for i, state in enumerate(('off', 'on')):
        lamp = Image.open(RES / f'polish/ui_polish_host_sync_{state}.png').convert('RGBA')
        assert lamp.size == (11, 12) and lamp.getchannel('A').getextrema() == (255, 255)
        for xy in ((0, 0), (10, 0), (0, 11), (10, 11)):
            assert max(lamp.getpixel(xy)[:3]) > 0, 'black exposed corner'
        comparison.paste(lamp.resize((44, 48)), (i * 75, 0))
    pack = RES / 'control-restoration'
    original = face.crop((27, 600, 86, 623))
    for i, state in enumerate(('normal', 'hover', 'pressed')):
        idle = Image.open(pack / f'control_restoration_rec_idle_{state}.png').convert('RGBA')
        active = Image.open(pack / f'control_restoration_rec_active_{state}.png').convert('RGBA')
        assert idle.size == active.size == (59, 23)
        assert idle.getchannel('A').getextrema() == active.getchannel('A').getextrema() == (255, 255)
        off = idle.getpixel((18, 11))[:3]; on = active.getpixel((18, 11))[:3]
        assert max(off) - min(off) <= 5 and max(off) < 40, (state, off)
        assert on[0] > on[1] * 2 and on[0] > max(off) * 4, (state, off, on)
        for y in range(23):
            for x in range(59):
                if not (4 <= x < 24 and 4 <= y < 20):
                    assert idle.getpixel((x, y)) == active.getpixel((x, y)), 'non-lamp pixels changed between ON/OFF'
                    if state == 'normal': assert idle.getpixel((x, y)) == original.getpixel((x, y))
        facts[state] = {'idle_center_rgb': off, 'active_center_rgb': on}
        idle.save(report / f'rec-off-{state}.png'); active.save(report / f'rec-on-{state}.png')
    idle = Image.open(pack / 'control_restoration_rec_idle_normal.png')
    active = Image.open(pack / 'control_restoration_rec_active_normal.png')
    comparison.paste(idle, (0, 60)); comparison.paste(active, (75, 60))
    comparison.save(report / 'lamps-off-on-native.png')
    (report / 'measurements.json').write_text(json.dumps(facts, indent=2) + '\n')
    print('LAMP_REPAIR_PASS ' + json.dumps(facts, separators=(',', ':')))

if __name__ == '__main__': main()
