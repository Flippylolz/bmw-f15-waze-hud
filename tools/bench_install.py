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
PROVIDER_FILES = PIPE_FILES + ("f15_provider.h", "PROVIDER.md", "bench_preflight.py", "PREFLIGHT.md")
CARD_FILES = PROVIDER_FILES + (
    "f15_card.h", "WAZE_F15.md", "WAZE-LICENSE", "WAZE-FONT-LICENSE", "WAZE-NOTICE",
    "F15-LICENSE", "F15-NOTICE", "f15-card",
)
STREAM_FILES = CARD_FILES + (
    "f15_card_stream.h", "banner_session.cpp", "banner_fixture.hpp", "startup_model.py",
    "banner_evidence.py", "STARTUP_MODEL.md", "BANNER_EVIDENCE.md", "BANNER_STREAM.md",
)
FILES = STREAM_FILES + ("f15_banner_provider.h", "BANNER_PROVIDER.md", "handover.html", "startup.html")
APP = "f15-carplay-bench"
MARKER = "current"
MAX_STARTS = 3
MARKER_LIMIT = 75  # 64 hex digits, optional " pending N", newline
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
    if names == set(PROVIDER_FILES):
        return 3, PROVIDER_FILES
    if names == set(CARD_FILES):
        return 4, CARD_FILES
    if names == set(STREAM_FILES):
        return 5, STREAM_FILES
    require(names == set(FILES))
    return 6, FILES


def manifest_limit(version):
    return 5120 if version >= 5 else 4096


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
    record = (result + "\n").encode("ascii")
    require(len(record) <= manifest_limit(version))
    return record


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
    return 0o700 if name in ("f15-receiver", "f15-card") else 0o600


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
    version, files = schema(names - {MANIFEST})
    record = read(fd, MANIFEST, manifest_limit(version), installed)
    require(hashlib.sha256(record).hexdigest() == expected)
    data = {}
    remaining = MAX_BUNDLE
    for name in files:
        data[name] = read(fd, name, min(remaining, MAX_FILE), installed)
        remaining -= len(data[name])
    require(record == manifest(data) and stamp(os.fstat(fd)) == before)
    data[MANIFEST] = record
    return data


def selector(version, attempts):
    # One atomic record for both fields. A truncated pending record never
    # has the newline required for a clean, backwards-compatible selector.
    suffix = f" pending {attempts}" if attempts else ""
    return (version + suffix + "\n").encode("ascii")


def versions(app, staging=False):
    before = stamp(os.fstat(app))
    known = inventory(app, MAX_BUILDS + 2)
    if not staging and not known:
        # A previous removal can finish deleting the payload and selector
        # before the OS refuses the last rmdir. Never remove an unclaimed
        # empty directory. A verified install can reuse this private folder.
        return None, set(), 0
    if staging:
        require(".next" in known)
        known.remove(".next")
    attempts = 0
    if MARKER in known:
        known.remove(MARKER)
        current = read(app, MARKER, MARKER_LIMIT)
        match = re.fullmatch(rb"([0-9a-f]{64})(?: pending ([1-3]))?\n", current)
        require(match)
        active = match[1].decode("ascii")
        attempts = int(match[2] or 0)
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
    return active, known, attempts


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


def remove(parent, app, version, sole, attempts):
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
            current = read(app, MARKER, MARKER_LIMIT)
            require(current == selector(version, attempts))
            pending[MARKER] = current
            os.unlink(MARKER, dir_fd=app)
        os.rmdir(version, dir_fd=app)
        repair.pop_all()
    if sole:
        os.rmdir(APP, dir_fd=parent)


