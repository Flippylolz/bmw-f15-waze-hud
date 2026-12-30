"""Fail on any missed owned executable line or incomplete instrumentation.

The input tree is copied so that fixture generation and intentional negative
tests cannot modify the checkout. No network access is needed after provisioning the test environment.
"""
from concurrent.futures import ThreadPoolExecutor
from html.parser import HTMLParser
from pathlib import Path
import os
import re
import runpy
import shutil
import subprocess
import sys
import tempfile
import json

ROOT = Path(__file__).resolve().parents[1]
C_EXTENSIONS = {".c", ".h", ".cc", ".cpp", ".hpp", ".cxx", ".m", ".mm"}
BINS = ("lab", "most", "profiles", "card", "fixturegen", "card_faults", "fixture_faults",
        "carplay", "controls", "faults", "idrive", "suite", "host", "host98", "host_rescue",
        "deck_view", "vehicle_dispatch", "recovery", "recovery_io", "replay", "replay_faults", "menu_replay",
        "carplay_host", "carplay_host98", "arbiter_compat", "receiver_reader", "receiver_writer",
        "provider", "vehicle_guidance", "mac_decoder", "f15-receiver", "receiver_faults",
        "read_banner", "banner_geometry", "v6f1", "card_distance", "waze_flow", "waze_flow_faults",
        "waze_card_faults", "f15-card", "banner_provider", "banner_owner_session", "owner_watchdog", "display_isolation", "owner_trace", "owner_model",
        "turn_client", "turn_client98", "turn_match", "turn_model", "turn_atlas",
        "background", "instruction_reader", "background_model", "dispatch", "update",
        "bytes", "metric_emit", "metric_check", "metric_turn", "portable_restore",
        "visual_review", "standard", "window_sample", "window_source", "window_app", "window_fixture")


def require(ok, message):
    if not ok:
        raise SystemExit("Coverage gate failed: " + message)


def command(*args, capture=False, **kwargs):
    proc = subprocess.run(args, text=True, stdout=subprocess.PIPE if capture else None, **kwargs)
    if proc.returncode:
        if capture:
            print(proc.stdout, file=sys.stderr)
        raise SystemExit(f"{args[0]} failed with status {proc.returncode}")
    return proc.stdout


def owned_changes():
    """Track inserted/replaced lines, never all pre-existing upstream code."""
    areas = {}
    for group, diff in runpy.run_path("tools/audit.py")["PATCHES"].items():
        collect_edits(areas, group, diff.read_text())
    return areas


def collect_edits(areas, group, diff):
    path = None
    for line in diff.splitlines():
        if line.startswith("+++ b/"):
            path = "vendor/" + group + "/" + line[6:]
            areas[path] = set()
        elif line.startswith("@@"):
            line_no = int(re.search(r"\+(\d+)", line).group(1))
        elif line.startswith("+"):
            areas[path].add(line_no)
            line_no += 1
        elif line.startswith(" "):
            line_no += 1


def instrumented_sources():
    files = set()
    for folder in ("src", "tools"):
        for path in Path(folder).rglob("*"):
            if not path.is_file() or path.name == ".DS_Store":
                continue
            if path.suffix in C_EXTENSIONS:
                files.add(str(path))
            elif path.suffix != ".py" and str(path) not in {"tools/preview.template.html", "tools/cockpit.template.html"}:
                raise SystemExit(f"Add measurement for new first-party source {path}")
    return files


def function_counts(record, counters, name, exe):
    starts = re.findall(r"^FN:(\d+),(.+)$", record, re.M)
    start = {symbol: int(line) for line, symbol in starts}
    counts = re.findall(r"^FNDA:(\d+),(.+)$", record, re.M)
    require(len(starts) == len(start) == len(counts) and set(start) == {s for _, s in counts},
            f"incomplete or ambiguous function mappings for {name} in {exe}")
    for n, symbol in counts:
        require(symbol in counters or int(n) == 0, f"missing counter for {symbol} in {exe}")
        # Strip only a C/C++ translation-unit prefix from the definition
        # key. Keep source, row, overloads and qualified names distinct.
        base = re.sub(r"^[^:]+\.(?:c|cc|cpp|cxx|C):(?!:)", "", symbol)
        yield start[symbol], base, symbol, int(n)


