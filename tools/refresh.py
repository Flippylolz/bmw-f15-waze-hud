"""Check one allowlisted upstream release. No downloaded code is executed."""
from pathlib import Path
import argparse
import base64
import json
import re
import runpy
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
AUDIT = runpy.run_path(str(ROOT / "tools" / "audit.py"))
CHANNELS = {
    # clusterhud uses plain numeric tags on GitHub prereleases.
    "clusterhud": ("st1ng/clusterhud-service", r"v(\d+)\.(\d+)\.(\d+)"),
    "hudplus": ("LeongKY/HUD-Plus", r"v(\d+)\.(\d+)\.(\d+)"),
    "carplay": ("st1ng/nbtevo-carplay-advanced", r"v2\.0\.0-beta\.(\d+)"),
}
REPOSITORY_IDS = {"clusterhud": 1488635844, "hudplus": 1491658260, "carplay": 1456894151}
MAX_FILE = 1024 * 1024


def require(ok, message):
    if not ok:
        raise ValueError("Manual review needed: " + message)


def api(repo, path):
    route = "repos/" + repo + ("/" + path if path else "")
    return json.loads(subprocess.check_output(["gh", "api", route]))


def select(name, current, releases):
    pattern = CHANNELS[name][1]
    matches = {tuple(map(int, re.fullmatch(pattern, current).groups())): current}
    for release in releases:
        tag = release["tag_name"]
        match = re.fullmatch(pattern, tag)
        if not match or release["draft"] or (name == "hudplus" and release["prerelease"]):
            continue
        key = tuple(map(int, match.groups()))
        matches.setdefault(key, tag)
    return matches[max(matches)]


def fetch_tree(repo, sha):
    require(re.fullmatch("[0-9a-f]{40}", sha), "invalid repository commit")
    tree = api(repo, "git/trees/" + sha + "?recursive=1")
    require(not tree["truncated"], "incomplete upstream tree")
    return {entry["path"]: entry for entry in tree["tree"]}


def notices(tree):
    return {name: item["sha"] for name, item in tree.items()
            if re.fullmatch(r"(?:licen[cs]e|notice|copying)(?:[.-].*)?", name, re.I)}


def read_blob(repo, entry):
    require(entry["mode"] == "100644" and entry["type"] == "blob" and 0 < entry["size"] <= MAX_FILE,
            "unexpected file type or size")
    sha = entry["sha"]
    require(re.fullmatch("[a-f0-9]{40}", sha), "invalid blob ID")
    response = api(repo, "git/blobs/" + sha)
    require(response["encoding"] == "base64", "unexpected blob encoding")
    data = base64.b64decode("".join(response["content"].split()), validate=True)
    require(len(data) == entry["size"] and AUDIT["blob"](data) == sha and b"\0" not in data,
            "content differs from the upstream tree")
    data.decode("utf-8")
    return data


def locate_ranges(wrapper, spec, source):
    """Move source references only when each wrapped block is still byte-exact and unique."""
    rows = wrapper.splitlines(keepends=True)
    for span in spec["ranges"]:
        first, last, local = span
        block = b"".join(rows[local - 1:local + last - first])
        pos = source.find(block)
        require(block and pos >= 0 and source.count(block) == 1 and
                (pos == 0 or source[pos - 1:pos] == b"\n"), "edited or ambiguous excerpt in " + spec["from"])
        offset = source[:pos].count(b"\n") + 1
        span[:] = [offset, offset + last - first, local]


def verify_positions(root):
    # Coverage uses the new-file line numbers in the committed patch. Git
    # accepts offset hunks, so check their positions independently as well.
    for section in AUDIT["PATCH"].read_text().split("+++ b/")[1:]:
        filename, diff = section.split("\n", 1)
        rows = (root / filename).read_text().splitlines()
        pieces = re.split(r"^@@ -[\d,]+ \+(\d+)(?:,\d+)? @@.*\n", diff, flags=re.M)
        for start, hunk in zip(pieces[1::2], pieces[2::2]):
            added = [row[1:] for row in hunk.splitlines() if row.startswith(("+", " "))]
            i = int(start) - 1
            require(rows[i:i + len(added)] == added, "shifted patch hunk in " + filename)


