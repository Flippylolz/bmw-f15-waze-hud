"""Build or compare a source or Arm bench ZIP from a trusted checkout."""
import argparse
from hashlib import sha256
import os
from pathlib import Path
import runpy
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PAIR = runpy.run_path(str(ROOT / "tools/arm_pair.py"))
LIBRARY = PAIR["LIBRARY"]
INPUTS = PAIR["INPUTS"]
archive_bytes = PAIR["archive_bytes"]


def source(root, name):
    path = root / name
    if path.resolve() != path or not path.is_file() or path.stat().st_nlink != 1:
        raise SystemExit(f"Expected a regular source file at {name}")
    data = path.read_bytes()
    if not data or b"\0" in data or b"/Users/" in data or b"/private/var/" in data:
        raise SystemExit(f"Unexpected source content at {name}")
    data.decode("utf-8")
    return data


def inputs(root):
    paths = [f"{folder}/{name}" for folder, names in INPUTS.items() for name in names]
    files = {path: source(root, path) for path in paths}
    files["Makefile"] = source(root, "tests/background_kit.mk")
    files["PILOT.md"] = source(root, "docs/PILOT.md")
    readme, terms = source(root, "docs/BACKGROUND_KIT.md").split(b"\n## Sources and terms\n")
    files["README.md"] = readme
    files["SOURCES.md"] = b"# Sources and terms\n" + terms
    files["ARM.md"] = source(root, "docs/ARM.md")
    return files


def build_arm(files):
    # This is a fixed, in-memory source snapshot from the trusted checkout.
    # No input archive, previous output, caller's Make flags or prebuilt
    # compiler object is consumed by this build.
    env = {k: os.environ[k] for k in ("PATH", "HOME", "TMPDIR", "ZIG_GLOBAL_CACHE_DIR")
           if k in os.environ}
    env["LC_ALL"] = "C"
    with tempfile.TemporaryDirectory(prefix="f15-arm-build-") as directory:
        stage = Path(directory).resolve()
        for name, body in files.items():
            path = stage / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(body)
        subprocess.run(["make", "-s", "-j", "3", "check-freestanding"], cwd=stage, env=env, check=True)
        products = {}
        for role, name in (("guidance", "libf15_guidance.so.1"), ("recovery", "libf15_restore.so.1")):
            data = LIBRARY["PROFILE"]["local"](stage / "build" / "portable" / name)
            LIBRARY["check"](data, restore=role == "recovery")
            products["lib/" + name] = data
        return products


def assemble(root, *, arm=False):
    files = inputs(root)
    if arm:
        return PAIR["bench_bytes"](files, build_arm(files))
    return archive_bytes(files, "f15-background")


def verify(path, expected):
    # Compare every byte, including names and modes. Never extract an input ZIP.
    try:
        if LIBRARY["PROFILE"]["local"](path) == expected:
            return
    except (ValueError, OSError):
        pass
    raise SystemExit("ZIP differs from this trusted build or is unavailable.")


def main(root=ROOT):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", type=Path, help="Compare a ZIP before extracting it.")
    parser.add_argument("--arm", action="store_true", help="Build and check both optional offline Arm libraries.")
    args = parser.parse_args()
    data = assemble(root, arm=args.arm)
    digest = sha256(data).hexdigest()
    path = args.check
    if path is None:
        directory = root / "build"
        directory.mkdir(exist_ok=True)
        name = "f15-arm-bench" if args.arm else "f15-background"
        path = directory / f"{name}-{digest[:16]}.zip"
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