@contextmanager
def locked(parent_path, expected):
    require(os.geteuid() != 0 and os.geteuid() == os.getuid())
    require(re.fullmatch("[0-9a-f]{64}", expected))
    with root(parent_path) as (parent, chain):
        private(os.fstat(parent), 0o700)
        fcntl.flock(parent, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield parent, chain


def select_build(parent, app, previous, version, attempts, cleanup):
    """Commit a selector and its start count together, under the parent lock."""
    body = selector(version, attempts)
    write(app, ".next", body, cleanup)
    require(versions(app, staging=True) == previous)
    require(read(app, ".next", MARKER_LIMIT) == body)
    staged = stamp(lookup(app, ".next"))
    require(stamp(lookup(parent, APP)) == stamp(os.fstat(app)))
    # Detach destructive cleanup before publishing. Even pop_all() can fail
    # to allocate, and an error after rename must never delete the active build.
    uncommitted = cleanup.pop_all()
    try:
        os.replace(".next", MARKER, src_dir_fd=app, dst_dir_fd=app)
    except (OSError, KeyboardInterrupt):
        # If the outcome is uncertain, preserve both builds. Clean up only
        # while the original staged record is still present.
        if ".next" in os.listdir(app) and stamp(lookup(app, ".next")) == staged:
            uncommitted.close()
        raise
    os.fsync(app)


def interrupted_guard(app, active, attempts):
    """Recognize only a complete same-build start reservation or clean close."""
    before = stamp(lookup(app, ".next"))
    body = read(app, ".next", MARKER_LIMIT)
    require((attempts < MAX_STARTS and body == selector(active, attempts + 1))
            or (attempts > 0 and body == selector(active, 0))
            or (attempts > 1 and body == selector(active, attempts - 1)))
    return before


def verify_location(parent_path, chain, app):
    # Programs are launched by pathname, while our lock and reads refer to
    # open directories. Refuse a moved or replaced parent.
    with root(parent_path) as (live_parent, current_chain):
        require(current_chain == chain)
        private(os.fstat(live_parent), 0o700)
        require(os.path.samestat(lookup(live_parent, APP), os.fstat(app)))


def discard_staged(parent_path, chain, app, previous, before):
    require(versions(app, staging=True) == previous)
    verify_location(parent_path, chain, app)
    discard(app, ".next", before)
    os.fsync(app)
    require(versions(app) == previous)


def pending_switch(app, selection, expected, staged):
    active, known, attempts = selection
    require(active == expected and staged in known)
    before = stamp(lookup(app, ".next"))
    body = read(app, ".next", MARKER_LIMIT)
    # An install carries the strike count forward. Only a rollback
    # can stage a reset. Neither record should be applied here.
    require(body in (selector(staged, attempts), selector(staged, 0)))
    return before


def switch_status(parent_path, expected, requested):
    """Identify the active member of a reviewed pair without modifying either build."""
    require(requested != expected and re.fullmatch("[0-9a-f]{64}", requested))
    with locked(parent_path, expected) as (parent, chain), directory(parent, APP) as app:
        original = stamp(lookup(app, MARKER))
        staged = ".next" in inventory(app, MAX_BUILDS + 2)
        active, known, attempts = current = versions(app, staging=staged)
        require({expected, requested} <= known and active in (expected, requested))
        side = "BEFORE" if active == expected else "REQUESTED"
        if staged:
            before = pending_switch(app, current, expected, requested)
            side = "INTERRUPTED BEFORE"
        elif attempts == MAX_STARTS:
            side = "BLOCKED " + side
        # Report only a consistent observation, without consuming a start,
        # completing a switch, clearing a strike or printing either digest.
        require(versions(app, staging=staged) == current)
        require(stamp(lookup(app, MARKER)) == original)
        if staged:
            require(stamp(lookup(app, ".next")) == before)
        verify_location(parent_path, chain, app)
        return f"{side} {attempts}/{MAX_STARTS}"


def abort_switch(parent_path, expected, staged):
    """Cancel only an uncommitted install or rollback. Retain both builds and all strikes."""
    require(staged != expected and re.fullmatch("[0-9a-f]{64}", staged))
    with locked(parent_path, expected) as (parent, chain), directory(parent, APP) as app:
        previous = versions(app, staging=True)
        before = pending_switch(app, previous, expected, staged)
        discard_staged(parent_path, chain, app, previous, before)
    return "SWITCH_ABORTED"


@contextmanager
def supervised_start(parent_path, expected, *, prepare=None):
    """Run optional preparation under the same lock, then reserve a managed start."""
    with locked(parent_path, expected) as (parent, chain), directory(parent, APP) as app:
        active, known, attempts = previous = versions(app)
        require(active == expected and attempts < MAX_STARTS)
        if prepare is not None:
            # A preflight script or compiler reads installed files by path.
            # Hold the lock without charging a start until setup succeeds.
            def recheck():
                require(versions(app) == previous)
                verify_location(parent_path, chain, app)

            verify_location(parent_path, chain, app)
            prepare(recheck)
            verify_location(parent_path, chain, app)
        with ExitStack() as cleanup:
            select_build(parent, app, previous, expected, attempts + 1, cleanup)
        pending = (active, known, attempts + 1)
        require(versions(app) == pending)
        verify_location(parent_path, chain, app)
        image_published = None

        def healthy_close(published=True):
            """Record a verified clean close. Only a published image clears prior failures."""
            nonlocal image_published
            require(image_published is None and isinstance(published, bool))
            image_published = published

        # A supervised process may outlive this interpreter. Keep the flock
        # on the very same open directory until the child has also exited.
        healthy_close.lock_fd = parent
        # Exiting via any exception, including after healthy_close(), keeps
        # this attempt on disk. A killed process leaves exactly the same state.
        yield healthy_close
        require(image_published is not None)
        verify_location(parent_path, chain, app)
        remaining = 0 if image_published else attempts
        with ExitStack() as cleanup:
            select_build(parent, app, pending, expected, remaining, cleanup)
        require(versions(app) == (active, known, remaining))
        verify_location(parent_path, chain, app)


def manage(command, parent_path, expected, source=None, *, expected_active=None):
    """Optionally require the reviewed predecessor before switching an installation."""
    require(command in ("install", "verify", "rollback", "remove", "status", "recover"))
    if expected_active is not None:
        require(command == "install" and isinstance(expected_active, str))
        require(re.fullmatch("[0-9a-f]{64}", expected_active) and expected_active != expected)
    with locked(parent_path, expected) as (parent, chain), ExitStack() as opened, ExitStack() as cleanup:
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
        # A killed writer may leave a staged record. Only explicit inspection
        # or recovery can consider it, never a launch or a version switch.
        staged = command in ("status", "recover") and ".next" in inventory(app, MAX_BUILDS + 2)
        active, known, attempts = versions(app, staging=staged) if exists else (None, set(), 0)
        # Compare under the lock after verifying every retained build and
        # before either staging files or treating the selection as a no-op.
        require(expected_active is None or active == expected_active)
        if command == "remove":
            if expected not in known:
                return "ABSENT"
            require(active != expected or len(known) == 1)
            remove(parent, app, expected, len(known) == 1, attempts)
            return "REMOVED"
        if command in ("verify", "status", "recover"):
            require(active == expected)
            if staged:
                before = interrupted_guard(app, active, attempts)
                if command == "status":
                    return f"INTERRUPTED {attempts}/{MAX_STARTS}"
                discard_staged(parent_path, chain, app, (active, known, attempts), before)
            if command == "status":
                state = "BLOCKED" if attempts == MAX_STARTS else "READY"
                return f"{state} {attempts}/{MAX_STARTS}"
            if command == "recover":
                if attempts:
                    select_build(parent, app, (active, known, attempts), expected, 0, cleanup)
                return "RECOVERED"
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
            os.fsync(stage)
            os.fsync(app)
            os.fsync(parent)
        previous = (active, known | {expected}, attempts)
        select_build(parent, app, previous, expected, 0 if command == "rollback" else attempts, cleanup)
        return "ACTIVE"


def main(args):
    try:
        if len(args) == 4 and args[0] == "install":
            status = manage(args[0], args[1], args[3], args[2])
        elif len(args) == 4 and args[0] == "abort-switch":
            status = abort_switch(*args[1:])
        elif len(args) == 4 and args[0] == "switch-status":
            status = switch_status(*args[1:])
        else:
            require(len(args) == 3 and args[0] in ("verify", "rollback", "remove", "status", "recover"))
            status = manage(*args)
    except (OSError, ValueError, OverflowError, MemoryError, KeyboardInterrupt):
        print("REFUSED check the command, reviewed digest and private local folders")
        return 2
    print(status)
    return 2 if status.startswith(("BLOCKED ", "INTERRUPTED ", "BEFORE ")) else 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
