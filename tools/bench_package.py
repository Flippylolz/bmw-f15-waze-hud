"""Package the host build and its public SDK. Run on a reviewed Mac checkout."""
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import platform
import posixpath
import re
import runpy
import struct
import subprocess
import sys
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
INSTALLER = TOOLS / "bench_install.py"
CHECKER = TOOLS / "bench_check.py"
RULES = runpy.run_path(str(INSTALLER))
require = RULES["require"]


def inputs():
    """Only these checkout paths may be distributed. Never walk a build folder."""
    where = {}
    for folder, names in (
        ("build-release", ("f15-receiver", "f15-card", "libf15_carplay.a")),
        ("src", ("f15_carplay_host.h", "f15_rescue.h", "f15_mac_decoder.h",
                 "f15_receiver_reader.h", "f15_receiver_writer.h", "f15_provider.h", "f15_card.h",
                 "f15_card_stream.h", "f15_banner_provider.h")),
        ("tools", ("bench_preflight.py", "startup_model.py", "banner_evidence.py")),
        ("tests", ("receiver_check.c", "banner_session.cpp", "banner_fixture.hpp")),
        ("vendor/clusterhud/include", ("clusterhud.h",)),
        ("docs", ("BENCH_INSTALL.md", "CARPLAY_HOST.md", "MAC_DECODER.md", "RECEIVER.md",
                  "PIPE_SDK.md", "PROVIDER.md", "PREFLIGHT.md", "WAZE_F15.md", "cockpit.html",
                  "STARTUP_MODEL.md", "BANNER_EVIDENCE.md", "BANNER_STREAM.md", "BANNER_PROVIDER.md",
                  "handover.html", "startup.html")),
        (".", ("SOURCES.md",)),
    ):
        for name in names:
            where[name] = ROOT / folder / name
    for dependency in ("carplay", "clusterhud", "hudplus", "f15"):
        for name in (("LICENSE",) if dependency == "clusterhud" else ("LICENSE", "NOTICE")):
            where[dependency.upper() + "-" + name] = ROOT / "vendor" / dependency / name
    for name in ("LICENSE", "FONT-LICENSE", "NOTICE"):
        where["WAZE-" + name] = ROOT / "vendor" / "ftojke" / name
    return where


def read(path):
    require(path.resolve(strict=True) == path and path.is_file())
    require(path.stat().st_nlink == 1 and path.stat().st_size <= RULES["MAX_FILE"])
    return path.read_bytes()


def verify_programs(data, cpu, build):
    # Check the precise bytes going into the ZIP in isolation. A valid local
    # signature checks integrity only. It does not authenticate a publisher.
    with tempfile.TemporaryDirectory(prefix="f15-signatures-") as tmp:
        for name in ("f15-receiver", "f15-card"):
            body = data[name]
            require(body[:8] == struct.pack("<II", 0xfeedfacf, cpu))
            require(f"{name} 1 {build} macOS bench".encode() in body)
            path = Path(tmp) / name
            require(path.write_bytes(body) == len(body))
            result = subprocess.run(["/usr/bin/codesign", "--verify", "--strict", "--all-architectures", path],
                                    stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                                    stderr=subprocess.DEVNULL, timeout=15)
            require(result.returncode == 0)