def native_report(exe, profdata, llvm_cov):
    """Only this worker writes this executable's merged profile."""
    raw = sorted(Path("build/profraw").glob(exe + "-*.profraw"))
    require(raw, f"no raw profiles for {exe}")
    profile = f"build/{exe}.profdata"
    # A sparse merge drops real, uncalled functions. Keep the complete
    # counter inventory, including functions whose counts are all zero.
    command(profdata, "merge", *map(str, raw), "-o", profile)
    text = command(profdata, "show", "--all-functions", "--text", profile, capture=True)
    counters = set(re.findall(r"^(.+)\n# Func Hash:$", text, re.M))
    require(counters, f"missing function counters in {exe}")
    info = command(llvm_cov, "export", "-format=lcov",
                   "-instr-profile=" + profile, "build/" + exe, capture=True)
    return exe, counters, info


def native_counts(executables):
    """Pool hits by source and symbol across executables, keeping TU prefixes."""
    hits, definitions, functions, branches = {}, {}, {}, {}
    root = Path.cwd().resolve()
    names = tuple(executables)
    require(names and len(set(names)) == len(names), "empty or duplicate coverage targets")
    profdata = command("xcrun", "--find", "llvm-profdata", capture=True).strip()
    llvm_cov = command("xcrun", "--find", "llvm-cov", capture=True).strip()
    # Export independent reports concurrently. Consume every result in the
    # original order. Only the main thread combines counters and checks hits.
    with ThreadPoolExecutor(max_workers=4) as pool:
        reports = list(pool.map(lambda exe: native_report(exe, profdata, llvm_cov), names))
    for exe, counters, info in reports:
        for record in info.split("end_of_record"):
            record = record.strip()
            if not record:
                continue
            first = record.splitlines()[0]
            require(first.startswith("SF:"), f"missing source path in {exe}")
            source = Path(first[3:]).resolve()
            if root not in source.parents:
                continue
            name = source.relative_to(root).as_posix()
            for row, n in re.findall(r"^DA:(\d+),(\d+)", record, re.M):
                key = (name, int(row))
                hits[key] = hits.get(key, 0) + int(n)
            # Clang maps an unused static inline in every including file,
            # even when that file emitted no code or counter for it. Demand
            # a hit for every mapped definition AND every emitted full symbol.
            # The same symbol at the same source line can run in any binary.
            for row, base, symbol, n in function_counts(record, counters, name, exe):
                key = (name, row, base)
                definitions[key] = definitions.get(key, 0) + n
                if symbol in counters:
                    key = (name, row, symbol)
                    functions[key] = functions.get(key, 0) + n
            for row, block, arm, n in re.findall(r"^BRDA:(\d+),(\d+),(\d+),(\d+|-)",record,re.M):
                key = (name, int(row), block, arm)
                branches[key] = branches.get(key, 0) + (0 if n == "-" else int(n))
    return hits, definitions, functions, branches


def measured_native():
    hits, definitions, functions, branches = native_counts(BINS)
    sources = instrumented_sources()
    changes = owned_changes()
    # These two added files are entirely first-party. Only the encoder has
    # executable lines. The profile is a const data initializer, tested by lookup.
    encoder = "vendor/clusterhud/src/render/f15_6wa.c"
    sources.add(encoder)
    # Each changed backend, state-file helper and reader patch must contribute
    # counters even if a future Makefile edit accidentally omits one.
    required = sources | {path for path in changes if path.startswith("vendor/clusterhud/src/backend/")}
    required.add("vendor/clusterhud/tests/most/test_most.c")
    required.add("vendor/ftojke/src/waze_banner.hpp")
    def owned(name, row):
        return name in sources or row in changes.get(name, set())
    rows = {k: v for k, v in hits.items() if owned(*k)}
    require(required <= {k[0] for k in rows}, "unmeasured native files " +
            str(sorted(required - {k[0] for k in rows})))
    defs = {k: v for k, v in definitions.items() if owned(k[0], k[1])}
    funcs = {k: v for k, v in functions.items() if owned(k[0], k[1])}
    require(sources <= {k[0] for k in funcs}, "incomplete function counters")
    arms = {k: v for k, v in branches.items() if owned(k[0], k[1])}
    gate("Native lines", rows)
    gate("Native function definitions", defs)
    gate("Native emitted functions", funcs)
    gate("Native branches", arms)


