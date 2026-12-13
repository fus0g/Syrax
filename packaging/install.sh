#!/bin/sh
# SPDX-License-Identifier: MIT
# Installs this unpacked copy of Syrax. Usage: ./install.sh [prefix]   (default: ~/.local)
set -e
src="$(cd "$(dirname "$0")" && pwd)"
prefix="${1:-$HOME/.local}"
mkdir -p "$prefix"
prefix="$(cd "$prefix" && pwd)"
# The prefix goes into the launcher entry through sed: these characters would change what is written (or quote it wrongly).
case "$prefix" in
  *[\"\`\$\\\|\&]*) echo "install.sh: the folder name must not contain any of  \" \` \$ \\ | &  ($prefix)" >&2; exit 1 ;;
esac
# --remove-destination: replace files by new ones instead of writing into them, so a running Syrax (whose binary and
# libraries are in use: "Text file busy") can update itself
cp -a --remove-destination "$src/bin" "$src/lib" "$src/share" "$prefix/"
sed -i "s|^Exec=syrax |Exec=\"$prefix/bin/syrax\" |" "$prefix/share/applications/syrax.desktop"
echo "Installed Syrax to $prefix - run $prefix/bin/syrax"
