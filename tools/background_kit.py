"""Build or compare the portable F15 source ZIP using a trusted checkout."""
import argparse
from hashlib import sha256
from io import BytesIO
from pathlib import Path
from zipfile import ZipFile, ZipInfo

ROOT = Path(__file__).resolve().parents[1]
INPUTS = {
    "src": ("f15_update.c", "f15_update.h", "f15_dispatch.c", "f15_dispatch.h",
            "f15_pilot.c", "f15_pilot.h", "f15_background.c", "f15_background.h", "f15_instruction_reader.c",
            "f15_instruction_reader.h", "f15_turn.cpp", "f15_turn_render.cpp", "f15_delivery.c",
            "f15_card_private.h", "f15_turn.hpp", "f15_card_distance.hpp", "f15_turn_rows.hpp",
            "f15_card.h", "f15_provider.h", "f15_receiver_reader.h", "f15_receiver_writer.h"),
    "tools": ("arm_profile.py",),
    "tests": ("update.c", "provider_abi.cpp", "provider_layout.h", "turn_pixels.py", "dispatch_arm.c", "card_caller.c", "background.c", "dispatch.c", "instruction_reader.c", "instruction_drawing.h"),
    "vendor/f15": ("LICENSE", "NOTICE"),
    "vendor/ftojke": ("LICENSE", "NOTICE"),
}


def source(root, name):
    path = root / name
    if path.resolve() != path or not path.is_file() or path.stat().st_nlink != 1:
        raise SystemExit(f"Expected a regular source file at {name}")
    data = path.read_bytes()
    if not data or b"\0" in data or b"/Users/" in data or b"/private/var/" in data:
        raise SystemExit(f"Unexpected source content at {name}")
    data.decode("utf-8")
    return data


def assemble(root):
    paths = [f"{folder}/{name}" for folder, names in INPUTS.items() for name in names]
    files = {path: source(root, path) for path in paths}
    files["Makefile"] = source(root, "tests/background_kit.mk")
    files["PILOT.md"] = source(root, "docs/PILOT.md")
    readme, terms = source(root, "docs/BACKGROUND_KIT.md").split(b"\n## Sources and terms\n")
    files["README.md"] = readme
    files["SOURCES.md"] = b"# Sources and terms\n" + terms
    files["SHA256SUMS"] = "".join(f"{sha256(files[path]).hexdigest()}  {path}\n"
                                  for path in sorted(files)).encode("ascii")
    stream = BytesIO()
    with ZipFile(stream, "w") as archive:
        for path in sorted(files):
            entry = ZipInfo("f15-background/" + path)  # fixed date, no compression
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, files[path])
    return stream.getvalue()


def verify(path, expected):
    # Compare every byte, including names and modes. Never extract an input ZIP.
    if not path.is_file() or path.stat().st_size != len(expected) or path.read_bytes() != expected:
        raise SystemExit("Source ZIP differs from this checkout.")


def main(root=ROOT):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", type=Path, help="Compare a ZIP before extracting it.")
    args = parser.parse_args()
    data = assemble(root)
    digest = sha256(data).hexdigest()
    path = args.check
    if path is None:
        directory = root / "build"
        directory.mkdir(exist_ok=True)
        path = directory / f"f15-background-{digest[:16]}.zip"
        if path.resolve() != path:
            raise SystemExit("Expected a local build directory and ZIP.")
        try:
            with path.open("xb") as output:
                output.write(data)
        except FileExistsError:
            pass
    verify(path, data)
    print(f"{digest}  {path.name}")


if __name__ == "__main__":
    main()
