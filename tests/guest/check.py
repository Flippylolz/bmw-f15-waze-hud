"""Negative controls for cold-boot evidence, with no Docker or guest dependency."""
from contextlib import redirect_stdout
import io
import os
from pathlib import Path
import runpy
import struct
import subprocess
import sys
import tempfile
from types import SimpleNamespace
from unittest.mock import patch

HERE = Path(__file__).resolve().parent
HOST = runpy.run_path(str(HERE / "run.py"))
VM = HOST["VM"]
REPLAY = "[    1.234567] EXT4-fs (vda): recovery complete"
OUTCOMES = ("OBSERVED_REQUESTED", "OBSERVED_INTERRUPTED_BEFORE", "OBSERVED_BEFORE")


def refused(func, *args, **kwargs):
    try:
        func(*args, **kwargs)
    except (RuntimeError, SystemExit):
        return
    raise AssertionError("Unexpected success")


def exercise(lines, *, name="POWER_RESOLVE_PASS", final=False, replay=True):
    r, w = os.pipe()
    payload = ("\r\n".join(lines) + "\r\n").encode("ascii")
    with os.fdopen(r, "rb") as stream, redirect_stdout(io.StringIO()) as out:
        with os.fdopen(w, "wb") as writer:
            writer.write(payload)
        VM["serial"](SimpleNamespace(stdout=stream), name, final, replay)
        return out.getvalue()


def serial():
    start = [REPLAY, "LAB_MOUNTED"]
    body = start + [OUTCOMES[0], "POWER_RESOLVE_PASS", "LAB_CUT_READY"]
    for result in OUTCOMES:
        assert exercise(start + [result] + body[3:]) == result + "\n"
    exercise(start + ["RESTART_VERIFY_PASS", "LAB_UNMOUNTED"], name="RESTART_VERIFY_PASS", final=True)
    exercise(start + ["POWER_COPY_BARRIER"], name="POWER_COPY_BARRIER")
    exercise(["LAB_MOUNTED", "STORAGE_PUBLISH_PASS", "LAB_CUT_READY"],
             name="STORAGE_PUBLISH_PASS", replay=False)
    for i in range(len(body)):
        refused(exercise, body[:i] + body[i+1:])
        refused(exercise, body[:i+1] + body[i:])
    for rogue in ("OBSERVED_OTHER", "LAB_FAILURE line=2", "Kernel panic", "PILOT_CONSUME_PASS"):
        refused(exercise, start + [rogue] + body[3:])
    refused(exercise, body[:2] + [body[3], body[2], body[4]])
    refused(exercise, [body[1], body[0], *body[2:]])
    exercise(start + ["SCRATCH_RESTART_VERIFY_PASS", "LAB_UNMOUNTED"],
             name="SCRATCH_RESTART_VERIFY_PASS", final=True)
    refused(exercise, start + ["SCRATCH_PILOT_CONSUME_PASS", "PILOT_CONSUME_PASS", "LAB_CUT_READY"],
            name="PILOT_CONSUME_PASS")
    with patch("time.monotonic", side_effect=[10, 101]):
        refused(exercise, body)
    with patch("os.read", return_value=b"x" * 65537):
        refused(exercise, body)


def receipts():
    # Keep these expectations independent of vm.py's iteration order.
    labels = """storage_publish storage_inspect bench_stage bench_first bench_second bench_third
                bench_blocked bench_rollback bench_audit power_copy power_draft power_switch
                power_resolve power_reverse power_inspect pilot_consume pilot_replay restart_prepare
                restart_interrupt restart_recover restart_verify""".upper().split()
    assert len(labels) == 21
    lines = ["QEMU emulator version 7 vmlinuz-example"]
    for index, name in enumerate(labels):
        if name == "POWER_RESOLVE":
            lines.append(OUTCOMES[0])
        suffix = "BARRIER" if name in ("POWER_COPY", "POWER_DRAFT", "POWER_SWITCH", "POWER_REVERSE") else "PASS"
        journal = "fresh" if not index else "replayed"
        end = "clean" if name == "RESTART_VERIFY" else "cut"
        lines.append(f"{name}_{suffix} journal={journal} end={end}")
    lines.append("GUEST_LAB_PASS ext4=clean reference=unchanged receipts=12 os=Linux qnx=untested vehicle_install=blocked")
    check = HOST["check_receipt"]
    check(lines)
    refused(check, [])
    for i in range(len(lines)):
        refused(check, lines[:i] + lines[i+1:])
        refused(check, lines[:i+1] + lines[i:])
        refused(check, lines[:i] + ["GUEST_LAB_PASS"] + lines[i+1:])
    refused(check, [line.replace("journal=replayed", "journal=fresh") for line in lines])
    refused(check, [line.replace("end=clean", "end=cut") for line in lines])
    # Six separate legacy file-sync boots cannot stand in for the strict 21.
    short = [lines[0], *("SCRATCH_" + s for s in lines[-7:-1]),
             "SCRATCH_LAB_PASS ext4=clean reference=unchanged receipts=12 os=Linux qnx=untested vehicle_install=blocked"]
    short[1] = short[1].replace("replayed", "fresh")
    check(short, True)
    refused(check, short)
    refused(check, lines, True)
    for i in range(len(short)):
        refused(check, short[:i] + short[i+1:], True)
        refused(check, short[:i+1] + short[i:], True)
        refused(check, short[:i] + [lines[-len(short)+i]] + short[i+1:], True)


