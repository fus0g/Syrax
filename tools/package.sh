#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Builds distributable packages of Syrax into dist/. Releases are built by .github/workflows/packages.yml.
#
#   tools/package.sh [format...]      (default: all)
#     deb rpm arch slackware tar run appimage snap source recipes
#
# One Release build is made in build-release/ with the GCC runtime linked in, installed into a staging tree together with the
# Wayland and xkbcommon libraries (found through the RUNPATH), and then wrapped once per format. Needs: cmake, ninja, strip, tar, xz, ar, libstdc++.a.
# rpm needs rpmbuild; arch needs zstd; snap needs mksquashfs; appimage downloads a pinned appimagetool; source needs git.
# `all` skips a format whose tool is missing; naming the format makes that an error.
# The result needs glibc >= 2.38 (Ubuntu 24.04+, Debian 13+, Fedora 39+, Arch, openSUSE Tumbleweed).
# Other formats are made from the tarball: packaging/{flatpak,void,alpine,nix,gentoo,guix,solus,container}.
#
# Environment: SKIP_BUILD=1 packages the existing staging tree; BUILD_DIR and DIST_DIR move build-release/ and dist/.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
ALL=(deb rpm arch slackware tar run appimage snap source recipes)
TARGETS=("$@"); STRICT=1
if [[ ${#TARGETS[@]} -eq 0 || "${TARGETS[0]}" == all ]]; then TARGETS=("${ALL[@]}"); STRICT=0; fi
for t in "${TARGETS[@]}"; do
  [[ " ${ALL[*]} " == *" $t "* ]] || { echo "unknown format '$t' (${ALL[*]})" >&2; exit 2; }
done

VERSION="$(sed -n 's/^project(Syrax VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
[[ -n "$VERSION" ]] || { echo "cannot read the version from CMakeLists.txt" >&2; exit 1; }
HASH="$(git rev-parse --short HEAD 2>/dev/null || echo nogit)"
if git describe --tags --exact-match --match "v$VERSION" >/dev/null 2>&1; then
  DEB_VERSION="$VERSION-1"; RPM_RELEASE="1"
else   # untagged commit: sorts before the real release
  DEB_VERSION="$VERSION~git$HASH-1"; RPM_RELEASE="0.1.git$HASH"
fi
case "$(uname -m)" in
  x86_64)  ARCH=x86_64; DEB_ARCH=amd64 ;;
  aarch64) ARCH=aarch64; DEB_ARCH=arm64 ;;
  *) echo "unsupported architecture $(uname -m)" >&2; exit 1 ;;
esac
MAINTAINER="Syrax maintainers <noreply@users.noreply.github.com>"
HOMEPAGE="https://github.com/fus0g/syrax"
DESCRIPTION="Offline LaTeX editor with live PDF preview"
LONGDESC="Syrax is an offline LaTeX editor for Linux: a native Wayland and Vulkan window, syntax highlighting, completion, problems panel, a live PDF preview with two-way SyncTeX, project search, git and a searchable LaTeX reference. The Tectonic TeX engine is downloaded on first use."
DIST="${DIST_DIR:-$ROOT/dist}"; BUILD="${BUILD_DIR:-$ROOT/build-release}"; STAGE="$BUILD/stage"
TARBALL="syrax-$VERSION-linux-$ARCH.tar.xz"
mkdir -p "$DIST" "$BUILD"

# missing <tool>: true (after saying so) when it is not installed; fatal when the format was asked for by name.
missing() {
  command -v "$1" >/dev/null && return 1
  echo "   $1 not found - cannot build this format" >&2
  [[ $STRICT == 0 ]] || exit 1
  return 0
}

stage() {
  echo "== Building Syrax $VERSION ($HASH) Release"
  cmake -S . -B "$BUILD" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSYRAX_STATIC_RUNTIME=ON -DSYRAX_BUILD_TECTONIC=OFF >/dev/null
  cmake --build "$BUILD" --target Syrax
  echo "== Staging"
  rm -rf "$STAGE"
  DESTDIR="$STAGE" cmake --install "$BUILD" --prefix /usr >/dev/null
  strip --strip-unneeded "$STAGE/usr/bin/syrax"
  # The small Wayland libraries travel with the program (RUNPATH $ORIGIN/../lib/syrax).
  mkdir -p "$STAGE/usr/lib/syrax"
  local lib path
  for lib in libwayland-client.so.0 libwayland-cursor.so.0 libxkbcommon.so.0; do
    path="$(ldd "$STAGE/usr/bin/syrax" | awk -v l="$lib" '$1==l {print $3}')"
    [[ -n "$path" ]] && cp -L "$path" "$STAGE/usr/lib/syrax/$lib"
  done
  install -Dm644 LICENSE "$STAGE/usr/share/doc/syrax/copyright"
  install -Dm644 THIRD_PARTY_NOTICES.md "$STAGE/usr/share/doc/syrax/THIRD_PARTY_NOTICES.md"
  install -Dm644 CHANGELOG.md "$STAGE/usr/share/doc/syrax/CHANGELOG.md"
  sed -i 's|^Exec=syrax %F|Exec=/usr/bin/syrax %F|' "$STAGE/usr/share/applications/syrax.desktop"
  echo "   $(du -sh "$STAGE" | cut -f1) staged"
}

