"""Verify the ZIP against an independent inventory, then test only extracted inputs."""
from contextlib import redirect_stdout
from hashlib import sha256
from io import BytesIO, StringIO
import json
import os
from pathlib import Path
import re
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


def check_driver(kit, goal):
    # Inspect the real Make recipes, including recursive makes. No target
    # compiler, service, stored credentials or synthetic QNX defines.
    expected = {"qnx-shared-check": 3, "qnx-restore-check": 1, "qnx-link-check": 7}
    for driver in ("gcc", "qcc"):
        prefix = "-Wc," if driver == "qcc" else ""
        target = " -Vgcc_ntoarmv7le" if prefix else ""
        recipe = subprocess.check_output(
            ["make", "-n", "--no-print-directory", goal, "D=probe", "CC=kit-cc" + target,
             "CXX=kit-cxx" + target,
             "QNX_DRIVER=" + driver], cwd=kit, text=True, env=TURN["build_environment"]())
        links, objects = 0, 0
        for line in re.findall(r"\bkit-(?:cc|cxx) [^;\n]+", recipe.replace("\\\n", " ")):
            words = line.split()
            if prefix:
                assert words[1] == target.strip()
            if "-c" not in words:
                assert words[0] == "kit-cc" and "-o" in words
                assert not any(w.startswith(("-Wc,", "-std=", "-f", "-lang-", "-x")) for w in words)
                if goal in ("qnx-restore-check", "qnx-shared-check"):
                    lib, = [w for w in words if ".so.1" in w]
                    assert lib.startswith("-Wl,") == bool(prefix)
                    assert words.index(lib) > next(i for i, w in enumerate(words) if w.endswith(".o"))
                links += 1
                continue
            cpp = words[0] == "kit-cxx"
            std = "-std=c++98" if cpp else "-std=c99"
            assert [w for w in words if "-std=" in w] == [prefix + std]
            assert prefix + "-Werror" in words and "-include" not in words
            if cpp and any(w.endswith(".c") for w in words):
                assert ("-xc++" if prefix else "-x c++") in line
            if not any("$temp/" in w for w in words):
                objects += 1
        assert links == expected.get(goal, 0)
        assert objects == {"qnx-shared-check": 3, "qnx-restore-check": 1}.get(goal, 17)
        assert not (kit / "probe-qnx").exists() and not (kit / "probe-rescue").exists()


def refuse(message, fn, *args):
    try:
        fn(*args)
    except SystemExit as exc:
        assert message in str(exc), exc
    else:
        raise AssertionError(f"Expected refusal for {message}")


