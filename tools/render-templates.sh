#!/bin/sh
# Compiles every project template and renders its first page to templates/<id>/preview.png (shown in File > New Project).
# Run it after changing a template:  tools/render-templates.sh [id ...]      TECTONIC=/path/to/tectonic overrides the engine.
set -eu
root=$(cd "$(dirname "$0")/.." && pwd)
engine=${TECTONIC:-$(command -v tectonic || ls "${XDG_DATA_HOME:-$HOME/.local/share}"/syrax/tools/tectonic/*/tectonic | tail -1)}
[ $# -gt 0 ] || set -- $(ls "$root/templates")
failed=
for id in "$@"; do
    tmp=$(mktemp -d)
    cp -r "$root/templates/$id/." "$tmp/"
    rm -f "$tmp/preview.png" "$tmp/template.txt"
    if (cd "$tmp" && "$engine" main.tex >build.log 2>&1) && [ -f "$tmp/main.pdf" ]; then
        pdftoppm -png -f 1 -l 1 -singlefile -scale-to 900 "$tmp/main.pdf" "$root/templates/$id/preview"
        echo "ok    $id"
        rm -rf "$tmp"
    else
        echo "FAIL  $id  (log: $tmp/build.log)"
        failed=1
    fi
done
[ -z "$failed" ]
