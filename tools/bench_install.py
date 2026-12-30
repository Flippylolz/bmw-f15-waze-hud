"""Install a reviewed, local Mac bench build. No execution or vehicle transport."""
from contextlib import ExitStack, contextmanager
import ctypes
import fcntl
import hashlib
import json
import os
from pathlib import Path
import re
import secrets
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
ROLLBACK = ".rollback"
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


def versions(app, staging=False, *, rollback=False):
    before = stamp(os.fstat(app))
    known = inventory(app, MAX_BUILDS + 2 + int(rollback))
    if rollback:
        require(ROLLBACK in known and MARKER in known)
        known.remove(ROLLBACK)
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


def repair_removal(app, name, version, fd, pending):
    # A signal can arrive after rmdir has committed. Never point current at a
    # deleted generation, or write into a directory that replaced it.
    try:
        linked = lookup(app, name)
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


def erase(parent, retired, app, version, sole, attempts):
    # Journal each verified file before unlink. An interrupt may arrive just
    # after the OS deletes it, before Python reaches the next statement.
    entry = version if sole else retired
    with directory(app, entry) as fd, ExitStack() as repair:
        data = payload(fd, version)
        pending = {}
        repair.callback(repair_removal, app, entry, version, fd, pending)
        for name, body in data.items():
            require(read(fd, name, len(body)) == body)
            pending[name] = body
            os.unlink(name, dir_fd=fd)
        if sole:
            current = read(app, MARKER, MARKER_LIMIT)
            require(current == selector(version, attempts))
            pending[MARKER] = current
            os.unlink(MARKER, dir_fd=app)
        os.rmdir(entry, dir_fd=app)
        repair.pop_all()
    if sole:
        require(os.path.samestat(lookup(parent, retired), os.fstat(app)))
        os.rmdir(retired, dir_fd=parent)


def undo_removal(parent, retired, original, folder, version, sole, attempts):
    """A handled failure may return only a complete, verified generation."""
    if retired not in os.listdir(parent):
        return
    with directory(parent, retired) as fd:
        require(os.path.samestat(os.fstat(fd), original))
        if sole:
            state = versions(fd)
            if state == (None, set(), 0):
                # The last generation is gone. Retire only our own empty
                # container. Reattaching an empty app would block a reinstall.
                require(os.path.samestat(lookup(parent, retired), original))
                os.rmdir(retired, dir_fd=parent)
                os.fsync(parent)
                return
            require(state == (version, {version}, attempts))
        else:
            require(os.path.samestat(lookup(parent, APP), os.fstat(folder)))
            payload(fd, version)
        publish(parent, retired, folder, APP if sole else version)
        os.fsync(folder)
        os.fsync(parent)


def remove(parent, app, version, sole, attempts):
    # Detach the last installation, or just the inactive version, in one
    # move. Even a hard exit midway through erasure cannot expose a partial
    # payload to the selected build's verifier.
    retired = ".f15-removing-" + secrets.token_hex(16)
    folder, name = (parent, APP) if sole else (app, version)
    original = lookup(folder, name)
    with ExitStack() as undo:
        undo.callback(undo_removal, parent, retired, original, folder, version, sole, attempts)
        publish(folder, name, parent, retired)
        require(os.path.samestat(lookup(parent, retired), original))
        os.fsync(folder)
        os.fsync(parent)
        erase(parent, retired, app if sole else parent, version, sole, attempts)
        undo.pop_all()
    os.fsync(parent)


@contextmanager
def locked(parent_path, expected):
    require(os.geteuid() != 0 and os.geteuid() == os.getuid())
    require(re.fullmatch("[0-9a-f]{64}", expected))
    with root(parent_path) as (parent, chain):
        private(os.fstat(parent), 0o700)
        fcntl.flock(parent, fcntl.LOCK_EX | fcntl.LOCK_NB)
        yield parent, chain


def publish(parent, temporary, target, name):
    """Atomic no-replace rename of one complete private item on a local volume."""
    # Unlike os.rename, these APIs refuse an unexpected destination even
    # between checking its absence and moving the staged item into place.
    # Darwin RENAME_EXCL and Linux RENAME_NOREPLACE use different flags.
    abi = {"darwin": ("renameatx_np", 4), "linux": ("renameat2", 1)}.get(sys.platform)
    require(abi)
    symbol, flags = abi
    move = getattr(ctypes.CDLL(None, use_errno=True), symbol, None)
    require(move is not None)
    move.argtypes = [ctypes.c_int, ctypes.c_char_p, ctypes.c_int, ctypes.c_char_p, ctypes.c_uint]
    move.restype = ctypes.c_int
    if move(parent, os.fsencode(temporary), target, os.fsencode(name), flags):
        raise OSError(ctypes.get_errno(), "Cannot publish staged item")


def temporary_name():
    # A previous process may have died without closing its cleanup stack.
    # Never resume, enumerate as a build, or reap someone else's staging.
    return ".f15-preparing-" + secrets.token_hex(16)


