FROM debian:bookworm-slim@sha256:8fc23199a66929a35c183c2592c022cd5a99f07fd512fc0e1b9cee4b7329fe2c
ENV DEBIAN_FRONTEND=noninteractive
RUN dpkg --add-architecture armhf && dpkg --add-architecture armel && apt-get -o Acquire::Retries=2 -o APT::Update::Error-Mode=any update && \
    apt-get -o Acquire::Retries=2 install --no-install-recommends -y \
        qemu-system-arm python3 e2fsprogs kmod && \
    cd /tmp && \
    kernel=$(apt-cache depends linux-image-armmp:armhf | awk '/Depends: linux-image-.*-armmp/{sub(/:.*/, "", $2); print $2; exit}') && \
    test -n "$kernel" && apt-get -o Acquire::Retries=2 download "$kernel:armhf" libc6:armel libgcc-s1:armel \
        python3.11-minimal:armel libpython3.11-minimal:armel libpython3.11-stdlib:armel \
        libssl3:armel libexpat1:armel zlib1g:armel libffi8:armel libbz2-1.0:armel liblzma5:armel && \
    dpkg-deb -x linux-image-*-armmp_*_armhf.deb /opt/guest && \
    for pkg in *_armel.deb; do dpkg-deb -x "$pkg" /opt/armel || exit 1; done && \
    kver=$(basename /opt/guest/lib/modules/*) && \
    depmod -b /opt/guest "$kver" && \
    grep -E '^CONFIG_(VIRTIO_BLK|VIRTIO_MMIO|EXT4_FS|AEABI|VFP|DEVTMPFS|BLK_DEV_INITRD)=' /opt/guest/boot/config-* && \
    ls -lh /opt/guest/boot/ /opt/armel/lib/arm-linux-gnueabi/libc.so.6 && \
    qemu-system-arm --version && \
    rm -f /tmp/*.deb && rm -rf /var/lib/apt/lists/*
ENV PATH="/usr/sbin:/usr/bin:/sbin:/bin"
WORKDIR /scratch
USER 65534:65534
