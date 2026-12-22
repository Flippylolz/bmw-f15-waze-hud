"""Install a reviewed, local Mac bench build. No execution or vehicle transport."""
from contextlib import ExitStack, contextmanager
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import stat
import sys

LEGACY_FILES = (
    "f15-receiver", "libf15_carplay.a", "f15_carplay_host.h", "f15_rescue.h",
    "clusterhud.h", "HUDPLUS-LICENSE", "HUDPLUS-NOTICE", "CARPLAY-LICENSE", "CARPLAY-NOTICE",
    "CLUSTERHUD-LICENSE", "SOURCES.md", "CARPLAY_HOST.md", "RECEIVER.md",
    "BENCH_INSTALL.md", "cockpit.html", "build.json", "f15_mac_decoder.h", "MAC_DECODER.md",
)
PIPE_FILES = LEGACY_FILES + ("f15_receiver_reader.h", "f15_receiver_writer.h", "receiver_check.c", "PIPE_SDK.md")
FILES = PIPE_FILES + ("f15_provider.h", "PROVIDER.md", "bench_preflight.py", "PREFLIGHT.md")
APP = "f15-carplay-bench"
MARKER = "current"
MANIFEST = "manifest.json"
MAX_FILE = 8 * 1024 * 1024
MAX_BUNDLE = 2 * MAX_FILE
MAX_BUILDS = 32
READ = os.O_RDONLY | os.O_NOFOLLOW | os.O_NONBLOCK | os.O_NOCTTY
DIRECTORY = READ | os.O_DIRECTORY


def require(ok):
    if not ok:
        raise ValueError


def schema(names):
    """Keep earlier verified builds reachable. No partial or mixed inventories."""
    if names == set(LEGACY_FILES):
        return 1, LEGACY_FILES
    if names == set(PIPE_FILES):
        return 2, PIPE_FILES
    require(names == set(FILES))
    return 3, FILES


def manifest(data):
    """Build the exact inventory from file bytes. Never parse names out of a package."""
    version, files = schema(set(data))
    records = {}
    for name in files:
        body = data[name]
        require(0 < len(body) <= MAX_FILE)
        records[name] = {"bytes": len(body), "sha256": hashlib.sha256(body).hexdigest()}
    require(sum(len(value) for value in data.values()) <= MAX_BUNDLE)
    result = json.dumps({"format": version, "files": records}, sort_keys=True, separators=(",", ":"))
    return (result + "\n").encode("ascii")


def stamp(info):
    require(not getattr(info, "st_flags", 0) & getattr(stat, "SF_DATALESS", 0x40000000))
    return (info.st_dev, info.st_ino, info.st_mode, info.st_uid, info.st_nlink,
            info.st_size, info.st_mtime_ns, info.st_ctime_ns)


def lookup(parent, name):
    return os.stat(name, dir_fd=parent, follow_symlinks=False)


@contextmanager
def root(path):
    require(path and len(path) <= 4096 and "://" not in path)
    parts = (Path.cwd() / path).parts
    require(len(parts) > 1 and parts[0] == "/" and ".." not in parts)
    fd = os.open("/", DIRECTORY)
    ancestry = []
    try:
        for name in parts[1:]:
            before = stamp(lookup(fd, name))[:2]
            parent = fd
            fd = os.open(name, DIRECTORY, dir_fd=parent)
            os.close(parent)
            require(stamp(os.fstat(fd))[:2] == before)
            ancestry.append(before)
        yield fd, ancestry
    finally:
        os.close(fd)


def private(info, mode):
    require(info.st_uid == os.geteuid() and stat.S_IMODE(info.st_mode) == mode)


@contextmanager
def directory(parent, name):
    info = lookup(parent, name)
    private(info, 0o700)
    require(stat.S_ISDIR(info.st_mode) and info.st_dev == os.fstat(parent).st_dev)
    before = stamp(info)
    fd = os.open(name, DIRECTORY, dir_fd=parent)
    try:
        require(stamp(os.fstat(fd)) == before)
        yield fd
    finally:
        os.close(fd)