def audit_after_recovery():
    verify = VM["pilot_audit"]
    with tempfile.TemporaryDirectory() as work:
        folder = Path(work)
        pin = bytes(range(32))
        for source in (1, 2):
            for cut in range(1, 7):
                i = 0x100000000 + 10 * source + cut
                raw = struct.pack("<8Q", i, i+100, i+200, i+300, i+400, i+500, source, i+600) + pin
                (folder / f"spent-{source}-{cut}").write_bytes(raw[:48] if cut == 1 else raw)
        verify(folder, pin)
        refused(verify, folder, bytes(32))
        for item in sorted(folder.iterdir()):
            original = item.read_bytes()
            item.unlink()
            refused(verify, folder, pin)
            for damaged in (original + b"x", original[:-1], b"x" * len(original)):
                item.write_bytes(damaged)
                refused(verify, folder, pin)
            item.unlink()
            item.symlink_to(folder)
            refused(verify, folder, pin)
            item.unlink()
            item.write_bytes(original)
        verify(folder, pin)


def restrictions():
    with patch.dict(os.environ, {"DOCKER_HOST": "remote"}):
        refused(HOST["local_docker"])
    with patch.dict(os.environ, {}, clear=True), patch("subprocess.check_output", side_effect=["test", "tcp://host"]):
        refused(HOST["local_docker"])
    with patch.dict(os.environ, {}, clear=True), patch("subprocess.check_output", side_effect=["test", "unix:///local"]):
        engine = HOST["local_docker"]()
    refused(HOST["container"], engine, "latest")
    command = HOST["container"](engine, "sha256:" + "a" * 64)
    assert {"--pull=never", "--network=none", "--read-only", "--user=65534:65534",
            "--cap-drop=ALL", "--security-opt=no-new-privileges", "--rm"} <= set(command)
    assert not any(arg.startswith(("--volume", "-v", "--mount", "--privileged", "--device")) for arg in command[:-1])
    with tempfile.TemporaryDirectory() as work:
        path = Path(work) / "disk"
        buf = bytearray(2048)
        fn = VM["dirty"]
        with patch.dict(fn.__globals__, DISK=path):
            path.write_bytes(buf)
            refused(fn)
            buf[1080:1082] = b"\x53\xef"
            path.write_bytes(buf)
            refused(fn)
            for value in (0, 4, 0x80, 0x84):
                struct.pack_into("<II", buf, 1024 + 92, 4, value)
                path.write_bytes(buf)
                assert fn() == bool(value & 4)


def restart_controls(args):
    legacy = runpy.run_path(str(HERE / "scratch_run.py"))
    for symbol in (b"openat", b"__openat64_2", b"__openat_2", b"__fxstatat64", b"fstatat64",
                   b"__readlinkat_chk", b"dlopen", b"fdopendir", b"renameat"):
        assert legacy["unsupported"](symbol)
    for symbol in (b"open", b"__open64_2", b"fstat64", b"opendir", b"lstat64", b"rename"):
        assert not legacy["unsupported"](symbol)
    for script, profiles in (("selector_restart.py", ("select", "restore")), ("pilot_restart.py", ("pilot",))):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work).resolve() / "strict"
            extra = [*args, "--arm-out", folder] if args else []
            subprocess.run([sys.executable, "-I", "-B", HERE.parent / script, *extra], check=True, timeout=300)
            if args:
                # The strict Linux binaries import descriptor-relative filesystem
                # calls and loader probes. They cannot qualify as portable callers.
                for role in profiles:
                    image = folder if role == "pilot" else folder / role
                    binary = (image / (role + "-restart")).read_bytes()
                    try:
                        legacy["check_binary"](binary, role, False)
                    except SystemExit as error:
                        assert str(error) == "Unexpected import in a scratch caller."
                    else:
                        raise AssertionError("Linux-only binary accepted as a portable caller")


