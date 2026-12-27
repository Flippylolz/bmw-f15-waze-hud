"""Black-box synthetic evidence and strict parsing checks. Run with a build directory."""
import argparse
from itertools import permutations
import os
from pathlib import Path
import subprocess
import tempfile


def report(ms, phase="H", step=1, ref="UL120", actual=None):
    if actual is None:
        actual = ref
    return (f"{ms} {phase} report {ref} {step} {ms-1} {actual} "
            f"{step} {ms-5} {ms-4} {ms-2}\n")


def check(ms, ref, step=1, phase="H", op="check"):
    return f"{ms} {phase} {op} {ref} {step} {ms-1}\n"


def probe(run):
    start, end = "1 H open -\n", "1300 H end -\n"
    first = start + report(10)
    pair = first + report(20)
    live = pair + check(24, "UL120")
    # Two distinct H observations are necessary for local evidence. Merely
    # keeping a D turn on a different screen is a separate successful check.
    d = "1 D open -\n" + report(10, "D") + report(20, "D") + check(24, "UL120", phase="D")
    carried = d + check(30, "UL120", phase="F", op="tick") + check(40, "UL120", op="tick")
    t = run(carried + check(1215, "-", op="tick") + end)
    assert t["D"]["local"] == t["H"]["expired"] == 1
    assert all(t[p]["exact"] == 1 and t[p]["delivered"] == t[p]["local"] == 0 for p in "FH")
    strict = "--require-hidden-change"
    # Keeping an exact old label, re-publishing it with new timestamps, or
    # starting with Waze already hidden does not show a changed maneuver.
    assert not run(carried + check(1215, "-", op="tick") + end, 1, strict)["hidden_changes"]
    assert not run(live + "30 H end -\n", 1, strict)["hidden_changes"]
    h = d + check(40, "UL120", op="tick")
    same = h + report(50) + report(60) + check(64, "UL120")
    t = run(same + "65 H end -\n", 1, strict)
    assert t["H"]["local"] == 1 and not t["hidden_changes"]
    update = report(50, ref="UR80", step=2) + report(60, ref="UR80", step=2) + check(64, "UR80", 2)
    assert run(h + update + "70 H end -\n", 0, strict)["hidden_changes"] == 1
    # A distance change is also a new label on the same step. Count one
    # transition per hidden period even when multiple reports follow.
    extra = report(70, ref="UL90") + report(80, ref="UL90") + check(84, "UL90")
    more = report(90, ref="UL80") + report(100, ref="UL80") + check(104, "UL80")
    t = run(same + extra + more + "110 H end -\n", 0, strict)
    assert t["H"]["local"] == 3 and t["hidden_changes"] == 1
    # A new reference at display time catches a wrong cue even with
    # independently correct reports and an existing foreground baseline.
    wrong = update.replace("check UR80", "check UL80")
    t = run(h + wrong + "70 H end -\n", 1, strict)
    assert not t["hidden_changes"] and t["H"]["wrong"] == 1
    # A correct hidden delivery still needs a trustworthy foreground.
    # Reject both an incorrect initial display and a later contradiction,
    # even if a subsequent tick happens to match again.
    for ref, finding in (("UR120", "wrong"), ("-", "unexpected")):
        damaged = d.replace("check UL120", "check " + ref)
        mismatch = d + check(25, ref, phase="D", op="tick")
        for prior_match, before in enumerate((damaged, mismatch)):
            before += check(26, "UL120", phase="D", op="tick") + check(40, "UL120", op="tick")
            t = run(before + update + "70 H end -\n", 1, strict)
            assert t["D"][finding] == t["H"]["local"] == 1 and not t["hidden_changes"]
            assert t["D"]["local"] == prior_match
    # A prior session, a stale picture, and an intervening phase with
    # no local delivery must not supply the foreground baseline.
    resumed = d + "30 D disconnect -\n40 H open -\n" + update + "70 H end -\n"
    assert not run(resumed, 1, strict)["hidden_changes"]
    assert not run(carried + update + "70 H end -\n", 1, strict)["hidden_changes"]
    after = d + check(1215, "-", op="tick") + report(1225, ref="L48") + report(1235, ref="L48")
    assert not run(after + check(1240, "L48") + end, 1, strict)["hidden_changes"]
    for p in "DFH":
        for cue in ("L1", "R1500", "UL120", "UR120"):
            turns = f"1 {p} open -\n" + report(10, p, 1, cue) + report(20, p, 1, cue)
            t = run(turns + check(1214, cue, phase=p) + check(1215, "-", phase=p) + end)[p]
            assert t["local"] == t["exact"] == t["first"] == t["blank"] == t["expired"] == 1
            assert not t["late_wake"] and not t["stale"]
    early = d + report(40) + report(50) + check(54, "UL120")
    t = run(early + "60 H end -\n")["H"]
    assert t["delivered"] == 1 and t["local"] == 0  # first source predates H transition
    t = run(early + report(60) + check(65, "UL120") + "70 H end -\n")["H"]
    assert t["delivered"] == 2 and t["local"] == 1
    t = run(live + report(1000) + check(1215, "-", op="tick") + check(1216, "UL120")
            + check(2195, "-", op="tick") + "2200 H end -\n")["H"]
    assert t["local"] == t["expired"] == 2  # newer ticket survived expiry of old drawing
    t = run(live + check(1222, "-", op="tick") + end, 1)["H"]
    assert t["late_wake"] == t["stale"] == 1 and t["overdue_ms"] == 7
    t = run(pair + check(1215, "-"), 1)["H"]
    assert t["late_take"] == t["rejected"] == 1 and not t["stale"]
    t = run(first + check(1206, "-", op="tick") + end, 1)["H"]
    assert t["late_wake"] == 1 and not t["delivered"] and not t["stale"]
    for ref in ("L120", "UR120", "UL119", "-"):
        wrong = start + report(10, ref=ref, actual="UL120") + report(20, ref=ref, actual="UL120")
        t = run(wrong + check(24, ref) + "30 H end -\n", 1)["H"]
        assert t["source_wrong"] == 2 and t["local"] == t["exact"] == 0
        assert t["unexpected"] == (ref == "-") and t["wrong"] == (ref != "-")
        # A reference change between observation and display is independent
        # of the two source reports. Only the display score should change.
        t = run(pair + check(24, ref) + "30 H end -\n", 1)["H"]
        assert t["delivered"] == 1 and not t["source_wrong"] and not t["exact"]
        assert t["unexpected"] == (ref == "-") and t["wrong"] == (ref != "-")
    t = run(first + report(20, ref="R1", actual="UL120") + check(24, "UL120")
            + "30 H end -\n", 1)["H"]
    assert t["source_wrong"] == t["exact"] == 1 and not t["local"]
    t = run(live + report(30, ref="-") + check(35, "-") + "40 H end -\n")["H"]
    assert t["unavailable"] == t["blank"] == 1 and not t["source_missing"]
    t = run(first + check(14, "UL120") + "20 H end -\n", 1)["H"]
    assert t["missed"] == 1 and not t["source_missing"]
    t = run(first + check(14, "UL120") + report(20, actual="-") + check(24, "-")
            + report(30) + report(40) + check(44, "UL120") + "50 H end -\n", 1)["H"]
    assert t["missed"] == t["source_missing"] == t["unavailable"] == t["local"] == 1
    assert t["first"] == 2 and t["blank"] == 1
    for new, step in (("UR120", 1), ("UL119", 1), ("UL120", 2)):
        t = run(live + report(30, "H", step, new) + check(34, "-", step)
                + report(40, "H", step, new) + check(44, new, step) + "50 H end -\n")["H"]
        assert t["local"] == 2 and t["blank"] == t["changed"] == 1
    t = run(live + report(30) + check(35, "-", 2, op="tick") + check(40, "-", 2)
            + report(50, step=2) + report(60, step=2) + check(64, "UL120", 2)
            + "70 H end -\n")["H"]
    assert t["first"] == t["blank"] == t["local"] == 2
    # A monitor can get to a new step first. It must not reset the source
    # clocks or turn an older observation into fresh confirmation.
    moved = "1 D open -\n50 D report L100 1 10 L100 1 10 40 45\n51 D tick - 2 11\n"
    for observed in (15, 40):
        t = run(moved + f"53 D report R90 2 13 R90 2 12 {observed} 52\n", 1)["D"]
        assert t["rejected"] == 1 and not t["queued"] and not t["delivered"]
    reused = "1 D open -\n50 D report L100 1 10 L100 1 10 40 50\n50 D tick - 2 10\n"
    for route, priority in ((10, 52), (12, 50)):
        t = run(reused + f"53 D report R90 2 13 R90 2 {route} 41 {priority}\n", 1)["D"]
        assert t["rejected"] == 1 and not t["queued"]
    fresh = moved + "53 D report R90 2 13 R90 2 12 41 52\n55 D report R90 2 17 R90 2 14 42 54\n"
    t = run(fresh + check(60, "R90", 2, "D") + "61 D end -\n")["D"]
    assert t["first"] == 2 and t["delivered"] == t["local"] == 1
    # A step change observed during an attempted take retires that session.
    denied = pair + check(24, "-", 2)
    run(denied + check(25, "-", 2, op="tick"), 2)
    t = run(denied + "30 H open -\n" + report(40) + report(50) + check(54, "UL120")
            + "60 H end -\n", 1)
    assert t["sessions"] == 2 and t["H"]["rejected"] == t["H"]["local"] == 1
    # Even a short competing overlay ends the session. There must be a
    # fresh visible baseline before a hidden change can qualify again.
    t = run(h + "41 H occupied -\n42 H open -\n" + update + "70 H end -\n", 1, strict)
    assert t["occupied"] == t["H"]["local"] == 1 and not t["hidden_changes"]
    assert t["sessions"] == 2 and not t["warning"] and not t["bmw"]
    run(pair + "22 H occupied -\n" + check(24, "UL120"), 2)
    for stop in ("warning", "bmw", "occupied", "cancel", "revoke", "disconnect", "error", "end"):
        for prefix in (first, pair, live):
            t = run(prefix + f"30 H {stop} -\n31 H open -\n" + report(40) + check(44, "-")
                    + report(50) + check(54, "UL120") + "60 H end -\n")
            assert t["H"]["first"] == t["sessions"] == 2 and t["H"]["blank"] == 1
            assert t["H"]["local"] == 1 + (prefix == live) and t[stop] == 1 + (stop == "end")
    for denied in (pair + check(21, "-"), first + report(10), start + report(10, step=2)
                   + check(12, "-", 1), start + "10 H report L1 2 9 L1 1 5 6 8\n"):
        t = run(denied, 1)["H"]
        assert t["rejected"] == 1 and not t["delivered"]
    t = run(start + "1300 H report R1 1 1299 R1 1 100 101 102\n", 1)["H"]
    assert t["rejected"] == t["source_stale"] == 1
    valid = start + end
    run(valid, 1)  # all blank, no useful delivery
    many = start + "2 H tick - 1 1\n" * 65534
    assert run(many + end, 1)["H"]["blank"] == 65534
    for bad in ("", "1", "\n", " ", start, end, start + valid, valid[:-1], valid + end,
                valid + valid, start + "2 H other -\n", start + "2 H end - extra\n",
                "9" * 129 + "\n", "a " * 11 + "a\n", many + "2 H tick - 1 1\n" + end,
                start + "10 H report L1 1 9 L1 1 9 8 7\n", start + "2 H tick - 1 3\n",
                start + "10 H report L1 1 9 L1 1 5 8 7\n", start + "10 H report L1 1 9 L1 1 5 8 11\n",
                start + "2 H tick - 1\n", start + "2 H cancel L1\n", "86400001 D open -\n"):
        run(bad, 2)
    for bad in ("1 DD open -\n", "1 X open -\n", "1  D open -\n", " 1 D open -\n",
                "1 D open - \n", "1 D open -\r\n", "1 D open -\x00\n", "1 D open -\t\n",
                "1 D open L1\n", "1 D open - extra\n", "1 D open -\x7f\n", "6 H open -\n" + report(10)):
        run(bad + end, 2)
    for token in ("U", "X2", "L", "L0", "R1501", "UL01", "L-1", "R+3", "R2a", "L2.5", "LZ"):
        run(start + report(10, actual=token) + end, 2)
    run(valid, 2, "extra")
    run(valid, 2, strict, strict)