def gate(label, hits):
    require(hits, f"no {label} counters")
    for path in sorted({k[0] for k in hits}):
        rows = [k for k in hits if k[0] == path]
        missing = [k[1] for k in rows if not hits[k]]
        print(f"  {path}: {len(rows)-len(missing)}/{len(rows)}")
        require(not missing, f"{label} below 100% in {path}, missed {sorted(set(missing))}")
    print(f"{label}: {len(hits)}/{len(hits)} (100%)", flush=True)


def measured_python():
    """Collect line events for our Python utilities, including negative runs."""
    from coverage import Coverage
    sources = {str(f) for folder in ("src", "tools") for f in Path(folder).rglob("*.py")}
    cov = Coverage(source=["src", "tools"], branch=True, config_file=False, data_file=None, timid=True)
    cov.set_option("report:exclude_lines", [])
    cov.set_option("report:partial_branches", [])

    def execute(file, *args, error=None):
        saved = sys.argv
        sys.argv = [str(Path("tools",file).resolve()), *args]
        try:
            runpy.run_path(sys.argv[0], run_name="__main__")
        except SystemExit as exc:
            if not error or error not in str(exc):
                raise
        else:
            require(not error, f"expected rejection of {args}")
        finally:
            sys.argv = saved

    cov.start()
    # Test that importing either tool is side-effect free.
    for source in sorted(sources):
        runpy.run_path(str(Path(source).resolve()))
    execute("audit.py")
    execute("build_id.py")
    for suite in ("upstream.py", "refresh_pr.py", "scan_cases.py", "route_check.py", "backup_check.py",
                  "bench_install.py", "bench_interruptions.py", "guard_rollback.py", "guard_interruptions.py",
                  "bench_preflight.py", "recovery_copy.py", "bench_package.py",
                  "window_package.py", "background_kit.py", "arm_profile.py", "arm_library.py", "arm_clients.py", "guest_evidence.py",
                  "menu_descriptors.py", "menu_profile.py",
                  "startup_model.py", "banner_evidence.py"):
        runpy.run_path(str((Path("tests") / suite).resolve()), run_name="__main__")
    execute("preview.py", error="Run make preview")
    execute("preview.py", "other", "--check", error="Expected a local build")
    execute("preview.py", "build", "--check")
    page = Path("docs/preview.html")
    page.write_text(page.read_text(encoding="utf-8") + "\n", encoding="utf-8")
    execute("preview.py", "build", "--check", error="Preview differs")
    execute("preview.py", "build", "--write")
    execute("preview.py", "build", "--check")
    execute("cockpit.py", error="Run make cockpit")
    execute("cockpit.py", "other", "--check", error="Expected a local build")
    execute("cockpit.py", "build", "--check")
    cockpit = Path("docs/cockpit.html")
    cockpit.write_text("stale", encoding="utf-8")
    execute("cockpit.py", "build", "--check", error="Cockpit differs")
    execute("cockpit.py", "build", "--write")
    execute("cockpit.py", "build", "--check")
    module = Path("build/cockpit.wasm")
    wasm = module.read_bytes()
    module.write_bytes(b"invalid")
    execute("cockpit.py", "build", "--check", error="Expected a WebAssembly")
    module.write_bytes(wasm)
    template = Path("tools/cockpit.template.html")
    body = template.read_bytes()
    template.write_bytes(body + b"@@WASM@@")
    execute("cockpit.py", "build", "--check", error="Missing or repeated")
    template.write_bytes(body)
    cov.stop()
    filename = "build/python-coverage.json"
    cov.json_report(outfile=filename)
    files = json.loads(Path(filename).read_text())["files"]
    require(sources == set(files), "unmeasured Python files " + str(sorted(sources ^ set(files))))
    for kind in ("lines", "branches"):
        hits = {}
        for file, info in files.items():
            require(not info["excluded_lines"], f"excluded Python lines in {file}")
            for prefix in ("executed", "missing"):
                for item in info[prefix + "_" + kind]:
                    loc = [item] if kind == "lines" else item
                    hits[(file, *loc)] = int(prefix == "executed")
        require(kind != "lines" or {k[0] for k in hits} == sources, "empty Python coverage")
        gate("Python utility " + kind, hits)