def replace_selected(name, directory, pin, tree):
    original = pin["blobs"]
    repo = pin["repository"]
    protected = {key: {"sha": sha} for key, sha in original.items()}
    require(notices(protected) == notices(tree), "license or notice changed")
    if name == "clusterhud":
        AUDIT["patch"](directory, "--reverse")
    for path, old in original.items():
        entry = tree[path]
        require(entry["mode"] == "100644", "non-regular upstream file " + path)
        if entry["sha"] != old:
            data = read_blob(repo, entry)
            dest = directory / path
            rights = rb"(?im)^.*(?:SPDX-License-Identifier:|Required Notice:|copyright).*$"
            require(re.findall(rights, dest.read_bytes()) == re.findall(rights, data),
                    "attribution changed in " + path)
            dest.write_bytes(data)
            original[path] = entry["sha"]
    if name == "clusterhud":
        AUDIT["patch"](directory)
        verify_positions(directory)
    cache = {}
    for wrapper, spec in pin["custom"].items():
        if "from" in spec:
            path = spec["from"]
            if path not in cache:
                cache[path] = read_blob(repo, tree[path])
            locate_ranges((directory / wrapper).read_bytes(), spec, cache[path])
            spec["blob"] = tree[path]["sha"]


def proposal(name, root=ROOT):
    require(__debug__, "Python assertions must be enabled")
    vendor = root / "vendor"
    AUDIT["check"](vendor)
    pins = json.loads((vendor / "origins.json").read_text())
    pin = pins[name]
    repo = CHANNELS[name][0]
    require(pin["repository"] == repo, "unexpected upstream")
    upstream = api(repo, "")
    require(upstream["id"] == REPOSITORY_IDS[name] and upstream["full_name"] == repo,
            "upstream repository identity changed")
    old, tag = pin["commit"], pin["ref"]
    releases = api(repo, "releases?per_page=100")
    new_tag = select(name, tag, releases)
    require(api(repo, "commits/" + tag)["sha"] == old, "existing tag moved")
    if tag == new_tag:
        print(f"{repo} is current at {tag}.")
        return {}
    sha = api(repo, "commits/" + new_tag)["sha"]
    tree = fetch_tree(repo, sha)
    comparison = api(repo, "compare/" + old + "..." + sha)
    require(comparison["status"] == "ahead", "release is not a descendant of the pinned commit")
    with tempfile.TemporaryDirectory(prefix="f15-update-") as tmp:
        stage = Path(tmp) / "vendor"
        shutil.copytree(vendor, stage)
        replace_selected(name, stage / name, pin, tree)
        pin.update(commit=sha, ref=new_tag)
        manifest = stage / "origins.json"
        manifest.write_text(json.dumps(pins, sort_keys=True, indent=2) + "\n")
        AUDIT["check"](stage)
        sources = root / "SOURCES.md"
        text = sources.read_text()

        def label(commit, release):
            return f"https://github.com/{repo}/tree/{commit}) | `{release}` |"

        old_label = label(old, tag)
        require(text.count(old_label) == 1, "source table is out of sync")
        changes = {"vendor/origins.json": manifest.read_bytes(),
                   "SOURCES.md": text.replace(old_label, label(sha, new_tag)).encode()}
        for path in pin["blobs"]:
            updated = (stage / name / path).read_bytes()
            if (vendor / name / path).read_bytes() != updated:
                changes[f"vendor/{name}/{path}"] = updated
        print(f"{repo}: {tag} -> {new_tag} ({sha})")
        return changes


def refresh(name, write=False, root=ROOT):
    changes = proposal(name, root)
    if write:
        for path, data in changes.items():
            (root / path).write_bytes(data)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("source", choices=sorted(CHANNELS))
    parser.add_argument("--write", action="store_true", help="Update the reviewed subset after verification.")
    options = parser.parse_args()
    refresh(options.source, options.write)
