"""Verify the ZIP against an independent inventory, then test only extracted inputs."""
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch
from zipfile import ZipFile

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/background_kit.py"
KIT = runpy.run_path(str(TOOL))
TURN = runpy.run_path(str(ROOT / "tests/turn_isolation.py"))


def refuse(message, fn, *args):
    try:
        fn(*args)
    except SystemExit as exc:
        assert message in str(exc), exc
    else:
        raise AssertionError(f"Expected refusal for {message}")


def check(stage):
    portable = TURN["SOURCES"] + TURN["HEADERS"] + (
        "f15_update.c", "f15_update.h", "f15_dispatch.c", "f15_dispatch.h", "f15_pilot.c", "f15_pilot.h", "f15_background.c", "f15_background.h",
        "f15_instruction_reader.c", "f15_instruction_reader.h")
    files = {"src/" + name for name in portable}
    files.update({"tools/arm_profile.py", "tests/provider_abi.cpp", "tests/provider_layout.h", "tests/turn_pixels.py", "tests/card_caller.c", "tests/background.c", "tests/dispatch.c", "tests/instruction_reader.c",
                  "tests/instruction_drawing.h", "tests/dispatch_arm.c", "tests/update.c"})
    files.update(f"vendor/{component}/{name}" for component in ("f15", "ftojke") for name in ("NOTICE", "LICENSE"))
    for path in files | {"tests/background_kit.mk", "docs/BACKGROUND_KIT.md", "docs/PILOT.md"}:
        copy = stage / path
        copy.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / path, copy)
        os.utime(copy, (1000000000, 1000000000))
    (stage / "src/unrelated.c").write_bytes(b"fixture")
    (stage / "tests/unrelated.raw").write_bytes(b"fixture")
    (stage / "build").mkdir()
    (stage / "build/unrelated.o").write_bytes(b"fixture")

    data = KIT["assemble"](ROOT)
    digest = sha256(data).hexdigest()
    path = stage / "build" / f"f15-background-{digest[:16]}.zip"
    with patch.object(sys, "argv", [str(TOOL)]):
        KIT["main"](stage)
        KIT["main"](stage)
    assert path.read_bytes() == data
    with patch.object(sys, "argv", [str(TOOL), "--check", str(path)]):
        runpy.run_path(str(TOOL), run_name="__main__")

    prefix = "f15-background/"
    names = files | {"README.md", "PILOT.md", "SOURCES.md", "SHA256SUMS", "Makefile"}
    extracted = stage / "extracted"
    with ZipFile(path) as archive:
        assert archive.namelist() == [prefix + name for name in sorted(names)]
        assert all(info.external_attr >> 16 == 0o100644 for info in archive.infolist())
        assert archive.read(prefix + "Makefile") == (ROOT / "tests/background_kit.mk").read_bytes()
        assert archive.read(prefix + "PILOT.md") == (ROOT / "docs/PILOT.md").read_bytes()
        for name in files:
            assert archive.read(prefix + name) == (ROOT / name).read_bytes()
        entries = [(item, archive.read(item)) for item in archive.infolist()]
        archive.extractall(extracted)

    kit = extracted / "f15-background"
    matches = runpy.run_path(str(kit / "tests/turn_pixels.py"))["matches"]
    pattern = b"\x00\x40\x80\xff" * 7
    with patch.dict(matches.__globals__, SIZE=len(pattern), DIGEST=sha256(pattern).hexdigest()):
        assert matches(BytesIO(pattern))
        for bad in (b"", pattern[:-1], pattern + b"\0", b"!" + pattern[1:]):
            assert not matches(BytesIO(bad))
    assert (kit / "SHA256SUMS").read_text() == "".join(
        f"{sha256((kit / name).read_bytes()).hexdigest()}  {name}\n" for name in sorted(names - {"SHA256SUMS"}))
    origins = json.loads((ROOT / "vendor/origins.json").read_text())
    sources = (kit / "SOURCES.md").read_text()
    for component in ("f15", "ftojke"):
        assert origins[component]["commit"] in sources
        for notice in ("NOTICE", "LICENSE"):
            lines = (kit / "vendor" / component / notice).read_text().splitlines()
            assert all(line.strip() in sources for line in lines if line.strip().startswith("Required Notice:"))
    assert "Copyright (c) 2014-2020, Mapbox" in (kit / "src/f15_turn_rows.hpp").read_text()
    subprocess.run(["make", "-s", "check-turn-clients", "check-background"], cwd=kit, check=True,
                   env=TURN["build_environment"]())
    # A host compiler must never satisfy the optional QNX target.
    for goal in ("qnx-object-check", "qnx-link-check"):
        host = subprocess.run(["make", "-s", goal, "DEPFLAGS="], cwd=kit, capture_output=True,
                              env=TURN["build_environment"](), text=True)
        assert host.returncode and "F15 requires a configured QNX Neutrino compiler" in host.stderr
        assert not (kit / "build-qnx").exists() and not list(kit.glob("f15-probe.*"))
    TURN["inspect"](kit / "build/libf15_turns.a")
    TURN["inspect"](kit / "build/libf15_background.a", background=True)
    TURN["inspect"](kit / "build/libf15_update.a", update=True)

    with ZipFile(path, "w") as archive:
        for item, body in entries:
            if item.filename == prefix + "src/f15_background.c":
                body = b"!" + body[1:]
            archive.writestr(item, body)
    assert path.stat().st_size == len(data)
    refuse("differs", KIT["verify"], path, data)
    path.write_bytes(data)
    with ZipFile(path, "a") as archive:
        archive.writestr(prefix + "extra.o", b"fixture")
    with patch.object(sys, "argv", [str(TOOL)]):
        refuse("differs", KIT["main"], stage)
        path.unlink()
        path.symlink_to(stage / "build/unrelated.o")
        refuse("local build", KIT["main"], stage)
    header = stage / "src/f15_background.h"
    header.write_bytes(b"bad\0source")
    refuse("Unexpected source", KIT["assemble"], stage)
    header.unlink()
    header.symlink_to(stage / "src/unrelated.c")
    refuse("regular source", KIT["assemble"], stage)
    print("Background source ZIP passed reproducibility, inventory, tamper, build and symbol checks.")


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="background kit ") as directory:
        check(Path(directory).resolve())