def discard_marker(parent, temporary, app, original, body):
    """Remove only our unpublished marker, even if the move just committed."""
    where, key = (parent, temporary) if temporary in os.listdir(parent) else (app, ".next")
    current = stamp(lookup(where, key))
    # A rename may change ctime. Check every other field and all bytes.
    require(current[:-1] == original[:-1] and read(where, key, MARKER_LIMIT) == body)
    discard(where, key, current)


def prepare_directory(parent, opened, cleanup):
    temporary = temporary_name()
    os.mkdir(temporary, 0o700, dir_fd=parent)
    fd = opened.enter_context(directory(parent, temporary))

    def remove_empty():
        require(os.path.samestat(lookup(parent, temporary), os.fstat(fd)))
        os.rmdir(temporary, dir_fd=parent)

    cleanup.callback(remove_empty)
    return temporary, fd


def cancel_copy(parent, temporary, stage, app, version, active, attempts, pending):
    """Isolate a promoted candidate again before undoing any file writes."""
    if temporary not in os.listdir(parent):
        require(os.path.samestat(lookup(app, version), os.fstat(stage)))
        require(".next" not in os.listdir(app))
        if active is not None:
            require(read(app, MARKER, MARKER_LIMIT) == selector(active, attempts))
        else:
            require(MARKER not in os.listdir(app))
        payload(stage, version)
        publish(app, version, parent, temporary)
        os.fsync(app)
        os.fsync(parent)
    require(os.path.samestat(lookup(parent, temporary), os.fstat(stage)))
    pending.close()


def prepare_payload(parent, app, version, data, active, attempts, opened, cleanup):
    with ExitStack() as private_copy:
        temporary, stage = prepare_directory(parent, opened, private_copy)
        for name, body in data.items():
            write(stage, name, body, private_copy)
        require(payload(stage, version) == data)
        os.fsync(stage)
        require(os.path.samestat(lookup(parent, temporary), os.fstat(stage)))
        # A signal can arrive *inside* the rename. Arm the isolation check
        # first. Never unwind file deletion callbacks in the retained tree.
        cleanup.callback(cancel_copy, parent, temporary, stage, app, version,
                         active, attempts, private_copy.pop_all())
    publish(parent, temporary, app, version)
    os.fsync(app)
    os.fsync(parent)


def prepare_marker(parent, app, body, cleanup):
    # A short write or a killed writer must never create a partial .next.
    temporary = temporary_name()
    with ExitStack() as initial:
        write(parent, temporary, body, initial)
        original = stamp(lookup(parent, temporary))
        require(read(parent, temporary, MARKER_LIMIT) == body)
        initial.pop_all()
    cleanup.callback(discard_marker, parent, temporary, app, original, body)
    publish(parent, temporary, app, ".next")
    require(stamp(lookup(app, ".next"))[:2] == original[:2])


def select_build(parent, app, previous, version, attempts, cleanup, *, app_name=APP):
    """Commit a selector and its start count together, under the parent lock."""
    body = selector(version, attempts)
    prepare_marker(parent, app, body, cleanup)
    require(versions(app, staging=True) == previous)
    require(read(app, ".next", MARKER_LIMIT) == body)
    staged = stamp(lookup(app, ".next"))
    require(stamp(lookup(parent, app_name)) == stamp(os.fstat(app)))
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


def rollback_state(app, expected, fallback):
    """Recognize only a guard, a dedicated rollback draft, or both during handoff."""
    names = inventory(app, MAX_BUILDS + 3)
    guard, rescue = ".next" in names, ROLLBACK in names
    require(guard or rescue)
    previous = versions(app, staging=guard, rollback=rescue)
    active, known, attempts = previous
    require(active == expected and fallback in known)
    current = stamp(lookup(app, MARKER))
    pending = interrupted_guard(app, active, attempts) if guard else None
    prepared = None
    if rescue:
        prepared = stamp(lookup(app, ROLLBACK))
        require(read(app, ROLLBACK, MARKER_LIMIT) == selector(fallback, 0))
    return previous, current, pending, prepared


def switch_status(parent_path, expected, requested):
    """Identify the active member of a reviewed pair without modifying either build."""
    require(requested != expected and re.fullmatch("[0-9a-f]{64}", requested))
    with locked(parent_path, expected) as (parent, chain), directory(parent, APP) as app:
        names = inventory(app, MAX_BUILDS + 3)
        if ROLLBACK in names:
            observation = rollback_state(app, expected, requested)
            require(rollback_state(app, expected, requested) == observation)
            verify_location(parent_path, chain, app)
            return f"INTERRUPTED ROLLBACK {observation[0][2]}/{MAX_STARTS}"
        original = stamp(lookup(app, MARKER))
        staged = ".next" in names
        active, known, attempts = current = versions(app, staging=staged)
        require(expected in known and active in (expected, requested))
        side = "BEFORE" if active == expected else "REQUESTED"
        if staged:
            before = pending_switch(app, current, expected, requested)
            side = "INTERRUPTED BEFORE"
        else:
            if requested not in known:
                side = "BEFORE MISSING"
            if attempts == MAX_STARTS:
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


