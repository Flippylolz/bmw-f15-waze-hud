"""Negative controls for cold-boot evidence, with no Docker or guest dependency."""
from contextlib import ExitStack, redirect_stdout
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
READBACK = "CANARY_READBACK_PASS"
CANARY = ("CANARY_UNSYNCED_LOST", "CANARY_UNSYNCED_RETAINED")


def refused(func, *args, **kwargs):
    try:
        func(*args, **kwargs)
    except (RuntimeError, SystemExit):
        return
    raise AssertionError("Unexpected success")


def exercise(lines, *, name="POWER_RESOLVE_PASS", final=False, replay=True, disk=None):
    r, w = os.pipe()
    payload = ("\r\n".join(lines) + "\r\n").encode("ascii")
    with os.fdopen(r, "rb") as stream, redirect_stdout(io.StringIO()) as out:
        with os.fdopen(w, "wb") as writer:
            writer.write(payload)
        VM["serial"](SimpleNamespace(stdout=stream), name, final, replay, disk)
        return out.getvalue()


def serial():
    start = [REPLAY, "LAB_MOUNTED"]
    body = start + [OUTCOMES[0], "POWER_RESOLVE_PASS", "LAB_CUT_READY"]
    for result in OUTCOMES:
        assert exercise(start + [result] + body[3:]) == result + "\n"
    failures = ["SPACE_FULL_CLOSE", "SPACE_FULL_INSTALL", "SPACE_FULL_START", "SPACE_FULL_ROLLBACK"]
    sequence = start + failures + ["SPACE_EXHAUST_PASS", "LAB_CUT_READY"]
    assert exercise(sequence, name="SPACE_EXHAUST_PASS") == "".join(f + "\n" for f in failures)
    for i in range(len(failures)):
        pos = len(start) + i
        refused(exercise, sequence[:pos] + sequence[pos+1:], name="SPACE_EXHAUST_PASS")
        refused(exercise, sequence[:pos+1] + sequence[pos:], name="SPACE_EXHAUST_PASS")
    exercise(start + ["SPACE_VERIFY_PASS", "LAB_UNMOUNTED"], name="SPACE_VERIFY_PASS", final=True)
    refused(exercise, start + ["SPACE_VERIFY_PASS", "RESTART_VERIFY_PASS", "LAB_UNMOUNTED"],
            name="RESTART_VERIFY_PASS", final=True)
    exercise(start + ["RESTART_VERIFY_PASS", "LAB_UNMOUNTED"], name="RESTART_VERIFY_PASS", final=True)
    for phase, results in (("POWER_COPY_BARRIER", (READBACK,)), ("POWER_DRAFT_BARRIER", CANARY)):
        for result in results:
            assert exercise(start + [result, phase], name=phase) == result + "\n"
            refused(exercise, [REPLAY, result, "LAB_MOUNTED", phase], name=phase)
            refused(exercise, start + [result, result, phase], name=phase)
        refused(exercise, start + [phase], name=phase)
        refused(exercise, start + [*CANARY, phase], name=phase)
        for unexpected in ("CANARY_OTHER", OUTCOMES[0], READBACK, *CANARY):
            if unexpected not in results:
                refused(exercise, start + [unexpected, phase], name=phase)
    refused(exercise, start + [READBACK, "POWER_SWITCH_BARRIER"], name="POWER_SWITCH_BARRIER")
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


def cache_receipts(check, source):
    final = "CACHE_LAB_PASS control_saved=4096 control_lost=4096 " + source[-1].split(" ", 1)[1]
    result = []
    for line in source[:-1]:
        if " journal=" in line:
            label = line.split()[0]
            if label == "STORAGE_PUBLISH_PASS":
                result.append("LAB_CACHE_VISIBLE")
            if label == "STORAGE_INSPECT_PASS":
                result.append("LAB_CACHE_LOST")
            values = "8 changed=8" if label == "STORAGE_PUBLISH_PASS" else "0 changed=0"
            result.append(f"CACHE_{label} pending={values}")
        result.append(line)
    result.append(final)
    check(result, cache_loss=True)
    refused(check, result)
    refused(check, source, cache_loss=True)
    for i in range(len(result)):
        refused(check, result[:i] + result[i+1:], cache_loss=True)
        refused(check, result[:i+1] + result[i:], cache_loss=True)
    for pos, bad in ((2, ("0 changed=0", "7 changed=8", "9 changed=9", "8 changed=0", "-1 changed=8",
                          "08 changed=8", "393217 changed=8", "8 changed=8 extra")), (-3, ("8 changed=1",))):
        for value in bad:
            altered = result.copy()
            altered[pos] = altered[pos].split("pending=")[0] + "pending=" + value
            refused(check, altered, cache_loss=True)
    # An acknowledged pending write can repeat what is already stable.
    result[-3] = "CACHE_RESTART_VERIFY_PASS pending=8 changed=0"
    check(result, cache_loss=True)