def check_extracted(folder, digest, guidance, recovery):
    # This script runs from the reviewed checkout. Only a ZIP just built and
    # matched there is extracted for the independent target tests.
    tool = ROOT / "tools/arm_pair.py"
    staged = folder / "test-link"

    def run(*options, pin=digest):
        with patch.object(sys, "argv", [str(tool), str(folder), pin, *options]):
            runpy.run_path(str(tool), run_name="__main__")

    run()
    run("--stage", str(staged))
    run("--staged", str(staged))
    refuse("unavailable", run, "--stage", str(staged))
    refuse("unavailable", lambda: run(pin=""))
    refuse("unavailable", lambda: run(pin="0" * 64))
    subprocess.run(["make", "-s", "check-arm-kit", "ARM_KIT_SHA256=" + digest],
                   cwd=folder, check=True, env=TURN["build_environment"]())

    for path in (guidance, recovery, "QUALIFICATION.json", "SHA256SUMS", "src/f15_dispatch.h"):
        target = folder / path
        original = target.read_bytes()
        changed = original[:-1] + bytes([original[-1] ^ 1])
        target.write_bytes(changed)
        if path in (guidance, recovery):
            # The last byte changes the file's identity without changing its
            # ELF layout. A shape-only validator still accepts it.
            KIT["LIBRARY"]["check"](changed, restore=path == recovery)
            copy = staged / target.name
            copy.write_bytes(changed)
            refuse("unavailable", run)
            target.write_bytes(original)
            refuse("unavailable", run, "--staged", str(staged))
            copy.write_bytes(original)
        else:
            refuse("unavailable", run)
            target.write_bytes(original)
    stray = folder / "src/unreviewed.h"
    stray.write_text("obsolete")
    refuse("unavailable", run)
    stray.unlink()
    run("--staged", str(staged))

    def link(*args, expected=None):
        result = subprocess.run([sys.executable, "-I", "-B", "tests/portable_run.py", "--build-only",
                                 "lib", *args], cwd=folder, env=TURN["build_environment"](),
                                text=True, capture_output=True)
        if expected is None:
            assert not result.returncode and "linked only, no execution" in result.stdout, result
        else:
            assert result.returncode and expected in result.stderr, result

    link(expected="--kit-sha256")
    link("--kit-sha256", digest)
    # Exercise the extra cold-boot callers against the exact sealed pair.
    # No guest or container is needed for these link and native checks.
    subprocess.run([sys.executable, "-I", "-B", ROOT / "tests/guest/check.py", folder, digest],
                   cwd=ROOT, env=TURN["build_environment"](), check=True)
    (folder / guidance).unlink()
    refuse("unavailable", run)
    pin = sha256((folder / recovery).read_bytes()).hexdigest()
    rescue_target = folder / "test-rescue"
    run("--restore-only", "--stage", str(rescue_target), pin=pin)
    assert [p.name for p in rescue_target.iterdir()] == [Path(recovery).name]
    run("--restore-only", "--staged", str(rescue_target), pin=pin)
    refuse("unavailable", lambda: run("--restore-only", pin=digest))
    refuse("unavailable", lambda: run("--restore-only", pin="0" * 64))
    link("--restore-only", expected="--restore-sha256")
    link("--restore-only", "--restore-sha256", "0" * 64, expected="independent SHA-256")
    link("--restore-only", "--restore-sha256", pin)
    print("Trusted kit checked against extracted and staged bytes. Standalone recovery linked without guidance.")


def check_qcc_profile(stage, module):
    driver, environment = module["qcc_driver"], module["qcc_env"]
    assert driver() == ("qcc", "-Vgcc_ntoarmv7le")
    assert driver("12.10.3") == ("qcc", "-V12.10.3,gcc_ntoarmv7le")
    for version in ("", "4", "4.4", "4.4.2.0", "4-4-2", " 4.4.2", "4.4.2\n",
                    "\u0664.4.2", "gcc/4.4.2", "/4.4.2", "-V4.4.2", "4.4.2,gcc_ntoarmle", 442):
        refuse("--qcc-version", driver, version)

    root = stage / "sdk configuration"
    root.mkdir()
    file = root / "file"
    file.touch()
    sdk = {k: str(root) for k in ("PATH", "HOME", "TMPDIR", "QNX_HOST", "QNX_TARGET", "QNX_CONFIGURATION")}
    for missing in ("QNX_HOST", "QNX_TARGET"):
        with patch.dict(os.environ, {**sdk, missing: ""}, clear=True):
            refuse("Configure", environment)
    with patch.dict(os.environ, {**sdk, "CPATH": "exclude", "LD_LIBRARY_PATH": "exclude"}, clear=True):
        assert environment() == sdk
        os.environ["QCC_CONF_PATH"] = str(root)
        first = environment()
        assert first == {**sdk, "QCC_CONF_PATH": str(root)}
        first.clear()
        assert environment() == {**sdk, "QCC_CONF_PATH": str(root)}
        with patch.object(Path, "is_dir", side_effect=PermissionError()):
            refuse("QCC_CONF_PATH", environment)
        for value in ("", ".", "relative", str(file), str(root / "absent")):
            os.environ["QCC_CONF_PATH"] = value
            refuse("QCC_CONF_PATH", environment)


