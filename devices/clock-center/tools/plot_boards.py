"""Plot the P9 main board and the P8 USB / panel boards to PNG for docs/renders (KiCad's Python + kicad-cli + rsvg-convert).

Run from devices/clock-center:  python3 -B tools/plot_boards.py

For each board a temporary copy without the parked SMD parts (footprints wholly outside Edge.Cuts) is plotted with
kicad-cli (page = board area only, no drawing sheet) and rasterised; the full SVGs stay in research/render/pcb/.
"""
import shutil
import subprocess
import sys
import tempfile
from pathlib import Path

import pcbnew

MODULE = Path(__file__).resolve().parents[1]
HW = MODULE / 'hardware'
RES = MODULE / 'research/render/pcb'
DOCS = MODULE / 'docs/renders'
BOARDS = {  # board -> (png name, layers, px per mm)
    'clock-center': ('main-board-p9', 'B.Cu,F.Cu,F.SilkS,F.Fab,F.CrtYd,Dwgs.User,Edge.Cuts', 9),
    'clock-center-usb': ('usb-board-p8', 'F.Cu,B.Cu,F.Fab,B.Fab,F.SilkS,Dwgs.User,Edge.Cuts', 20),
    'clock-center-panel': ('panel-board-p8', 'B.Cu,F.Cu,F.SilkS,F.Fab,Dwgs.User,Edge.Cuts', 9),
}


def plot(name):
    png, layers, ppmm = BOARDS[name]
    with tempfile.TemporaryDirectory() as tmp:
        for f in HW.glob(f'{name}.kicad_p*'):
            shutil.copy(f, Path(tmp) / f.name)
        for f in ('fp-lib-table', 'sym-lib-table'):
            shutil.copy(HW / f, Path(tmp) / f)
        path = Path(tmp) / f'{name}.kicad_pcb'
        board = pcbnew.LoadBoard(str(path))
        edge = board.GetBoardEdgesBoundingBox()
        width_mm = pcbnew.ToMM(edge.GetWidth()) + 2
        for fp in list(board.GetFootprints()):
            if not edge.Intersects(fp.GetBoundingBox(False)):
                board.Remove(fp)
        pcbnew.SaveBoard(str(path), board)
        svg = RES / f'{png}.svg'
        subprocess.run(['kicad-cli', 'pcb', 'export', 'svg', '--mode-single', '--page-size-mode', '2',
                        '--exclude-drawing-sheet', '--layers', layers, '-o', str(svg), str(path)],
                       check=True, stdout=subprocess.DEVNULL)
    subprocess.run(['rsvg-convert', '-b', 'white', '-w', str(int(width_mm * ppmm)), '-o', str(DOCS / f'{png}.png'),
                    str(svg)], check=True)
    print(DOCS / f'{png}.png')


def main():
    RES.mkdir(parents=True, exist_ok=True)
    if len(sys.argv) > 1:
        plot(sys.argv[1])
        return
    for name in BOARDS:        # one process per board: pcbnew's SWIG objects do not survive a second LoadBoard here
        subprocess.run([sys.executable, '-B', __file__, name], check=True, stderr=subprocess.DEVNULL)


if __name__ == '__main__':
    main()
