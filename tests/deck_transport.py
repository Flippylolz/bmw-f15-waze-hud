"""Check both pinned menu test sets without connecting to either service."""
from contextlib import redirect_stderr
from hashlib import sha256
from io import StringIO
from pathlib import Path
import runpy
import subprocess
import tempfile
from unittest import TestCase, main
from unittest.mock import patch

DECK = runpy.run_path(str(Path(__file__).with_name("deck_compat.py")))
COMMAND = ["curl", "-q", "--proto", "=https", "--fail", "--silent", "--show-error",
           "--retry", "3", "--max-time", "35", "--max-filesize", "131072"]
BODY = b"synthetic test content\n"
PIN = sha256(BODY).hexdigest()


def success(body=BODY):
    return subprocess.CompletedProcess([], 0, stdout=body)


def failure(code):
    return subprocess.CalledProcessError(code, [], output=b"incomplete transfer")


class Downloads(TestCase):
    def read(self, *steps, commit=DECK["PIN"], name="LICENSE", local=None):
        raw = f"https://raw.githubusercontent.com/inotbarnacle/iDriveDeck/{commit}/source/{name}"
        api = f"https://api.github.com/repos/inotbarnacle/iDriveDeck/contents/source/{name}?ref={commit}"
        expected = [[*COMMAND, raw], [*COMMAND, "--header", "Accept: application/vnd.github.raw+json", api]]
        log = StringIO()
        with patch.object(subprocess, "run", side_effect=steps) as run, redirect_stderr(log):
            try:
                return DECK["fixture"](commit, name, PIN, local)
            finally:
                self.assertEqual(len(steps), run.call_count)
                for i, call in enumerate(run.call_args_list):
                    self.assertEqual(call.args, (expected[i],))
                    self.assertEqual(call.kwargs, {"stdout": subprocess.PIPE, "check": True})
                self.assertEqual("GitHub Contents" in log.getvalue(), len(steps) == 2)

    def test_pins_and_paths(self):
        for commit, files in DECK["RELEASES"].values():
            for name in files:
                with self.subTest(commit=commit, name=name):
                    self.assertEqual(self.read(success(), commit=commit, name=name), BODY)
                    self.assertEqual(self.read(failure(56), success(), commit=commit, name=name), BODY)

    def test_transport(self):
        for code in (6, 7, 18, 28, 52, 56, 92):
            self.assertEqual(self.read(failure(code), success()), BODY)
        with self.assertRaises(subprocess.CalledProcessError) as caught:
            self.read(failure(6), failure(28))
        self.assertEqual(caught.exception.returncode, 28)

    def test_other_failures(self):
        for code in (22, 23, 35, 60, 63):
            with self.assertRaises(subprocess.CalledProcessError):
                self.read(failure(code))
        for steps in ((success(b"changed"),), (failure(56), success(b"changed"))):
            with self.assertRaisesRegex(SystemExit, "Unexpected iDriveDeck fixture"):
                self.read(*steps)

    def test_local_is_offline(self):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work)
            native = folder / "native"
            native.mkdir()
            with self.assertRaises(FileNotFoundError):
                self.read(local=native)
            license_file = folder / "LICENSE"
            license_file.write_bytes(BODY)
            self.assertEqual(self.read(local=native), BODY)
            license_file.write_bytes(b"changed")
            with self.assertRaisesRegex(SystemExit, "Unexpected iDriveDeck fixture"):
                self.read(local=native)


if __name__ == "__main__":
    main()
