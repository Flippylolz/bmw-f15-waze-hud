"""Reproduce the two offline ZIPs and verify an extracted kit against an independent digest."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import runpy
from zipfile import ZipFile, ZipInfo

LIBRARY = runpy.run_path(str(Path(__file__).with_name("arm_library.py")))
local = LIBRARY["PROFILE"]["local"]
require = LIBRARY["require"]
PRODUCTS = ("lib/libf15_guidance.so.1", "lib/libf15_restore.so.1")
INPUTS = {
    "src": ("f15_update.c", "f15_update.h", "f15_dispatch.c", "f15_dispatch.h",
            "f15_pilot.c", "f15_pilot.h", "f15_background.c", "f15_background.h", "f15_instruction_reader.c",
            "f15_instruction_reader.h", "f15_turn.cpp", "f15_turn_render.cpp", "f15_delivery.c",
            "f15_card_private.h", "f15_turn.hpp", "f15_card_distance.hpp", "f15_turn_rows.hpp",
            "f15_metric.hpp", "f15_bytes.c", "f15_card.h", "f15_provider.h", "f15_receiver_reader.h", "f15_receiver_writer.h"),
    "tools": ("arm_profile.py", "arm_library.py", "arm_clients.py", "arm_pair.py"),
    "tests": ("loader_cycle.c", "loader_cycle.py", "update.c", "provider_abi.cpp", "provider_layout.h", "turn_pixels.py", "dispatch_arm.c",
              "card_caller.c", "background.c", "dispatch.c", "instruction_reader.c", "instruction_drawing.h",
              "freestanding.mk", "bytes.c", "metric_atlas.cpp", "arm_library.py", "arm_clients.py", "portable_run.py",
              "portable_restore.c", "portable_host.c", "portable_handoff.c", "portable_pixels.c", "portable_pixels.py"),
    "tests/freestanding": ("string.h", "exports.map", "restore.map"),
    "vendor/f15": ("LICENSE", "NOTICE"),
    "vendor/ftojke": ("LICENSE", "NOTICE"),
}


def archive_bytes(files, prefix):
    files = files.copy()
    files["SHA256SUMS"] = "".join(f"{sha256(files[path]).hexdigest()}  {path}\n"
                                  for path in sorted(files)).encode("ascii")
    stream = BytesIO()
    with ZipFile(stream, "w") as archive:
        for path in sorted(files):
            entry = ZipInfo(prefix + "/" + path)  # fixed date, no compression
            entry.create_system = 3
            entry.external_attr = 0o100644 << 16
            archive.writestr(entry, files[path])
    return stream.getvalue()


def bench_bytes(files, products):
    source_zip = archive_bytes(files, "f15-background")
    record = {
        "format": 1,
        "name": "f15-arm-bench",
        "target": "armv7-a-le32-eabi5-base",
        "qnx_execution": "unverified",
        "vehicle_install": "blocked",
        "source_zip_sha256": sha256(source_zip).hexdigest(),
        "libraries": {name: sha256(body).hexdigest() for name, body in products.items()},
    }
    record_bytes = (json.dumps(record, sort_keys=True, indent=2) + "\n").encode("ascii")
    return archive_bytes({**files, **products, "QUALIFICATION.json": record_bytes}, record["name"])


def read_entry(folder, name):
    path = folder / name
    require(path.resolve(strict=True) == path)
    info = path.stat()
    require(info.st_nlink == 1 and info.st_size <= 2 * 1024 * 1024)
    return local(path)


def verified_snapshot(folder, digest):
    """Use only the declared sources and the two products. Do not follow links."""
    require(len(digest) == 64)
    folder = folder.absolute()
    sources = {"Makefile", "README.md", "SOURCES.md", "PILOT.md", "ARM.md"}
    sources.update(f"{directory}/{name}" for directory, names in INPUTS.items() for name in names)
    # Block stray objects and headers in the include and library directories.
    # Host test products live outside them and do not enter either archive.
    for directory in ("src", "tests", "tests/freestanding", "tools", "lib"):
        names = {path.name for path in map(Path, sources | set(PRODUCTS)) if str(path.parent) == directory}
        if directory == "tests":
            names.add("freestanding")
        path = folder / directory
        require(path.resolve(strict=True) == path)
        require({item.name for item in path.iterdir()} == names)
    files = {path: read_entry(folder, path) for path in sources}
    products = {path: read_entry(folder, path) for path in PRODUCTS}
    for path, data in products.items():
        LIBRARY["check"](data, restore=path == PRODUCTS[1])
    # Reconstruct the manifest, not just the two digest fields in an editable
    # file. The external digest covers the inventory and both roles.
    data = bench_bytes(files, products)
    require(sha256(data).hexdigest() == digest)
    with ZipFile(BytesIO(data)) as archive:
        for name in ("SHA256SUMS", "QUALIFICATION.json"):
            require(read_entry(folder, name) == archive.read("f15-arm-bench/" + name))
    return files, products


def verify(folder, digest):
    return verified_snapshot(folder, digest)[1]


def recovery(folder, digest):
    """Check only the rescue product. The caller must bring a trusted harness."""
    name = PRODUCTS[1]
    data = read_entry(folder.absolute(), name)
    require(sha256(data).hexdigest() == digest)
    LIBRARY["check"](data, restore=True)
    return {name: data}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path)
    parser.add_argument("digest", help="Trusted full SHA-256 of the Arm ZIP or the independent rescue file")
    parser.add_argument("--restore-only", action="store_true", help="Verify just the rescue file by its own hash")
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--stage", type=Path, help="Create a fresh directory with verified linker inputs")
    mode.add_argument("--staged", type=Path, help="Compare the staged linker inputs again after linking")
    args = parser.parse_args()
    try:
        check = recovery if args.restore_only else verify
        products = check(args.folder, args.digest)
        if args.stage:
            args.stage.mkdir(mode=0o700)
            for name, body in products.items():
                with (args.stage / Path(name).name).open("xb") as target:
                    target.write(body)
        directory = args.stage or args.staged
        if directory:
            for name, body in products.items():
                require(read_entry(directory.absolute(), Path(name).name) == body)
    except (OSError, ValueError):
        raise SystemExit("Arm kit unavailable or changed. Check the original ZIP and trusted SHA-256.") from None
    verdict = "ARM_RESTORE_MATCH" if args.restore_only else "ARM_KIT_MATCH"
    print(f"{verdict} sha256={args.digest} vehicle_install=blocked")


if __name__ == "__main__":
    main()
