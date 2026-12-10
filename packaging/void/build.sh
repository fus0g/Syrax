#!/bin/sh
# SPDX-License-Identifier: MIT
# Makes the Void Linux .xbps from the release tarball. Run on Void:  packaging/void/build.sh <tarball> <outdir>
set -e
tarball="$(readlink -f "$1")"; out="$(readlink -f "$2")"
version="$(basename "$tarball" | sed 's/^syrax-\([0-9.]*\)-linux.*/\1/')"
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT
tar -xJf "$tarball" -C "$w"
mkdir -p "$w/root/usr"
cp -a "$w/syrax-$version/bin" "$w/syrax-$version/lib" "$w/syrax-$version/share" "$w/root/usr/"
# Void's libffi is older than the one the bundled Wayland library wants, so this package uses Void's own libraries.
rm -rf "$w/root/usr/lib/syrax/"libwayland-*.so* "$w/root/usr/lib/syrax/"libxkbcommon.so*
echo void > "$w/root/usr/share/syrax/INSTALL_FORMAT"
cd "$out"
xbps-create -A "$(xbps-uhelper arch)" -n "syrax-${version}_1" -s "Offline LaTeX editor with live PDF preview" \
  -l "MIT" -H "https://github.com/fus0g/syrax" -D "vulkan-loader>=0 wayland>=0 libxkbcommon>=0" "$w/root"
