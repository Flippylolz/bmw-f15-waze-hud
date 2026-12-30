"""Run a strict C++98 menu and C++14 CarPlay session with offline doubles."""
from hashlib import sha256
from pathlib import Path
import runpy
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
PIN = "ce31e123ec4a20b44a8579f2da3d5a0af8463de1"
FILES = {
    "LICENSE": "24df2844c820d956a289637d518974a2baf1dedbebf2d6973307f8be999f6b81",
    "native/sdk/bmw_list.h": "9b12697ea4842c2da6d084b9615a0070830f174546216707fd61c41485e8e9e9",
    "native/tests/fake_bmw.h": "46d725886767919b420cf65e81b46f64f459fb64239a81dbb118c88618fc5a27",
    "native/tests/fake_bmw.cpp": "201f7ece9d90207e8aad25eb3f37d3ec49122073826a7512c14fa00850ab5456",
}
RELEASES = {
    "0.7.20": (PIN, FILES),
    "0.8.1": ("06931b40211482b0e99132efbc12626d4975e34a", {
        **FILES,
        "native/sdk/bmw_list.h": "5c3d2b39cf403090fafaae6821e13b1ff60a8ccf97e0513fb1b9217aae8d4387",
        "native/tests/fake_bmw.cpp": "b4c90ef3f76ae917edcdd1d449f4f8bb1bab20bd74cf2a8de255178b9d1cb05a",
    }),
}


def fetch(pin, name):
    args = ["curl", "-q", "--proto", "=https", "--fail", "--silent", "--show-error",
            "--retry", "3", "--max-time", "35", "--max-filesize", "131072"]
    raw = f"https://raw.githubusercontent.com/inotbarnacle/iDriveDeck/{pin}/source/{name}"
    try:
        return subprocess.run([*args, raw], stdout=subprocess.PIPE, check=True).stdout
    except subprocess.CalledProcessError as error:
        # Only transport failures. Discard any partial bytes, keep all TLS and
        # size checks, and never retry a content mismatch on another endpoint.
        if error.returncode not in (6, 7, 18, 28, 52, 56, 92):
            raise
    print("Transfer interrupted. Retrying the pinned file via GitHub Contents.", file=sys.stderr)
    api = f"https://api.github.com/repos/inotbarnacle/iDriveDeck/contents/source/{name}?ref={pin}"
    return subprocess.run([*args, "--header", "Accept: application/vnd.github.raw+json", api],
                          stdout=subprocess.PIPE, check=True).stdout


def fixture(pin, name, digest, local):
    data = (local.parent / name).read_bytes() if local else fetch(pin, name)
    if sha256(data).hexdigest() != digest:
        raise SystemExit("Unexpected iDriveDeck fixture content in " + name)
    return data


def run(option, release="0.7.20"):
    pin, files = RELEASES[release]
    local = None if option == "--download" else Path(option).resolve()
    library = ROOT / "build/libf15_host.a"
    carplay = ROOT / "build/libf15_carplay.a"
    receiver = ROOT / "build/f15-receiver"
    if not library.is_file() or not carplay.is_file() or (sys.platform == "darwin" and not receiver.is_file()):
        raise SystemExit("Run make host-lib carplay-lib first. On macOS also run make receiver.")
    with tempfile.TemporaryDirectory(prefix="f15-hmi-") as tmp:
        folder = Path(tmp).resolve()
        for name, digest in files.items():
            data = fixture(pin, name, digest, local)
            copy = folder / name
            copy.parent.mkdir(parents=True, exist_ok=True)
            copy.write_bytes(data)

        def run_step(args):
            subprocess.run(args, cwd=folder, check=True)

        # Use the same host-only encoder and scripted display as the route tests.
        hud = ROOT / "vendor/clusterhud"
        common = ["-DCHS_HOST", "-DCHS_F15_LAB", "-I", hud / "include",
                  "-I", hud / "src/backend", "-I", hud / "src/render",
                  "-Wall", "-Wextra", "-Werror", "-pedantic-errors"]
        run_step(["cc", "-std=c99", *common, "-c", hud / "src/render/f15_6wa.c", "-o", "encoder.o"])
        run_step(["c++", "-std=c++14", *common, "-DF15_DECK_COMPAT", "-I", ROOT / "src",
                  "-I", ROOT / "vendor/carplay", "-c", ROOT / "tests/carplay.cpp", "-o", "route.o"])
        # Only the upstream fake needs access to its own private test storage.
        run_step(["c++", "-std=gnu++98", "-fno-access-control", "-Inative/sdk", "-Inative/tests",
                  "-c", "native/tests/fake_bmw.cpp", "-o", "fake.o"])
        cxx = ["c++", "-std=c++98", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
               "-I", ROOT / "src", "-isystem", "native/sdk", "-isystem", "native/tests"]
        run_step([*cxx, ROOT / "tests/deck_compat.cpp", "fake.o", "route.o", "encoder.o", library, "-o", "check"])
        run_step([folder / "check"])
        # Give the C test driver's entry point a distinct name so the C++98
        # harness can validate the complete HMI transcript before exiting.
        video_flags, frameworks = [], []
        if sys.platform == "darwin":
            video_flags = ["-DF15_TEST_COREVIDEO", "-I", hud / "include"]
            frameworks = ["-framework", "CoreFoundation", "-framework", "CoreVideo",
                          "-framework", "CoreMedia", "-framework", "VideoToolbox"]
        run_step(["cc", "-std=c99", *video_flags, "-DF15_PINNED_HMI", "-Dmain=f15_receiver_test", "-I", ROOT / "src",
                  "-c", ROOT / "tests/receiver_check.c", "-o", "source.o"])
        run_step([*cxx, ROOT / "tests/deck_provider.cpp", "fake.o", "source.o", library, carplay,
                  *frameworks, "-o", "provider"])
        run_step([folder / "provider"])
        print("Provider HMI passed expiry, hide and return, and loss of guidance.")
        if sys.platform == "darwin":
            session = runpy.run_path(str(ROOT / "tools/bench_check.py"))["playback"]
            settings = {"cwd": folder, "env": {"PATH": "/usr/bin:/bin", "TMPDIR": str(folder)}}
            for terminal in ("end", "factory", "yield"):
                session(receiver, folder / "provider", terminal, settings)
            print("Mac receiver to pinned HMI passed CoreVideo NV12, I420, H.264, route end, BMW priority and yield.")
            # Keep the synthetic Mac producer C++14 and the menu C++98. Only
            # the producer calls the test forwarder, which invokes the actual
            # reader once and passes its borrowed result to both consumers.
            run_step(["c++", "-std=c++14", "-Wall", "-Wextra", "-Werror", "-pedantic-errors",
                      "-Dmain=f15_banner_test", "-Df15_read_next=f15_deck_banner_next", "-I", ROOT / "src",
                      "-c", ROOT / "tests/banner_session.cpp", "-o", "banner-source.o"])
            run_step([*cxx, "-DF15_BANNER_HMI", ROOT / "tests/deck_provider.cpp", "fake.o",
                      "banner-source.o", library, carplay, *frameworks, "-o", "banner"])
            session(receiver, folder / "banner", "banner", settings)
            print("Mac banner reader to pinned HMI passed five turns, five withdrawals and BMW priority.")
    print("Verified the pinned iDriveDeck test HMI at " + pin)


if __name__ == "__main__":
    if len(sys.argv) not in (2, 3) or (len(sys.argv) == 3 and sys.argv[2] not in RELEASES):
        raise SystemExit("Pass --download or a local path to iDriveDeck/source/native, optionally followed by 0.7.20 or 0.8.1.")
    run(*sys.argv[1:])
