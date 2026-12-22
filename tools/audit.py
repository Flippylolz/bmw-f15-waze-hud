"""Check the upstream files and local patches offline in disposable copies."""
from pathlib import Path
import hashlib
import json
import os
import shutil
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
VENDOR = ROOT / "vendor"
PATCH = ROOT / "patches" / "clusterhud-v0.5.17-host.patch"
PATCHES = {"clusterhud": PATCH, "ftojke": ROOT / "patches" / "ftojke-rc7-row-offset.patch"}
# These imports require manual review. Keep them outside refresh.CHANNELS.
MANUAL = ("f15", "ftojke")


def inventory(base):
    return {p.relative_to(base).as_posix(): p.read_bytes()
            for p in base.rglob("*") if p.is_file() and p.name != ".DS_Store"}


def blob(data):
    return hashlib.sha1(("blob %d\0" % len(data)).encode("ascii") + data).hexdigest()


def patch(stage, *args, diff=PATCH):
    """Apply a checked-in patch outside the user's Git context."""
    env = {"PATH": os.environ["PATH"], "LC_ALL": "C", "TMPDIR": str(stage.parent),
           "GIT_CEILING_DIRECTORIES": str(stage.parent.resolve()),
           "GIT_CONFIG_NOSYSTEM": "1", "GIT_CONFIG_GLOBAL": os.devnull}
    for action in (["--check"], []):
        subprocess.run(["git", "apply", *action, *args, str(diff)], check=True, cwd=stage, env=env)


def check(vendor=VENDOR):
    manifest = json.loads((vendor / "origins.json").read_text())
    groups = MANUAL + ("clusterhud", "hudplus", "carplay")
    assert set(manifest) == set(groups), "Unexpected upstream inventory"
    for name in groups:
        root = vendor / name
        before = inventory(root)
        group = manifest[name]
        extra = group["custom"]
        assert group.get("sources", {}).keys() <= group["blobs"].keys(), name
        assert set(before) == set(group["blobs"]) | set(extra), name
        for path, spec in extra.items():
            assert hashlib.sha256(before[path]).hexdigest() == spec["sha256"], path
        original = {key: data for key, data in before.items() if key not in extra}
        if name in PATCHES:
            with tempfile.TemporaryDirectory(prefix="f15-audit-") as tmp:
                stage = Path(tmp) / "tree"
                shutil.copytree(root, stage)
                patch(stage, "--reverse", diff=PATCHES[name])
                original = inventory(stage)
                patch(stage, diff=PATCHES[name])
                assert inventory(stage) == before, "Patch round trip failed"
        actual = {key: blob(data) for key, data in original.items()}
        assert actual == group["blobs"], (name, "Upstream file mismatch", sorted(set(actual.items()) ^ set(group["blobs"].items())))
        print(f"{name}: {len(actual)} pinned files and {len(extra)} local additions or extracts checked")
    print("Both patches reversed and reapplied with byte-identical results.")


if __name__ == "__main__":
    check()
