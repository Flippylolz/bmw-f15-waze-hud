"""Verify an existing F15 development transfer in memory. No extraction or installation."""
from collections import Counter
from contextlib import contextmanager
import csv
import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
import struct
import sys
import warnings
import zipfile

MIB = 1024 * 1024
MAX_ARCHIVE = 64 * MIB
MAX_ORIGINAL = 96 * MIB
MAX_FILE = 64 * MIB
MAX_RECORD = 2 * MIB
MAX_TOTAL = 192 * MIB
MAX_MEMBERS = 2048
READ = os.O_RDONLY | os.O_NONBLOCK | os.O_NOFOLLOW | os.O_NOCTTY
SETS = ("Core", "Layouts", "Theme")
MANIFEST_FIELDS = ("format", "source_reads", "completed_at", "hmi_first_line", "entries")
ENTRY_FIELDS = {"type", "mode", "links", "uid", "gid", "size", "mtime_display", "source_listing", "path"}
MODE_PREFIX = {"file": "-", "dir": "d", "special": "n"}
PERMISSIONS = r"[r-][w-][xsS-][r-][w-][xsS-][r-][w-][xtT-]"
SETTINGS = "/opt/conn/data/carplay/carplay.ini"
HMI = "/opt/hmi/ID5/data/ro/"
RECORDS = {"Records/" + name for name in (
    "Core.json", "Layouts.json", "Theme.json", "Scope.json", "File inventory.tsv",
    "My Vehicle.tsv", "menu-profile.txt",
)}
# Public N18032I pair in docs/MENU_PROFILE.md. The installed tool runs in isolation.
REFERENCE = (
    "93f4c7ab7e59c0adf7923b9b491de06165ba9d97bbe7412292e7ddc418ca2123",
    "64ba154c68c772f9ca779fc18507f5b34715be58ded4a198b8a62b90d16c3ee0",
)


def require(ok):
    if not ok:
        raise ValueError


def stamp(info):
    require(not getattr(info, "st_flags", 0) & getattr(stat, "SF_DATALESS", 0x40000000))
    return (info.st_dev, info.st_ino, info.st_mode, info.st_nlink, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


def snapshot(value, expected, limit):
    """Hash the exact bytes that will be parsed. Refuse links and cloud placeholders."""
    require(re.fullmatch("[0-9a-f]{64}", expected))
    require(value and len(value) <= 4096 and "://" not in value)
    path = Path.cwd() / value
    require(path.anchor == "/" and len(path.parts) > 1 and ".." not in path.parts)
    parent = os.open("/", READ | os.O_DIRECTORY)
    try:
        for name in path.parts[1:-1]:
            identity = stamp(os.stat(name, dir_fd=parent, follow_symlinks=False))[:2]
            old = parent
            parent = os.open(name, READ | os.O_DIRECTORY, dir_fd=old)
            os.close(old)
            require(stamp(os.fstat(parent))[:2] == identity)
        info = os.stat(path.name, dir_fd=parent, follow_symlinks=False)
        before = stamp(info)
        require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1 and 0 < info.st_size <= limit)
        with os.fdopen(os.open(path.name, READ, dir_fd=parent), "rb") as fp:
            require(stamp(os.fstat(fp.fileno())) == before)
            body = fp.read(info.st_size + 1)
            require(len(body) == info.st_size and stamp(os.fstat(fp.fileno())) == before)
            require(stamp(path.lstat()) == before)
    finally:
        os.close(parent)
    require(hashlib.sha256(body).hexdigest() == expected)
    return body


@contextmanager
def bounded_zip(body):
    # Bound central directory allocation before constructing any ZipInfo list.
    sig, disk, start, entries, count, size, offset, comment = struct.unpack("<4s4H2IH", body[-22:])
    require(sig == b"PK\x05\x06" and disk == start == comment == 0 and entries == count)
    require(0 < count <= MAX_MEMBERS and size <= MIB and offset + size == len(body) - 22)
    require(body[-42:-38] != b"PK\x06\x07")  # no ZIP64 locator overriding these bounds
    with warnings.catch_warnings():
        # A ZIP parser warning can disclose a private path on stderr.
        warnings.simplefilter("error", UserWarning)
        with zipfile.ZipFile(io.BytesIO(body)) as z:
            require(len(z.infolist()) == count and z.start_dir == offset)
            yield z


