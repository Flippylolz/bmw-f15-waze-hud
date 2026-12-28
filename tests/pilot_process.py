"""Interrupt the real portable pilot gate in disposable Mac processes."""
from contextlib import contextmanager, closing, ExitStack
from hashlib import sha256
from pathlib import Path
import select
import sqlite3
import subprocess
import sys
import tempfile


OPEN = b"opened and retired\n"
REFUSED = b"withheld\n"
# Test public identities, no credential or external input to the child.
IMAGE = sha256(b"generated pilot image A").digest()
OTHER = sha256(b"generated pilot image B").digest()


@contextmanager
def ledger():
    with tempfile.TemporaryDirectory(prefix="f15-one-start-") as directory:
        with closing(sqlite3.connect(Path(directory, "trial.db"))) as db:
            db.execute("CREATE TABLE trial(id INTEGER PRIMARY KEY, digest BLOB, "
                       "authorized INTEGER, receipt INTEGER)")
            db.execute("INSERT INTO trial VALUES(1, ?, 1, 0)", (IMAGE,))
            db.commit()
            yield directory, db


def receipt(db):
    return db.execute("SELECT receipt FROM trial WHERE id=1").fetchone()[0]


def attempt(binary, folder, digest=IMAGE):
    return subprocess.run([binary, "normal"], cwd=folder, input=digest,
                          stdout=subprocess.PIPE, timeout=15, check=True).stdout


@contextmanager
def paused(binary, folder, at):
    with subprocess.Popen([binary, at], cwd=folder, stdin=subprocess.PIPE,
                          stdout=subprocess.PIPE) as child:
        try:
            child.stdin.write(IMAGE)
            child.stdin.flush()
            assert select.select([child.stdout], [], [], 15)[0], at
            assert child.stdout.readline() == at.encode() + b"\n", at
            yield child
        finally:
            if child.poll() is None:
                child.kill()
                child.wait(timeout=10)


def test(binary):
    if not __debug__:
        raise SystemExit("Require Python assertions")
    with tempfile.TemporaryDirectory(prefix="f15-no-approval-") as folder:
        assert attempt(binary, folder) == REFUSED
        assert not list(Path(folder).iterdir())
        Path(folder, "trial.db").write_bytes(b"invalid store")
        assert attempt(binary, folder) == REFUSED
    with ledger() as (folder, db):
        assert attempt(binary, folder, OTHER) == REFUSED and receipt(db) == 0
        assert attempt(binary, folder) == OPEN and receipt(db) > 0
        assert attempt(binary, folder) == REFUSED

    # Kill before spending, after committing but before reporting success,
    # after independent confirmation, and after the real subscription opens.
    for at in ("verified", "pending", "committed", "confirmed", "opened"):
        with ledger() as (folder, db):
            with paused(binary, folder, at) as child:
                child.kill()
                assert child.wait(timeout=10) < 0
                assert child.stdout.read() == b""
            if at in ("verified", "pending"):
                assert receipt(db) == 0
                # A crash before commit started no subscription. The test
                # controller withdraws that unused grant before another run.
                db.execute("UPDATE trial SET authorized=0")
                db.commit()
            else:
                assert receipt(db) == child.pid
            assert attempt(binary, folder) == REFUSED

    for at in ("verified", "committed"):
        for edit in ("authorized=0", "digest=zeroblob(32)"):
            with ledger() as (folder, db):
                with paused(binary, folder, at) as child:
                    db.execute("UPDATE trial SET " + edit)
                    db.commit()
                    assert child.communicate(b"G", timeout=15)[0] == REFUSED
                    assert child.returncode == 0
                assert receipt(db) == (0 if at == "verified" else child.pid)
                assert attempt(binary, folder) == REFUSED

    # Every process must have passed the preliminary check before racing.
    with ledger() as (folder, db), ExitStack() as stack:
        tries = [stack.enter_context(paused(binary, folder, "verified")) for _ in range(8)]
        for child in tries:
            child.stdin.write(b"G")
            child.stdin.flush()
        result = [child.communicate(timeout=15)[0] for child in tries]
        assert all(child.returncode == 0 for child in tries)
        assert result.count(OPEN) == 1 and result.count(REFUSED) == 7
        assert receipt(db) == tries[result.index(OPEN)].pid
        assert attempt(binary, folder) == REFUSED
    print("Pilot process test passed. Five interrupted stages, four in-flight "
          "changes, eight contenders with one winner, no second start.")


if __name__ == "__main__":
    test(Path(sys.argv[1]).resolve(strict=True))
