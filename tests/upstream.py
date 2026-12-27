"""Dry-run trusted refresh code against synthetic releases, never against a network."""
import base64
from contextlib import redirect_stdout
from functools import partial
import io
import json
from pathlib import Path
import runpy
import shutil
import subprocess
import sys
import tempfile
from unittest.mock import patch

ROOT = Path(__file__).resolve().parents[1]
SCRIPT = ROOT / "tools" / "refresh.py"
R = runpy.run_path(str(SCRIPT))
A = R["AUDIT"]
PINS = json.loads((ROOT / "vendor" / "origins.json").read_text())
# Always exercise a *future* release, even after a real update lands.
def successor(ref):
    family, number = ref.rsplit(".", 1)
    return family + "." + str(int(number) + 1)


NEXT = {name: successor(PINS[name]["ref"]) for name in R["CHANNELS"]}
MODIFY = {"clusterhud": "src/backend/most_hudterm/draw.c",
          "hudplus": "src/bitmap.h", "carplay": "src/h264sw.h"}


def release(tag, draft=False, pre=False):
    return {"tag_name": tag, "draft": draft, "prerelease": pre}


def demo(upstream, name):
    """Match the shape of the public GitHub responses using local test inputs."""
    pin = PINS[name]
    result = {}
    new_sha = "c" * 40
    result["releases?per_page=100"] = [release(NEXT[name], pre=name != "hudplus")]
    result["commits/" + pin["ref"]] = {"sha": pin["commit"]}
    result["commits/" + NEXT[name]] = {"sha": new_sha}
    result["compare/" + pin["commit"] + "..." + new_sha] = {"status": "ahead"}

    def entry(path, data):
        sha = A["blob"](data)
        result["git/blobs/" + sha] = {"encoding": "base64",
                                     "content": base64.encodebytes(data).decode("ascii")}
        return {"sha": sha, "path": path, "size": len(data), "type": "blob", "mode": "100644"}

    files = {}
    for path in pin["blobs"]:
        data = (upstream / name / path).read_bytes()
        if path == MODIFY[name]:
            data += b"\n/* synthetic, harmless release */\n"
        files[path] = entry(path, data)
    # Build unique source blocks with deliberately shifted line numbers.
    for wrapper, spec in pin["custom"].items():
        if "from" not in spec:
            continue
        path = spec["from"]
        text = files.get(path, {}).get("source", b"")
        lines = (upstream / name / wrapper).read_bytes().splitlines(keepends=True)
        for start, end, offset in spec["ranges"]:
            text += b"/* separator */\n" + b"".join(lines[offset - 1:offset + end - start])
        files[path] = dict(entry(path, text), source=text)
    for record in files.values():
        record.pop("source", None)
    result["git/trees/" + new_sha + "?recursive=1"] = {"truncated": False, "tree": list(files.values())}
    return result, files, entry


def responder(name, records):
    def answer(cmd):
        assert cmd[:2] == ["gh", "api"] and len(cmd) == 3
        prefix = "repos/" + PINS[name]["repository"] + "/"
        if cmd[2] == prefix[:-1]:
            return json.dumps({"full_name": PINS[name]["repository"], "id": R["REPOSITORY_IDS"][name]}).encode()
        assert cmd[2].startswith(prefix)
        return json.dumps(records[cmd[2][len(prefix):]]).encode()
    return patch.object(subprocess, "check_output", side_effect=answer)


