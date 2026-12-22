"""Disposable synthetic development transfers. No BMW files or original measurements."""
from collections import Counter
from contextlib import redirect_stderr, redirect_stdout
from hashlib import sha256
import io
import json
import os
from pathlib import Path
import runpy
import sys
import tempfile
from unittest.mock import patch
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
    repeated["links"] = 2
    reject(pack({**data, label: encode(record)}))
    assert list(folder.iterdir()) == [path]


if __name__ == "__main__":
    published = runpy.run_path(str(TOOL.with_name("menu_profile.py")))["REFERENCE"]
    assert tuple(x.encode() for x in CODE["REFERENCE"]) == published
    with tempfile.TemporaryDirectory(prefix="f15-preflight-") as tmp:
        exercise(Path(tmp).resolve())
    print("Transfer preflight passed. Synthetic archive, both framework pairs, menu, display candidates and privacy checked.")
