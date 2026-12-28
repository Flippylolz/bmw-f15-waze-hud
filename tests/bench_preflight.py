"""Disposable synthetic development transfers. No BMW files or original measurements."""
from binascii import crc32
from collections import Counter
from contextlib import redirect_stderr, redirect_stdout
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import runpy
import struct
import sys
import tempfile
from unittest.mock import patch
import warnings
import zipfile

TOOL = Path(__file__).resolve().parents[1] / "tools" / "bench_preflight.py"
CODE = runpy.run_path(str(TOOL))
MODULE = CODE["main"].__globals__
DATE = "2001-02-03"
ROOT = "BMW-F15-" + DATE + "/"
CONFIG = "/opt/conn/data/carplay/carplay.ini"
HMI = "/opt/hmi/ID5/data/ro/"
PROFILE = "Records/menu-profile.txt"
SCOPE = "Records/Scope.json"
MENU = "Records/My Vehicle.tsv"
TABLE = "Records/File inventory.tsv"
SETTINGS = b"[normal]\r\nWIDTH=640\r\nHeight = 400\r\nMaxFPS=25\r\n[large]\nwidth=1024\nheight=576\nmaxfps=30\n"
PAIR = (b"example-app", b"example-core")
SYNTHETIC = tuple(sha256(value).hexdigest() for value in PAIR)


def offline_match(candidates):
    return (
        "OFFLINE_MATCH files=18 framework_pairs=2 menu_rows=8 vehicle_status=5 "
        f"center_candidates={candidates} active_display=unknown live_waze=unverified "
        "recovery=unverified vehicle_install=blocked"
    )


EXPECTED = (
    offline_match("640x400,1024x576"),
    "DIFFER dashboard reference mismatch. Vehicle installation remains blocked.",
    "UNVERIFIED check the local transfer, its records and the reviewed digest. Vehicle installation remains blocked.",
)
ORIGINAL_MATCH = EXPECTED[0].replace(
    "recovery=", "originals=3 inventory_entries=28 regular_entries=19 special=3 absent=3 recovery=")


def encode(obj):
    return (json.dumps(obj, indent=2) + "\n").encode()


