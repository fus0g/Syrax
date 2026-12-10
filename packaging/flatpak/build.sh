#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Wraps the release tarball in a Flatpak bundle:  packaging/flatpak/build.sh <tarball> <outdir>
# Needs flatpak with org.freedesktop.Platform and org.freedesktop.Sdk of $RUNTIME_VERSION installed.
#
# Syrax has to run the host's poppler, hunspell and git, so the launcher starts Syrax ON THE HOST
# (flatpak-spawn --host). The Flatpak is therefore a delivery format, not a sandbox; the host needs glibc >= 2.38.
set -euo pipefail
TARBALL="$(realpath "$1")"; OUT="$(realpath "$2")"
APP=io.github.fus0g.Syrax
RUNTIME_VERSION="${RUNTIME_VERSION:-25.08}"
VERSION="$(basename "$TARBALL" | sed 's/^syrax-\([0-9.]*\)-linux.*/\1/')"
w="$(mktemp -d)"; trap 'rm -rf "$w"' EXIT
flatpak build-init "$w/app" "$APP" org.freedesktop.Sdk org.freedesktop.Platform "$RUNTIME_VERSION"
tar -xJf "$TARBALL" -C "$w"
cp -a "$w/syrax-$VERSION"/{bin,lib,share} "$w/app/files/"
cat > "$w/app/files/bin/syrax-flatpak" <<'EOF'
#!/bin/sh
# app-path is where this app's files live as the host sees them
files="$(sed -n 's/^app-path=//p' /.flatpak-info)"
exec flatpak-spawn --host --watch-bus --directory="$PWD" "$files/bin/syrax" "$@"
EOF
chmod +x "$w/app/files/bin/syrax-flatpak"
share="$w/app/files/share"
echo flatpak > "$share/syrax/INSTALL_FORMAT"
mv "$share/applications/syrax.desktop" "$share/applications/$APP.desktop"
sed -i "s|^Exec=.*|Exec=syrax-flatpak %F|; s|^Icon=.*|Icon=$APP|" "$share/applications/$APP.desktop"
for f in "$share"/icons/hicolor/*/apps/syrax.*; do mv "$f" "$(dirname "$f")/$APP.${f##*.}"; done
flatpak build-finish "$w/app" --command=syrax-flatpak --socket=wayland --filesystem=host --talk-name=org.freedesktop.Flatpak
flatpak build-export "$w/repo" "$w/app"
flatpak build-bundle "$w/repo" "$OUT/syrax-$VERSION-x86_64.flatpak" "$APP" \
  --runtime-repo=https://dl.flathub.org/repo/flathub.flatpakrepo
echo "$OUT/syrax-$VERSION-x86_64.flatpak"