def safe_name(name):
    require(re.fullmatch(r"[A-Za-z0-9._+/ -]{1,400}", name))
    path = PurePosixPath(name)
    require(path.as_posix() == name and not path.is_absolute() and ".." not in path.parts)


def read_record(z, info):
    require(info.file_size <= MAX_RECORD)
    with z.open(info) as member:
        body = member.read(info.file_size + 1)
    require(len(body) == info.file_size)
    return body


def file_digest(z, info):
    digest = hashlib.sha256()
    with z.open(info) as member:
        for block in iter(lambda: member.read(256 * 1024), b""):
            digest.update(block)
        require(member.tell() == info.file_size)
    return digest.hexdigest()


def archive(body):
    """Accept the transfer writer's single-folder, ordinary, comment-free ZIP format."""
    records, items, seen = {}, {}, set()
    remaining = MAX_TOTAL
    with bounded_zip(body) as z:
        root = z.infolist()[0].filename.partition("/")[0]
        require(re.fullmatch(r"BMW-F15-\d{4}-\d{2}-\d{2}", root))
        for info in z.infolist():
            folder, _, name = info.filename.partition("/")
            require(folder == root and info.orig_filename == info.filename)
            safe_name(name)
            require(name.casefold() not in seen and info.external_attr >> 16 == 0o100600)
            seen.add(name.casefold())
            require(info.compress_type == zipfile.ZIP_DEFLATED and not info.flag_bits)
            require(0 < info.file_size <= min(remaining, MAX_FILE))
            remaining -= info.file_size
            if name in RECORDS or name in {"SHA256SUMS", "files" + SETTINGS}:
                records[name] = read_record(z, info)
                digest = hashlib.sha256(records[name]).hexdigest()
            else:
                digest = file_digest(z, info)
            items[name] = info.file_size, digest
    del items["SHA256SUMS"]
    checks = "".join(f"{items[n][1]}  {n}\n" for n in sorted(items))
    require(records["SHA256SUMS"] == checks.encode("ascii"))
    require({n for n in items if not n.startswith("files/")} == RECORDS | {"Checklist.pdf", "Read first.md"})
    return root, records, {n[5:]: entry for n, entry in items.items() if n.startswith("files/")}


def unique(pairs):
    result = dict(pairs)
    require(len(pairs) == len(result))
    return result


def document(records, label):
    return json.loads(records["Records/" + label + ".json"].decode("utf-8"), object_pairs_hook=unique)


def same(actual, expected):
    # JSON booleans and floating-point values must not stand in for observed integer counts.
    require(json.dumps(actual, sort_keys=True, allow_nan=False) == json.dumps(expected, sort_keys=True))


