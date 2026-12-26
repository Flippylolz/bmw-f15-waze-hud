"""Assemble the universal Mac reviewer and synthetic source outside synced folders."""
from hashlib import sha256
from io import BytesIO
from pathlib import Path
import plistlib
import re
import runpy
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
APPS = (("F15 Window Review", "f15-window", "Info.plist"),
        ("F15 Synthetic Window", "f15-window-fixture", "Fixture.plist"))
ARCHES = ("arm64", "x86_64")
package_guide = runpy.run_path(str(ROOT / "tools/package_guides.py"))["package_guide"]


def require(ok):
    if not ok:
        raise ValueError("Invalid review build")


def checked(path):
    require(path.resolve(strict=True) == path and path.is_file() and path.stat().st_nlink == 1)
    return path.read_bytes()


def command(*args):
    return subprocess.check_output(args, stderr=subprocess.STDOUT)


def verify(app, name):
    command("/usr/bin/codesign", "--verify", "--strict", "--all-architectures", app)
    binary = app / "Contents" / "MacOS" / name
    require(sorted(command("/usr/bin/lipo", "-archs", binary).decode().split()) == sorted(ARCHES))
    for arch in ARCHES:
        linked = command("/usr/bin/otool", "-arch", arch, "-L", binary)
        require((b"ScreenCaptureKit" in linked) == (name == "f15-window"))


def fixture_rule(app):
    """Bind the reviewer to both signed slices of the companion in this ZIP."""
    hashes = []
    for arch in ARCHES:
        info = command("/usr/bin/codesign", "-dv", "--verbose=4", "--arch", arch, app)
        values = re.findall(rb"^CDHash=([a-f0-9]{40})$", info, re.MULTILINE)
        require(len(values) == 1)
        hashes.append('cdhash H"' + values[0].decode("ascii") + '"')
    require(len(set(hashes)) == len(ARCHES))
    rule = 'identifier "io.github.flippylolz.f15-synthetic-window" and (' + " or ".join(hashes) + ")"
    command("/usr/bin/codesign", "--verify", "--strict", "--all-architectures", "-R=" + rule, app)
    return rule.encode("ascii")


def bundle(folder, title, name, plist):
    app = folder / (title + ".app")
    contents = app / "Contents"
    resources = contents / "Resources"
    resources.mkdir(parents=True)
    (contents / "MacOS").mkdir()
    info = checked(ROOT / "mac" / plist)
    metadata = plistlib.loads(info)
    require(metadata.get("CFBundleExecutable") == name and metadata.get("CFBundleName") == title)
    (contents / "Info.plist").write_bytes(info)
    (resources / "WINDOW_REVIEW.md").write_bytes(checked(ROOT / "docs" / "WINDOW_REVIEW.md"))
    if name == "f15-window":
        (resources / "Synthetic.req").write_bytes(fixture_rule(folder / "F15 Synthetic Window.app"))
        by_path = {"docs/WINDOW_REVIEW.md": "WINDOW_REVIEW.md", "SOURCES.md": "SOURCES.md"}
        for vendor, prefix, names in (("ftojke", "WAZE", ("LICENSE", "FONT-LICENSE", "NOTICE")),
                                      ("f15", "F15", ("LICENSE", "NOTICE"))):
            for file in names:
                original = ROOT / "vendor" / vendor / file
                local = prefix + "-" + file
                (resources / local).write_bytes(checked(original))
                by_path[original.relative_to(ROOT).as_posix()] = local
        sources = ROOT / "SOURCES.md"
        (resources / sources.name).write_bytes(package_guide(ROOT, sources, checked(sources), by_path, require))
        glyphs = checked(ROOT / "vendor/f15/src/hudglyphs.h")
        notice, separator, _ = glyphs.partition(b"#pragma once")
        require(separator and b"Permission to use" in notice)
        (resources / "MAPBOX-NOTICE").write_bytes(notice)
    binary = contents / "MacOS" / name
    slices = [ROOT / ("build-window_" + arch) / name for arch in ARCHES]
    for path in slices:
        data = checked(path)
        require(all(marker not in data for marker in (b"/Users/", b"/private/var/", b"__asan_",
                b"__llvm_prf", b"_f15_banner_provider_", b"_f15_host_", b"_f15_cp_", b"_f15_maneuver_",
                b"_f15_card_", b"_f15_display_", b"_f15_owner_", b"_f15_rx_", b"_f15_provider_")))
    command("/usr/bin/lipo", "-create", *slices, "-output", binary)
    binary.chmod(0o755)
    command("/usr/bin/codesign", "--force", "--sign", "-", "--timestamp=none", app)
    verify(app, name)


def assemble():
    # Keep Finder and cloud metadata off the signed bundle. Only regular
    # files and their intended Unix modes travel in the ZIP.
    with tempfile.TemporaryDirectory(prefix="f15-window-") as temp:
        stage = Path(temp).resolve()
        folder = stage / "F15 Window Review"
        # Sign the companion before sealing its code hashes inside the reviewer.
        for settings in reversed(APPS):
            bundle(folder, *settings)
        (folder / "READ ME.md").write_bytes(checked(ROOT / "docs/WINDOW_REVIEW.md"))
        stream = BytesIO()
        with zipfile.ZipFile(stream, "w") as archive:
            for path in sorted(folder.rglob("*")):
                if path.is_dir():
                    continue
                entry = zipfile.ZipInfo(path.relative_to(stage).as_posix())
                entry.create_system = 3
                entry.external_attr = (0o100755 if path.parent.name == "MacOS" else 0o100644) << 16
                archive.writestr(entry, checked(path), compress_type=zipfile.ZIP_DEFLATED)
        body = stream.getvalue()
        packed = stage / "review.zip"
        packed.write_bytes(body)
        command("/usr/bin/ditto", "-x", "-k", packed, stage / "check")
        for title, name, _ in APPS:
            verify(stage / "check" / folder.name / (title + ".app"), name)
        restored = stage / "check" / folder.name
        pinned = restored / "F15 Window Review.app/Contents/Resources/Synthetic.req"
        require(checked(pinned) == fixture_rule(restored / "F15 Synthetic Window.app"))
        return body


def package():
    body = assemble()
    digest = sha256(body).hexdigest()
    directory = ROOT / "build"
    directory.mkdir(exist_ok=True)
    require(directory.resolve() == directory)
    dest = directory / ("F15-Window-Review-" + digest[:16] + ".zip")
    try:
        with dest.open("xb") as file:
            require(file.write(body) == len(body))
    except FileExistsError:
        require(checked(dest) == body)
    print(f"Verified both universal Mac applications in build/{dest.name}")
    print(f"ZIP SHA-256 {digest}")
    return dest


if __name__ == "__main__":
    try:
        package()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit("Window package refused. Check the release build and signing tools.") from error