# The format marker: share/syrax/INSTALL_FORMAT tells the running program how it was installed, so it can update itself the
# right way (libs/services/update.cpp). The portable payload writes its own (tar / run).
mark_format() {
  case "$1" in
    deb|rpm|arch|slackware|appimage|snap) mkdir -p "$STAGE/usr/share/syrax"; echo "$1" > "$STAGE/usr/share/syrax/INSTALL_FORMAT" ;;
  esac
}

# ------------------------------------------------------------------ .deb
make_deb() {
  local out="$DIST/syrax_${DEB_VERSION}_${DEB_ARCH}.deb" w="$BUILD/deb"
  rm -rf "$w"; mkdir -p "$w/control"
  local size; size=$(du -sk "$STAGE" | cut -f1)
  cat > "$w/control/control" <<EOF
Package: syrax
Version: $DEB_VERSION
Architecture: $DEB_ARCH
Maintainer: $MAINTAINER
Installed-Size: $size
Depends: libc6 (>= 2.38), libvulkan1, libwayland-client0, libwayland-cursor0, libxkbcommon0
Recommends: poppler-utils, hunspell, git, mesa-vulkan-drivers
Section: editors
Priority: optional
Homepage: $HOMEPAGE
Description: $DESCRIPTION
 $LONGDESC
EOF
  ( cd "$STAGE" && find usr -type f -print0 | sort -z | xargs -0 md5sum ) > "$w/control/md5sums"
  tar --owner=0 --group=0 --numeric-owner -C "$w/control" -cJf "$w/control.tar.xz" .
  tar --owner=0 --group=0 --numeric-owner -C "$STAGE" -cJf "$w/data.tar.xz" usr
  echo "2.0" > "$w/debian-binary"
  rm -f "$out"
  ( cd "$w" && ar rc "$out" debian-binary control.tar.xz data.tar.xz )
  echo "   $out"
}

# ------------------------------------------------------------------ .rpm
make_rpm() {
  missing rpmbuild && return 0
  local w="$BUILD/rpm"; rm -rf "$w"; mkdir -p "$w"/{BUILD,RPMS,SOURCES,SPECS,SRPMS}
  cat > "$w/SPECS/syrax.spec" <<EOF
%global debug_package %{nil}
%global __strip /bin/true
%global __provides_exclude_from ^%{_prefix}/lib/syrax/.*
Name:           syrax
Version:        $VERSION
Release:        $RPM_RELEASE
Summary:        $DESCRIPTION
License:        MIT
URL:            $HOMEPAGE
Requires:       libvulkan.so.1()(64bit)
Recommends:     poppler-utils hunspell git mesa-vulkan-drivers
%description
$LONGDESC

%install
mkdir -p %{buildroot}
cp -a $STAGE/usr %{buildroot}/usr

%files
%license %{_docdir}/syrax/copyright
%doc %{_docdir}/syrax/THIRD_PARTY_NOTICES.md
%doc %{_docdir}/syrax/CHANGELOG.md
%{_docdir}/syrax/LICENSE-materialdesignicons.txt
%{_bindir}/syrax
%{_prefix}/lib/syrax
%{_datadir}/syrax
%{_datadir}/darksister
%{_datadir}/applications/syrax.desktop
%{_datadir}/icons/hicolor/*/apps/syrax.*
EOF
  rpmbuild -bb --define "_topdir $w" --target "$ARCH" "$w/SPECS/syrax.spec" >"$w/rpmbuild.log" 2>&1 || { tail -20 "$w/rpmbuild.log" >&2; return 1; }
  cp "$w"/RPMS/*/*.rpm "$DIST/"
  echo "   $(ls "$DIST"/syrax-"$VERSION"-"$RPM_RELEASE"*.rpm)"
}