class PreviewParser(HTMLParser):
    def __init__(self):
        super().__init__(convert_charrefs=False)
        self.inside = False
        self.found = False
        self.chunks = []

    def handle_starttag(self, tag, attrs):
        if tag == "script":
            require(not self.found and not attrs, "only one inline script without attributes is allowed")
            self.inside = self.found = True

    def handle_endtag(self, tag):
        if tag == "script":
            require(self.inside, "extra script end tag")
            self.inside = False

    def handle_data(self, data):
        if self.inside:
            self.chunks.append(data)


def extract_script(page):
    parser = PreviewParser()
    parser.feed(page)
    parser.close()
    code = "".join(parser.chunks)
    require(parser.found and not parser.inside and code.strip(), "missing or incomplete inline script")
    return code


def measured_preview():
    page = Path("docs/preview.html").read_text(encoding="utf-8")
    for bad in ("<script>", "<script>unfinished", "<script/>", "</script>", "<p>empty</p>",
                "<script src='external'></script>", "<script>1</script><ScRiPT>2</SCRIPT>"):
        try:
            extract_script(bad)
        except SystemExit:
            continue
        raise SystemExit("Untrusted or incomplete preview script accepted")
    measure_script("preview", page)
    measure_script("startup", Path("docs/startup.html").read_text(encoding="utf-8"))
    command("node", "tests/wasm.cjs")
    measure_script("cockpit", Path("docs/cockpit.html").read_text(encoding="utf-8"))
    measure_script("handover", Path("docs/handover.html").read_text(encoding="utf-8"))
    measure_script("parked", Path("docs/parked.html").read_text(encoding="utf-8"))


def measure_script(name, page):
    js = Path(f"build/{name}_script.js")
    js.write_text(extract_script(page), encoding="utf-8")
    report = command("node", "--test", "--experimental-test-coverage", "--test-reporter=spec",
                     "--test-coverage-include=" + str(js), "--test-coverage-lines=100",
                     "--test-coverage-functions=100", "--test-coverage-branches=100",
                     f"tests/{name}.test.cjs", capture=True)
    require(js.name in report and "100.00" in report, f"{name} coverage was not reported")
    print(report, end="")


def check_archive_modes(stage, archive, members, env):
    """Use the same ten real objects under two different input permissions."""
    release = stage / "build-release"
    files = {f.name: f for f in release.rglob("*.o")}
    baseline = archive.read_bytes()
    for mode in (0o600, 0o644):
        # The temporary parent is private regardless of the developer's mask.
        with tempfile.TemporaryDirectory(prefix="ar-mode-", dir=stage) as folder:
            temp = Path(folder)
            inputs = []
            for name in members:
                if name.startswith("__.SYMDEF"):
                    continue
                obj = temp / name
                shutil.copyfile(files[name], obj)
                obj.chmod(mode)
                inputs.append(obj)
            command("make", "RELEASE=1", "D=" + temp.name,
                    "CP_OBJECTS=" + " ".join(str(p.relative_to(stage)) for p in inputs),
                    "carplay-lib", env=env)
            require((temp / archive.name).read_bytes() == baseline, "SDK archive depends on object permissions")
            require(all(p.stat().st_mode & 0o777 == mode and p.read_bytes() == files[p.name].read_bytes()
                        for p in inputs), "archiving changed an input")
            require(not list(temp.glob("cp-lib.*")), "archive staging left behind")
    print("Release library matched all ten objects at 0600 and 0644. Input modes and bytes preserved.")


