"""Exercise the guest evidence census with synthetic bytes and disposable archives."""
from contextlib import redirect_stderr, redirect_stdout
from hashlib import sha256
import io
import json
from pathlib import Path
import runpy
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
TOOL = ROOT / "tools/guest_evidence.py"
CODE = runpy.run_path(str(TOOL))
ARM = runpy.run_path(str(ROOT / "tests/arm_profile.py"))
FIXTURE = ARM["FIXTURE"]
LIMITS = "guest_boot=unverified recovery=unverified vehicle_install=blocked"
REFUSED = "UNVERIFIED " + LIMITS


def summary(files=18, *, elf=0, arm=0, requests=0, images=0, packages=0, startup=0, kernel=0,
            loader=0, libc=0, unknown=0, review=False):
    decision = "CANDIDATE_REVIEW_REQUIRED" if review else "NO_GUEST_EVIDENCE"
    return (f"{decision} files={files} file_bytes=TOTAL elf_files={elf} arm_elf={arm} loader_requests={requests} "
            f"image_names={images} package_names={packages} startup_elf={startup} kernel_elf={kernel} "
            f"loader_elf={loader} libc_elf={libc} unconfirmed_names={unknown} {LIMITS}")


def exercise(folder):
    transfer = folder / "private-transfer"
    sources = [folder / f"private-original-{i}" for i in range(3)]

    total = 0

    def stage(data):
        nonlocal total
        total = json.loads(data[FIXTURE["SCOPE"]])["bytes"]
        for path, body in zip(sources, FIXTURE["originals"](data)):
            path.write_bytes(body)
        raw = FIXTURE["pack"](data)
        transfer.write_bytes(raw)
        return [str(transfer), sha256(raw).hexdigest(), "--originals", *map(str, sources)]

    def state():
        return {p: (p.lstat().st_mtime_ns, p.lstat().st_ctime_ns, sha256(p.read_bytes()).digest())
                for p in folder.iterdir()}

    def check(args, expected=REFUSED, *, cli=False):
        before = state()
        out, err = io.StringIO(), io.StringIO()
        with redirect_stdout(out), redirect_stderr(err):
            if cli:
                with patch.object(sys, "argv", [str(TOOL), *args]):
                    try:
                        runpy.run_path(str(TOOL), run_name="__main__")
                    except SystemExit as error:
                        status = error.code
            else:
                status = CODE["main"](args)
        assert before == state()
        assert status == (2 if expected == REFUSED else 0)
        assert out.getvalue() == expected.replace("TOTAL", str(total)) + "\n" and not err.getvalue()

    fixture = FIXTURE["fixture"]
    args = stage(fixture())
    check(args, cli=True)  # synthetic framework measurements cannot match the real reference
    with patch.dict(CODE["PREFLIGHT"]["dashboard"].__globals__, REFERENCE=FIXTURE["SYNTHETIC"]):
        check(args, summary())
        for bad in ([], args[:2], args[:-1], [*args, "--survey"], [*args[:2], "--bad", *args[3:]],
                    [args[0], "0" * 64, *args[2:]], [*args[:3], *reversed(args[3:])]):
            check(bad)
        alias = folder / "private-alias"
        alias.symlink_to(sources[2])
        check([*args[:-1], str(alias)])
        alias.unlink()
        sources[2].write_bytes(b"private marker")
        check(args)

        # Missing, special and directory records cannot supply guest inputs.
        data = fixture()
        for label in ("Core", "Layouts", "Theme"):
            key = "Records/" + label + ".json"
            record = json.loads(data[key])
            for row, name in zip(record["entries"], ("/missing.ifs", "/boot/dir.img", "/proc/boot/procnto")):
                row["path"] = name
            data[key] = FIXTURE["encode"](record)
        check(stage(data), summary())
        # Reissued ZIP digests cannot hide a contradictory cross-set observation.
        theme = json.loads(data[key])
        theme["entries"][0]["path"] = "/MISSING.ifs"
        data[key] = FIXTURE["encode"](theme)
        check(stage(data))

        # A program can request an interpreter absent from the capture.
        request = ARM["linked"](b"/usr/lib/ldqnx.so.2\0")
        data = fixture(replace={"/private/app": request})
        check(stage(data), summary(19, elf=1, arm=1, requests=1))
        # A second capture of the same regular path adds no loader request.
        core = json.loads(data["Records/Core.json"])
        theme = json.loads(data["Records/Theme.json"])
        theme["entries"].append(next(row for row in core["entries"] if row["path"] == "/private/app"))
        data["Records/Theme.json"] = FIXTURE["encode"](theme)
        scope = json.loads(data[FIXTURE["SCOPE"]])
        scope["source_archives"][2]["regular_files"] += 1
        scope["folder_contents"]["Theme"]["file"] += 1
        data[FIXTURE["SCOPE"]] = FIXTURE["encode"](scope)
        rows = data[FIXTURE["TABLE"]].splitlines(keepends=True)
        data[FIXTURE["TABLE"]] = b"".join(row.replace(b"\tCore\n", b"\tCore Theme\n")
                                           if row.startswith(b"/private/app\t") else row for row in rows)
        check(stage(data), summary(19, elf=1, arm=1, requests=1))
        runtime = {"/usr/lib/ldqnx.so.2": ARM["elf"](), "/lib/libc.so.3": ARM["elf"](first=True)}
        check(stage(fixture(replace=runtime)), summary(20, elf=2, arm=2, loader=1, libc=1))

        # Unrelated names, text, incompatible conventions, incomplete bytes and
        # a different interpreter cannot satisfy the named component checks.
        decoys = {"/a/not-startup": b"text", "/a/startup": b"private", "/a/procnto": b"\x7fELF",
                  "/a/libc.so.3": ARM["elf"](flags=0x05000400),
                  "/a/ldqnx.so.2": ARM["linked"](b"/private/other\0")}
        check(stage(fixture(replace=decoys)), summary(23, elf=3, arm=1, unknown=4))
        images = {"/private/ifs-example.bin": b"opaque", "/elsewhere/COPY.IFS": b"opaque",
                  "/private/disk.qcow2": b"opaque"}
        check(stage(fixture(replace=images)), summary(21, images=3, review=True))
        packages = {"/a/SWFL_001.bin": b"opaque", "/b/x.swfl": b"other", "/d/btld-001.xml": b"metadata",
                    "/c/not-swfl.bin": b"no", "/b/swfList": b"no", "/b/not.btld.txt": b"no"}
        check(stage(fixture(replace=packages)), summary(24, packages=3, review=True))
        check(stage(fixture(replace={"/a/startup": ARM["elf"]()})),
              summary(19, elf=1, arm=1, startup=1, review=True))
        check(stage(fixture(replace={"/a/procnto": ARM["elf"]()})),
              summary(19, elf=1, arm=1, kernel=1, review=True))
        parts = {**runtime, "/proc/boot/startup-example": ARM["elf"](kind=2),
                 "/proc/boot/procnto-smp": request}
        check(stage(fixture(replace=parts)), summary(22, elf=4, arm=4, requests=1,
                                                    startup=1, kernel=1, loader=1, libc=1, review=True))


if __name__ == "__main__":
    with tempfile.TemporaryDirectory(prefix="f15-guest-") as tmp:
        exercise(Path(tmp).resolve())
    print("Guest evidence checks passed on synthetic transfers. No guest was started.")