def cache_lifecycle():
    for step in ("start", "spawn", "serial", "fence", "audit", "normal"):
        calls = []

        def event(name, value=None):
            calls.append(name)
            if step == name:
                raise RuntimeError(step)
            return value

        disk = SimpleNamespace(start=lambda: event("start"), fence=lambda: event("fence"),
                               audit=lambda first, final: event("audit", (8, 8)),
                               close=lambda: event("close"))
        boot = VM["boot"]
        flags = iter((False, True))
        with patch.dict(boot.__globals__, {"serial": lambda *a: event("serial"), "dirty": lambda: next(flags)}), \
             patch("subprocess.Popen") as popen, redirect_stdout(io.StringIO()) as out:
            if step == "spawn":
                popen.side_effect = RuntimeError(step)
            child = popen.return_value.__enter__.return_value
            child.wait.return_value = -9
            try:
                boot("kernel", "storage", "publish", False, backend=lambda: disk)
            except RuntimeError as error:
                assert str(error) == step and step != "normal"
            else:
                assert step == "normal" and calls == ["start", "serial", "fence", "audit", "close"]
                assert out.getvalue().splitlines() == ["LAB_CACHE_VISIBLE", "CACHE_STORAGE_PUBLISH_PASS pending=8 changed=8",
                                                       "STORAGE_PUBLISH_PASS journal=fresh end=cut"]
            assert calls.count("close") == 1 and calls[-1] == "close"
            if step not in ("start", "spawn"):
                child.kill.assert_called_once()
                child.wait.assert_called_once_with(timeout=10)
        if step != "normal":
            assert not out.getvalue()
    for phase, marker in (("STORAGE_PUBLISH_PASS", "LAB_CACHE_VISIBLE"), ("STORAGE_INSPECT_PASS", "LAB_CACHE_LOST")):
        good = [REPLAY, "LAB_MOUNTED", phase, marker, "LAB_CUT_READY"]
        reader, writer = os.pipe()
        with os.fdopen(reader, "rb") as endpoint, os.fdopen(writer, "wb"):
            disk = SimpleNamespace(endpoint=endpoint)
            exercise(good, name=phase, disk=disk)
            refused(exercise, good, name=phase)
            refused(exercise, good[:3] + good[4:], name=phase, disk=disk)
            refused(exercise, good[:3] + ["LAB_CACHE_WRONG"] + good[4:], name=phase, disk=disk)


def receipts():
    # Keep these expectations independent of vm.py's iteration order.
    labels = """storage_publish storage_inspect bench_stage bench_first bench_second bench_third
                bench_blocked bench_rollback bench_audit power_copy power_draft power_switch
                power_resolve power_reverse power_inspect pilot_consume pilot_replay restart_prepare
                restart_interrupt restart_recover restart_verify""".upper().split()
    assert len(labels) == 21
    lines = ["QEMU emulator version 7 vmlinuz-example"]
    for index, name in enumerate(labels):
        if name == "POWER_COPY":
            lines.append(READBACK)
        if name == "POWER_DRAFT":
            lines.append(CANARY[0])
        if name == "POWER_RESOLVE":
            lines.append(OUTCOMES[0])
        suffix = "BARRIER" if name in ("POWER_COPY", "POWER_DRAFT", "POWER_SWITCH", "POWER_REVERSE") else "PASS"
        journal = "fresh" if not index else "replayed"
        end = "clean" if name == "RESTART_VERIFY" else "cut"
        lines.append(f"{name}_{suffix} journal={journal} end={end}")
    lines.append("GUEST_LAB_PASS ext4=clean reference=unchanged receipts=12 os=Linux qnx=untested vehicle_install=blocked")
    check = HOST["check_receipt"]
    cache_receipts(check, lines)
    check(lines)
    check([CANARY[1] if line == CANARY[0] else line for line in lines])
    index = lines.index(CANARY[0])
    for unexpected in (["CANARY_UNKNOWN"], [READBACK], list(CANARY)):
        refused(check, lines[:index] + unexpected + lines[index + 1:])
    refused(check, [CANARY[0] if line == READBACK else line for line in lines])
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
    # A full disk run uses an isolated Python fixture and cannot qualify either Arm kit.
    pressure = [lines[0], "SPACE_FULL_CLOSE", "SPACE_FULL_INSTALL", "SPACE_FULL_START",
                "SPACE_FULL_ROLLBACK", "SPACE_EXHAUST_PASS journal=fresh end=cut",
                "SPACE_ROLLBACK_PASS journal=replayed end=cut", "SPACE_VERIFY_PASS journal=replayed end=clean",
                "SPACE_LAB_PASS enospc=4 ext4=clean reference=unchanged prior=restored os=Linux qnx=untested vehicle_install=blocked"]
    check(pressure, pressure=True)
    refused(check, pressure)
    refused(check, pressure, True)
    refused(check, pressure, True, True)
    refused(check, lines, pressure=True)
    refused(check, short, pressure=True)
    for i in range(len(pressure)):
        refused(check, pressure[:i] + pressure[i+1:], pressure=True)
        refused(check, pressure[:i+1] + pressure[i:], pressure=True)
        refused(check, pressure[:i] + [lines[i+1]] + pressure[i+1:], pressure=True)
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


