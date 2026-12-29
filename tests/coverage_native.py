"""Regression checks for Clang's zero mappings and uncalled emitted copies."""
import contextlib
import io
import os
from pathlib import Path
import runpy
import shutil
import subprocess
import tempfile

GATE = runpy.run_path(str(Path(__file__).with_name("coverage_gate.py")))


def refuses(message, check, *args):
    with contextlib.redirect_stdout(io.StringIO()):
        try:
            result = check(*args)
            if result is not None:
                list(result)
        except SystemExit as exc:
            assert message in str(exc), exc
        else:
            raise AssertionError(f"Gate accepted {message}")


def check():
    # An unpaired count or a hit without an actual counter is never valid.
    parse = GATE["function_counts"]
    refuses("function mappings", parse, "FNDA:0,missing", {"missing"}, "fixture", "probe")
    refuses("missing counter", parse, "FN:1,ghost\nFNDA:1,ghost", set(), "fixture", "probe")
    for symbol, base in (("unit.cpp:ns::run", "ns::run"), ("ns::run", "ns::run"),
                         ("a.c:_Z3fooi", "_Z3fooi"), ("other:run", "other:run")):
        record = f"FN:4,{symbol}\nFNDA:1,{symbol}"
        assert list(parse(record, {symbol}, "fixture", "probe")) == [(4, base, symbol, 1)]

    Path("helper.h").write_text("static inline int pick(int x) { return x < 0 ? 0 : x; }\n")
    Path("a.c").write_text("""#include "helper.h"
int other(int), branch(int);
int main(int argc, char **argv) {
    (void)argv;
    int n = pick(-1) + pick(1) + branch(argc);
    if (argc > 1) n += other(1);
    return n < 0;
}
""")
    Path("b.c").write_text('#include "helper.h"\nint other(int x) { return pick(x); }\n')
    Path("c.c").write_text("""#include "helper.h"
static inline int orphan(void) { return 7; }
int branch(int n) { return n == 1 ? 2 : 3; }
""")
    Path("build/profraw").mkdir(parents=True)
    subprocess.run(["clang", "-std=c99", "-O0", "-fprofile-instr-generate", "-fcoverage-mapping",
                    "a.c", "b.c", "c.c", "-o", "build/probe"], check=True)
    env = dict(os.environ, LLVM_PROFILE_FILE="build/profraw/probe-%p.profraw")
    subprocess.run(["build/probe"], env=env, check=True)
    lines, defs, emitted, arms = GATE["native_counts"](["probe"])
    assert defs["helper.h", 1, "pick"] == emitted["helper.h", 1, "a.c:pick"] == 2
    assert ("helper.h", 1, "c.c:pick") not in emitted  # only an empty mapping
    assert emitted["helper.h", 1, "b.c:pick"] == 0  # compiled but uncalled
    assert lines["c.c", 3] and emitted["c.c", 3, "branch"]
    gate = GATE["gate"]
    refuses("below 100%", gate, "orphan", {k: v for k, v in defs.items() if k[2] == "orphan"})
    refuses("below 100%", gate, "copies", {k: v for k, v in emitted.items() if k[0] == "helper.h"})
    refuses("below 100%", gate, "branches", {k: v for k, v in arms.items() if k[:2] == ("c.c", 3)})

    subprocess.run(["build/probe", "again"], env=env, check=True)
    _, _, emitted, arms = GATE["native_counts"](["probe"])
    assert emitted["helper.h", 1, "b.c:pick"]
    assert sorted(n for k, n in arms.items() if k[:2] == ("c.c", 3)) == [1, 1]
    # Use two distinct profiles with identical contents. Both must count.
    collect = GATE["native_counts"]
    shutil.copyfile("build/probe", "build/second")
    for profile in Path("build/profraw").glob("probe-*.profraw"):
        shutil.copyfile(profile, profile.with_name(profile.name.replace("probe-", "second-", 1)))
    single = collect(["probe"])
    both = collect(["probe", "second"])
    assert both == tuple({k: 2 * n for k, n in values.items()} for values in single)
    refuses("no raw profiles for missing", collect, ["probe", "missing"])
    refuses("duplicate coverage targets", collect, ["probe", "probe"])
    print("Clang probe distinguished empty mappings, uncalled copies and missed branches.")


if __name__ == "__main__":
    original = Path.cwd()
    with tempfile.TemporaryDirectory(prefix="f15-counters-") as directory:
        try:
            os.chdir(directory)
            check()
        finally:
            os.chdir(original)
