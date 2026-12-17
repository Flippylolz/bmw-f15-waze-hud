"""Compare two existing, quiet local export trees without printing private data."""
from contextlib import contextmanager
import hashlib
import os
from pathlib import Path
import stat
import sys

BLOCK = 256 * 1024
MAX_ENTRIES = 8192
MAX_DEPTH = 32
READ = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_NOCTTY
DIRECTORY = READ | os.O_DIRECTORY


def stamp(info):
    # Reject known macOS cloud placeholders before opening their contents.
    if getattr(info, "st_flags", 0) & getattr(stat, "SF_DATALESS", 0x40000000):
        raise ValueError
    # Reading alone can change atime. Do not try to restore it.
    return (info.st_dev, info.st_ino, info.st_mode, info.st_nlink, info.st_size,
            info.st_mtime_ns, info.st_ctime_ns)


@contextmanager
def root(value):
    """Walk even the supplied path one component at a time without following links."""
    if not value or len(value) > 4096 or "://" in value:
        raise ValueError
    parts = (Path.cwd() / value).parts
    if len(parts) < 2 or parts[0] != "/" or ".." in parts:
        raise ValueError
    fd = os.open("/", DIRECTORY)
    ancestry = []
    try:
        for name in parts[1:]:
            before = stamp(os.stat(name, dir_fd=fd, follow_symlinks=False))
            parent = fd
            fd = os.open(name, DIRECTORY, dir_fd=parent)
            os.close(parent)
            # Other unrelated entries in an ancestor directory may change.
            identity = stamp(os.fstat(fd))[:2]
            if identity != before[:2]:
                raise ValueError
            ancestry.append(identity)
        yield fd, ancestry
    finally:
        os.close(fd)


def digest(fd, size):
    h = hashlib.sha256()
    remaining = size
    while remaining:
        block = os.read(fd, min(BLOCK, remaining))
        if not block:
            raise ValueError
        remaining -= len(block)
        h.update(block)
    if os.read(fd, 1):
        raise ValueError
    return h.digest()


def payload(path):
    # Compare metadata files too, but never count them as evidence by themselves.
    return not any(p.startswith(".") or p.lower() in {"thumbs.db", "desktop.ini", "__macosx"}
                   for p in path)


def claim(seen, signature):
    identity = signature[:2]
    if identity in seen:
        raise ValueError
    seen.add(identity)


class Tree:
    def __init__(self, fd, seen, contents):
        self.items = {}
        self.metadata = {}
        self.files = self.total = 0
        self.useful = False
        self.walk(fd, (), seen, contents)
        if not self.useful:
            raise ValueError

    def walk(self, fd, path, seen, contents):
        start = stamp(os.fstat(fd))
        claim(seen, start)
        if len(path) > MAX_DEPTH:
            raise ValueError
        self.metadata[path] = start
        with os.scandir(fd) as entries:
            for entry in entries:
                name = entry.name
                key = path + (name,)
                if len(self.items) >= MAX_ENTRIES or key in self.items:
                    raise ValueError
                info = os.stat(name, dir_fd=fd, follow_symlinks=False)
                before = stamp(info)
                folder = stat.S_ISDIR(info.st_mode)
                single = stat.S_ISREG(info.st_mode) and info.st_nlink == 1
                if info.st_dev != start[0] or not (folder or single):
                    raise ValueError
                child = os.open(name, DIRECTORY if folder else READ, dir_fd=fd)
                try:
                    if stamp(os.fstat(child)) != before:
                        raise ValueError
                    if folder:
                        self.items[key] = None
                        self.walk(child, key, seen, contents)
                    else:
                        claim(seen, before)
                        size = info.st_size
                        self.files += 1
                        self.total += size
                        self.useful |= bool(size) and payload(key)
                        self.metadata[key] = before
                        self.items[key] = (size, digest(child, size) if contents else None)
                    if stamp(os.fstat(child)) != before:
                        raise ValueError
                finally:
                    os.close(child)
        if stamp(os.fstat(fd)) != start:
            raise ValueError


def snapshots(source, copy, contents):
    with root(source) as (a, left), root(copy) as (b, right):
        if left[-1] in right or right[-1] in left:
            raise ValueError
        seen = set()
        return Tree(a, seen, contents), Tree(b, seen, contents)


def main(args):
    try:
        if len(args) != 2:
            raise ValueError
        a, b = snapshots(*args, contents=True)
        # Reopen both roots to detect replacements or edits after earlier reads.
        c, d = snapshots(*args, contents=False)
        if a.metadata != c.metadata or b.metadata != d.metadata:
            raise ValueError
    except (OSError, ValueError, OverflowError, MemoryError, KeyboardInterrupt):
        print("UNVERIFIED unsafe, empty or incomplete input")
        return 2

    missing = len(a.items.keys() - b.items.keys())
    extra = len(b.items.keys() - a.items.keys())
    changed = sum(a.items[k] != b.items[k] for k in a.items.keys() & b.items.keys())
    differs = bool(missing or extra or changed)
    print("DIFFER" if differs else "MATCH",
          f"source_files={a.files} source_bytes={a.total} copy_files={b.files} copy_bytes={b.total}",
          f"missing={missing} extra={extra} changed={changed}")
    return int(differs)


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