def inventory(scope, records, files):
    entries, sets, counts = {}, {}, {}
    require(isinstance(scope["hmi"], str) and scope["hmi"].strip())
    sources = scope["source_archives"]
    require([src["label"] for src in sources] == list(SETS))
    for label, src in zip(SETS, sources):
        data = document(records, label)
        same(data["source_reads"], 2)
        require(data["hmi_first_line"] == scope["hmi"])
        require(data["completed_at"] == src["completed_at"] and data["completed_at"][:10] == scope["captured"])
        rows = data["entries"]
        counts[label] = dict(Counter(e["type"] for e in rows))
        require(counts[label].keys() <= {"file", "dir", "special", "absent"})
        same(src["regular_files"], counts[label]["file"])
        require(len({e["path"] for e in rows}) == len(rows))
        for row in rows:
            if row["type"] != "file":
                continue
            path = row["path"]
            require(row["member"] == "files" + path and row["mode"].startswith("-"))
            same([row["size"], row["sha256"]], files[path])
            same(entries.setdefault(path, row), row)
            sets.setdefault(path, []).append(label)
    require(entries.keys() == files.keys())
    same(scope["folder_contents"], counts)
    same(scope["file_paths"], len(files))
    same(scope["bytes"], sum(v[0] for v in files.values()))
    same(scope["unique_payloads"], len({v[1] for v in files.values()}))
    table = io.StringIO()
    out = csv.writer(table, delimiter="\t", lineterminator="\n")
    out.writerow(("Original path", "Bytes", "SHA-256", "Mode", "UID", "GID",
                  "Hard-link count", "Time as listed", "Capture sets"))
    for path, e in sorted(entries.items()):
        out.writerow((path, e["size"], e["sha256"], e["mode"], e["uid"], e["gid"],
                      e["links"], e["mtime_display"], " ".join(sets[path])))
    require(records["Records/File inventory.tsv"] == table.getvalue().encode("utf-8"))


def source_files(data):
    """Only regular records have bytes. Other rows describe omissions and directories."""
    require(isinstance(data["format"], str) and data["format"].strip())
    rows = data["entries"]
    require(isinstance(rows, list) and 0 < len(rows) <= MAX_MEMBERS)
    files, seen = {}, set()
    for row in rows:
        path, kind = row["path"], row["type"]
        require(path.startswith("/") and path.casefold() not in seen)
        safe_name("files" + path)
        seen.add(path.casefold())
        if kind == "absent":
            require(row.keys() == {"type", "path"})
            continue
        fields = ENTRY_FIELDS
        if kind == "file":
            fields = fields | {"member", "sha256"}
            files[row["member"]] = row["size"], row["sha256"]
        require(row.keys() == fields)
        require(re.fullmatch(MODE_PREFIX[kind] + PERMISSIONS, row["mode"]))
        for field in ("links", "uid", "gid", "size"):
            require(type(row[field]) is int and 0 <= row[field] < 2**64)
        require(row["links"] > 0 and isinstance(row["mtime_display"], str) and row["mtime_display"].strip())
        listing = row["source_listing"]
        require(isinstance(listing, str) and listing.rstrip().endswith(path) and " -> " not in listing)
    return files


def original(path, src, data, compare=None, *, reader=snapshot):
    """Compare one source ZIP to its transfer receipts without following recorded paths."""
    files = source_files(data)
    body = reader(path, src["original_archive_sha256"], MAX_ORIGINAL)
    with bounded_zip(body) as z:
        require(len(z.infolist()) == len(files) + 1)
        require(set(z.namelist()) == files.keys() | {"manifest.json"})
        offset = 0
        for info in z.infolist():
            name = info.filename
            require(info.orig_filename == name and info.external_attr == 0o600 << 16)
            require(info.compress_type == zipfile.ZIP_STORED and not info.flag_bits)
            require(not (info.extra or info.comment or info.volume))
            require(0 < info.file_size == info.compress_size <= MAX_FILE)
            # The source writer emits contiguous local records. Match every local
            # header to its directory entry, including name, flags, sizes and CRC.
            header = info.FileHeader(zip64=False)
            require(info.header_offset == offset and body.startswith(header, offset))
            offset += len(header) + info.file_size
            if name == "manifest.json":
                raw = read_record(z, info)
                require(hashlib.sha256(raw).hexdigest() == src["original_manifest_sha256"])
                manifest = json.loads(raw.decode("utf-8"), object_pairs_hook=unique)
                # Private capture details stay in the original. Compare just the
                # exported fields, including entry order and exact JSON types.
                same({key: manifest[key] for key in MANIFEST_FIELDS}, data)
            else:
                require((info.file_size, file_digest(z, info)) == files[name])
                if compare:
                    # Stored and contiguous. Compare the exact verified original, never a reopened path.
                    compare(name, memoryview(body)[offset - info.file_size:offset])
        require(offset == z.start_dir)


