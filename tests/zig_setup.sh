#!/usr/bin/env bash
# CI only. Each toolchain has a separate digest, signed filename and size.
set -euo pipefail
cd "$RUNNER_TEMP"
case "$RUNNER_OS/$RUNNER_ARCH" in
  macOS/X64) platform=macos; length=55800460 ;;
  Linux/X64) platform=linux; length=53733924 ;;
  *) echo "Unsupported CI compiler platform" >&2; exit 1 ;;
esac
target="zig-x86_64-$platform-0.15.2"
archive="$target.tar.xz"
mirrors=(https://pkg.hexops.org/zig https://zigmirror.hryx.net/zig https://zig.squirl.dev)
start=$((RANDOM % 3))
fetch() {
  curl -q --proto '=https' --proto-redir '=https' --fail --silent --show-error \
    --location --connect-timeout 8 --max-time "$2" --max-filesize "$3" \
    -o "$1" "$mirror/$1?source=f15-hud-ci"
}
for attempt in 0 1 2 3; do
  if (( attempt == 3 )); then
    mirror=https://ziglang.org/download/0.15.2
  else
    mirror=${mirrors[$(((start + attempt) % 3))]}
  fi
  if fetch "$archive.minisig" 15 4096 && fetch "$archive" 75 "$length"; then
    node "$GITHUB_WORKSPACE/tests/zig_archive.cjs" | tar -xJf -
    echo "$RUNNER_TEMP/$target" >> "$GITHUB_PATH"
    exit 0
  fi
done
echo "Unable to download the pinned Zig release." >&2
exit 1