def canary_controls():
    # Simulate both permitted on-disk results in native scratch. A native
    # process exit alone would keep the kernel's cached writes available.
    probe = runpy.run_path(str(HERE / "power.py"))
    control, sample = Path(probe["CONTROL"]), Path(probe["SAMPLE"])
    prepare, update, recover = (probe["canary_" + step] for step in ("prepare", "update", "recover"))

    def rejected(function, *args):
        with redirect_stdout(io.StringIO()) as out:
            try:
                function(*args)
            except (AssertionError, OSError, ValueError):
                pass
            else:
                raise AssertionError("Unexpected canary success")
        assert not out.getvalue()

    with tempfile.TemporaryDirectory() as work, ExitStack() as cleanup:
        cleanup.callback(os.chdir, Path.cwd())
        os.chdir(work)
        for expected in CANARY:
            with ExitStack() as files:
                with patch("os.fsync", wraps=os.fsync) as fence:
                    c, s = prepare(files)
                synced = [call.args[0] for call in fence.call_args_list]
                assert synced.count(c) == 2 and synced.count(s) == 1
                assert control.read_bytes() == probe["SYNCED"] and sample.read_bytes() == probe["BEFORE"]
                # Even a complete byte count is insufficient without matching readback.
                for reported in (probe["BLOCK"] - 1, probe["BLOCK"]):
                    with patch("os.pwrite", return_value=reported):
                        rejected(update, c, s)
                with patch("os.fsync") as fence, redirect_stdout(io.StringIO()) as out:
                    update(c, s)
                assert not fence.called and out.getvalue() == READBACK + "\n"
                assert os.fstat(c).st_size == os.fstat(s).st_size == probe["BLOCK"]
                assert sample.read_bytes() == probe["AFTER"]
            if expected == "CANARY_UNSYNCED_LOST":
                sample.write_bytes(probe["BEFORE"])
            with redirect_stdout(io.StringIO()) as out:
                recover()
            assert out.getvalue() == expected + "\n" and not list(Path(".").iterdir())

        with ExitStack() as files:
            prepare(files)
        for path, values in ((control, (probe["BASE"], b"")),
                             (sample, (b"", probe["BEFORE"][:2048] + probe["AFTER"][2048:]))):
            original = path.read_bytes()
            for value in values:
                path.write_bytes(value)
                rejected(recover)
                assert control.exists() and sample.exists() and path.read_bytes() == value
            path.write_bytes(original)
        sample.unlink()
        rejected(recover)
        assert control.read_bytes() == probe["SYNCED"]


