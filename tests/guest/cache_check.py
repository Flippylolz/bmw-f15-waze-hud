"""Exercise the disposable disk without a listener, VM or device access."""
from contextlib import contextmanager
import os
from pathlib import Path
import runpy
import selectors
import socket
import struct
import tempfile

Disk = runpy.run_path(str(Path(__file__).with_name("cache_disk.py")))["VolatileDisk"]
TAG = b"F15-DISPOSABLE-ARM-LAB-v1\0"
START, SAVED, LOST = (word * 512 for word in (b"F15:A:00", b"F15:S:19", b"F15:W:23"))
TOKEN = b"test-123"


def refused(call, *args):
    try:
        call(*args)
    except RuntimeError:
        return
    raise AssertionError("Invalid disk exchange accepted")


def header(kind, offset=0, size=0, flags=0, magic=0x25609513):
    return struct.pack(">IHH8sQI", magic, flags, kind, TOKEN, offset, size)


class Peer:
    """Supply one fragment at a time through the same selector as the guest."""

    def __init__(self, disk, client, reader):
        self.disk, self.client, self.reader = disk, client, reader

    def step(self):
        events = self.reader.select(2)
        assert len(events) == 1 and events[0][0].data is self.disk
        self.disk.poll(self.reader)

    def feed(self, part):
        self.client.sendall(part)
        self.step()
        while not self.disk.output and self.reader.select(0):
            self.step()  # A stream may split even one short write.

    def receive(self, expected):
        while self.disk.output:
            before = len(self.disk.output)
            self.step()
            sent = before - len(self.disk.output)
            while sent:
                part = self.client.recv(sent)
                assert part and expected.startswith(part)
                expected = expected[len(part):]
                sent -= len(part)
        assert not expected

    def exchange(self, kind, offset=0, data=b""):
        request = header(kind, offset, len(data))
        self.feed(request[:1])
        self.feed(request[1:19])
        assert not self.disk.output
        self.feed(request[19:])
        if kind == 1:
            self.feed(data[:17])
            assert not self.disk.output
            for i in range(17, len(data), 4096):
                self.feed(data[i:i+4096])
        self.receive(struct.pack(">II8s", 0x67446698, 0, TOKEN) + (data if kind == 0 else b""))


@contextmanager
def session():
    with tempfile.NamedTemporaryFile(buffering=0) as image, selectors.DefaultSelector() as reader:
        image.truncate(Disk.BYTES)
        disk = Disk()
        refused(disk.attach, image)  # Correct size without the disposable marker.
        image.write(TAG)
        stream, client = socket.socketpair(socket.AF_UNIX, socket.SOCK_STREAM)
        with client, disk.resources:
            disk.stream = disk.resources.enter_context(stream)
            disk.attach(image)
            stream.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 8192)
            stream.setblocking(False)
            client.settimeout(2)
            reader.register(stream, selectors.EVENT_WRITE, disk)
            peer = Peer(disk, client, reader)
            peer.receive(struct.pack(">8sQQI124x", b"NBDMAGIC", 0x00420281861253, 192 << 20, 5))
            yield peer
        disk.close()
        assert stream.fileno() == -1 and disk.shadow.closed
    assert not Path(image.name).exists()


def controls():
    for mode in ("cut", "missing", "extra", "fragmented", "overwritten"):
        with session() as peer:
            disk = peer.disk
            peer.exchange(1, 4096, START * 3)
            peer.exchange(3)
            peer.exchange(1, 4096, SAVED)
            peer.exchange(3)
            if mode == "overwritten":
                peer.exchange(1, 4096, START)
                peer.exchange(3)
            if mode == "fragmented":
                peer.exchange(1, 8192, LOST[:-512])
                peer.exchange(1, 12288, LOST[-512:])
            elif mode != "missing":
                peer.exchange(1, 8192, LOST)
            if mode == "extra":
                peer.exchange(1, 12288, b"x" * 512)
            peer.exchange(0, 0, TAG.ljust(512, b"\0"))
            if mode == "cut":
                peer.exchange(0, 4096, (SAVED + LOST + START).ljust(128 * 1024, b"\0"))
                assert os.pread(disk.fd, 8192, 4096) == SAVED + START
            refused(disk.audit, True, False)
            disk.fence()
            refused(disk.audit, False, False)
            if mode != "cut":
                refused(disk.audit, True, False)
                continue
            assert disk.audit(True, False) == (8, 8)
            refused(disk.fence)
            refused(disk.poll, peer.reader)
            disk.close()
            assert os.pread(disk.fd, 8192, 4096) == SAVED + START


def boundaries():
    end = Disk.BYTES - 512
    for request in (header(0), header(0, 1, 512), header(1, 0, 511), header(0, end, 1024),
                    header(1, 0, (8 << 20) + 512), header(3, 512), header(3, 0, 512),
                    header(2), header(4), header(1, 0, 512, flags=1), header(3, magic=0)):
        with session() as peer:
            refused(peer.feed, request)
            assert not peer.disk.output and not peer.disk.pending
    for mode in ("clean", "dirty", "queued", "partial", "disconnect"):
        with session() as peer:
            disk = peer.disk
            peer.exchange(1, end, b"a" * 512)
            peer.exchange(3)
            peer.exchange(0, end, b"a" * 512)
            if mode in ("clean", "dirty"):
                peer.exchange(1, end, b"c" * 512)
                peer.exchange(0, end, b"c" * 512)
                last = (b"a" if mode == "clean" else b"b") * 512
                peer.exchange(1, end, last)
                peer.exchange(0, end, last)
                assert os.pread(disk.fd, 512, end) == b"a" * 512
                disk.fence()
                assert disk.audit(False, False) == (1, int(mode == "dirty"))
                if mode == "clean":
                    assert disk.audit(False, True) == (1, 0)
                else:
                    refused(disk.audit, False, True)
            elif mode == "queued":
                peer.client.sendall(header(3))
                refused(disk.fence)
            else:
                if mode == "partial":
                    peer.feed(header(1, end, 512))
                    peer.feed(b"unfinished")
                    refused(disk.fence)
                peer.client.close()
                refused(disk.fence)
                refused(peer.step)


if __name__ == "__main__":
    controls()
    boundaries()
    print("Volatile disk controls passed for fragmented I/O, flush, loss, refusal and cleanup.")
