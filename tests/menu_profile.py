"""Exercise the local reference comparison without reading a real device report."""
from contextlib import redirect_stderr, redirect_stdout
import io
from pathlib import Path
import runpy
import sys
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools" / "menu_profile.py"
# Published pair, independently checked against the pinned compatibility table.
APP = b"93f4c7ab7e59c0adf7923b9b491de06165ba9d97bbe7412292e7ddc418ca2123"
CORE = b"64ba154c68c772f9ca779fc18507f5b34715be58ded4a198b8a62b90d16c3ee0"
SUMMARY = " N18032I dashboard reference only. Vehicle support remains unverified.\n"
EXPECTED = ("MATCH" + SUMMARY, "DIFFER" + SUMMARY,
            "UNVERIFIED expected a two-line AppFramework and CoreFramework report on stdin\n")


def report(app=APP, core=CORE):
    return b"AppFramework=" + app + b"\nCoreFramework=" + core + b"\n"


def check(data, code=2, args=(), terminal=False, reads=None):
    stdin = io.TextIOWrapper(io.BytesIO(data))
    out, err = io.StringIO(), io.StringIO()
    with stdin, redirect_stdout(out), redirect_stderr(err), \
            patch.object(sys, "argv", [str(TOOL), *args]), patch.object(sys, "stdin", stdin), \
            patch.object(stdin, "isatty", return_value=terminal), \
            patch.object(stdin.buffer, "read", wraps=stdin.buffer.read, side_effect=reads):
        try:
            runpy.run_path(str(TOOL), run_name="__main__")
        except SystemExit as result:
            assert result.code == code
        else:
            raise AssertionError("Missing profile status")
        assert out.getvalue() == EXPECTED[code] and not err.getvalue()
        assert stdin.buffer.tell() <= 160
        if terminal or args:
            assert not stdin.buffer.read.called


if __name__ == "__main__":
    check(report(), 0)
    check(report(APP.upper(), CORE.upper()).replace(b"\n", b"\r\n"), 0)
    check(report().rstrip(b"\n"), 0)
    check(report(b"a" * 64), 1)
    check(report(core=b"b" * 64), 1)
    check(report(CORE, APP), 1)
    for bad in (b"", b"N18032I\n", APP + b"\n" + CORE, report().splitlines()[0],
                report(APP[:-1]), report(core=CORE + b"c"), report(APP[:-1] + b"g"),
                report().replace(b"CoreFramework", b"AppFramework"), report().replace(b"=", b" = "),
                report().replace(b"a", b"\xff"), report() + b"\n", report() + b"private" * 1000):
        check(bad)
    check(report(), args=("private",))
    check(report(), terminal=True)
    check(b"", reads=[None])
    check(b"", reads=[report(), None])
    check(b"", reads=[report(), b"x"])
    check(report(), reads=OSError("private"))
    check(report(), reads=KeyboardInterrupt)
    print("Menu profile passed. Both framework digests, bounded input and private output verified.")