def handover_trace(order, unchanged=False):
    """Keep the same client alive across six handbacks and one last reacquisition."""
    starts = ("UL120", "R40", "L320", "UR120", "R30", "L1500", "R320")
    changes = ("UL90", "L30", "L310", "UR90", "R20", "UL140")
    rows = []
    for i, stop in enumerate((*order, "end")):
        base, phase, initial = i * 1000, "DF"[i % 2], starts[i]
        rows.extend((f"{base+1} {phase} open -\n",
                     report(base+20, phase, ref=initial), check(base+30, "-", phase=phase),
                     report(base+80, phase, ref=initial), check(base+90, initial, phase=phase)))
        if stop == "end":
            rows.append(f"{base+150} {phase} end -\n")
            break
        # Alternate a new distance on the same step with a new maneuver.
        step = 1 + i % 2
        changed = initial if unchanged else changes[i]
        rows.extend((check(base+150, initial, op="tick"),
                     report(base+240, step=step, ref=changed), check(base+270, "-", step),
                     report(base+350, step=step, ref=changed), check(base+390, changed, step)))
        # Retire a displayed turn, an unconsumed ticket, or one observation
        # of a replacement. None may survive the next open.
        if i % 3 == 1:
            rows.append(report(base+410, step=step, ref=changed))
        if i % 3 == 2:
            rows.append(report(base+410, step=step+1, ref="L99"))
        rows.append(f"{base+440} H {stop} -\n")
    return "".join(rows)