def provider(args):
    tool = HERE / "scratch_run.py"
    if not args:
        return
    kit, digest = args

    def request(*tokens):
        with patch.dict(os.environ, {"QNX_HOST": "", "QNX_TARGET": ""}):
            return subprocess.run([sys.executable, "-I", "-B", tool, *tokens], timeout=30,
                                  capture_output=True, text=True)

    result = request(kit, digest, "--qnx-plan")
    assert result.returncode == 0 and not result.stderr
    lines = result.stdout.splitlines()
    assert len(lines) == 10 and lines[0].startswith("Plan only.")
    for i, role in enumerate(("pilot", "select", "restore")):
        caller, io, link = lines[1+3*i:4+3*i]
        for row in (caller, io, link):
            assert row.startswith("qcc -Vgcc_ntoarmv7le ")
        for row in (caller, io):
            assert all(f in row.split() for f in ("-Wc,-std=c99", "-DF15_REQUIRE_QNX", "-DF15_REQUIRE_D16",
                                                  "-DF15_PORTABLE_LAB", "-D_QNX_SOURCE", "-D_FILE_OFFSET_BITS=64"))
            assert ("-DF15_STAGE" in row.split()) == (role == "select")
        assert ("pilot_restart.c" if i == 0 else "selector_restart.c") in caller.split()
        assert "scratch.c" in io.split()
        library = "restore" if role == "restore" else "guidance"
        assert link.split()[2:] == [role + ".o", "storage.o", f"-Wl,libf15_{library}.so.1", "-o", role + "-restart"]
    wrong = ("0" if digest[0] != "0" else "1") + digest[1:]
    for tokens in ((kit,), (kit, wrong, "--qnx-plan"), ("--qnx-plan",), ("--qnx-link", "out")):
        result = request(*tokens)
        assert result.returncode and not result.stdout
    with tempfile.TemporaryDirectory() as tmp:
        parent = Path(tmp).resolve()
        target = parent / "unused"
        for path, error in ((target, "Configure"), (parent, "Use a new"), ("relative", "Use a new"),
                            (Path(kit).resolve() / "scratch", "outside")):
            result = request(kit, digest, "--qnx-link", path)
            assert result.returncode and error in result.stderr and not result.stdout
        assert not list(parent.iterdir())


def storage():
    with tempfile.TemporaryDirectory(prefix="f15-store-") as directory:
        root = Path(directory)
        work = root / "state"
        work.mkdir(mode=0o700)
        program = root / "storage-test"
        subprocess.run(["cc", "-std=c99", "-O1", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                        HERE / "storage.c", "-o", program], check=True)

        def run(name, ok=False):
            result = subprocess.run([program, name], cwd=work, timeout=5, capture_output=True, text=True)
            assert result.returncode == (0 if ok else 1) and not result.stderr
            assert result.stdout == (f"STORAGE_{name.upper()}_PASS\n" if ok else "")

        run("inspect")
        run("unknown")
        external = root / "other"
        external.write_bytes(b"untouched")
        lab = work / "storage-lab"
        lab.symlink_to(root)
        run("publish")
        run("inspect")
        lab.unlink()
        work.chmod(0o755)
        run("publish")
        work.chmod(0o700)
        run("publish", True)
        file = lab / "record"
        original, info = file.read_bytes(), file.stat()
        run("publish")
        run("inspect", True)
        run("inspect", True)
        assert info.st_ino == file.stat().st_ino and file.stat().st_ctime_ns == info.st_ctime_ns
        os.link(file, root / "alias")
        run("inspect")
        (root / "alias").unlink()
        file.chmod(0o644)
        run("inspect")
        file.chmod(0o600)
        (lab / "draft").write_bytes(b"extra")
        run("inspect")
        (lab / "draft").unlink()
        assert file.read_bytes() == original
        file.write_bytes(b"x" * len(original))
        run("inspect")
        file.unlink()
        os.mkfifo(file)
        run("inspect")
        file.unlink()
        file.symlink_to(external)
        run("inspect")
        run("publish")
        assert external.read_bytes() == b"untouched"


if __name__ == "__main__":
    if len(sys.argv) not in (1, 3):
        raise SystemExit("Supply both the Arm kit and its independent ZIP digest, or neither.")
    for script in ("bench_restart.py", "guest/power.py"):
        subprocess.run([sys.executable, "-I", "-B", HERE.parent / script], check=True, timeout=300)
    restart_controls(sys.argv[1:])
    for script in ("scratch_check.py", "scratch_run.py"):
        args = sys.argv[1:] if script == "scratch_run.py" else []
        subprocess.run([sys.executable, "-I", "-B", HERE / script, *args], check=True, timeout=300)
    provider(sys.argv[1:])
    serial()
    receipts()
    audit_after_recovery()
    restrictions()
    storage()
    print("Cold-boot controls passed for storage, serial, isolation, journal and both profiles (21 + 6 boots).")