# ------------------------------------------------------------------ Arch Linux .pkg.tar.zst
make_arch() {
  missing zstd && return 0
  local w="$BUILD/arch" out="$DIST/syrax-$VERSION-$RPM_RELEASE-$ARCH.pkg.tar.zst"
  rm -rf "$w"; mkdir -p "$w"; cp -a "$STAGE/usr" "$w/usr"
  cat > "$w/.PKGINFO" <<EOF
pkgname = syrax
pkgbase = syrax
pkgver = $VERSION-$RPM_RELEASE
pkgdesc = $DESCRIPTION
url = $HOMEPAGE
builddate = $(date +%s)
packager = $MAINTAINER
size = $(du -sb "$STAGE" | cut -f1)
arch = $ARCH
license = MIT
depend = glibc
depend = vulkan-icd-loader
optdepend = poppler: the PDF preview
optdepend = hunspell: spell checking
optdepend = git: source control
EOF
  tar --owner=0 --group=0 --numeric-owner -C "$w" --zstd -cf "$out" .PKGINFO usr
  echo "   $out"
}

# ------------------------------------------------------------------ Slackware .txz
make_slackware() {
  local w="$BUILD/slackware" out="$DIST/syrax-$VERSION-$ARCH-1_syrax.txz"
  rm -rf "$w"; mkdir -p "$w/install"; cp -a "$STAGE/usr" "$w/usr"
  cat > "$w/install/slack-desc" <<EOF
syrax: syrax ($DESCRIPTION)
syrax:
syrax: An offline LaTeX editor for Linux with a live PDF preview,
syrax: project search, git and a searchable LaTeX reference.
syrax:
syrax: Homepage: $HOMEPAGE
syrax:
syrax:
syrax:
syrax:
syrax:
EOF
  tar --owner=0 --group=0 --numeric-owner -C "$w" -cJf "$out" ./usr ./install
  echo "   $out"
}

# ------------------------------------------------------------------ portable .tar.xz and self-extracting .run
# The tree is relocatable: unpack anywhere and run bin/syrax, or use install.sh.
payload() {
  local w="$BUILD/tar" d="$BUILD/tar/syrax-$VERSION"
  rm -rf "$w"; mkdir -p "$d"; cp -a "$STAGE/usr/." "$d/"
  echo "$1" > "$d/share/syrax/INSTALL_FORMAT"
  sed -i 's|^Exec=.*|Exec=syrax %F|' "$d/share/applications/syrax.desktop"
  install -m755 packaging/install.sh "$d/install.sh"
}
make_tar() {
  payload tar
  tar --owner=0 --group=0 --numeric-owner -C "$BUILD/tar" -cJf "$DIST/$TARBALL" "syrax-$VERSION"
  echo "   $DIST/$TARBALL"
}
make_run() {
  payload run
  local out="$DIST/syrax-$VERSION-$ARCH.run"
  cat > "$out" <<EOF
#!/bin/sh
# Syrax $VERSION installer. Usage: sh $(basename "$out") [prefix]   (default: ~/.local)
set -e
tmp="\$(mktemp -d)"
trap 'rm -rf "\$tmp"' EXIT
sed '1,/^__ARCHIVE__\$/d' "\$0" | tar -xJf - -C "\$tmp"
sh "\$tmp/syrax-$VERSION/install.sh" "\$@"
exit 0
__ARCHIVE__
EOF
  tar --owner=0 --group=0 --numeric-owner -C "$BUILD/tar" -cJf - "syrax-$VERSION" >> "$out"
  chmod +x "$out"
  echo "   $out"
}

# ------------------------------------------------------------------ AppImage
APPIMAGETOOL_VERSION=1.9.1
APPIMAGETOOL_SHA256=ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0   # x86_64
make_appimage() {
  [[ $ARCH == x86_64 ]] || { echo "   no pinned appimagetool for $ARCH - skipping" >&2; return 0; }
  missing curl && return 0
  missing file && return 0
  local cache="${XDG_CACHE_HOME:-$HOME/.cache}/syrax-packaging" tool
  tool="$cache/appimagetool-$APPIMAGETOOL_VERSION-$ARCH.AppImage"
  mkdir -p "$cache"
  if [[ ! -x "$tool" ]]; then
    curl -fsSL -o "$tool.part" "https://github.com/AppImage/appimagetool/releases/download/$APPIMAGETOOL_VERSION/appimagetool-$ARCH.AppImage"
    echo "$APPIMAGETOOL_SHA256  $tool.part" | sha256sum -c --quiet || { rm -f "$tool.part"; echo "appimagetool checksum mismatch" >&2; return 1; }
    chmod +x "$tool.part"; mv "$tool.part" "$tool"
  fi
  local app="$BUILD/appimage/Syrax.AppDir" out="$DIST/Syrax-$VERSION-$ARCH.AppImage"
  rm -rf "$BUILD/appimage"; mkdir -p "$app"
  cp -a "$STAGE/usr" "$app/usr"
  cp assets/syrax.png "$app/syrax.png"
  sed 's|^Exec=.*|Exec=syrax %F|' assets/syrax.desktop > "$app/syrax.desktop"
  printf '#!/bin/sh\nexec "$(dirname "$(readlink -f "$0")")/usr/bin/syrax" "$@"\n' > "$app/AppRun"
  chmod +x "$app/AppRun"
  ARCH="$ARCH" APPIMAGE_EXTRACT_AND_RUN=1 "$tool" --no-appstream "$app" "$out" >"$BUILD/appimage/log" 2>&1 || { tail -20 "$BUILD/appimage/log" >&2; return 1; }
  echo "   $out"
}