def mode(name):
    return 0o700 if name == "f15-receiver" else 0o600


def read(parent, name, limit, installed=True):
    info = lookup(parent, name)
    require(stat.S_ISREG(info.st_mode) and info.st_nlink == 1)
    require(info.st_dev == os.fstat(parent).st_dev and 0 < info.st_size <= limit)
    if installed:
        private(info, mode(name))
    before = stamp(info)
    with os.fdopen(os.open(name, READ, dir_fd=parent), "rb") as stream:
        require(stamp(os.fstat(stream.fileno())) == before)
        data = stream.read(info.st_size + 1)
        require(len(data) == info.st_size and stamp(lookup(parent, name)) == before)
    return data


def inventory(fd, limit):
    names = set()
    with os.scandir(fd) as entries:
        for entry in entries:
            require(len(names) < limit)
            names.add(entry.name)
    return names


def payload(fd, expected, installed=True):
    before = stamp(os.fstat(fd))
    names = inventory(fd, len(FILES) + 1)
    require(MANIFEST in names)
    _, files = schema(names - {MANIFEST})
    record = read(fd, MANIFEST, 4096, installed)
    require(hashlib.sha256(record).hexdigest() == expected)
    data = {}
    remaining = MAX_BUNDLE
    for name in files:
        data[name] = read(fd, name, min(remaining, MAX_FILE), installed)
        remaining -= len(data[name])
    require(record == manifest(data) and stamp(os.fstat(fd)) == before)
    data[MANIFEST] = record
    return data


def versions(app, staging=False):
    before = stamp(os.fstat(app))
    known = inventory(app, MAX_BUILDS + 2)
    if not staging and not known:
        # A previous removal can finish deleting the payload and selector
        # before the OS refuses the last rmdir. Never remove an unclaimed
        # empty directory. A verified install can reuse this private folder.
        return None, set()
    if staging:
        require(".next" in known)
        known.remove(".next")
    if MARKER in known:
        known.remove(MARKER)
        current = read(app, MARKER, 65)
        require(len(current) == 65 and current.endswith(b"\n"))
        active = current[:-1].decode("ascii")
        require(active in known)
    else:
        require(staging)
        active = None
    require(len(known) <= MAX_BUILDS)
    for version in known:
        require(re.fullmatch("[0-9a-f]{64}", version))
        with directory(app, version) as fd:
            payload(fd, version)
    require(stamp(os.fstat(app)) == before)
    return active, known


def discard(parent, name, before):
    require(stamp(lookup(parent, name)) == before)
    os.unlink(name, dir_fd=parent)


def write(parent, name, body, cleanup=None):
    flags = os.O_WRONLY | os.O_CREAT | os.O_EXCL | os.O_NOFOLLOW
    with os.fdopen(os.open(name, flags, mode(name), dir_fd=parent), "wb", buffering=0) as stream:
        try:
            require(stream.write(body) == len(body))
            os.fsync(stream.fileno())
        finally:
            if cleanup is not None:
                cleanup.callback(discard, parent, name, stamp(os.fstat(stream.fileno())))


def restore_missing(parent, name, body):
    try:
        lookup(parent, name)
    except FileNotFoundError:
        write(parent, name, body)


def repair_removal(app, version, fd, pending):
    # A signal can arrive after rmdir has committed. Never point current at a
    # deleted generation, or write into a directory that replaced it.
    try:
        linked = lookup(app, version)
    except FileNotFoundError:
        return
    require(os.path.samestat(linked, os.fstat(fd)))
    marker = pending.pop(MARKER, None)
    with ExitStack() as files:
        for name, body in pending.items():
            files.callback(restore_missing, fd, name, body)
    if marker is not None:
        payload(fd, version)
        restore_missing(app, MARKER, marker)


