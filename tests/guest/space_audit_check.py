"""Native controls for the external readback of the inert installer fixture."""
from hashlib import sha256
import os
from pathlib import Path
import runpy
import sys
import tempfile

HERE = Path(__file__).resolve().parent
audit = runpy.run_path(str(HERE / "vm.py"))["space_audit"]
fixture = runpy.run_path(str(HERE.parent / "bench_restart.py"))


def expected_tree():
    app = fixture["APP"]
    tree = {app.parent: None, app: None}
    for revision in ("prior", "candidate"):
        pin, files = fixture["package"](revision)
        if revision == "prior":
            tree[app / "current"] = (pin + "\n").encode("ascii")
        tree[app / pin] = None
        tree.update({app / pin / leaf: data for leaf, data in files.items()})
    return tree


def fingerprint():
    """Generate the public constant from known inputs only, without any disk dump."""
    result = sha256()
    for path, body in sorted(expected_tree().items(), key=lambda item: item[0].as_posix()):
        result.update(path.as_posix().encode("ascii") + b"\0")
        result.update(b"D" if body is None else b"F" + sha256(body).digest())
    return result.hexdigest()


def check():
    with tempfile.TemporaryDirectory(prefix="f15-audit-") as work:
        base = Path(work)
        root = base / fixture["PARENT"]
        app = base / fixture["APP"]
        marker = app / "current"
        tree = expected_tree()

        def refused(path=root):
            try:
                audit(path)
            except RuntimeError:
                return
            raise AssertionError("Unexpected readback accepted")

        refused()
        for relative, body in tree.items():
            path = base / relative
            if body is None:
                path.mkdir()
            else:
                path.write_bytes(body)
        audit(root)
        original = marker.read_bytes()
        candidate, _ = fixture["package"]("candidate")
        for wrong in [b"", b"x" * 5121, (candidate + "\n").encode("ascii"),
                      original[:-1], original[:-1] + b" pending 1\n"]:
            marker.write_bytes(wrong)
            refused()
        marker.write_bytes(original)

        for relative, body in tree.items():
            path = base / relative
            if body is None:
                extra = path / ".extra"
                extra.touch()
                refused()
                extra.unlink()
                extra.mkdir()
                refused()
                extra.rmdir()
            else:
                path.write_bytes(bytes([body[0] ^ 1]) + body[1:])
                refused()
                path.unlink()
                refused()
                path.write_bytes(body)

        saved = base / "saved"
        for path in (root, app / candidate, marker):
            path.rename(saved)
            refused(saved)
            path.symlink_to(saved)
            refused()
            path.unlink()
            saved.rename(path)
        os.link(marker, saved)
        refused()
        saved.unlink()
        for name in ("CURRENT-WRONG", "curr\u00e9nt"):
            marker.rename(app / name)
            refused()
            (app / name).rename(marker)
        audit(root)


if __name__ == "__main__":
    if sys.argv[1:] == ["--fingerprint"]:
        print(fingerprint())
    else:
        check()
        print("External installer readback checks passed.")