# ------------------------------------------------------------------ Snap (classic: the editor runs the host's PDF and spell tools)
make_snap() {
  missing mksquashfs && return 0
  local w="$BUILD/snap" out="$DIST/syrax_${VERSION}_${DEB_ARCH}.snap"
  rm -rf "$w"; mkdir -p "$w/meta/gui"; cp -a "$STAGE/usr" "$w/usr"
  cat > "$w/meta/snap.yaml" <<EOF
name: syrax
version: '$VERSION'
summary: '$DESCRIPTION'
description: '$LONGDESC'
base: core24
grade: stable
confinement: classic
architectures: [$DEB_ARCH]
apps:
  syrax:
    command: usr/bin/syrax
EOF
  cp assets/syrax.png "$w/meta/gui/icon.png"
  sed 's|^Exec=.*|Exec=syrax %F|; s|^Icon=.*|Icon=${SNAP}/meta/gui/icon.png|' assets/syrax.desktop > "$w/meta/gui/syrax.desktop"
  rm -f "$out"
  mksquashfs "$w" "$out" -noappend -comp xz -all-root -no-xattrs -no-fragments >/dev/null
  echo "   $out"
}

# ------------------------------------------------------------------ source tarball (committed files + the darksister it builds with)
# The UI framework is a separate project that CMake downloads when it configures. A source tarball is built offline too
# (Alpine, distribution builders), so it carries the copy this build used under third_party/darksister, which CMake prefers.
darksister_dir() {
  local d
  for d in "${DARKSISTER_SOURCE_DIR:-}" "$BUILD/_deps/darksister-src" build/_deps/darksister-src; do
    [[ -n "$d" && -f "$d/CMakeLists.txt" ]] && { echo "$d"; return 0; }
  done
  return 1
}
make_source() {
  missing git && return 0
  local out="$DIST/syrax-$VERSION-source.tar.gz" dd tmp="$BUILD/source.tar"
  mkdir -p "$BUILD"
  git archive --format=tar --prefix="syrax-$VERSION/" -o "$tmp" HEAD
  if dd="$(darksister_dir)"; then
    tar --append -f "$tmp" --exclude-vcs --exclude=build --transform "s,^\./,syrax-$VERSION/third_party/darksister/," -C "$dd" .
  else
    echo "   warning: darksister was not found (build first, or set DARKSISTER_SOURCE_DIR): the tarball will need network access to build" >&2
  fi
  gzip -9 -c "$tmp" > "$out"
  rm -f "$tmp"
  echo "   $out"
}

# ------------------------------------------------------------------ recipes that point at the release tarball
make_recipes() {
  [[ -f "$DIST/$TARBALL" ]] || make_tar
  local sha out="$DIST/recipes"
  sha="$(sha256sum "$DIST/$TARBALL" | cut -d' ' -f1)"
  rm -rf "$out"; mkdir -p "$out/gentoo" "$out/guix" "$out/solus" "$out/nix"
  fill() { sed "s/@VERSION@/$VERSION/g; s/@SHA256@/$sha/g" "$1" > "$2"; }
  fill packaging/gentoo/syrax-bin.ebuild "$out/gentoo/syrax-bin-$VERSION.ebuild"
  fill packaging/guix/syrax.scm "$out/guix/syrax.scm"
  fill packaging/solus/package.yml "$out/solus/package.yml"
  cp packaging/nix/package.nix "$out/nix/package.nix"
  tar --owner=0 --group=0 --numeric-owner -C "$DIST" -cJf "$DIST/syrax-$VERSION-recipes.tar.xz" recipes
  rm -rf "$out"
  echo "   $DIST/syrax-$VERSION-recipes.tar.xz"
}

if [[ -z "${SKIP_BUILD:-}" && "${TARGETS[*]}" != source ]]; then stage; fi
for t in "${TARGETS[@]}"; do
  echo "== Packaging $t"
  mark_format "$t"
  "make_$t"
done
echo "== Done: $(ls -1 "$DIST" | tr '\n' ' ')"