def fixture(settings=SETTINGS, replace=None, omit=None, *, candidates=((640, 400), (1024, 576))):
    core = {}
    for lib in ("ID5/lib/", "lib/"):
        for label, blob in zip(("App", "Core"), PAIR):
            core["/opt/hmi/" + lib + "lib" + label + "Framework.A.so"] = blob
    for root in ("", "/fs/sda0"):
        core[root + CONFIG] = settings
        core[root + "/opt/conn/bin/carplay/mm-ipod"] = b"example-player"
        core[root + "/opt/conn/bin/Connectivity"] = b"example-session"
        core[root + "/opt/conn/lib/carplay/devctrl/libconn_carplay.so"] = b"example-library"
    layouts = {
        HMI + "common/widget/mainMenu.pbw": b"example-home",
        HMI + "common/widget/AppleCarPlay.pbw": b"example-widget",
        HMI + "common/widget/generated/Spec_MyVehicle.pbw": b"example-vehicle",
    }
    theme = {
        HMI + "bmw/id6l/widget/generated/Spec_MyVehicle.pbw": b"example-skin",
        HMI + "bmw/id6l/widget/generated/Spec_QuickAccess.pbw": b"example-access",
        HMI + "common/widget/mainMenu.pbw": b"example-home",
        "/local/private-marker.bin": b"test" * 70000,
    }
    if replace:
        core.update(replace)
    if omit:
        for source in (core, layouts, theme):
            source.pop(omit, None)
    data = {"Checklist.pdf": b"placeholder", "Read first.md": b"example"}
    scope = {
        "captured": DATE, "hmi": "synthetic reference", "framework_reference": "N18032I",
        "matched_pairs": 2, "display_candidates_px": candidates,
        "active_display_px": None, "live_waze_hud": None, "tested_boot_recovery": False,
        "folder_contents": {}, "source_archives": [],
        "menu_photos": {"row_count_observed": 8, "per_view": 6, "overlap": 4,
                        "vehicle_status": 5, "selection_by_view": [1, 8], "on_open": None,
                        "right_pane": None, "after_back": None, "labels": MENU, "photos_included": False},
    }
    captures = (("Core", core), ("Layouts", layouts), ("Theme", theme))
    for label, source in captures:
        rows = [{"type": "absent", "path": "/missing"}, {"type": "dir", "path": "/local"},
                {"type": "special", "path": "/excluded"}]
        for path, body in sorted(source.items()):
            data["files" + path] = body
            rows.append({"type": "file", "path": path, "member": "files" + path, "size": len(body),
                         "sha256": sha256(body).hexdigest(), "mode": "-rw-------", "uid": 1,
                         "gid": 1, "links": 1, "mtime_display": "fixture time"})
        completed = DATE + "T12:00:00Z"
        data["Records/" + label + ".json"] = encode({
            "entries": rows, "hmi_first_line": scope["hmi"], "source_reads": 2, "completed_at": completed})
        scope["source_archives"].append({"label": label, "regular_files": len(source), "completed_at": completed})
        scope["folder_contents"][label] = dict(Counter(e["type"] for e in rows))
    merged = {**core, **layouts, **theme}
    scope.update(file_paths=len(merged), bytes=sum(map(len, merged.values())), unique_payloads=len(set(merged.values())))
    table = "Original path\tBytes\tSHA-256\tMode\tUID\tGID\tHard-link count\tTime as listed\tCapture sets\n"
    for path, body in sorted(merged.items()):
        owners = " ".join(label for label, source in captures if path in source)
        table += f"{path}\t{len(body)}\t{sha256(body).hexdigest()}\t-rw-------\t1\t1\t1\tfixture time\t{owners}\n"
    data[TABLE] = table.encode()
    data[PROFILE] = f"AppFramework={SYNTHETIC[0]}\nCoreFramework={SYNTHETIC[1]}\n".encode()
    data[SCOPE] = encode(scope)
    data[MENU] = (
        "Row\tLabel shown in Russian\tEnglish preview\tUpper view\tLower view\n"
        "1\tАвтомобильные настройки\tVehicle settings\tSelected\t\n"
        "2\tНастройки iDrive\tiDrive settings\tVisible\t\n"
        "3\tСодержание главного меню\tMain menu contents\tVisible\tVisible\n"
        "4\tВодительские профили\tDriver profiles\tVisible\tVisible\n"
        "5\tСостояние автомобиля\tVehicle status\tVisible\tVisible\n"
        "6\tТехника в работе\tTechnology in action\tVisible\tVisible\n"
        "7\tИнформация по движению\tDriving information\t\tVisible\n"
        "8\tРуководство по эксплуатации\tOwner's Manual\t\tSelected\n"
    ).encode()
    return data


def original_zip(members, *, mode=0o600, compression=zipfile.ZIP_STORED, extra=b""):
    archive = io.BytesIO()
    with zipfile.ZipFile(archive, "w") as z:
        for name, body in members:
            info = zipfile.ZipInfo(name)
            info.external_attr = mode << 16
            info.extra = extra
            z.writestr(info, body, compress_type=compression)
    return archive.getvalue()


def originals(data):
    """Add source receipts to a fixture in place and return its three disposable ZIPs."""
    scope = json.loads(data[SCOPE])
    archives = []
    for src in scope["source_archives"]:
        name = "Records/" + src["label"] + ".json"
        record = json.loads(data[name])
        record["format"] = "synthetic-v1"
        members = []
        for row in record["entries"]:
            if row["type"] == "absent":
                continue
            if row["type"] == "file":
                members.append((row["member"], data[row["member"]]))
            else:
                mode = "drwx------" if row["type"] == "dir" else "nrwx------"
                row.update(mode=mode, links=2, uid=0, gid=0, size=0, mtime_display="fixture time")
            row["source_listing"] = (f"{row['mode']} {row['links']} {row['uid']} {row['gid']} "
                                     f"{row['size']} fixture time {row['path']}")
        data[name] = encode(record)
        manifest = encode({**record, "private": "private-marker"})
        raw = original_zip([*members, ("manifest.json", manifest)])
        src.update(file=src["label"] + ".zip", original_archive_sha256=sha256(raw).hexdigest(),
                   original_manifest_sha256=sha256(manifest).hexdigest())
        archives.append(raw)
    data[SCOPE] = encode(scope)
    return tuple(archives)


