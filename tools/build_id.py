"""Identify the product sources without embedding a machine path or Git data."""
from hashlib import sha256
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def build_id():
    digest = sha256()
    files = {ROOT / p for p in ("Makefile", "mac/Info.plist", "mac/Fixture.plist",
                                 "docs/assets/x5-silver.webp", "docs/assets/f15-waze-turn.png",
                                 "vendor/carplay/bar_crop.hpp",
                                 "vendor/carplay/secondary.hpp", "vendor/clusterhud/src/render/f15_6wa.c",
                                 "tests/banner_fixture.hpp", "vendor/f15/src/hudshapes.h",
                                 "vendor/f15/src/hudglyphs.h", "vendor/ftojke/src/kombi_defs.hpp",
                                 "vendor/ftojke/src/waze_banner.hpp", "vendor/ftojke/src/waze_font_data.hpp")}
    files.update((ROOT / "hmi" / "my-vehicle").glob("*/*.xml"))
    for subtree in ("src", "tools"):
        files.update(p for p in (ROOT / subtree).rglob("*")
                     if p.suffix in {".c", ".cpp", ".h", ".hpp", ".mm", ".html"})
    for path in sorted(files):
        digest.update(path.relative_to(ROOT).as_posix().encode() + b"\0")
        digest.update(sha256(path.read_bytes()).digest())
    return digest.hexdigest()[:16]


if __name__ == "__main__":
    print('#define F15_BUILD_ID "' + build_id() + '"')