def remove(parent, app, version, sole):
    # Journal each verified file before unlink. An interrupt may arrive just
    # after the OS deletes it, before Python reaches the next statement.
    with directory(app, version) as fd, ExitStack() as repair:
        data = payload(fd, version)
        pending = {}
        repair.callback(repair_removal, app, version, fd, pending)
        for name, body in data.items():
            require(read(fd, name, len(body)) == body)
            pending[name] = body
            os.unlink(name, dir_fd=fd)
        if sole:
            current = read(app, MARKER, 65)
            require(current == (version + "\n").encode("ascii"))
            pending[MARKER] = current
            os.unlink(MARKER, dir_fd=app)
        os.rmdir(version, dir_fd=app)
        repair.pop_all()
    if sole:
        os.rmdir(APP, dir_fd=parent)


def manage(command, parent_path, expected, source=None, *, expected_active=None):
    """Optionally require the reviewed predecessor before switching an installation."""
    require(command in ("install", "verify", "rollback", "remove"))
    require(os.geteuid() != 0 and os.geteuid() == os.getuid())
    require(re.fullmatch("[0-9a-f]{64}", expected))
    if expected_active is not None:
        require(command == "install" and isinstance(expected_active, str))
        require(re.fullmatch("[0-9a-f]{64}", expected_active) and expected_active != expected)
    with ExitStack() as opened, ExitStack() as cleanup:
        parent, chain = opened.enter_context(root(parent_path))
        private(os.fstat(parent), 0o700)
        fcntl.flock(parent, fcntl.LOCK_EX | fcntl.LOCK_NB)
        if command == "install":
            with root(source) as (package, origin):
                require(origin[-1] not in chain and chain[-1] not in origin)
                data = payload(package, expected, installed=False)

        exists = APP in os.listdir(parent)
        if not exists:
            if command == "remove":
                return "ABSENT"
            require(command == "install" and expected_active is None)
            os.mkdir(APP, 0o700, dir_fd=parent)
            cleanup.callback(os.rmdir, APP, dir_fd=parent)
        app = opened.enter_context(directory(parent, APP))
        active, known = versions(app) if exists else (None, set())
        # Compare under the lock after verifying every retained build and
        # before either staging files or treating the selection as a no-op.
        require(expected_active is None or active == expected_active)
        if command == "remove":
            if expected not in known:
                return "ABSENT"
            require(active != expected or len(known) == 1)
            remove(parent, app, expected, len(known) == 1)
            return "REMOVED"
        if command == "verify":
            require(active == expected)
            return "VERIFIED"
        if active == expected:
            return "ACTIVE"

        # Stage a fresh generation without changing the active selector.
        if expected not in known:
            require(command == "install" and len(known) < MAX_BUILDS)
            os.mkdir(expected, 0o700, dir_fd=app)
            cleanup.callback(os.rmdir, expected, dir_fd=app)
            stage = opened.enter_context(directory(app, expected))
            for name, body in data.items():
                write(stage, name, body, cleanup)
        selector = (expected + "\n").encode("ascii")
        write(app, ".next", selector, cleanup)
        require(versions(app, staging=True) == (active, known | {expected}))
        require(read(app, ".next", 65) == selector)
        require(stamp(lookup(parent, APP)) == stamp(os.fstat(app)))
        try:
            os.replace(".next", MARKER, src_dir_fd=app, dst_dir_fd=app)
            cleanup.pop_all()
        except (OSError, KeyboardInterrupt):
            # An interrupt can land after the rename has already committed.
            if ".next" not in os.listdir(app):
                cleanup.pop_all()
            raise
        return "ACTIVE"


def main(args):
    try:
        if len(args) == 4 and args[0] == "install":
            status = manage(args[0], args[1], args[3], args[2])
        else:
            require(len(args) == 3 and args[0] in ("verify", "rollback", "remove"))
            status = manage(*args)
    except (OSError, ValueError, OverflowError, MemoryError, KeyboardInterrupt):
        print("REFUSED check the command, reviewed digest and private local folders")
        return 2
    print(status)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