def rollback_interrupted(parent_path, expected_active, fallback):
    """Select an intact fallback without ever rearming the interrupted build."""
    require(isinstance(fallback, str) and re.fullmatch("[0-9a-f]{64}", fallback))
    require(fallback != expected_active)
    with locked(parent_path, expected_active) as (parent, chain), directory(parent, APP) as app:
        def inspect():
            verify_location(parent_path, chain, app)
            return rollback_state(app, expected_active, fallback)

        previous, current, pending, prepared = inspect()
        if prepared is None:
            # An ordinary upgrade can stage a clean selector, too. Never accept
            # such a .next as proof of this operation. Keep the guard until the
            # separate rollback record is durable in the application directory.
            os.fsync(app)
            temporary = temporary_name()
            wanted = selector(fallback, 0)
            with ExitStack() as initial:
                write(parent, temporary, wanted, initial)
                original = stamp(lookup(parent, temporary))
                require(read(parent, temporary, MARKER_LIMIT) == wanted)
                require(inspect() == (previous, current, pending, None))
                require(stamp(lookup(parent, temporary)) == original)
                # A crash can strand a private sibling, never a cleanup callback
                # that removes a committed rollback decision.
                initial.pop_all()
                publish(parent, temporary, app, ROLLBACK)
            prepared = stamp(lookup(app, ROLLBACK))
            require(prepared[:-1] == original[:-1])

        os.fsync(app)
        os.fsync(parent)
        require(inspect() == (previous, current, pending, prepared))
        if pending is not None:
            discard(app, ".next", pending)
            os.fsync(app)
            require(inspect() == (previous, current, None, prepared))
        os.replace(ROLLBACK, MARKER, src_dir_fd=app, dst_dir_fd=app)
        os.fsync(app)
        verify_location(parent_path, chain, app)
        require(versions(app) == (fallback, previous[1], 0))
    return "ACTIVE"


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
        require((command == "install" or (command == "rollback" and source is None))
                and isinstance(expected_active, str))
        require(re.fullmatch("[0-9a-f]{64}", expected_active) and expected_active != expected)
    with locked(parent_path, expected) as (parent, chain), ExitStack() as opened, ExitStack() as cleanup:
        if command == "install":
            with root(source) as (package, origin):
                require(origin[-1] not in chain and chain[-1] not in origin)
                data = payload(package, expected, installed=False)

        exists = APP in os.listdir(parent)
        if exists:
            app = opened.enter_context(directory(parent, APP))
            # Only explicit inspection and recovery may see a pending marker.
            staged = command in ("status", "recover") and ".next" in inventory(app, MAX_BUILDS + 2)
            active, known, attempts = versions(app, staging=staged)
        else:
            if command == "remove":
                return "ABSENT"
            require(command == "install" and expected_active is None)
            active, known, attempts = None, set(), 0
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

        # A first installation has no old selector to recover. Prepare the
        # whole app privately, then publish the complete directory at once.
        app_name = APP
        if active is None:
            require(command == "install")
            empty = app if exists else None
            app_name, app = prepare_directory(parent, opened, cleanup)

        # An interrupted upgrade leaves only an isolated partial copy. A
        # retained digest directory must always contain a complete payload.
        if expected not in known:
            require(command == "install" and len(known) < MAX_BUILDS)
            prepare_payload(parent, app, expected, data, active, attempts, opened, cleanup)
        previous = (active, known | {expected}, attempts)
        select_build(parent, app, previous, expected, 0 if command == "rollback" else attempts,
                     cleanup, app_name=app_name)
        if active is None:
            require(versions(app) == (expected, {expected}, 0))
            require(os.path.samestat(lookup(parent, app_name), os.fstat(app)))
            if empty is None:
                publish(parent, app_name, parent, APP)
            else:
                # Only a verified empty private root from an earlier removal
                # can be replaced. The OS also refuses a non-empty directory.
                verify_location(parent_path, chain, empty)
                require(not os.listdir(empty))
                os.rename(app_name, APP, src_dir_fd=parent, dst_dir_fd=parent)
            os.fsync(parent)
        verify_location(parent_path, chain, app)
        return "ACTIVE"


def main(args):
    try:
        if len(args) == 4 and args[0] == "install":
            status = manage(args[0], args[1], args[3], args[2])
        elif len(args) == 4 and args[0] == "abort-switch":
            status = abort_switch(*args[1:])
        elif len(args) == 4 and args[0] == "switch-status":
            status = switch_status(*args[1:])
        elif len(args) == 4 and args[0] == "rollback-interrupted":
            status = rollback_interrupted(*args[1:])
        elif len(args) == 4 and args[0] == "rollback-from":
            status = manage("rollback", args[1], args[3], expected_active=args[2])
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