def check_provider_link(stage, folder, digest, clean):
    # Exercise the extracted script's command plan, then test only metadata
    # and publication with a mock compiler. No QNX tool or program runs here.
    caller = [sys.executable, "-I", "-B", "tests/loader_cycle.py", ".", digest]
    dry = subprocess.check_output(caller + ["--qnx-plan"], cwd=folder, env=clean, text=True)
    _, compile_cmd, link_cmd = dry.splitlines()
    assert compile_cmd.split()[:2] == ["qcc", "-Vgcc_ntoarmv7le"]
    assert {"-Wc,-std=c99", "-DF15_REQUIRE_QNX", "-DF15_REQUIRE_D16", "-D_QNX_SOURCE"} <= set(compile_cmd.split())
    assert link_cmd == "qcc -Vgcc_ntoarmv7le client.o -o lifecycle"
    assert "-ldl" not in dry and ".so" not in dry and "__QNXNTO__" not in dry
    version = ["--qcc-version", "4.4.2"]
    pinned = subprocess.check_output(caller + ["--qnx-plan", *version], cwd=folder, env=clean, text=True)
    assert pinned == dry.replace("-Vgcc_ntoarmv7le", "-V4.4.2,gcc_ntoarmv7le")
    for args in (version, ["--armel", ".", *version], ["--qnx-plan", "--qcc-version=4.4.2,other"]):
        bad = subprocess.run(caller + args, cwd=folder, env=clean, text=True, capture_output=True)
        assert bad.returncode and not bad.stdout and "--qcc-version" in bad.stderr
    work, output = stage / "provider", stage / "caller"
    work.mkdir()
    module = runpy.run_path(str(ROOT / "tests/loader_cycle.py"))
    check_qcc_profile(stage, module)
    link = module["provider"]
    with patch.dict(os.environ, {}, clear=True):
        refuse("absolute", link, work, Path("relative"))
        refuse("QNX SDK", link, work, output)
    profiles = runpy.run_path(str(ROOT / "tests/arm_profile.py"))
    sample = runpy.run_path(str(ROOT / "tests/arm_clients.py"))["fixture"]
    obj = profiles["elf"](kind=1, tags=profiles["PROFILE"])
    image = sample((), True, lifecycle=True)
    for plan, options, label in ((dry, [], "SDK default"), (pinned, version, "pinned")):
        calls = []
        commands = plan.splitlines()[1:]
        sdk = {"QNX_HOST": str(work), "QNX_TARGET": str(work)}
        if options:
            sdk["QCC_CONF_PATH"] = str(stage / "sdk configuration")
        artifact = output.with_name(label)

        def synthetic(args, *, check, cwd, env):
            assert check and env == sdk and (cwd / "client.c").is_file()
            calls.append(" ".join(args))
            assert calls[-1] == commands[len(calls) - 1]
            (cwd / args[-1]).write_bytes(obj if len(calls) == 1 else image)

        argv = ["loader_cycle.py", str(folder), digest, "--qnx-link", str(artifact), *options]
        with patch.dict(os.environ, {**sdk, "CPATH": "exclude"}, clear=True), \
                patch.object(subprocess, "run", synthetic), patch.object(sys, "argv", argv), \
                redirect_stdout(StringIO()) as evidence:
            module["main"]()
            refuse("absolute", link, work, artifact)
        assert calls == commands and artifact.read_bytes() == image
        assert not artifact.stat().st_mode & 0o111
        report = evidence.getvalue()
        assert commands[0].split()[1] in report and label in report
        assert sha256(image).hexdigest() in report and str(stage) not in report


def check_loader(stage, folder, digest, records):
    caller = [sys.executable, "-I", "-B", ROOT / "tests/loader_cycle.py"]
    clean = TURN["build_environment"]()
    bad = subprocess.run(caller + [folder, "0" * 64], env=clean, capture_output=True)
    assert bad.returncode and b"does not match" in bad.stderr and not bad.stdout

    check_provider_link(stage, folder, digest, clean)

    # Valid external digest, valid product metadata, different consumer inputs.
    # This checkout must never silently combine those two revisions.
    files = KIT["inputs"](ROOT)
    files["tests/dispatch.c"] += b"\n/* alternate test revision */\n"
    pair = KIT["PAIR"]
    alternate = pair["bench_bytes"](files, {name: records[name] for name in pair["PRODUCTS"]})
    changed = stage / "alternate"
    with ZipFile(BytesIO(alternate)) as z:
        z.extractall(changed)
    other = changed / "f15-arm-bench"
    pin = sha256(alternate).hexdigest()
    pair["verify"](other, pin)
    mismatch = subprocess.run(caller + [other, pin], env=clean, capture_output=True)
    assert mismatch.returncode and b"sources differ" in mismatch.stderr and not mismatch.stdout

    # Neither a neighbouring file nor ambient compiler paths may supply headers.
    checkout = stage / "reviewed"
    paths = {f"{folder}/{item}" for folder, names in pair["INPUTS"].items() for item in names}
    for name in paths:
        copy = checkout / name
        copy.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(ROOT / name, copy)
    (checkout / "tests/f15_dispatch.h").write_text("#error unreviewed adjacent header\n")
    caller = [sys.executable, "-I", "-B", checkout / "tests/loader_cycle.py"]
    stray = stage / "stray"
    stray.mkdir()
    for name in ("dispatch.c", "stdio.h"):
        (stray / name).write_text("#error outside the reviewed snapshot\n")
    env = dict(clean, CPATH=str(stray), C_INCLUDE_PATH=str(stray))
    subprocess.run(caller + [folder, digest], cwd=stray, check=True, env=env)