def test_manual_pins(vendor):
    """Check all imported bytes, including line endings and the reader's one local edit."""
    assert set(A["MANUAL"]) == set(PINS) - set(NEXT) == {"f15", "ftojke"}
    assert set(NEXT) == set(MODIFY) == set(R["REPOSITORY_IDS"])
    expected = {
        "f15": {"LICENSE", "NOTICE", "src/hudglyphs.h", "src/hudshapes.h"},
        "ftojke": {"LICENSE", "NOTICE", "FONT-LICENSE", "src/waze_banner.hpp",
                   "src/waze_font_data.hpp", "src/kombi_defs.hpp"},
    }
    assert PINS["ftojke"]["sources"]["NOTICE"] == {"path": "src/most/NOTICE"}
    font = PINS["ftojke"]["sources"]["FONT-LICENSE"]
    assert (font["repository"], font["path"]) == ("rsms/inter", "LICENSE.txt")
    assert set(A["PATCHES"]) == {"clusterhud", "ftojke"}
    header = vendor / "ftojke" / "src" / "waze_banner.hpp"
    local = header.read_bytes()
    patched = b"in_main[static_cast<size_t>(y - k) * rw]"
    assert local.count(patched) == 1
    upstream = local.replace(patched, b"in_main[(y-k)*rw]")
    assert A["blob"](upstream) == PINS["ftojke"]["blobs"]["src/waze_banner.hpp"]
    sources = (vendor.parent / "SOURCES.md").read_text()
    for pin in (PINS["f15"], PINS["ftojke"], font):
        label = f"https://github.com/{pin['repository']}/tree/{pin['commit']}) | `{pin['ref']}` |"
        assert sources.count(label) == 1
    for name in A["MANUAL"]:
        assert not PINS[name]["custom"] and set(PINS[name]["blobs"]) == expected[name]
        for notice in ("LICENSE", "NOTICE"):
            lines = (vendor / name / notice).read_text().splitlines()
            assert all(line.strip() in sources for line in lines if line.strip().startswith("Required Notice:"))
        for path in PINS[name]["blobs"]:
            file = vendor / name / path
            original = file.read_bytes()
            # Keep the hunk applicable so we exercise the original blob comparison too.
            file.write_bytes(original.replace(b"\r\n", b"\n", 1) if b"\r\n" in original else original + b"\n")
            try:
                A["check"](vendor)
            except AssertionError as error:
                assert error.args[0][:2] == (name, "Upstream file mismatch")
            else:
                raise AssertionError(f"Undetected change in {name}/{path}")
            file.write_bytes(original)
    A["check"](vendor)


def test_clusterhud_review(upstream, root, reject):
    """A reviewed notice can remain unchanged. It never authorizes a patch conflict."""
    records, entries, put = demo(upstream, "clusterhud")
    tree = next(v["tree"] for k, v in records.items() if k.startswith("git/trees/"))
    name = "NOTICE" if "NOTICE" not in entries else "NOTICE.extra"
    text = b"Synthetic display contributor credits.\n"
    notice = put(name, text)
    tree.append(notice)
    with responder("clusterhud", records):
        before = A["inventory"](root)
        reject("license or notice changed", R["refresh"], "clusterhud", True, root)
        assert A["inventory"](root) == before

        # Model the next check after a separate review pins these exact bytes.
        manifest = root / "vendor" / "origins.json"
        pins = json.loads(manifest.read_text())
        pins["clusterhud"]["blobs"][name] = notice["sha"]
        manifest.write_text(json.dumps(pins, sort_keys=True, indent=2) + "\n")
        (root / "vendor" / "clusterhud" / name).write_bytes(text)
        before = A["inventory"](root)
        changes = R["proposal"]("clusterhud", root)
        assert set(changes) == {"vendor/origins.json", "SOURCES.md", "vendor/clusterhud/" + MODIFY["clusterhud"]}
        assert json.loads(changes["vendor/origins.json"])["clusterhud"]["blobs"][name] == notice["sha"]

        tree[-1] = put(name, text + b"New attribution.\n")
        reject("license or notice changed", R["refresh"], "clusterhud", True, root)
        tree.pop()
        reject("license or notice changed", R["refresh"], "clusterhud", True, root)
        tree.append(notice)

        # An edit inside the renderer hunk must fail even with matching credits.
        path = "src/render/render.h"
        original = (upstream / "clusterhud" / path).read_bytes()
        changed = original.replace(b"int chs_c05_rle32x(", b"int synthetic_replacement(")
        assert changed != original
        entries[path].update(put(path, changed))
        with patch.object(subprocess, "run", partial(subprocess.run, stderr=subprocess.PIPE)):
            reject(path, R["refresh"], "clusterhud", True, root)
        assert A["inventory"](root) == before


