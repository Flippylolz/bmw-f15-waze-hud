"""Reopen two inert installer revisions across seven independent processes.

Run with no arguments for a disposable local trial, or one named phase per
boot in the same private working directory. Never run either payload.
"""
from hashlib import sha256
from io import BytesIO
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
from zipfile import ZipFile, ZipInfo

SELF = Path(__file__).resolve()
INSTALL = runpy.run_path(str(SELF.parents[1] / "tools/bench_install.py"))
manage = INSTALL["manage"]
start = INSTALL["supervised_start"]
PHASES = ("stage", "first", "second", "third", "blocked", "rollback", "audit")
PARENT = "bench-restart"
APP = Path(PARENT) / INSTALL["APP"]


def check(ok):
    if not ok:
        raise AssertionError("Unexpected installer state")


def package(revision):
    # Recompute the expected bytes and pins on each boot, independently of
    # the installed selector and manifests. Even executable slots are data.
    data = {name: (revision + "\0" + name).encode("ascii") for name in INSTALL["FILES"]}
    files = {name: {"bytes": len(body), "sha256": sha256(body).hexdigest()} for name, body in data.items()}
    text = json.dumps({"format": 6, "files": files}, sort_keys=True, separators=(",", ":"))
    manifest = (text + "\n").encode("ascii")
    check(manifest == INSTALL["manifest"](data))
    data["manifest.json"] = manifest
    return sha256(manifest).hexdigest(), data


def install(pin, files, previous=None):
    # The installer consumes a payload directory. Only use fixed member
    # names from our own stored ZIP. No external package is accepted.
    stream = BytesIO()
    with ZipFile(stream, "w") as archive:
        for name, body in files.items():
            archive.writestr(ZipInfo("payload/" + name), body)
    with tempfile.TemporaryDirectory(dir=Path.cwd()) as source, ZipFile(stream) as archive:
        for name in files:
            (Path(source) / name).write_bytes(archive.read("payload/" + name))
        check(manage("install", PARENT, pin, source, expected_active=previous) == "ACTIVE")


def marker(pin, attempts):
    suffix = f" pending {attempts}" if attempts else ""
    check((APP / "current").read_bytes() == (pin + suffix + "\n").encode("ascii"))


def status(pin, attempts):
    state = "BLOCKED" if attempts == 3 else "READY"
    check(manage("status", PARENT, pin) == f"{state} {attempts}/3")
    marker(pin, attempts)


def refuse_rollback(active, target):
    try:
        manage("rollback", PARENT, target, expected_active=active)
    except ValueError:
        return
    raise AssertionError("Unexpected rollback")


def passed(phase):
    return "BENCH_" + phase.upper() + "_PASS"


def phase(name):
    check(os.getuid() == os.geteuid() != 0)
    INSTALL["private"](os.stat("."), 0o700)
    prior, original = package("prior")
    new, candidate = package("candidate")
    check(prior != new)
    if name == "stage":
        os.mkdir(PARENT, 0o700)
        install(prior, original)
        status(prior, 0)
        install(new, candidate, prior)
        status(new, 0)
        # Persist creation of the fixture parent. The installer is responsible
        # for syncing its own payloads, selections and start reservations.
        fd = os.open(".", os.O_RDONLY | os.O_DIRECTORY)
        try:
            os.fsync(fd)
        finally:
            os.close(fd)
    elif name in ("first", "second", "third"):
        attempt = PHASES.index(name)
        status(new, attempt - 1)
        with start(PARENT, new):
            marker(new, attempt)
            print(passed(name), flush=True)
            os._exit(0)  # no healthy close, exception cleanup or supervisor unwind
    elif name == "blocked":
        status(new, 3)
        try:
            with start(PARENT, new):
                raise AssertionError("Fourth start admitted")
        except ValueError:
            pass
        status(new, 3)
    elif name == "rollback":
        status(new, 3)
        refuse_rollback(new, "0" * 64)
        status(new, 3)
        check(manage("rollback", PARENT, prior, expected_active=new) == "ACTIVE")
        check(manage("verify", PARENT, prior) == "VERIFIED")
        refuse_rollback(new, prior)  # replay after the predecessor changed
        status(prior, 0)
    else:
        check(name == "audit")
        status(prior, 0)
        check(INSTALL["switch_status"](PARENT, new, prior) == "REQUESTED 0/3")
        check(set(os.listdir(PARENT)) == {APP.name})
        check(set(os.listdir(APP)) == {prior, new, "current"})
        for pin, files in ((prior, original), (new, candidate)):
            check({p.name: p.read_bytes() for p in (APP / pin).iterdir()} == files)
    print(passed(name), flush=True)


def local():
    import subprocess
    with tempfile.TemporaryDirectory(prefix="f15-bench-restart-") as work:
        for name in PHASES:
            result = subprocess.run([sys.executable, "-I", "-B", SELF, name], cwd=work,
                                    check=True, capture_output=True, text=True, timeout=60)
            check(result.stdout == passed(name) + "\n" and not result.stderr)
            print(passed(name), flush=True)


if __name__ == "__main__":
    if len(sys.argv) == 1:
        local()
    elif len(sys.argv) == 2 and sys.argv[1] in PHASES:
        phase(sys.argv[1])
    else:
        raise SystemExit("Expected one restart phase or no arguments.")