def check_arm(stage, names, source_digest):
    prefix = "f15-arm-bench/"
    guidance, recovery = "lib/libf15_guidance.so.1", "lib/libf15_restore.so.1"
    stale = stage / "build/portable"
    stale.mkdir()
    for product in (guidance, recovery):
        (stale / Path(product).name).write_bytes(b"old build")
    # Rebuild twice from independent snapshots. Ignore ambient compiler and
    # Make overrides, cached products and unrelated files in the checkout.
    with patch.dict(os.environ, {"MAKEFLAGS": "CC=false", "CXX": "false", "ZIG": "false"}):
        with patch.object(sys, "argv", [str(TOOL), "--arm"]):
            KIT["main"](stage)
    path, = (stage / "build").glob("f15-arm-bench-*.zip")
    actual = path.read_bytes()
    assert path.name == f"f15-arm-bench-{sha256(actual).hexdigest()[:16]}.zip"
    with patch.object(sys, "argv", [str(TOOL), "--arm", "--check", str(path)]):
        KIT["main"](ROOT)
    with ZipFile(path) as archive:
        members = names | {"QUALIFICATION.json", guidance, recovery}
        assert archive.namelist() == [prefix + name for name in sorted(members)]
        assert all(info.external_attr >> 16 == 0o100644 for info in archive.infolist())
        records = {name: archive.read(prefix + name) for name in members}
    checksums = records.pop("SHA256SUMS")
    assert checksums == "".join(f"{sha256(records[p]).hexdigest()}  {p}\n"
                                for p in sorted(records)).encode("ascii")
    for name in names - {"SHA256SUMS"}:
        assert records[name] == (stage / "extracted/f15-background" / name).read_bytes()
    assert json.loads(records["QUALIFICATION.json"]) == {
        "format": 1, "name": "f15-arm-bench", "target": "armv7-a-le32-eabi5-base",
        "qnx_execution": "unverified", "vehicle_install": "blocked",
        "source_zip_sha256": source_digest,
        "libraries": {p: sha256(records[p]).hexdigest() for p in (guidance, recovery)}}
    for name in (guidance, recovery):
        assert (stale / Path(name).name).read_bytes() == b"old build"
        KIT["LIBRARY"]["check"](records[name], restore=name == recovery)
    with ZipFile(path) as archive:
        archive.extractall(stage / "checked")
    folder = stage / "checked/f15-arm-bench"
    digest = sha256(actual).hexdigest()
    exits = [sys.executable, "-I", "-B", ROOT / "tests/selector_exits.py", folder]
    bad = subprocess.run(exits + ["0" * 64], capture_output=True, env=TURN["build_environment"]())
    assert bad.returncode and b"do not match" in bad.stderr and not bad.stdout
    subprocess.run(exits + [digest], check=True, env=TURN["build_environment"]())
    check_loader(stage, folder, digest, records)
    check_extracted(folder, digest, guidance, recovery)
    for change in ("replace", "swap", "extra"):
        altered = records.copy()
        if change == "swap":
            altered[guidance], altered[recovery] = altered[recovery], altered[guidance]
        if change == "replace":
            altered[guidance] = altered[guidance][:-1] + bytes([altered[guidance][-1] ^ 1])
        if change == "extra":
            altered["unreviewed.so"] = b"fixture"
        # Even a rewritten internal checksum list must not authorize the ZIP.
        path.write_bytes(KIT["archive_bytes"](altered, prefix[:-1]))
        refuse("differs", KIT["verify"], path, actual)
    print("Both Arm libraries reproduced. Replaced, swapped and extra payloads failed comparison.")