def pack(data, *, root=ROOT, mode=0o100600, override=None, compression=zipfile.ZIP_DEFLATED):
    sums = "".join(f"{sha256(b).hexdigest()}  {n}\n" for n, b in sorted(data.items()))
    archive = io.BytesIO()
    with zipfile.ZipFile(archive, "w") as z:
        for name, body in {**data, "SHA256SUMS": sums.encode(), **(override or {})}.items():
            info = zipfile.ZipInfo(root + name)
            info.external_attr = mode << 16
            z.writestr(info, body, compress_type=compression)
    return archive.getvalue()


def check(*args, expected=2, cli=False, message=None):
    stdout, stderr = io.StringIO(), io.StringIO()
    with redirect_stdout(stdout), redirect_stderr(stderr):
        argv = list(map(str, args))
        if cli:
            with patch.object(sys, "argv", [str(TOOL), *argv]):
                try:
                    runpy.run_path(str(TOOL), run_name="__main__")
                except SystemExit as exc:
                    code = exc.code
        else:
            code = CODE["main"](argv)
    line = EXPECTED[expected] if message is None else message
    assert (code, stdout.getvalue(), stderr.getvalue()) == (expected, line + "\n", "")


def display_fixture(*sizes):
    # Keep both settings copies, inventory and scope consistent for each geometry.
    settings = "".join(f"[mode{i}]\nwidth={w}\nheight={h}\nmaxfps=30\n"
                       for i, (w, h) in enumerate(sizes))
    return fixture(settings.encode(), candidates=sizes)


def exercise_originals(folder):
    data = fixture()
    archives = originals(data)
    transfer = folder / "private-transfer.zip"
    paths = [folder / f"private-{i}.zip" for i in range(3)]
    for path, body in zip(paths, archives):
        path.write_bytes(body)

    def stage(contents):
        raw = pack(contents)
        transfer.write_bytes(raw)
        return [transfer, sha256(raw).hexdigest(), "--originals", *paths]

    def state():
        return {p: (p.stat().st_mtime_ns, p.stat().st_ctime_ns, sha256(p.read_bytes()).digest())
                for p in folder.iterdir()}

    args = stage(data)
    before = state()
    check(*args, expected=1, cli=True)
    with patch.dict(MODULE, REFERENCE=SYNTHETIC):
        check(*args[:2], expected=0)
        # A stored original can exceed the transfer's compressed input limit.
        with patch.dict(MODULE, MAX_ARCHIVE=transfer.stat().st_size):
            check(*args, expected=0, message=ORIGINAL_MATCH)
        assert state() == before
        for bad in (args[:3], args[:5], [*args, paths[0]], [*args[:2], "--bad", *paths],
                    [*args[:3], *reversed(paths)], [*args[:-1], paths[1]], [*args[:-1], folder]):
            check(*bad)
        with patch.dict(MODULE, MAX_ORIGINAL=len(archives[-1]) - 1):
            check(*args)
        alias = folder / "alias"
        alias.symlink_to(paths[-1])
        check(*args[:-1], alias)
        alias.unlink()
        os.link(paths[1], alias)
        check(*args)
        alias.unlink()
        paths[2].write_bytes(archives[2] + b"changed")
        check(*args)
        paths[2].write_bytes(archives[2])
        check(*stage(fixture()))  # old transfer without original receipts

    # Reissue archive, manifest and transfer digests to reach structural checks
    # independently of the outer hash. Keep the two unaffected archives intact.
    with zipfile.ZipFile(io.BytesIO(archives[0])) as z:
        members = [(name, z.read(name)) for name in z.namelist()]
    payloads, (_, manifest) = members[:-1], members[-1]
    label = "Records/Core.json"

    def reject(parts=members, *, raw=None, record=None, receipts=None, **options):
        if raw is None:
            raw = original_zip(parts, **options)
        paths[0].write_bytes(raw)
        scope = json.loads(data[SCOPE])
        src = scope["source_archives"][0]
        src["original_archive_sha256"] = sha256(raw).hexdigest()
        src["original_manifest_sha256"] = sha256(dict(parts).get("manifest.json", b"")).hexdigest()
        src.update(receipts or {})
        check(*stage({**data, SCOPE: encode(scope), label: data[label] if record is None else encode(record)}))

    for field in ("original_archive_sha256", "original_manifest_sha256"):
        reject(receipts={field: "0" * 64})
        reject(receipts={field: None})
    reject(receipts={"original_archive_sha256": sha256(archives[1]).hexdigest()})
    reject(raw=b"prefix" + archives[0])
    reject(raw=archives[0] + b"suffix")
    reject(raw=archives[0][:6] + b"\x01" + archives[0][7:])  # local flags disagree
    reject(mode=0o120777)
    reject(mode=0o100600)
    reject(compression=zipfile.ZIP_DEFLATED)
    # An empty Unicode filename in ZIP metadata can emit a parser warning.
    reject(extra=struct.pack("<HHBI", 0x7075, 5, 1, crc32(members[0][0].encode())))
    reject(payloads)
    reject(members[1:])
    with warnings.catch_warnings():
        warnings.simplefilter("ignore", UserWarning)
        reject([*members, members[-1]])
        reject([members[1], *members[1:]])
    for name in ("../escape", "/absolute", "files/", "files/../bad", "files/NOT-RECORDED",
                 "files/missing", "files/excluded", "files/local", "MANIFEST.JSON", r"files\alias"):
        reject([(name, b"private-marker"), *members[1:]])
    first, body = members[0]
    for changed in (body + b"x", b"!" * len(body), b""):
        reject([(first, changed), *members[1:]])

    def bad_manifest(blob, **kwargs):
        reject([*payloads, ("manifest.json", blob)], **kwargs)

    bad_manifest(b"x" * (2 * 1024 * 1024 + 1))
    bad_manifest(b"\xff")
    bad_manifest(manifest.replace(b'"uid": 1', b'"uid": 1, "uid": 1', 1))
    for key, value in (("format", "other"), ("source_reads", 2.0), ("completed_at", "different"),
                       ("hmi_first_line", "private-marker"), ("entries", [])):
        bad_manifest(encode({**json.loads(manifest), key: value}))
    for key, value in (("links", True), ("gid", 1.0), ("uid", 0), ("mtime_display", "different"),
                       ("source_listing", "different"), ("member", "files/private-marker"), ("size", 0),
                       ("sha256", "0" * 64), ("mode", "-rw-r--r--")):
        parsed = json.loads(manifest)
        parsed["entries"][-1][key] = value
        bad_manifest(encode(parsed))
    # Agreement alone cannot make malformed records or unverified links safe.
    for index, changes in ((0, {"path": "/local/../unsafe"}), (0, {"path": "relative"}),
                           (0, {"path": "/LOCAL"}), (0, {"member": "files/missing"}),
                           (1, {"size": -1}), (1, {"mtime_display": ""}), (1, {"gid": False}),
                           (1, {"uid": 1.0}), (2, {"links": 0}), (2, {"links": 2**64}),
                           (2, {"mode": "lrwxrwxrwx"}), (2, {"mode": "nrwtrw-rw-"}),
                           (2, {"source_listing": "/excluded-extra"}), (2, {"source_listing": "a -> /excluded"}),
                           (2, {"sha256": "0" * 64})):
        record = json.loads(data[label])
        record["entries"][index].update(changes)
        bad_manifest(encode(record), record=record)


