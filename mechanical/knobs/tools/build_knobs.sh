#!/bin/sh
# Build the RV09 push-on knobs with FreeCAD's headless interpreter (as mechanical/case/tools/build.sh).
# Env: FREECAD (headless FreeCAD to run; default the OS freecadcmd, a FreeCAD AppImage also works).
set -e
here=$(cd "$(dirname "$0")" && pwd)
fc=${FREECAD:-freecadcmd}
case "$fc" in *.AppImage) set -- "$fc" freecadcmd ;; *) set -- "$fc" ;; esac
log=$(dirname "$here")/research/build.log
mkdir -p "$(dirname "$log")"
KNOB_DIR=$(dirname "$here") "$@" "$here/build_knobs.py" >"$log" 2>&1 || true
# freecadcmd may exit 0 on exceptions, and mesh progress can prefix either message
# with tabs and carriage returns instead of a newline.
if grep -q 'Exception while processing' "$log"; then
  grep -A3 'Exception while processing' "$log" >&2
  exit 1
fi
grep -o 'knob report {.*}' "$log"
