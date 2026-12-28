"""Copy a reviewed four-ZIP set to private local storage, or verify it independently."""
from contextlib import contextmanager
from functools import partial
import hashlib
import os
from pathlib import Path
import re
import runpy
import stat
import sys

CHECK = runpy.run_path(str(Path(__file__).with_name("bench_preflight.py")))
require, stamp, READ = CHECK["require"], CHECK["stamp"], CHECK["READ"]
FOLDER = "F15-recovery"
ARCHIVES = ("Transfer.zip", "Core.zip", "Layouts.zip", "Theme.zip")
MARKER = "COMPLETE"
COMPLETE = b"F15 recovery copy v1\n"


def local(value):
    require(value and len(value) <= 4096 and "://" not in value)
    path = Path(value)
    require(path.anchor == "/" and len(path.parts) > 1 and ".." not in path.parts)
    return path


def lookup(fd, name):
    return stamp(os.stat(name, dir_fd=fd, follow_symlinks=False))


@contextmanager
def directory(path):
    """Pin each component before opening the next. Never follow a link."""
    fd = os.open("/", READ | os.O_DIRECTORY)
    try:
        for name in path.parts[1:]:
            identity = lookup(fd, name)[:2]
            old = fd
            fd = os.open(name, READ | os.O_DIRECTORY, dir_fd=old)
            os.close(old)
            require(stamp(os.fstat(fd))[:2] == identity)
        yield fd
    finally:
        os.close(fd)


def private(fd):
    info = os.fstat(fd)
    require(info.st_uid == os.geteuid() and stat.S_IMODE(info.st_mode) == 0o700)
    return stamp(info)[:2]


def read(fd, name, limit, *, destination=None):
    info = os.stat(name, dir_fd=fd, follow_symlinks=False)
    before = stamp(info)
    require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1 and info.st_uid == os.geteuid())
    require(0 < info.st_size <= limit)
    if destination is None:
        require(info.st_dev == os.fstat(fd).st_dev and stat.S_IMODE(info.st_mode) == 0o600)
    else:
        require(info.st_dev != destination and stat.S_IMODE(info.st_mode) in (0o400, 0o600))
    with os.fdopen(os.open(name, READ, dir_fd=fd), "rb") as stream:
        require(stamp(os.fstat(stream.fileno())) == before)
        body = stream.read(info.st_size + 1)
        require(len(body) == info.st_size and stamp(os.fstat(stream.fileno())) == before)
        require(lookup(fd, name) == before)
    return body


def survey(expected, fetch):
    """Apply the same digest, transfer, framework and original checks on both passes."""
    def reader(name, digest, limit):
        require(re.fullmatch("[0-9a-f]{64}", digest))
        body = fetch(name, limit)
        require(hashlib.sha256(body).hexdigest() == digest)
        return body

    args = [ARCHIVES[0], expected, "--originals", *ARCHIVES[1:], "--survey"]
    body, root, scope, records, files, _, match = CHECK["preflight"](args, reader=reader)
    require(match)
    status, _ = CHECK["survey"](body, root, scope, records, files, args, reader=reader)
    require(status == 0)
    return len(files)


def sources(paths, expected, destination):
    locations = dict(zip(ARCHIVES, paths))
    saved = {}

    def fetch(name, limit):
        path = local(locations[name])
        with directory(path.parent) as fd:
            saved[name] = read(fd, path.name, limit, destination=destination)
        return saved[name]

    survey(expected, fetch)
    require(saved.keys() == set(ARCHIVES))
    return saved


def write(fd, name, body):
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW
    with os.fdopen(os.open(name, flags, 0o600, dir_fd=fd), "wb", buffering=0) as stream:
        info = os.fstat(stream.fileno())
        require(info.st_uid == os.geteuid() and stat.S_IMODE(info.st_mode) == 0o600)
        require(info.st_dev == os.fstat(fd).st_dev and info.st_nlink == 1)
        try:
            require(stream.write(body) == len(body))
            os.fsync(stream.fileno())
            if name == MARKER:
                os.fsync(fd)
        except BaseException:
            # Invalidate only the brand-new descriptor if marker publication
            # failed. Media removal or power loss can defeat even this step.
            if name == MARKER:
                os.ftruncate(stream.fileno(), 0)
            raise


def inventory(fd):
    seen = {}
    with os.scandir(fd) as entries:
        for entry in entries:
            require(entry.name in (*ARCHIVES, MARKER) and entry.name not in seen)
            seen[entry.name] = lookup(fd, entry.name)
    return seen


def run(args):
    create = len(args) == 8 and args[0] == "create" and args[4] == "--originals"
    require(create or (len(args) == 3 and args[0] == "verify"))
    path = local(args[1])
    expected = args[3] if create else args[2]
    with directory(path) as parent:
        identity = private(parent)
        if create:
            saved = sources([args[2], *args[5:]], expected, identity[0])
            os.mkdir(FOLDER, 0o700, dir_fd=parent)
        with directory(path / FOLDER) as fd:
            child = private(fd)
            require(child[0] == identity[0] and child == lookup(parent, FOLDER)[:2])
            if create:
                require(not inventory(fd))
                for name in ARCHIVES:
                    write(fd, name, saved.pop(name))
                os.fsync(fd)
                os.fsync(parent)
            before = inventory(fd)
            require(before.keys() == set(ARCHIVES) | (set() if create else {MARKER}))
            files = survey(expected, partial(read, fd))
            if create:
                # All four ZIPs have been flushed, reread and independently surveyed.
                require(before == inventory(fd))
                write(fd, MARKER, COMPLETE)
                before[MARKER] = lookup(fd, MARKER)
            require(read(fd, MARKER, len(COMPLETE)) == COMPLETE)
            require(before == inventory(fd) and private(fd) == child)
            require(lookup(parent, FOLDER)[:2] == child)
        with directory(path) as current:
            require(private(current) == identity)
    return "COPY_CREATED" if create else "COPY_VERIFIED", files


def main(args):
    try:
        result, files = run(args)
    except (Exception, KeyboardInterrupt):
        print("UNVERIFIED recovery=unverified vehicle_install=blocked")
        return 2
    separation = "different_filesystem" if result == "COPY_CREATED" else "unchecked"
    print(f"{result} archives=4 files={files} separation={separation} recovery=unverified vehicle_install=blocked")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