def handovers(run, exhaustive):
    stops = ("occupied", "bmw", "warning", "cancel", "disconnect", "revoke")
    # Six rotations exercise each stop in each position in normal CI.
    rotations = (stops[i:] + stops[:i] for i in range(len(stops)))
    orders = permutations(stops) if exhaustive else rotations
    strict = "--require-hidden-change"
    seen = set()
    for order in orders:
        seen.add(order)
        t = run(handover_trace(order), 0, strict)
        assert t["sessions"] == 7 and t["hidden_changes"] == 6, order
        assert all(t[k] == 1 for k in (*stops, "end")) and t["error"] == 0, order
        for phase, deliveries in zip("DFH", (4, 3, 6)):
            p = t[phase]
            assert p["delivered"] == p["local"] == p["blank"] == deliveries, (order, phase)
            assert p["exact"] == (12 if phase == "H" else deliveries), (order, phase)
            assert not any(p[k] for k in ("source_missing", "source_wrong", "source_stale",
                                          "missed", "wrong", "unexpected", "late_wake", "stale",
                                          "overdue_ms", "late_take", "rejected")), (order, phase)
    assert len(seen) == (720 if exhaustive else 6)
    assert all(set(column) == set(stops) for column in zip(*seen))
    # Reject a replay with no visible change, one wrong independent
    # reference among otherwise successful switches, and a missing open.
    assert not run(handover_trace(stops, unchanged=True), 1, strict)["hidden_changes"]
    seq = handover_trace(stops)
    wrong = seq.replace("390 H check UL90 ", "390 H check UR90 ", 1)
    assert run(wrong, 1, strict)["H"]["wrong"] == 1
    run(seq.replace("1001 F open -\n", "", 1), 2, strict)
    print(f"Handovers passed. {len(seen)} orders, {7*len(seen)} sessions, "
          f"{6*len(seen)} changed hidden turns.")