def test_refresh():
    count = 0

    def reject(expected, fn, *args):
        nonlocal count
        try:
            fn(*args)
        except subprocess.CalledProcessError as err:
            assert err.cmd[:3] == ["git", "apply", "--check"] and expected.encode() in err.stderr, err
            count += 1
        except (ValueError, KeyError) as err:
            assert expected in str(err), err
            count += 1
        else:
            raise AssertionError("Expected refusal: " + expected)

    choose = R["select"]
    assert choose("carplay", "v2.0.0-beta.19", [
        release("v2.0.0-rc.1", pre=True), release("v2.0.0-rc.99", pre=True)
    ]) == "v2.0.0-beta.19"
    assert choose("carplay", "v2.0.0-beta.16", [
        release("v1.5.7"), release("v2.0.0"), release("v2.1.0-beta.1"),
        release("v2.0.0-beta.99", draft=True), release("v2.0.0-beta.20", pre=True),
        release("v2.0.0-beta.18"), release("v2.0.0-beta.100/other")
    ]) == "v2.0.0-beta.20"
    assert choose("hudplus", "v1.0.8", [
        release("v1.0.7"), release("v1.0.10"), release("v1.0.11", pre=True), release("v1.0.9")
    ]) == "v1.0.10"
    assert choose("clusterhud", "v0.5.17", [release("v0.5.16")]) == "v0.5.17"
    assert choose("clusterhud", "v0.5.17", [release("v0.5.18", pre=True)]) == "v0.5.18"
    with tempfile.TemporaryDirectory(prefix="f15-refresh-test-") as tmp, redirect_stdout(io.StringIO()):
        work = Path(tmp)
        upstream = work / "original"
        shutil.copytree(ROOT / "vendor", upstream)
        A["patch"](upstream / "clusterhud", "--reverse")

        def checkout(folder):
            root = work / folder
            shutil.copytree(ROOT / "vendor", root / "vendor")
            shutil.copyfile(ROOT / "SOURCES.md", root / "SOURCES.md")
            return root

        test_manual_pins(checkout("manual") / "vendor")
        test_clusterhud_review(upstream, checkout("notice"), reject)
        for name in NEXT:
            root = checkout(name)
            old = A["inventory"](root)
            responses, entries, put = demo(upstream, name)
            with responder(name, responses):
                R["refresh"](name, False, root)
                assert A["inventory"](root) == old
                R["refresh"](name, True, root)
            changed = {path for path, data in A["inventory"](root).items() if old[path] != data}
            assert changed == {"vendor/origins.json", "SOURCES.md", "vendor/" + name + "/" + MODIFY[name]}
            pins = json.loads((root / "vendor" / "origins.json").read_text())
            assert pins[name]["ref"] == NEXT[name]
            assert NEXT[name] in (root / "SOURCES.md").read_text()
            assert all(pins[k] == PINS[k] for k in PINS if k != name)
            for path, spec in pins[name]["custom"].items():
                if "from" in spec:
                    assert spec["blob"] == entries[spec["from"]]["sha"]
                    remote = responses["git/blobs/" + spec["blob"]]["content"]
                    original = base64.b64decode(remote).splitlines(keepends=True)
                    local = (root / "vendor" / name / path).read_bytes().splitlines(keepends=True)
                    for first, last, offset in spec["ranges"]:
                        assert original[first-1:last] == local[offset-1:offset+last-first]
            A["check"](root / "vendor")

        root = checkout("negative")
        old = A["inventory"](root)
        for prefix, reject_for in [("commits/" + PINS["carplay"]["ref"], "existing tag moved"),
                                   ("compare/", "not a descendant"), ("git/trees/", "incomplete upstream tree")]:
            records, _, _ = demo(upstream, "carplay")
            response = next(value for key, value in records.items() if key.startswith(prefix))
            response.update(sha="not-the-pinned-commit", status="diverged", truncated=True)
            with responder("carplay", records):
                reject(reject_for, R["refresh"], "carplay", True, root)

        for reason in ("license or notice", "non-regular", "unexpected file type", "content differs",
                       "attribution changed", "edited or ambiguous", "shifted patch", "unexpected blob encoding"):
            name = "clusterhud" if reason == "shifted patch" else "carplay"
            records, entries, put = demo(upstream, name)
            path = MODIFY[name]
            item = entries[path]
            if reason == "license or notice":
                entries["LICENSE"]["sha"] = "1" * 40
            elif reason == "non-regular":
                item["mode"] = "120000"
            elif reason == "unexpected file type":
                item["size"] = R["MAX_FILE"] + 1
            elif reason == "content differs":
                item["size"] += 1
            elif reason == "attribution changed":
                item.update(put(path, b"// Copyright: changed\n"))
            elif reason == "edited or ambiguous":
                entries["src/hudvideo.h"].update(put("src/hudvideo.h", b"// edited\n"))
            elif reason == "shifted patch":
                item.update(put(path, b"// inserted\n" + (upstream / name / path).read_bytes()))
            else:
                records["git/blobs/" + item["sha"]]["encoding"] = "other"
            with responder(name, records):
                reject(reason, R["refresh"], name, True, root)
            assert A["inventory"](root) == old

        # Test CLI parsing and a no-op on an already pinned upstream.
        records, _, _ = demo(upstream, "clusterhud")
        records["releases?per_page=100"] = []
        with responder("clusterhud", records), patch.object(sys, "argv", [str(SCRIPT), "clusterhud"]):
            runpy.run_path(str(SCRIPT), run_name="__main__")
    print(f"Refresh tests passed for 3 clean updates, channel selection, no-op and {count} rejected changes.")


if __name__ == "__main__":
    test_refresh()