def run():
    require(sys.platform == "darwin", "the complete gate needs the macOS fixtures and LLVM tools")
    require(not sys.flags.optimize, "Python assertions must be enabled")
    command(sys.executable, "-I", "-B", str(ROOT / "tests/coverage_native.py"))
    original = Path.cwd()
    with tempfile.TemporaryDirectory(prefix="f15-coverage-") as tmp:
        stage = Path(tmp).resolve()
        for directory in ("src","tools","tests","docs","hmi","mac","patches","fixtures","vendor"):
            shutil.copytree(ROOT / directory, stage / directory,
                            ignore=shutil.ignore_patterns("__pycache__", ".DS_Store"))
        for file in ("Makefile", "SOURCES.md"):
            shutil.copyfile(ROOT / file, stage / file)
        try:
            os.chdir(stage)
            p = stage / "build" / "profraw"
            p.mkdir(parents=True)
            os.environ["F15_PROFILE"] = "1"
            os.environ["LLVM_PROFILE_FILE"] = str(p / "card-%m-%p.profraw")
            env = dict(os.environ)
            for name in ("MAKEFLAGS","MFLAGS","MAKELEVEL","MAKEOVERRIDES"):
                env.pop(name, None)
            command("make", "-j", "4", "CC=clang", "CXX=clang++", "D=build", "COV=1",
                    "SAN=0", "verify", "build/fixturegen", "build/card_faults", "build/fixture_faults",
                    "build/replay_faults", "build/cockpit.wasm", "receiver", "window-test", "bench-release",
                    "window-binaries", env=env)
            # Run the live deadline checks without competing with other suites.
            command("make", "-j", "4", "CC=clang", "CXX=clang++", "D=build", "COV=1",
                    "SAN=0", "receiver-test", env=env)
            # Make an obsolete member in this disposable release archive.
            # Rebuilding must discard it even if the archive looks up to date.
            archive = stage / "build-release" / "libf15_carplay.a"
            extra = stage / "obsolete.o"
            shutil.copyfile(stage / "build-release" / "src" / "f15_recovery_file.o", extra)
            command("ar", "rcs", str(archive), str(extra))
            require("obsolete.o" in command("ar", "-t", str(archive), capture=True), "missing test member")
            command("make", "-j", "4", "bench-release", env=env)
            members = command("ar", "-t", str(archive), capture=True).splitlines()
            require([m for m in members if not m.startswith("__.SYMDEF")] ==
                    ["f15_carplay_host.o", "f15_6wa.o", "f15_receiver_reader.o",
                     "f15_receiver_writer.o", "f15_provider.o", "f15_card.o", "f15_turn.o", "f15_delivery.o", "f15_banner_provider.o",
                     "f15_mac_decoder.o"], "unexpected SDK member")
            check_archive_modes(stage, archive, members, env)
            redraw = stage / "build" / "redraw"
            (redraw / "fixtures").mkdir(parents=True)
            command(str(stage / "build" / "fixturegen"), cwd=redraw,
                    env=dict(env, LLVM_PROFILE_FILE=str(p / "fixturegen-%m-%p.profraw")))
            for name in ("approach","near","turn","next","empty"):
                require((redraw / "fixtures" / (name + ".bgra")).stat().st_size == 172800,
                        "unexpected regenerated fixture size")
            for binary, args in (("card_faults", [stage / "fixtures" / "approach.bgra"]),
                                 ("replay_faults", [stage / "fixtures" / "approach.bgra"]),
                                 ("fixture_faults", [])):
                output = command(str(stage / "build" / binary), *args, cwd=redraw, capture=True,
                                 stderr=subprocess.STDOUT,
                                 env=dict(env, LLVM_PROFILE_FILE=str(p / (binary + "-%m-%p.profraw"))))
                print(output.strip().splitlines()[-1])
            measured_python()
            command("node", "--test", "tests/browser_exit.test.cjs")
            measured_preview()
            measured_native()
            print("100% coverage gate passed. No missing files or missed executable lines.")
        finally:
            os.chdir(original)


if __name__ == "__main__":
    run()