def originals(paths, scope, records, compare=None, *, reader=snapshot):
    sources = scope["source_archives"]
    require(len({src["original_archive_sha256"] for src in sources}) == len(SETS))
    counts = Counter()
    for path, src in zip(paths, sources):
        data = document(records, src["label"])
        original(path, src, data, compare, reader=reader)
        counts.update(row["type"] for row in data["entries"])
    return (f"originals={len(sources)} inventory_entries={sum(counts.values())} "
            f"regular_entries={counts['file']} special={counts['special']} absent={counts['absent']} ")


def spelling(folded, path):
    """Reject alternate case at every directory, including implicit parents."""
    prefix = ""
    for part in path.split("/")[1:]:
        prefix += "/" + part
        require(folded.setdefault(prefix.casefold(), prefix) == prefix)


def observations(records):
    """Deduplicate only identical evidence. Exact names never imply shared storage."""
    entries, folded = {}, {}
    for label in SETS:
        for row in document(records, label)["entries"]:
            path = row["path"]
            spelling(folded, path)
            same(entries.setdefault(path, row), row)
            if row["type"] != "absent":
                fields = ("mode", "links", "uid", "gid", "size", "mtime_display")
                prefix = " ".join(str(row[key]) for key in fields)
                listing = row["source_listing"].rstrip()[:-len(path)]
                require(listing[-1:].isspace() and listing.split() == prefix.split())
    for path, row in entries.items():
        for parent in PurePosixPath(path).parents:
            above = entries.get(str(parent))
            if above and above["type"] != "dir":
                require(above["type"] == row["type"] == "absent")
    return entries


def arm_header(stored):
    """ELF32 little-endian v1, ARM executable or shared object, EABI version 5."""
    if len(stored) < 52 or stored[4:7] != b"\x01\x01\x01":
        return False
    kind, machine, version, flags, size = struct.unpack_from("<HHI12xIH", stored, 16)
    return (kind in (2, 3) and machine == 40 and version == 1 and
            flags >> 24 == 5 and size == 52)


def survey(body, root, scope, records, files, args, *, reader=snapshot, inspect_elf=None):
    """Recover each file as a bounded in-memory stream from the transfer and compare it to source."""
    require(args[6:] == ["--survey"] or (len(args) == 10 and args[6] == "--changes"))
    formats = {}
    with bounded_zip(body) as transfer:
        def compare(name, stored):
            with transfer.open(root + "/" + name) as member:
                for start in range(0, len(stored), 256 * 1024):
                    block = stored[start:start + 256 * 1024]
                    require(member.read(len(block)) == block)
                require(not member.read(1))
            # Descriptive ELF fields only. An architecture match says nothing about the OS or loader.
            if stored[:4] == b"\x7fELF":
                if inspect_elf is not None and name not in formats:
                    inspect_elf(stored)
                formats[name] = arm_header(stored)

        proof = originals(args[3:6], scope, records, compare, reader=reader)
    entries = observations(records)
    types = Counter(e["type"] for e in entries.values())
    frequency = Counter(files.values())
    linked = [path for path in files if entries[path]["links"] > 1]
    unmatched = sum(frequency[files[path]] == 1 for path in linked)
    proof += (f"compared_bytes={sum(size for size, _ in files.values())} "
              f"distinct_paths={len(entries)} directories={types['dir']} "
              f"metadata_only={types['special']} recorded_absent={types['absent']} "
              f"multiple_links={len(linked)} without_equal_copy={unmatched} "
              f"elf_files={len(formats)} arm32_le_eabi5={sum(formats.values())} ")
    if len(args) == 7:
        return 0, proof + "changes=unknown "
    status, summary = change_coverage(entries, args[1], *args[7:])
    return status, proof + summary


