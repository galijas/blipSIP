#!/usr/bin/env bash
# Makes the .deb from an existing build folder.
#   packaging/deb.sh <build folder> <output folder>
set -euo pipefail
build="$(realpath "$1")"; mkdir -p "$2"; out="$(realpath "$2")"
work="$build/deb"; rm -rf "$work"; mkdir -p "$work"
(cd "$build" && cpack -G DEB -B "$work/cpack")
deb="$(ls "$work"/cpack/*.deb)"
# Ubuntu 24.04 calls some Qt packages "...t64", newer releases don't. Accept either.
dpkg-deb -R "$deb" "$work/root"
sed -Ei '/^Depends:/s/(libqt6[a-z]+6)(t64)?( \([^)]*\))/\1\3 | \1t64\3/g' "$work/root/DEBIAN/control"
dpkg-deb --root-owner-group -b "$work/root" "$out/$(basename "$deb")"
