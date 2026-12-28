"""Interrupt the C selector around actual SQLite commits in disposable processes."""
from contextlib import closing, contextmanager, ExitStack
from pathlib import Path
import select
import sqlite3
import subprocess
import sys
import tempfile


EMPTY, OLD, PREVIOUS_REVIEW, OLD_FALLBACK, NEW, REVIEW = (
    bytes([n]) + bytes(31) for n in range(6))
BEFORE = (7, 1, 1, OLD, PREVIOUS_REVIEW, OLD_FALLBACK)
PENDING = (8, 2, 1, NEW, REVIEW, OLD)
STABLE = (9, 1, 1, NEW, REVIEW, OLD)
FIELDS = "revision,phase,held_off,package,review,fallback"


def restored(marker):
    return (marker[0] + 1, 3, 1, OLD, REVIEW, EMPTY)


@contextmanager
def store():
    with tempfile.TemporaryDirectory(prefix="f15-update-") as directory:
        with closing(sqlite3.connect(Path(directory, "selector.db"), isolation_level=None)) as db:
            db.execute("CREATE TABLE selector(id INTEGER PRIMARY KEY, revision INTEGER, phase INTEGER, "
                       "held_off INTEGER NOT NULL CHECK(held_off=1), package BLOB, review BLOB, "
                       "fallback BLOB, request TEXT, candidate_ok INTEGER)")
            db.execute("INSERT INTO selector VALUES(1,?,?,?,?,?,?,'select',1)", BEFORE)
            # Keep each committed marker so an intermediate activation or retry cannot hide.
            db.execute(f"CREATE TABLE changes AS SELECT {FIELDS} FROM selector WHERE 0")
            db.execute(f"CREATE TRIGGER record AFTER UPDATE OF {FIELDS} ON selector BEGIN "
                       f"INSERT INTO changes SELECT {FIELDS} FROM selector; END")
            yield directory, db


def readback(db, *committed):
    actual = db.execute(f"SELECT {FIELDS} FROM selector").fetchall()
    assert actual == [committed[-1] if committed else BEFORE], actual
    assert db.execute("SELECT * FROM changes ORDER BY rowid").fetchall() == list(committed)


def run(binary, directory, request):
    return subprocess.run([binary, request, "normal"], cwd=directory, stdin=subprocess.DEVNULL,
                          stdout=subprocess.PIPE, timeout=15, check=True).stdout


@contextmanager
def paused(binary, directory, request, point):
    with subprocess.Popen([binary, request, point], cwd=directory, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as child:
        try:
            assert select.select([child.stdout], [], [], 15)[0], point
            assert child.stdout.readline() == point.encode() + b"\n", point
            yield child
        finally:
            if child.poll() is None:
                child.kill()
                child.wait(timeout=10)


def finish(child, reply):
    result = child.communicate(reply, timeout=15)[0]
    assert child.returncode == 0
    return result


def reconcile(binary, directory, db, committed):
    readback(db, *committed)
    if committed:
        # A fresh process with the original plan cannot resume a pending change.
        assert run(binary, directory, "select") == b"blocked\n"
    # Separate operator request. Restoration must work without the candidate.
    db.execute("UPDATE selector SET request='restore', candidate_ok=0")
    if committed and committed[-1] in (PENDING, STABLE):
        assert run(binary, directory, "restore") == b"back\n"
        committed += (restored(committed[-1]),)
    assert run(binary, directory, "restore") == b"blocked\n"
    assert run(binary, directory, "select") == b"blocked\n"
    readback(db, *committed)


def interruptions(binary):
    for stage, history in (("pending", (PENDING,)), ("stable", (PENDING, STABLE)),
                           ("rollback", (PENDING, STABLE, restored(STABLE)))):
        for fault in ("before", "after", "lost"):
            with store() as (directory, db):
                request = "select"
                if stage == "rollback":
                    assert run(binary, directory, "select") == b"held\n"
                    db.execute("UPDATE selector SET request='restore', candidate_ok=0")
                    request = "restore"
                point = ("before-" if fault == "before" else "after-") + stage
                with paused(binary, directory, request, point) as child:
                    if fault == "lost":
                        assert finish(child, b"X") == b"unknown\n"
                    else:
                        child.kill()
                        assert child.wait(timeout=10) < 0 and not child.stdout.read()
                reconcile(binary, directory, db, history[:-1] if fault == "before" else history)


def changes(binary):
    for point, history in (("after-pending", (PENDING,)), ("after-stable", (PENDING, STABLE))):
        with store() as (directory, db):
            with paused(binary, directory, "select", point) as child:
                db.execute("UPDATE selector SET candidate_ok=0")
                assert finish(child, b"G") == b"back\n"
            reconcile(binary, directory, db, history + (restored(history[-1]),))
        with store() as (directory, db):
            with paused(binary, directory, "select", point) as child:
                db.execute("UPDATE selector SET request='none'")
                assert finish(child, b"G") == b"unknown\n"
            reconcile(binary, directory, db, history)

    # Recheck dependencies, authorization and even a same-revision marker change at commit.
    for edit, history in (("candidate_ok=0", ()), ("request='none'", ()),
                          ("fallback=zeroblob(32)", (BEFORE[:-1] + (EMPTY,),))):
        with store() as (directory, db):
            with paused(binary, directory, "select", "qualified") as child:
                db.execute("UPDATE selector SET " + edit)
                assert finish(child, b"G") == b"unknown\n"
            readback(db, *history)


def race(binary):
    with store() as (directory, db), ExitStack() as stack:
        # All eight processes passed preflight against the same marker.
        children = [stack.enter_context(paused(binary, directory, "select", "qualified"))
                    for _ in range(8)]
        for child in children:
            child.stdin.write(b"G")
            child.stdin.flush()
        results = [finish(child, None) for child in children]
        assert results.count(b"held\n") == 1 and results.count(b"unknown\n") == 7, results
        reconcile(binary, directory, db, (PENDING, STABLE))


if __name__ == "__main__":
    if not __debug__:
        raise SystemExit("Require Python assertions")
    executable = Path(sys.argv[1]).resolve(strict=True)
    interruptions(executable)
    changes(executable)
    race(executable)
    print("Selector process test passed. Six interruptions, three lost acknowledgements, "
          "seven in-flight changes and one winner among eight contenders. Every selection stayed off.")
