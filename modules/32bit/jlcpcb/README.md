# 32bit — manufacturing exports, one folder per version

Each version of the module has its own sources and its own export (user, 2026-12-07: keep the original S3
next to S4 and ES1). Read that folder's `README.md` before ordering: it has the upload map, the sourcing
notes, the reproduce commands and the open order gates.

| Folder | Version | Sources | Shared-tool profile | State |
|---|---|---|---|---|
| [`s4/`](s4/README.md) | **S4**: CS4272 carrier S4 / R2 + ESP32-S3 MCU board S1 / R2, panel P2 (USB-C slot). Two orders: `s4/main/` (carrier + panel), `s4/mcu/` (MCU board) | `hardware/s4/`, `panels/s4/` | `tools/kicad-project.json`, `tools/kicad-project-mcu.json` | Exported and fab-reviewed 2026-11-23; built, runs `master` (bench results in `firmware/README.md`) |
| [`s3/`](s3/README.md) | **S3**: the original one-board ES8388 carrier S3 / R3 (MIDI, CV inputs, back USB-C), S3 panel | `hardware/s3/`, `panels/s3/` | `tools/s3/kicad-project.json` | Exported 2026-11-15; the board the user runs master 0.6.0 on. Predates the 0.3 mm hole and pre-order rules: re-export before ordering again |
| [`es1/`](es1/README.md) | **ES1**: S3 with its own codec supply (LP5907) and codec clock (11.2896 MHz), panel = S3 panel | `hardware/es1/`, `panels/es1/` | `tools/es1/kicad-project.json` | Exported 2026-11-23; not built |

The firmware picks the same three boards: `./flash.sh s4|s3|es1 ...` (`firmware/README.md`, Board).

Moved into these folders on 2026-12-07 (S4 from `jlcpcb/main|mcu/`, ES1 from `jlcpcb/es/`; S3 restored from
git history, the tree before commit `ccb3bfc`). No file was re-exported: every Gerber, drill, BOM and CPL is
byte-identical to its export; only the paths inside `source-sha256.json` and `export-report.json` follow the
move (hashes re-verified). Shared `check` on all four boards afterwards: ERC 0, DRC 0 / 0 / 0, manifests
equal; panel DRC 0 on all three panels (`research/split-2026-12-07/`, ignored).
