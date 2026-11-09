#!/usr/bin/env bash
# Builds the RPM from the current commit and copies it to build/rpm.
# Works in a temporary directory so no local paths end up in the binary.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
spec="$root/packaging/clipwin.spec"
version="$(rpmspec -q --qf '%{version}\n' "$spec" | head -1)"
top="$(mktemp -d)"
trap 'rm -rf "$top"' EXIT

mkdir -p "$top/SOURCES" "$root/build/rpm"
git -C "$root" archive --prefix="clipwin-$version/" -o "$top/SOURCES/clipwin-$version.tar.gz" HEAD
rpmbuild -bb --define "_topdir $top" "$spec"
cp "$top"/RPMS/*/clipwin-*.rpm "$root/build/rpm/"
ls "$root"/build/rpm/*.rpm
