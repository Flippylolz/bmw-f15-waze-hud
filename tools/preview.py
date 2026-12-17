"""Package only the five checked synthetic fixtures and their tested outputs."""
from pathlib import Path
import base64
import json
import re
import runpy
import subprocess
import sys

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"
ASSETS = DOCS / "assets"
VERIFY = runpy.run_path(str(ROOT / "tests" / "card_checks.py"))["verify_png"]
PREFIX = "data:image/png;base64,"
STEPS = [
    ("approach", "450 m", "Łazienkowska", "Day", "Turn right in 450 m",
     "One column comes off each side. The mask keeps the arrow, distance and street name while the map disappears."),
    ("near", "250 m", "Łazienkowska", "Day", "Turn right in 250 m",
     "The new distance replaces the previous card. The simulator prepares the hidden image before switching surfaces."),
    ("turn", "50 m", "Łazienkowska", "Night", "Turn right in 50 m",
     "The map switches to a dark palette. The same mask still isolates the turn card in this sample."),
    ("next", "180 m", "Żurawia", "Night", "Turn left in 180 m",
     "The new arrow and street replace the entire previous card. The accented characters stay in the original pixels."),
    ("empty", "Clear", "No turn banner", "Day", "The turn card clears",
     "When the banner disappears, the simulator clears both surfaces. No previous arrow or distance remains."),
]


def read_image(build, mode, frame):
    proc = subprocess.run([str(build / "card"), "bgra", mode],
                          input=frame, capture_output=True, check=True)
    return PREFIX + base64.b64encode(proc.stdout).decode("ascii")


def render(build, check):
    if build.parent != ROOT or not re.fullmatch(r"build(?:-[a-zA-Z0-9_]+)?", build.name):
        raise SystemExit("Expected a local build directory")
    template = (ROOT / "tools" / "preview.template.html").read_text(encoding="utf-8")
    page = DOCS / "preview.html"
    records = json.loads((build / "frames" / "sequence.json").read_text())
    if check:
        saved = page.read_text(encoding="utf-8")
        stored = json.loads(saved.split("const frames = ", 1)[1].split(";\n", 1)[0])
    else:
        ASSETS.mkdir(exist_ok=True, parents=True)
    assert len(records) == len(STEPS)
    frames = []
    for i, (name, label, road, time, title, detail) in enumerate(STEPS):
        item = records[i]
        assert item["name"] == name and set(item) == {"name", "bytes", "surface"}
        item.update(label=label, road=road, time=time, title=title, detail=detail)
        source = (ROOT / "fixtures" / (name + ".bgra")).read_bytes()
        result = (build / "frames" / (name + ".bgra")).read_bytes()
        for key, width, mode, pixels in (("input", 288, "source", source),
                                         ("output", 286, "png", result)):
            uri = stored[i][key] if check else read_image(build, mode, source)
            assert uri.startswith(PREFIX)
            png = base64.b64decode(uri[len(PREFIX):], validate=True)
            VERIFY(png, pixels, width)
            item[key] = uri
            if i == 0:
                asset = ASSETS / (name + "-" + key + ".png")
                if check:
                    assert asset.read_bytes() == png
                else:
                    asset.write_bytes(png)
        frames.append(item)
    data = json.dumps(frames, ensure_ascii=False, separators=(",", ":"), sort_keys=True)
    html = template.replace("__F15_DATA__", data.replace("<", "\\u003c"))
    if check:
        if saved != html:
            raise SystemExit("Preview differs from the checked sequence. Run make preview.")
        print("Preview verified against five synthetic inputs and five output buffers.")
    else:
        page.write_text(html, encoding="utf-8")
        print("Wrote docs/preview.html and two README images.")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[2] not in ("--write", "--check"):
        raise SystemExit("Run make preview or make check-preview.")
    render((ROOT / sys.argv[1]).resolve(), sys.argv[2] == "--check")
