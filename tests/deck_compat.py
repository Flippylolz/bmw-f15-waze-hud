"""Conformance test against pinned public iDriveDeck HMI test doubles only."""
from hashlib import sha256
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PIN = "ce31e123ec4a20b44a8579f2da3d5a0af8463de1"
BASE = f"https://raw.githubusercontent.com/inotbarnacle/iDriveDeck/{PIN}/source/"
FILES = {
    "LICENSE": "24df2844c820d956a289637d518974a2baf1dedbebf2d6973307f8be999f6b81",
    "native/sdk/bmw_list.h": "9b12697ea4842c2da6d084b9615a0070830f174546216707fd61c41485e8e9e9",
    "native/tests/fake_bmw.h": "46d725886767919b420cf65e81b46f64f459fb64239a81dbb118c88618fc5a27",
    "native/tests/fake_bmw.cpp": "201f7ece9d90207e8aad25eb3f37d3ec49122073826a7512c14fa00850ab5456",
}


def fetch(name):
    return subprocess.run(
        ["curl", "-q", "--proto", "=https", "--fail", "--silent", "--show-error",
         "--retry", "3", "--max-time", "35", "--max-filesize", "131072", BASE + name],
        stdout=subprocess.PIPE, check=True).stdout


def run(option):
    local = None if option == "--download" else Path(option).resolve()
    library = ROOT / "build/libf15_host.a"
    if not library.is_file():
        raise SystemExit("Run make host-lib first.")
    with tempfile.TemporaryDirectory(prefix="f15-hmi-") as tmp:
        folder = Path(tmp).resolve()
        for name, digest in FILES.items():
            data = (local.parent / name).read_bytes() if local else fetch(name)
            if sha256(data).hexdigest() != digest:
                raise SystemExit("Unexpected iDriveDeck fixture content in " + name)
            copy = folder / name
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_bytes(data)
        # Only the test framework needs access to its own private test storage.
        def run_step(args):
            subprocess.run(args, cwd=folder, check=True)

        run_step(["c++", "-std=gnu++98", "-fno-access-control", "-Inative/sdk", "-Inative/tests",
                  "-c", "native/tests/fake_bmw.cpp", "-o", "fake.o"])
        run_step(["c++", "-std=c++98", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                  "-I", ROOT / "src", "-isystem", "native/sdk", "-isystem", "native/tests",
                  ROOT / "tests/deck_compat.cpp", "fake.o", library, "-o", "check"])
        run_step([folder / "check"])
    print("Verified the pinned iDriveDeck test HMI at " + PIN)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("Pass --download or a local path to iDriveDeck/source/native.")
    run(sys.argv[1])
