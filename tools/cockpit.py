"""Bundle the controller, X5 illustration, route images and Mac turn sample."""
from pathlib import Path
from html import escape
import base64
import json
import re
import runpy
import sys

ROOT = Path(__file__).resolve().parents[1]
DOCS = ROOT / "docs"


def render(build, check):
    if build.parent != ROOT or not re.fullmatch(r"build(?:-[a-zA-Z0-9_]+)?", build.name):
        raise SystemExit("Expected a local build directory")
    page = DOCS / "cockpit.html"
    template = (ROOT / "tools/cockpit.template.html").read_text(encoding="utf-8")
    preview = (DOCS / "preview.html").read_text(encoding="utf-8")
    frames = json.loads(preview.split("const frames = ", 1)[1].split(";\n", 1)[0])
    wasm = (build / "cockpit.wasm").read_bytes()
    if not wasm.startswith(b"\0asm\x01\0\0\0"):
        raise SystemExit("Expected a WebAssembly 1 module")
    values = {"WASM": base64.b64encode(wasm).decode("ascii"),
              "PARKED": base64.b64encode((DOCS / "parked.html").read_bytes()).decode("ascii"),
              "VEHICLE": base64.b64encode((DOCS / "assets/x5-silver.webp").read_bytes()).decode("ascii"),
              "TURN": base64.b64encode((DOCS / "assets/f15-waze-turn.png").read_bytes()).decode("ascii"),
              "BUILD": runpy.run_path(str(ROOT / "tools/build_id.py"))["build_id"]()}
    credits = [(ROOT / "vendor" / rel).read_text(encoding="utf-8")
               for rel in ("carplay/NOTICE", "carplay/LICENSE", "clusterhud/LICENSE", "clusterhud/NOTICE",
                           "f15/NOTICE", "f15/LICENSE", "ftojke/NOTICE", "ftojke/LICENSE",
                           "ftojke/FONT-LICENSE")]
    values["NOTICES"] = escape("\n".join(credits), quote=False)
    for i, frame in enumerate(frames):
        values[f"HUD{i}"] = frame["output"]
        values[f"MAP{i}"] = frame["input"]
    for token, value in values.items():
        marker = "@@" + token + "@@"
        if template.count(marker) != 1:
            raise SystemExit("Missing or repeated cockpit placeholder")
        template = template.replace(marker, value)
    if check:
        if page.read_text(encoding="utf-8") != template:
            raise SystemExit("Cockpit differs from the native build or frames. Run make cockpit.")
        print("Verified WebAssembly, page template, X5 illustration, ten route images and Mac turn sample.")
    else:
        page.write_text(template, encoding="utf-8")
        print("Wrote the offline cockpit to docs/cockpit.html.")


if __name__ == "__main__":
    if len(sys.argv) != 3 or sys.argv[2] not in ("--write", "--check"):
        raise SystemExit("Run make cockpit or make check-cockpit.")
    render((ROOT / sys.argv[1]).resolve(), sys.argv[2] == "--check")