def pressure_controls():
    # Keep all native disk tests read-only or in TemporaryDirectory. The actual
    # allocator is NEVER exercised on the host, even for the refusal cases.
    import errno
    source = runpy.run_path(str(HERE / "pressure.py"))
    for func in (source["reserve"], source["exhaust"], lambda: source["phase"]("rollback")):
        with patch("os.getppid", return_value=12345), patch("os.open") as opened, \
                patch("os.mkdir") as made, patch("os.unlink") as deleted:
            try:
                func()
            except AssertionError:
                pass
            else:
                raise AssertionError("Guest-only operation reached the host")
            assert not (opened.called or made.called or deleted.called)

    def wrong_io():
        raise OSError(errno.EIO, "not a space failure")

    def out_of_space():
        raise OSError(errno.ENOSPC, "disk full")

    fn = source["denied"]
    with patch.dict(fn.__globals__, exhausted=lambda: effects.append("full"),
                    inspect=lambda: effects.append("inspected")):
        effects = []
        try:
            fn("START", wrong_io)
        except OSError as exc:
            assert exc.errno == errno.EIO
        else:
            raise AssertionError("Accepted an unrelated error")
        try:
            fn("START", lambda: None)
        except AssertionError:
            pass
        else:
            raise AssertionError("Accepted a successful write")
        assert not effects
        with redirect_stdout(io.StringIO()) as out:
            fn("START", out_of_space)
        assert out.getvalue() == "SPACE_FULL_START\n"
        assert effects == ["full", "inspected"]

    # Incompatible inputs must stop before any compiler or engine call.
    refused(HOST["build"], None, "kit", "pin", False, True)
    refused(HOST["build"], None, None, None, True, True)
    refused(HOST["build"], None, None, None, True, False, True)
    refused(HOST["build"], None, None, None, False, True, True)
    refused(VM["profile"], True, False, True)
    refused(VM["profile"], False, True, True)
    refused(VM["profile"], False, False, 1)
    refused(VM["profile"], None, True)
    refused(VM["profile"], False, 1)
    assert set(VM["SPACE_INPUTS"]) == {
        "tools/bench_install.py", "tests/bench_restart.py", "tests/guest/pressure.py"
    }


def restrictions():
    with patch.dict(os.environ, {"DOCKER_HOST": "remote"}):
        refused(HOST["local_docker"])
    with patch.dict(os.environ, {}, clear=True), patch("subprocess.check_output", side_effect=["test", "tcp://host"]):
        refused(HOST["local_docker"])
    with patch.dict(os.environ, {}, clear=True), patch("subprocess.check_output", side_effect=["test", "unix:///local"]):
        engine = HOST["local_docker"]()
    refused(HOST["container"], engine, "latest")
    command = HOST["container"](engine, "sha256:" + "a" * 64)
    cache = HOST["container"](engine, "sha256:" + "a" * 64, True)
    assert cache[:-1] == command[:-1] and "class VolatileDisk" not in command[-1]
    assert "class VolatileDisk" in cache[-1] and cache[-1].endswith("main(VolatileDisk)\n")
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