def exercise_survey(folder):
    """Private paths serve as opaque labels, never sources, destinations or output."""
    def elf(kind=3, machine=40, flags=0x05000002):
        return struct.pack("<7s9xHHI12xIH10x", b"\x7fELF\x01\x01\x01", kind, machine, 1, flags, 52)

    for sample in (elf(kind=1), elf(machine=62), elf(flags=0), elf()[:18], elf().replace(b"F\x01", b"F\x02")):
        assert not CODE["arm_header"](sample)
    assert CODE["arm_header"](elf(kind=2))
    link, other = "/saved/link", "/saved/other"
    data = fixture(replace={link: elf(), other: elf(machine=62)})
    core = json.loads(data["Records/Core.json"])
    link_row = next(e for e in core["entries"] if e["path"] == link)
    link_row["links"] = 2
    data["Records/Core.json"] = encode(core)
    table = data[TABLE].decode().splitlines(keepends=True)
    data[TABLE] = "".join(line.replace("\t1\tfixture", "\t2\tfixture")
                          if line.startswith(link + "\t") else line for line in table).encode()
    capture = folder / "private-marker-transfer"
    sources = [folder / f"private-marker-source-{i}" for i in range(3)]
    for p, body in zip(sources, originals(data)):
        p.write_bytes(body)
    raw = pack(data)
    capture.write_bytes(raw)
    transfer_hash = sha256(raw).hexdigest()
    args = [capture, transfer_hash, "--originals", *sources]
    size = sum(len(v) for n, v in data.items() if n.startswith("files/"))
    report = ORIGINAL_MATCH.replace("files=18", "files=20").replace(
        "entries=28 regular_entries=19", "entries=30 regular_entries=21").replace(
        "recovery=", f"compared_bytes={size} distinct_paths=23 directories=1 metadata_only=1 "
        "recorded_absent=1 multiple_links=1 without_equal_copy=1 elf_files=2 arm32_le_eabi5=1 "
        "changes=unknown recovery=")
    check(*args, "--survey", expected=0, message=report)
    for extra in (("--changes",), ("--survey", "a", "b", "c"), ("--changes", "a", "b")):
        check(*args, *extra)
    # Corrupted transfer data must fail the direct byte comparison even
    # if this helper is called separately from the top-level archive hash.
    _, rec, files = CODE["archive"](raw)
    altered = dict(data)
    altered["files" + link] = elf(machine=3)
    try:
        CODE["survey"](pack(altered), ROOT[:-1], json.loads(data[SCOPE]), rec, files, [*map(str, args), "--survey"])
    except ValueError:
        pass
    else:
        raise AssertionError("Unmatched original accepted")

    # Exact repeated observations coalesce. A different case, type,
    # listing or a file under a declared non-directory cannot be silently merged.
    for index, value in ((0, {"path": "/Missing"}), (0, {"path": "/MISSING/child"}),
                         (0, {"path": CONFIG}),
                         (0, {"path": CONFIG + "/child"}), (1, {"source_listing": "/local"})):
        modified = json.loads(rec["Records/Theme.json"])
        modified["entries"][index].update(value)
        try:
            CODE["observations"]({**rec, "Records/Theme.json": encode(modified)})
        except ValueError:
            pass
        else:
            raise AssertionError("Contradictory capture metadata accepted")

    plan = folder / "private-marker-plan"
    candidate = folder / "private-marker-candidate"
    candidate.write_bytes(b"opaque candidate for local comparison")
    package_hash = sha256(candidate.read_bytes()).hexdigest()
    proposed = {"format": "f15-file-changes-v1", "transfer_sha256": transfer_hash,
                "package_sha256": package_hash}

    def change(items, **update):
        value = {**proposed, "items": items, **update}
        contents = encode(value)
        plan.write_bytes(contents)
        return [*args, "--changes", plan, sha256(contents).hexdigest(), candidate]

    def original(name, action="replace"):
        source = next(e for e in core["entries"] if e["path"] == name)
        before = {k: source[k] for k in ("sha256", "size", "mode", "uid", "gid", "links")}
        return {"action": action, "path": name, "before": before}

    create = {"action": "create", "path": "/missing", "before": None}
    replace, remove = original(CONFIG), original(other, "remove")
    ok = [replace, remove, create]
    expected = report.replace("changes=unknown", "changes=3 before_matching=2 before_absent=1 "
                              "before_links=0 before_metadata=0 before_unknown=0 before_conflict=0 "
                              "gap_count=0 first_gaps=none")
    valid_args = change(ok)
    before = {p: p.stat().st_mtime_ns for p in folder.iterdir()}
    check(*valid_args, expected=0, message=expected)
    assert before == {p: p.stat().st_mtime_ns for p in folder.iterdir()}
    check(*valid_args[:-2], "f" * 64, candidate)
    candidate.write_bytes(b"changed")
    check(*valid_args)
    candidate.write_bytes(b"opaque candidate for local comparison")
    plan.write_bytes(b'{"items":[],"items":[]}')
    check(*valid_args[:-2], sha256(plan.read_bytes()).hexdigest(), candidate)

    wrong = {**remove, "before": {**remove["before"], "uid": 99}}
    mixed = [replace, wrong, original(link), {**remove, "path": "/excluded"},
             {**create, "path": "/local"}, {**create, "path": "/private-marker"},
             {**remove, "path": "/missing"}, {**create, "path": "/fs/sda0" + CONFIG}]
    expected = report.replace("OFFLINE_MATCH", "FILE_EVIDENCE_GAPS").replace(
        "changes=unknown", "changes=8 before_matching=1 before_absent=0 before_links=1 before_metadata=2 "
        "before_unknown=1 before_conflict=3 gap_count=7 "
        "first_gaps=2-conflict,3-links,4-metadata,5-metadata,6-unknown,7-conflict,8-conflict")
    check(*change(mixed), expected=1, message=expected)
    # Explicit absence of a nested file alone cannot cover the parent.
    for parent, result in ((None, "unknown"), ("absent", "conflict"), ("dir", "absent")):
        path = "/proposed/example"
        case = change([{**create, "path": path}])
        entries = {path: {"type": "absent"}}
        if parent:
            entries["/proposed"] = {"type": parent}
        code, line = CODE["change_coverage"](entries, transfer_hash, *map(str, case[7:]))
        assert code == int(parent != "dir") and f"before_{result}=1" in line

    for update in ({"format": 1}, {"unrelated": 1}, {"transfer_sha256": "0"*64},
                   {"package_sha256": "0"*64}):
        check(*change(ok, **update))
    for items in ([], 1, [create, create], [create, {**create, "path": "/Missing"}],
                  [create, {**create, "path": "/missing/name"}], [{**create, "action": "overwrite"}],
                  [{**create, "before": {}}], [{**replace, "before": {}}], [{**create, "path": "../bad"}],
                  [{**create, "path": "/one/../two"}], [{**create, "extra": True}]):
        check(*change(items))
    for key, value in (("links", 0), ("mode", "drwx------"), ("gid", True), ("uid", -1),
                       ("size", 0.0), ("sha256", "wrong")):
        check(*change([{**replace, "before": {**replace["before"], key: value}}]))