def classify_change(item, observed):
    """Compare a proposed file operation with its historical before-state only."""
    operation, before = item["action"], item["before"]
    require(operation in ("replace", "remove", "create"))
    if operation == "create":
        require(before is None)
    else:
        require(before.keys() == {"sha256", "size", "mode", "links", "uid", "gid"})
        require(re.fullmatch("[0-9a-f]{64}", before["sha256"]))
        require(re.fullmatch("-" + PERMISSIONS, before["mode"]))
        for key in ("size", "links", "uid", "gid"):
            require(type(before[key]) is int and 0 <= before[key] < 2**64)
        require(before["links"] > 0)

    if observed is None:
        return "unknown"
    if observed["type"] in ("dir", "special"):
        return "metadata"
    if operation == "create":
        return "absent" if observed["type"] == "absent" else "conflict"
    if observed["type"] != "file" or any(observed[k] != value for k, value in before.items()):
        return "conflict"
    return "links" if observed["links"] > 1 else "matching"


def change_coverage(entries, transfer_digest, path, digest, candidate):
    """Bind the private list to a specific transfer and opaque candidate. Never run or unpack it."""
    plan = json.loads(snapshot(path, digest, MAX_RECORD).decode("utf-8"), object_pairs_hook=unique)
    require(plan.keys() == {"format", "transfer_sha256", "package_sha256", "items"})
    require(plan["format"] == "f15-file-changes-v1" and plan["transfer_sha256"] == transfer_digest)
    items = plan["items"]
    require(isinstance(items, list) and 0 < len(items) <= MAX_MEMBERS)
    snapshot(candidate, plan["package_sha256"], MAX_ARCHIVE)
    names, counts, issues, folded = set(), Counter(), [], {}
    for number, item in enumerate(items, 1):
        require(item.keys() == {"path", "action", "before"})
        name = item["path"]
        require(name.startswith("/") and name.casefold() not in names)
        safe_name("files" + name)
        spelling(folded, name)
        names.add(name.casefold())
        outcome = classify_change(item, entries.get(name))
        if outcome == "absent":
            parent = str(PurePosixPath(name).parent)
            if parent != "/":
                # A recorded missing leaf cannot account for an implicit
                # directory creation. Require direct evidence of its parent.
                if parent not in entries:
                    outcome = "unknown"
                elif entries[parent]["type"] != "dir":
                    outcome = "conflict"
        counts[outcome] += 1
        if outcome not in ("matching", "absent"):
            issues.append(f"{number}-{outcome}")
    # File operations cannot also be ancestors of other file operations.
    for name in names:
        require(all(str(p) not in names for p in PurePosixPath(name).parents))
    reasons = ("matching", "absent", "links", "metadata", "unknown", "conflict")
    summary = " ".join(f"before_{key}={counts[key]}" for key in reasons)
    rows = ",".join(issues[:12]) or "none"
    return int(bool(issues)), f"changes={len(items)} {summary} gap_count={len(issues)} first_gaps={rows} "


def menu(scope, records, files):
    """Compare the public eight-row F15 view. Opening focus and Back remain unknown."""
    same(scope["menu_photos"], {
        "row_count_observed": 8, "per_view": 6, "overlap": 4, "vehicle_status": 5,
        "selection_by_view": [1, 8], "on_open": None, "right_pane": None, "after_back": None,
        "labels": "Records/My Vehicle.tsv", "photos_included": False,
    })
    labels = (
        ("Автомобильные настройки", "Vehicle settings"), ("Настройки iDrive", "iDrive settings"),
        ("Содержание главного меню", "Main menu contents"), ("Водительские профили", "Driver profiles"),
        ("Состояние автомобиля", "Vehicle status"), ("Техника в работе", "Technology in action"),
        ("Информация по движению", "Driving information"), ("Руководство по эксплуатации", "Owner's Manual"),
    )
    table = "Row\tLabel shown in Russian\tEnglish preview\tUpper view\tLower view\n"
    for n, (ru, en) in enumerate(labels, 1):
        upper = "Selected" if n == 1 else "Visible" if n <= 6 else ""
        lower = "Selected" if n == 8 else "Visible" if n >= 3 else ""
        table += f"{n}\t{ru}\t{en}\t{upper}\t{lower}\n"
    require(records["Records/My Vehicle.tsv"] == table.encode("utf-8"))
    for suffix in ("common/widget/mainMenu.pbw", "common/widget/AppleCarPlay.pbw",
                   "common/widget/generated/Spec_MyVehicle.pbw", "bmw/id6l/widget/generated/Spec_MyVehicle.pbw",
                   "bmw/id6l/widget/generated/Spec_QuickAccess.pbw"):
        require(HMI + suffix in files)