def provider_link_controls():
    # Feed inert ELF fixtures into the real compile/link/readback checks. No SDK,
    # target execution, external tools or untrusted package input.
    module = runpy.run_path(str(HERE / "scratch_run.py"))
    profiles = runpy.run_path(str(HERE.parent / "arm_profile.py"))
    clients = runpy.run_path(str(HERE.parent / "arm_clients.py"))
    obj = profiles["elf"](kind=1, tags=profiles["PROFILE"])
    sample = clients["fixture"]
    images = {"storage-test": sample((), True, storage=True),
              "pilot-restart": sample(clients["DISPATCH"], True),
              "select-restart": sample(("update_same", "update_select_confirmed"), True),
              "restore-restart": sample(clients["RESTORE"], True)}
    with tempfile.TemporaryDirectory() as tmp:
        parent = Path(tmp).resolve()
        source = (HERE / "storage.c").read_bytes()
        sdk = {"QNX_HOST": "fixture", "QNX_TARGET": "fixture", "QCC_CONF_PATH": str(parent),
               "CPATH": "exclude"}
        for case in ("stage", "probe", "linux", "changed", "badconfig"):
            work = parent / case
            work.mkdir(mode=0o700)
            target = work.with_name(case + "-out")
            probe = case != "stage"
            products, calls = {}, []
            if probe:
                (work / "storage.c").write_bytes(source)
            else:
                for library in (module["GUIDANCE"], module["RESTORE"]):
                    products[library] = b"fixture"
                    (work / Path(library).name).write_bytes(products[library])

            def synthetic(command, *, check, env, cwd, timeout):
                assert check and cwd == work and timeout > 0
                assert env["QCC_CONF_PATH"] == str(parent) and "CPATH" not in env
                assert tuple(command[:2]) == ("qcc", "-V4.4.2,gcc_ntoarmv7le")
                name = command[-1]
                if name.endswith(".o"):
                    assert {"-D_FILE_OFFSET_BITS=64", "-DF15_REQUIRE_D16", "-D_QNX_SOURCE",
                            "-Wc,-std=c99", "-DF15_REQUIRE_QNX"} <= set(command)
                    payload = obj
                else:
                    payload = sample((), False, storage=True) if case == "linux" else images[name]
                if probe:
                    assert not any(".so" in v or v == "scratch.c" for v in command)
                    assert (cwd / "storage.c").read_bytes() == source
                    if case == "changed" and name == "storage-test":
                        (cwd / "storage.c").write_bytes(b"changed")
                (cwd / name).write_bytes(payload)
                calls.append(name)

            out = io.StringIO()
            if case == "badconfig":
                sdk["QCC_CONF_PATH"] = "relative"
            with patch.dict(os.environ, sdk), patch.object(subprocess, "run", synthetic), redirect_stdout(out):
                try:
                    module["provider"](work, products, target, "4.4.2", probe)
                except (SystemExit, ValueError):
                    assert case in ("linux", "changed", "badconfig")
                    assert not out.getvalue() and not target.exists()
                    assert len(calls) == (0 if case == "badconfig" else 2)
                    continue
                assert case in ("stage", "probe")
                refused(module["provider"], work, products, target, "4.4.2", probe)
            expected = {"storage-test"} if probe else set(images) - {"storage-test"}
            assert len(calls) == (2 if probe else 9)
            assert {f.name for f in target.iterdir()} == expected
            for name in expected:
                assert (target / name).read_bytes() == images[name]
                assert (target / name).stat().st_mode & 0o777 == 0o400
            text = out.getvalue()
            assert str(parent) not in text and "No target execution" in text
            assert "-V4.4.2,gcc_ntoarmv7le (pinned)" in text


def provider(args):
    tool = HERE / "scratch_run.py"

    def request(*tokens):
        with patch.dict(os.environ, {"QNX_HOST": "", "QNX_TARGET": ""}):
            return subprocess.run([sys.executable, "-I", "-B", tool, *tokens], timeout=30,
                                  capture_output=True, text=True)

    provider_link_controls()
    flag = "--qcc-version"
    result = request("--qnx-probe-plan", flag, "4.4.2")
    assert result.returncode == 0 and not result.stderr
    notice, compile_cmd, link_cmd = result.stdout.splitlines()
    assert notice.startswith("Plan only.") and ".so" not in result.stdout
    assert compile_cmd.startswith("qcc -V4.4.2,gcc_ntoarmv7le ")
    assert {"-Wc,-std=c99", "-DF15_REQUIRE_QNX", "-DF15_REQUIRE_D16",
            "-D_QNX_SOURCE", "-D_FILE_OFFSET_BITS=64", "storage.c"} <= set(compile_cmd.split())
    assert link_cmd == "qcc -V4.4.2,gcc_ntoarmv7le probe.o -o storage-test"
    for tokens in (("--qnx-probe-plan", flag, "4.4.2,other"), ("--qnx-probe-plan", "kit", "pin"),
                   ("--qnx-probe-plan", "--qnx-plan"), (flag, "4.4.2")):
        result = request(*tokens)
        assert result.returncode and not result.stdout
    with tempfile.TemporaryDirectory() as tmp:
        target = Path(tmp).resolve() / "empty"
        result = request("--qnx-probe-link", target)
        assert result.returncode and "Configure" in result.stderr and not target.exists()
    if not args:
        return
    kit, digest = args
    result = request(kit, digest, "--qnx-plan", flag, "4.4.2")
    assert result.returncode == 0 and not result.stderr
    assert result.stdout.count("qcc -V4.4.2,gcc_ntoarmv7le ") == 9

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
    for script in ("scratch_check.py", "scratch_run.py", "space_audit_check.py", "cache_check.py"):
        args = sys.argv[1:] if script == "scratch_run.py" else []
        subprocess.run([sys.executable, "-I", "-B", HERE / script, *args], check=True, timeout=300)
    provider(sys.argv[1:])
    serial()
    cache_lifecycle()
    receipts()
    audit_after_recovery()
    canary_controls()
    restrictions()
    pressure_controls()
    storage()
    print("Cold-boot controls passed for storage, serial, isolation, journal and all profiles (21 + 6 + 3 + 21 boots).")