def main(build, work, guide, exhaustive):
    env = {k: os.environ[k] for k in ("PATH", "LC_ALL", "LANG", "TMPDIR") if k in os.environ}
    if os.environ.get("F15_PROFILE") == "1":
        (build / "profraw").mkdir(exist_ok=True)
        env["LLVM_PROFILE_FILE"] = str(build / "profraw" / "owner_trace-%m-%p.profraw")
    counts = [0, 0, 0]

    def run(rows, status=0, *args):
        counts[status] += 1
        p = subprocess.run([build / "owner_trace", *args], input=rows.encode("ascii"), env=env,
                           stdout=subprocess.PIPE, stderr=subprocess.PIPE, cwd=work, timeout=10)
        assert p.returncode == status
        if status == 2:
            assert not p.stdout and p.stderr == b"Invalid owner trace or handoff.\n"
            return
        assert not p.stderr
        lines = p.stdout.decode("ascii").splitlines()
        assert len(lines) == 4
        totals = {}
        for phase, line in zip("DFH", lines[:3]):
            fields = line.split()
            assert fields.pop(0) == f"phase={phase}"
            t = {k: int(v) for k, v in (x.split("=") for x in fields)}
            assert t["checks"] == t["expected"] + t["blank"] + t["unexpected"]
            assert t["expected"] == t["exact"] + t["wrong"] + t["missed"]
            assert t["local"] <= t["delivered"] <= t["checks"]
            totals[phase] = t
        totals.update({k: int(v) for k, v in (x.split("=") for x in lines[-1].split())})
        return totals

    probe_clocks = subprocess.run([build / "owner_trace", "--check-clocks"], env=env,
                                  stdin=subprocess.DEVNULL, capture_output=True, cwd=work, timeout=10)
    assert probe_clocks.returncode == 0 and not probe_clocks.stdout and not probe_clocks.stderr
    probe(run)
    handovers(run, exhaustive)
    if guide:
        # Keep the published foreground → hidden example executable. A
        # carried intermediate phase cannot establish a fresh baseline.
        example = guide.read_text(encoding="utf-8").split("<<'TRACE'\n")[1].split("\nTRACE\n")[0] + "\n"
        totals = run(example, 0, "--require-hidden-change")
        assert [totals[p]["local"] for p in "DFH"] == [1, 0, 2]
        assert totals["H"]["exact"] == 3 and totals["H"]["expired"] == 1
        assert totals["hidden_changes"] == 1 and totals["sessions"] == 2
    assert not list(Path(work).iterdir())
    print(f"Owner trace passed. {counts[0]} clean, {counts[1]} with findings, {counts[2]} invalid.")


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Run with assertions enabled.")
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("build", type=Path)
    parser.add_argument("guide", type=Path, nargs="?")
    parser.add_argument("--all-handovers", action="store_true", help="test all 720 interruption orders")
    arguments = parser.parse_args()
    directory = arguments.build.resolve()
    with tempfile.TemporaryDirectory(dir=directory, prefix="trace-") as tmp:
        main(directory, tmp, arguments.guide, arguments.all_handovers)
