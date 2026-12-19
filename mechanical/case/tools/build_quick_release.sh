#!/bin/sh
# Build only the quick-release 70-degree stand variant, preserving all other case exports.
set -eu
export TZ=UTC
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
case_dir=$(dirname "$here")
fc=${FREECAD:-freecadcmd}
case "$fc" in *.AppImage) set -- "$fc" freecadcmd ;; *) set -- "$fc" ;; esac
research="$case_dir/research/quick-release"
mkdir -p "$research"
out="$case_dir/print/stands/quick-release"
rm -rf "$out/fit-check" "$out/parts" "$out/reference"
rm -f "$research/build-report.json" "$out/verification.json" "$out/mesh-verification.json" \
      "$out"/*.stl "$out"/*.3mf "$out"/*.step
if ! CASE_DIR="$case_dir" "$@" "$here/build_quick_release.py" >"$research/build.log" 2>&1; then
    cat "$research/build.log" >&2
    exit 1
fi
if grep -q 'Exception while processing' "$research/build.log" ||
   ! grep -q 'QUICK_RELEASE_BUILD_PASS' "$research/build.log" ||
   ! test -s "$research/build-report.json"; then
    cat "$research/build.log" >&2
    exit 1
fi
cat "$research/build-report.json"