def check(stage):
    portable = TURN["SOURCES"] + TURN["HEADERS"] + (
        "f15_update.c", "f15_update.h", "f15_dispatch.c", "f15_dispatch.h", "f15_pilot.c", "f15_pilot.h", "f15_background.c", "f15_background.h",
        "f15_instruction_reader.c", "f15_instruction_reader.h", "f15_metric.hpp", "f15_bytes.c")
    files = {"src/" + name for name in portable}
    files.update({"tools/arm_profile.py", "tests/provider_abi.cpp", "tests/provider_layout.h", "tests/turn_pixels.py", "tests/card_caller.c", "tests/background.c", "tests/dispatch.c", "tests/instruction_reader.c",
                  "tests/instruction_drawing.h", "tests/dispatch_arm.c", "tests/update.c"})
    files.update({"tests/loader_cycle.c", "tests/loader_cycle.py"})
    files.update({"tools/arm_pair.py", "tools/arm_clients.py", "tests/arm_clients.py", "tools/arm_library.py", "tests/freestanding.mk", "tests/metric_atlas.cpp",
                  "tests/arm_library.py", "tests/bytes.c", "tests/freestanding/string.h",
                  "tests/freestanding/restore.map", "tests/freestanding/exports.map",
                  "tests/portable_run.py", "tests/portable_host.c", "tests/portable_handoff.c",
                  "tests/portable_restore.c", "tests/portable_pixels.c", "tests/portable_pixels.py"})
    files.update(f"vendor/{component}/{name}" for component in ("f15", "ftojke") for name in ("NOTICE", "LICENSE"))
    for path in files | {"tests/background_kit.mk", "docs/BACKGROUND_KIT.md", "docs/PILOT.md", "docs/ARM.md"}:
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
    refuse("differs", KIT["verify"], stage / "missing.zip", data)
    with patch.object(sys, "argv", [str(TOOL), "--check", str(path)]):
        runpy.run_path(str(TOOL), run_name="__main__")

    prefix = "f15-background/"
    names = files | {"README.md", "PILOT.md", "ARM.md", "SOURCES.md", "SHA256SUMS", "Makefile"}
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
    unknown = subprocess.run(["make", "-n", "qnx-shared-check", "QNX_DRIVER=typo"], cwd=kit,
                             env=TURN["build_environment"](), capture_output=True, text=True)
    assert unknown.returncode and "QNX_DRIVER must be gcc or qcc" in unknown.stderr
    # A host compiler must never satisfy the optional QNX target.
    for goal in ("qnx-object-check", "qnx-link-check", "qnx-shared-check", "qnx-restore-check"):
        check_driver(kit, goal)
        host = subprocess.run(["make", "-s", goal, "DEPFLAGS="], cwd=kit, capture_output=True,
                              env=TURN["build_environment"](), text=True)
        assert host.returncode and "F15 requires a configured QNX Neutrino compiler" in host.stderr
        assert not (kit / "build-qnx").exists() and not (kit / "build-rescue").exists()
        assert not list(kit.glob("f15-probe.*"))
    # A newer archive may still contain obsolete members. Rebuild all three
    # without forcing Make or touching the source/object timestamps.
    extra = kit / "build/old.o"
    shutil.copyfile(kit / "build/f15_update.o", extra)
    archives = [kit / f"build/libf15_{name}.a" for name in ("turns", "background", "update")]
    for item in archives:
        subprocess.run(["ar", "rcs", item, extra], check=True)
        assert b"old.o" in subprocess.check_output(["ar", "-t", item])
    subprocess.run(["make", "-s", "turn-lib", "background-lib", "update-lib"],
                   cwd=kit, check=True, env=TURN["build_environment"]())
    for item in archives:
        assert b"old.o" not in subprocess.check_output(["ar", "-t", item])
    TURN["inspect"](kit / "build/libf15_turns.a")
    TURN["inspect"](kit / "build/libf15_background.a", background=True)
    TURN["inspect"](kit / "build/libf15_update.a", update=True)

    check_arm(stage, names, digest)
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
