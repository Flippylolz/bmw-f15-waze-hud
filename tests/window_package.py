"""Check both signed bundles without starting a program or requesting a window."""
from hashlib import sha256
from pathlib import Path
from unittest.mock import patch
import plistlib
import re
import runpy
import subprocess
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools/window_package.py"
PACK = runpy.run_path(str(SCRIPT))


def rejected(operation):
    try:
        operation()
    except ValueError:
        return
    raise AssertionError("Unexpected window package accepted")


def check():
    # The first command signs and verifies a round trip through ditto. The
    # second must produce the same bytes and safely reuse the existing ZIP.
    runpy.run_path(str(SCRIPT), run_name="__main__")
    path = PACK["package"]()
    digest = sha256(path.read_bytes()).hexdigest()
    assert path.name == "F15-Window-Review-" + digest[:16] + ".zip"
    with zipfile.ZipFile(path) as archive:
        assert archive.testzip() is None
        root = "F15 Window Review/"
        guide = (ROOT / "docs" / "WINDOW_REVIEW.md").read_bytes()
        assert archive.read(root + "READ ME.md") == guide
        executables = []
        ids = set()
        for title, name, plist in PACK["APPS"]:
            prefix = root + title + ".app/Contents/"
            assert archive.read(prefix + "Info.plist") == (ROOT / "mac" / plist).read_bytes()
            info = plistlib.loads(archive.read(prefix + "Info.plist"))
            assert info["CFBundleExecutable"] == name and info["LSMinimumSystemVersion"] == "14.0"
            ids.add(info["CFBundleIdentifier"])
            assert archive.read(prefix + "_CodeSignature/CodeResources")
            assert archive.read(prefix + "Resources/WINDOW_REVIEW.md") == guide
            binary = prefix + "MacOS/" + name
            executables.append(binary)
            assert b"/Users/" not in archive.read(binary)
            if name == "f15-window":
                for notice in ("Synthetic.req", "F15-LICENSE", "F15-NOTICE", "WAZE-LICENSE", "WAZE-NOTICE",
                               "WAZE-FONT-LICENSE", "MAPBOX-NOTICE", "SOURCES.md"):
                    assert archive.read(prefix + "Resources/" + notice)
                credits = archive.read(prefix + "Resources/SOURCES.md").decode()
                assert "matching source `vendor/f15/src/hudglyphs.h`" in credits
                assert "/bmw-f15-waze-hud/blob/main/" not in credits
                local = re.findall(r"\]\((?!https?://|#)([^)]+)\)", credits)
                assert {"F15-LICENSE", "WAZE-NOTICE"} <= set(local)
                for target in local:
                    assert archive.read(prefix + "Resources/" + target.split("#")[0])
        assert len(ids) == 2
        assert sorted(f.filename for f in archive.infolist() if f.external_attr >> 16 == 0o100755) == sorted(executables)
        assert all(f.filename.startswith(root) and ".." not in Path(f.filename).parts for f in archive.infolist())

    for broken in (b"[file](../outside)", b"[file](docs/missing-guide.md)"):
        rejected(lambda: PACK["package_guide"](ROOT, ROOT / "SOURCES.md", broken, {}, PACK["require"]))
    state = PACK["assemble"].__globals__
    one = b"CDHash=" + b"0" * 40 + b"\n"
    for response in (b"", one, one + one, b"CDHash=" + b"z" * 40):
        with patch.dict(state, command=lambda *args: response):
            rejected(lambda: PACK["fixture_rule"](Path("unavailable")))
    with tempfile.TemporaryDirectory(prefix="f15-bad-zip-") as tmp:
        folder = Path(tmp).resolve()
        with patch.dict(state, ROOT=folder, assemble=lambda: b"expected"), patch("builtins.print"):
            test = PACK["package"]()
            test.write_bytes(b"unexpected")
            rejected(PACK["package"])
            assert test.read_bytes() == b"unexpected"
        alias = folder / "alias"
        alias.symlink_to(test)
        rejected(lambda: PACK["checked"](alias))
    for target, suffix in (("Info.plist", b"bad"), ("f15-window", b"/Users/"),
                           ("f15-window", b"_f15_maneuver_"), ("Synthetic.req", b"bad"),
                           ("f15-window-fixture", b"__llvm_prf"), ("hudglyphs.h", b"bad")):
        def altered(file):
            # Swap the rule after signing and restoring so the test
            # reaches the independent companion identity comparison.
            if file.name == target and (target != "Synthetic.req" or "check" in file.parts):
                return suffix
            return PACK["checked"](file)

        with patch.dict(state, checked=altered):
            rejected(PACK["assemble"])
    for command in ("/usr/bin/lipo", "/usr/bin/otool"):
        def incomplete(program, *args):
            if program == command and args[0] in ("-archs", "-arch"):
                return b"x86_64"
            return PACK["command"](program, *args)

        with patch.dict(state, command=incomplete):
            rejected(PACK["assemble"])
    with patch.object(subprocess, "check_output", side_effect=subprocess.CalledProcessError(1, "lipo")):
        try:
            runpy.run_path(str(SCRIPT), run_name="__main__")
        except SystemExit as error:
            assert "Window package refused" in str(error)
        else:
            raise AssertionError("A failed signing command was ignored")
    print("Window ZIP passed. Both processor families, signatures, notices, permissions and refusal cases.")


if __name__ == "__main__":
    check()