def assemble():
    require(sys.platform == "darwin")
    arch = platform.machine()
    cpu = {"arm64": 0x0100000c, "x86_64": 0x01000007}
    require(arch in cpu)
    files = inputs()
    data = {name: read(path) for name, path in files.items()}
    # Markdown is installed in one directory. Keep bundled licenses and
    # headers reachable offline. Unbundled paths refer to the matching
    # source tree, which can differ from public main for local builds.
    by_path = {path.relative_to(ROOT).as_posix(): name for name, path in files.items()}
    public_main = "https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/"
    for doc, path in files.items():
        if not doc.endswith(".md"):
            continue
        folder = path.parent.relative_to(ROOT).as_posix()

        def link(match):
            label = match[1]
            name, anchor, section = match[2].partition("#")
            target = posixpath.normpath(name[1:] if name.startswith("/") else posixpath.join(folder, name))
            if target in by_path:
                return f"[{label}]({by_path[target]}{anchor}{section})"
            require((ROOT / target).is_file() and not target.startswith(("/", "../")))
            return f"{label} (matching source `{target}{anchor}{section}`)"
        text = data[doc].decode().replace("](" + public_main, "](/")
        data[doc] = re.sub(r"\[([^\]\n]+)\]\((?!https?://|#)([^)]+)\)", link, text).encode()
    programs = (data["f15-receiver"], data["f15-card"])
    library = data["libf15_carplay.a"]
    build = runpy.run_path(str(TOOLS / "build_id.py"))["build_id"]()
    require(library.startswith(b"!<arch>\n"))
    # Refuse a stale SDK or an accidental capture dependency before writing
    # the ZIP. The installed client checks the real link separately.
    require(b"_f15_card_open_units" in library)
    for symbol in (b"open", b"open_units", b"deadline", b"frame", b"sent", b"read", b"finish", b"abort"):
        require(b"_f15_banner_provider_" + symbol in library)
    for symbol in (b"open", b"push", b"tick", b"stop"):
        require(b"_f15_maneuver_" + symbol in library)
    for symbol in (b"open", b"offer", b"take", b"tick", b"stop", b"retire_at"):
        require(b"_f15_display_" + symbol in library)
    for symbol in (b"open", b"push", b"take", b"tick", b"stop"):
        require(b"_f15_owner_" + symbol in library)
    require(("const build = '" + build + "';").encode() in data["cockpit.html"])
    for body in (*programs, library):
        for marker in (os.fsencode(ROOT), b"/Users/", b"/private/var/", b"__llvm_prf", b"__asan_",
                       b"ScreenCaptureKit", b"f15_window", b"SCShareableContent"):
            require(marker not in body)
    verify_programs(data, cpu[arch], build)
    script = read(INSTALLER)
    checker = read(CHECKER)
    origins = read(ROOT / "vendor" / "origins.json")
    metadata = {"arch": arch, "build": build, "format": 6, "host": "macOS", "minimum": "14.0",
                "paired_secondary": True, "checked_units": True,
                "vendor_inventory_sha256": sha256(origins).hexdigest(),
                "checker_sha256": sha256(checker).hexdigest(),
                "installer_sha256": sha256(script).hexdigest(), "target": "local-bench", "vehicle": False}
    data["build.json"] = (json.dumps(metadata, sort_keys=True, indent=2) + "\n").encode()
    manifest = RULES["manifest"](data)
    data["manifest.json"] = manifest
    files = {"payload/" + name: body for name, body in data.items()}
    files[INSTALLER.name] = script
    files[CHECKER.name] = checker
    stream = BytesIO()
    with zipfile.ZipFile(stream, "w") as archive:
        for name in sorted(files):
            record = zipfile.ZipInfo("f15-bench/" + name)
            record.create_system = 3
            # Extract as data. Only the verified private install gets an executable.
            record.external_attr = 0o100600 << 16
            archive.writestr(record, files[name])
    return arch, sha256(manifest).hexdigest(), stream.getvalue()


def package():
    arch, digest, body = assemble()
    checksum = sha256(body).hexdigest()
    directory = ROOT / "build"
    directory.mkdir(exist_ok=True)
    require(directory.resolve() == directory)
    dest = directory / f"f15-bench-macos-{arch}-{checksum[:16]}.zip"
    # Never overwrite an unexpected file or reuse a modified archive.
    try:
        with dest.open("xb") as output:
            require(output.write(body) == len(body))
    except FileExistsError:
        require(read(dest) == body)
    print(f"Mac bench package  build/{dest.name}")
    print(f"ZIP SHA-256        {checksum}")
    print(f"Manifest SHA-256   {digest}")
    return dest


if __name__ == "__main__":
    try:
        package()
    except (OSError, ValueError, subprocess.SubprocessError):
        raise SystemExit("Package refused. Check the Mac build, signatures and matching cockpit.") from None
