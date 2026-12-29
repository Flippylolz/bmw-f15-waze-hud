"""Local virtual disk for one isolated Arm Linux test VM.

Implement a small, single-client subset of the NBD protocol over an AF_UNIX
socket. Only acknowledged FLUSH operations commit writes to the synthetic
backing image. No device access, TCP, firmware, host shares or QNX code.
Specification: https://github.com/NetworkBlockDevice/nbd/blob/master/doc/proto.md
"""
from contextlib import ExitStack
import mmap
import os
from pathlib import Path
import selectors
import socket
import stat
import struct


def ensure(ok, why):
    if not ok:
        raise RuntimeError(why)


class VolatileDisk:
    """One bounded request at a time. Drive it from the serial event loop."""

    BYTES = 192 << 20
    SECTOR = 512
    MAX_IO = 8 << 20
    HEADER = struct.Struct(">IHH8sQI")
    # Oldstyle, an unnamed export, HAS_FLAGS and SEND_FLUSH only.
    HELLO = struct.pack(">8sQQI124x", b"NBDMAGIC", 0x00420281861253, BYTES, 5)
    START = b"F15:A:00" * 64
    DURABLE = b"F15:S:19" * 64
    UNSAVED = b"F15:W:23" * 64

    def __init__(self):
        self.resources = ExitStack()
        self.pending = set()
        self.saved = set()
        self.writes = self.reads = self.flushes = 0
        self.request = bytearray()
        self.size = self.HEADER.size
        self.output = memoryview(self.HELLO)
        self.stream = None
        self.ready = False
        self.sealed = False

    def start(self):
        try:
            ensure(Path.cwd() == Path("/scratch") and os.getuid() == 65534, "isolated scratch space required")
            ensure(not Path("trial.img").is_symlink(), "invalid synthetic image")
            disk = self.resources.enter_context(open("trial.img", "r+b", buffering=0))
            self.attach(disk)
            endpoint = self.resources.enter_context(socket.socket(socket.AF_UNIX, socket.SOCK_STREAM))
            endpoint.setblocking(False)
            endpoint.bind("block.sock")
            self.resources.callback(os.unlink, "block.sock")
            endpoint.listen(1)
            self.endpoint = endpoint
        except BaseException:
            self.close()
            raise

    def attach(self, disk):
        info = os.fstat(disk.fileno())
        ensure(stat.S_ISREG(info.st_mode) and info.st_nlink == 1 and
               info.st_size == self.BYTES and os.pread(disk.fileno(), 26, 0) == b"F15-DISPOSABLE-ARM-LAB-v1\0",
               "isolated image required")
        self.fd = disk.fileno()
        self.shadow = self.resources.enter_context(mmap.mmap(self.fd, self.BYTES, access=mmap.ACCESS_COPY))

    def close(self):
        self.resources.close()

    def commit(self):
        for index in sorted(self.pending):
            offset = index * self.SECTOR
            page = self.shadow[offset:offset+self.SECTOR]
            if page == self.DURABLE and os.pread(self.fd, self.SECTOR, offset) == self.START:
                self.saved.add(index)
            ensure(os.pwrite(self.fd, page, offset) == self.SECTOR, "short test image commit")
        os.fsync(self.fd)
        self.pending.clear()
        self.flushes += 1

    def dispatch(self):
        ensure(not self.sealed and not self.output and len(self.request) == self.size, "invalid state")
        magic, flags, kind, token, where, count = self.HEADER.unpack_from(self.request)
        ensure(magic == 0x25609513 and flags == 0 and kind in (0, 1, 3), "unhandled request")
        result = b""
        if kind == 3:
            ensure(where == count == 0, "invalid flush")
            self.commit()
        else:
            ensure(0 < count <= self.MAX_IO and where + count <= self.BYTES and
                   where % self.SECTOR == count % self.SECTOR == 0, "invalid range")
            if kind == 1:
                if self.size == self.HEADER.size:
                    self.size += count
                    return
                self.shadow[where:where+count] = self.request[self.HEADER.size:]
                self.pending.update(range(where // self.SECTOR, (where + count) // self.SECTOR))
                self.writes += 1
            else:
                result = self.shadow[where:where+count]
                self.reads += 1
        self.output = memoryview(struct.pack(">II8s", 0x67446698, 0, token) + result)
        self.request.clear()
        self.size = self.HEADER.size

    def poll(self, reader):
        ensure(not self.sealed, "closed disk")
        if self.stream is None:
            stream, _ = self.endpoint.accept()
            self.stream = self.resources.enter_context(stream)
            reader.unregister(self.endpoint)
            self.endpoint.close()
            stream.setblocking(False)
            reader.register(stream, selectors.EVENT_WRITE, self)
            return
        if self.output:
            n = self.stream.send(self.output)
            ensure(n > 0, "short test image reply")
            self.output = self.output[n:]
            if not self.output:
                self.ready = True
                reader.modify(self.stream, selectors.EVENT_READ, self)
            return
        part = self.stream.recv(min(65536, self.size - len(self.request)))
        ensure(part, "early test disk disconnect")
        self.request.extend(part)
        if len(self.request) == self.size:
            self.dispatch()
            if self.output:
                reader.modify(self.stream, selectors.EVENT_WRITE, self)

    def fence(self):
        ensure(self.ready and not self.sealed and not self.output and not self.request and
               self.reads and self.writes and self.flushes, "incomplete test disk exchange")
        try:
            self.stream.recv(1, socket.MSG_PEEK)
        except BlockingIOError:
            self.sealed = True
            return
        raise RuntimeError("unread request or early test disk disconnect")

    def audit(self, first, final):
        ensure(self.sealed, "missing cut boundary")
        lost = set()
        changed = 0
        for index in self.pending:
            offset = index * self.SECTOR
            written = self.shadow[offset:offset+self.SECTOR]
            kept = os.pread(self.fd, self.SECTOR, offset)
            ensure(len(kept) == self.SECTOR, "short readback")
            if written != kept:
                changed += 1
                if written == self.UNSAVED and kept == self.START:
                    lost.add(index)
        if first:
            # One saved and one lost contiguous 4 KiB control. Every other
            # modified sector must match stable storage at the first cut.
            ensure(len(self.saved) == len(lost) == changed == 8 and self.saved.isdisjoint(lost),
                   "cache controls inconclusive")
            for indexes in (self.saved, lost):
                ensure(max(indexes) - min(indexes) == 7, "fragmented control")
            for index in self.saved:
                ensure(os.pread(self.fd, self.SECTOR, index * self.SECTOR) == self.DURABLE,
                       "synchronized control changed")
        else:
            ensure(not self.saved and not lost, "unrelated control write")
        if final:
            ensure(changed == 0, "unsaved data after clean unmount")
        return len(self.pending), changed
