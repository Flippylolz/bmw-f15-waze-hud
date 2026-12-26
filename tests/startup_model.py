"""Verify the synthetic startup model without hardware, live clocks or personal data."""
from contextlib import redirect_stderr, redirect_stdout
import io
from itertools import product
from pathlib import Path
import runpy
import sys
from unittest.mock import patch

TOOL = Path(__file__).resolve().parents[1] / "tools" / "startup_model.py"


def cli(*args, expected=0):
    out, err = io.StringIO(), io.StringIO()
    with redirect_stdout(out), redirect_stderr(err), patch.object(sys, "argv", [str(TOOL), *args]):
        try:
            runpy.run_path(str(TOOL), run_name="__main__")
        except SystemExit as result:
            assert result.code == expected
        else:
            raise AssertionError("Missing simulator exit code")
    assert not err.getvalue()
    lines = out.getvalue().splitlines()
    if expected == 2:
        assert lines[0].startswith("Usage  startup_model.py")
        return lines
    label = {"--v1.1.0": "v1.1.0", "--v1.1.0-safe": "v1.1.0 with prior safe mode"}.get(args[0], "beta.7")
    profile = args[0] if label == "beta.7" else args[1]
    assert lines[0] == f"SIMULATION ONLY | {label} guidance-only | {profile} | Vehicle safety unverified."
    return lines[1:]


def check_samples(stable_at):
    assert stable_at([]) is None
    assert stable_at(["A"] * 12) is None
    assert stable_at(["A"] * 13) == 120
    assert stable_at([None] * 90) is None
    assert stable_at(["A"] * 12 + [None] + ["A"] * 13) == 250
    assert stable_at(["A"] * 12 + ["B"] * 13) == 240
    assert stable_at(["A"] * 13 + ["B"]) == 120
    # Poll 78 through 90 inclusive span 120 seconds. There is no poll 91.
    assert stable_at([None] * 77 + ["A"] * 13) == 890
    assert stable_at([None] * 78 + ["A"] * 13) is None


def check_guard(replay):
    # A stable run ends the streak on the following boot. Crossing the
    # threshold even once keeps safe mode active for the rest of the replay.
    for history in product(("stable", "interrupted"), repeat=8):
        lines = list(replay(history))
        assert len(lines) == len(history)
        for index, line in enumerate(lines):
            entered = ("interrupted",) * 3 in [history[i:i+3] for i in range(index - 2)]
            assert ("suppressed" in line) == entered
            assert ("pending" in line) == (history[index] == "interrupted")

    failed = ["interrupted"] * 3
    starts = cli("base", *failed, *failed, "stable", "stable")
    for index, line in enumerate(starts):
        assert f"stored strikes {index % 3 if index < 7 else 0}" in line
    assert starts[3].endswith("pending. Entered safe mode.")
    assert starts[6].endswith("stable at 120s. Three more prior failures in safe mode.")
    assert starts[7].endswith("suppressed | stable at 120s.")
    restarted = cli("6wb", *failed, "planned", "running", *failed, "stable")
    assert restarted[3:5] == ["Planned restart recorded for the next boot.", "UI already running. No new boot."]
    assert restarted[5].startswith("Boot 4 (interrupted) | stored strikes 0 | optional guidance unchanged")
    assert restarted[8].endswith("suppressed | stable at 120s. Entered safe mode.")
    resumed = cli("base_hud", "absent", "running", "changing", "late", "too-late")
    assert "Boot 2 (changing) | stored strikes 1" in resumed[2] and resumed[2].endswith("pending.")
    assert "stored strikes 2" in resumed[3] and resumed[3].endswith("stable at 890s.")
    assert resumed[4].endswith("stored strikes 0 | optional guidance unchanged | pending.")


if __name__ == "__main__":
    model = runpy.run_path(str(TOOL))
    check_samples(model["stable_at"])
    check_guard(model["replay"])
    for profile in ("base", "base_hud", "6wb", "6wb_hud", "hud_only"):
        assert len(cli(profile, *(["stable"] * 32))) == 32
    for profile in ("6wa", "6wa_nohud"):
        assert cli(profile, "stable", expected=1) == ["V6F1 lacks the newer startup guard. No simulation available."]
    # Do not silently credit old 6WA launchers with a later guard. The two
    # v1.1.0 scenarios share timing, including the final poll at 890 s.
    history = ["absent", "changing", "too-late", "late", "planned", "running", "stable"]
    for profile in (*model["STANDARD"], *model["V6F1"]):
        guarded = cli("--v1.1.0", profile, *history)
        assert guarded == cli("base", *history)
        assert guarded[3].endswith("stable at 890s. Entered safe mode.")
        safe = cli("--v1.1.0-safe", profile, *history)
        assert all("suppressed" in safe[i] for i in [0, 1, 2, 3, 6])
        assert safe[3].endswith("Three more prior failures in safe mode.")
        assert safe[6].endswith("suppressed | stable at 120s.")
        assert len(cli("--v1.1.0", profile, *(["stable"] * 32))) == 32
    for flag in model["STABLE_FLAGS"]:
        assert cli(flag, "unknown", "stable", expected=1) == ["Unknown profile. No startup protection assumed."]
    assert cli("unknown", "stable", expected=1) == ["Unknown profile. No startup protection assumed."]
    for bad in ((), ("base",), ("private", "stable"), ("base", "stable", "private"),
                ("--v1.1.0",), ("--v1.1.0-safe", "6wa", *(["stable"] * 33)),
                ("--v1.1.0", "--v1.1.0-safe", "6wa", "stable"), ("--latest", "6wa", "stable"),
                ("6wa", "private"), ("base", *(["stable"] * 33))):
        assert "private" not in " ".join(cli(*bad, expected=2))
    print("Startup model passed. Synthetic profile, timing and boot transitions verified.")