def exercise(folder):
    path = folder / "private-marker.zip"
    data = fixture()
    valid = pack(data)
    digest = sha256(valid).hexdigest()

    def reject(raw):
        path.write_bytes(raw)
        check(path, sha256(raw).hexdigest())

    check(cli=True)
    check(path, digest)
    path.write_bytes(valid)
    before = path.stat()
    check(path, digest, expected=1, cli=True)
    with patch.dict(MODULE, REFERENCE=SYNTHETIC):
        check(path, digest, expected=0)
    after = path.stat()
    assert before.st_mtime_ns == after.st_mtime_ns and before.st_ctime_ns == after.st_ctime_ns
    assert path.read_bytes() == valid and list(folder.iterdir()) == [path]
    for bad in [digest[:-1], digest.upper(), "0" * 64, digest + "\n", ""]:
        check(path, bad)
    for value in ["", "/", "../private-marker.zip", "https://private-marker", "//private-marker", folder]:
        check(value, digest)
    alias = folder / "alias"
    alias.symlink_to(folder)
    check(alias / path.name, digest)
    alias.unlink()
    alias.symlink_to(path)
    check(alias, digest)
    alias.unlink()
    os.link(path, alias)
    check(path, digest)
    alias.unlink()
    os.mkfifo(alias)
    check(alias, digest)
    alias.unlink()
    for limit in ("MAX_ARCHIVE", "MAX_TOTAL", "MAX_MEMBERS"):
        with patch.dict(MODULE, {limit: 5}):
            check(path, digest)
    with patch.object(Path, "lstat", side_effect=KeyboardInterrupt):
        check(path, digest)
    reject(b"")
    reject(b"truncated")
    reject(valid[:-1])
    reject(pack(data, root="../"))
    reject(pack(data, root="BMW-F15-2001-02-04/"))
    reject(pack(data, mode=0o120777))
    reject(pack(data, override={"SHA256SUMS": b"incomplete"}))
    reject(pack(data, compression=zipfile.ZIP_STORED))
    for name in ("../private-marker", "files//test", "files/../test", "/test", "records/scope.json",
                 "Records/Extra.txt", "files/missing-inventory", "test\\name"):
        reject(pack({**data, name: b"extra"}))
    for name in (PROFILE, MENU, TABLE, "files" + CONFIG, "files/opt/hmi/lib/libCoreFramework.A.so",
                 "files" + HMI + "common/widget/mainMenu.pbw", "Checklist.pdf", "Records/Layouts.json"):
        reject(pack({k: v for k, v in data.items() if k != name}))
    for name in (PROFILE, MENU, TABLE, "files" + CONFIG, "files/opt/hmi/ID5/lib/libAppFramework.A.so"):
        reject(pack({**data, name: data[name] + b"extra"}))
    reject(pack({**data, SCOPE: b'{"a":1,"a":2}'}))
    reject(pack({**data, SCOPE: b"x" * (2 * 1024 * 1024 + 1)}))
    for key, value in (("matched_pairs", 2.0), ("tested_boot_recovery", 0), ("file_paths", True),
                       ("display_candidates_px", [[1024, 576]]), ("active_display_px", [640, 400]),
                       ("live_waze_hud", True), ("bytes", 120), ("framework_reference", "other"),
                       ("source_archives", []), ("unique_payloads", 2), ("folder_contents", {})):
        reject(pack({**data, SCOPE: encode({**json.loads(data[SCOPE]), key: value})}))
    for key, value in (("selection_by_view", [1, 7]), ("vehicle_status", 4), ("on_open", 1),
                       ("photos_included", True), ("right_pane", "private-marker"), ("after_back", 5)):
        scope = json.loads(data[SCOPE])
        scope["menu_photos"][key] = value
        reject(pack({**data, SCOPE: encode(scope)}))
    for key, value in (("source_reads", 1), ("hmi_first_line", "other"), ("completed_at", "different")):
        name = "Records/Theme.json"
        reject(pack({**data, name: encode({**json.loads(data[name]), key: value})}))
    for cfg in [b"width=800", SETTINGS * 2, SETTINGS.replace(b"640", b"0"),
                SETTINGS.replace(b"640", b"704"), SETTINGS.replace(b"400", b"80")]:
        reject(pack(fixture(cfg)))
    # Even a single exact match for the card reader cannot prove the active
    # display, live Waze guidance, or startup recovery.
    center = (1440, 540)
    secondary = (288, 150)
    native = display_fixture(center)
    with patch.dict(MODULE, REFERENCE=SYNTHETIC):
        raw = pack(native)
        path.write_bytes(raw)
        check(path, sha256(raw).hexdigest(), expected=0, message=offline_match("1440x540"))
        for key, value in (("active_display_px", center), ("live_waze_hud", True),
                           ("tested_boot_recovery", True)):
            reject(pack({**native, SCOPE: encode({**json.loads(native[SCOPE]), key: value})}))
        # A secondary raster is never a center candidate, even alongside a valid mode.
        reject(pack(display_fixture(secondary)))
        reject(pack(display_fixture(center, secondary)))
    # Regenerate every enclosing receipt after these changes. File-level checks
    # alone cannot catch an internally consistent transfer with the wrong inputs.
    for lib in ("ID5/lib/", "lib/"):
        for part in ("App", "Core"):
            replace = {"/opt/hmi/" + lib + "lib" + part + "Framework.A.so": b"mismatch"}
            reject(pack(fixture(replace=replace)))
    for name in (CONFIG, "/opt/conn/bin/carplay/mm-ipod", "/opt/conn/bin/Connectivity",
                 "/opt/conn/lib/carplay/devctrl/libconn_carplay.so"):
        reject(pack(fixture(replace={"/fs/sda0" + name: b"diverged"})))
    for name in ("common/widget/mainMenu.pbw", "common/widget/AppleCarPlay.pbw",
                 "common/widget/generated/Spec_MyVehicle.pbw", "bmw/id6l/widget/generated/Spec_MyVehicle.pbw",
                 "bmw/id6l/widget/generated/Spec_QuickAccess.pbw"):
        reject(pack(fixture(omit=HMI + name)))
    label = "Records/Theme.json"
    record = json.loads(data[label])
    repeated = next(r for r in record["entries"] if r["path"].endswith("mainMenu.pbw"))
    for links in (2, 1.0, True):
        repeated["links"] = links
        reject(pack({**data, label: encode(record)}))
    assert list(folder.iterdir()) == [path]


if __name__ == "__main__":
    published = runpy.run_path(str(TOOL.with_name("menu_profile.py")))["REFERENCE"]
    assert tuple(x.encode() for x in CODE["REFERENCE"]) == published
    with tempfile.TemporaryDirectory(prefix="f15-preflight-") as tmp:
        exercise(Path(tmp).resolve())
        folder = Path(tmp).resolve() / "captures"
        folder.mkdir()
        exercise_originals(folder)
        folder = Path(tmp).resolve() / "local-survey"
        folder.mkdir()
        with patch.dict(MODULE, REFERENCE=SYNTHETIC):
            exercise_survey(folder)
    print("Transfer preflight passed. Synthetic archives, original receipts, framework pairs, "
          "menu, display candidates and privacy checked.")
