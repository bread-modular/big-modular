#!/bin/sh
# Render the board (F/B copper, F fab/courtyard, edge) to research/<name>.png for review.
set -e
name=${1:-board}
pcb=$(realpath hardware/line-in-6.kicad_pcb)
kicad-cli pcb export svg --mode-single --fit-page-to-board --exclude-drawing-sheet \
  --layers "${2:-F.Cu,B.Cu,F.Fab,F.Courtyard,Edge.Cuts,F.Silkscreen}" -o research/$name.svg "$pcb" >/dev/null 2>&1
rsvg-convert -z ${3:-6} -b white research/$name.svg -o research/$name.png
echo research/$name.png