def dashboard(scope, records, files):
    require(scope["framework_reference"] == "N18032I")
    same(scope["matched_pairs"], 2)
    for root in ("/opt/hmi/ID5/lib/", "/opt/hmi/lib/"):
        pair = tuple(files[root + "lib" + k + "Framework.A.so"][1] for k in ("App", "Core"))
        report = f"AppFramework={pair[0]}\nCoreFramework={pair[1]}\n"
        require(records["Records/menu-profile.txt"] == report.encode("ascii"))
    return pair == REFERENCE


def candidates(scope, records, files):
    for path in (SETTINGS, "/opt/conn/bin/carplay/mm-ipod", "/opt/conn/bin/Connectivity",
                 "/opt/conn/lib/carplay/devctrl/libconn_carplay.so"):
        require(files[path] == files["/fs/sda0" + path])
    require(scope["active_display_px"] is None and scope["live_waze_hud"] is None)
    require(scope["tested_boot_recovery"] is False)
    # Match the saved settings triplets. Never infer the negotiated mode or a secondary stream.
    props = re.findall(rb"^\s*(width|height|maxfps)\s*=\s*(\d{1,5})\s*$",
                       records["files" + SETTINGS].lower(), re.M)
    sizes = []
    for w, h, fps in zip(props, props[1:], props[2:]):
        if (w[0], h[0], fps[0]) == (b"width", b"height", b"maxfps"):
            size = int(w[1]), int(h[1])
            require(320 <= size[0] <= 8192 and 200 <= size[1] <= 4320 and int(fps[1]) > 0)
            require(size not in sizes and len(sizes) < 16)
            sizes.append(size)
    require(sizes)
    same(scope["display_candidates_px"], sizes)
    return ",".join(f"{w}x{h}" for w, h in sizes)


def preflight(args, *, reader=snapshot):
    """Validate the transfer. A trusted local reader must enforce snapshot's contract."""
    body = reader(*args[:2], MAX_ARCHIVE)
    root, records, files = archive(body)
    scope = document(records, "Scope")
    require(root == "BMW-F15-" + scope["captured"])
    inventory(scope, records, files)
    menu(scope, records, files)
    sizes = candidates(scope, records, files)
    match = dashboard(scope, records, files)
    return body, root, scope, records, files, sizes, match


def main(args):
    try:
        require(len(args) == 2 or (len(args) in (6, 7, 10) and args[2] == "--originals"))
        body, root, scope, records, files, sizes, match = preflight(args)
        status, proof = 0, ""
        if len(args) > 6:
            status, proof = survey(body, root, scope, records, files, args)
        elif len(args) == 6:
            proof = originals(args[3:], scope, records)
    except (Exception, KeyboardInterrupt):
        # Parser errors can include the original name or data. Keep this CLI boundary private.
        print("UNVERIFIED check the local transfer, its records and the reviewed digest. Vehicle installation remains blocked.")
        return 2
    if not match:
        print("DIFFER dashboard reference mismatch. Vehicle installation remains blocked.")
        return 1
    label = "OFFLINE_MATCH" if not status else "FILE_EVIDENCE_GAPS"
    print(f"{label} files={len(files)} framework_pairs=2 menu_rows=8 vehicle_status=5",
          f"center_candidates={sizes} active_display=unknown live_waze=unverified",
          proof + "recovery=unverified vehicle_install=blocked")
    return status


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
