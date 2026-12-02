# line-in-6 agent entry point

Read root `AGENTS.md`, then `Code.md`, `README.md` and `docs/research.md`. Paths are module-relative.

## Current state

- S2 schematic (ERC 0), 12HP module: six 1/4" mono jacks on a 16-pin ribbon (J2) -> ground-sense
  NE5532 balanced receiver -> gain stage (two solder jumpers) -> 1k -> 3.5 mm pigtail pads; two line
  outs: pigtail -> 68k / 33k divider (level jumper) -> U7 follower -> 10u -> 100R -> 10-pin ribbon (J3).
- P3 / R3 side board: 44 x 110 mm, 2 layers, all on F, on edge at right angles to the panel (F toward
  the jacks), carried by the printed backer (`panels/backer/`, idea B) on three M3 heat-set inserts;
  routed by hand (`tools/route.py`, six batches). DRC 0 / unconnected 0 / parity 0, no exclusions, no
  via in an SMD pad.
- P2 12HP panel (FR4 + printed; jacks X 13.5 / 37.5, slot 46 x 13). JLCPCB export (carrier top
  Economic, 129 parts / 15 rows, all Basic, no pre-order part on 2026-12-02; panel Gerbers). Not
  supplier-accepted, not built, backer not printed, jacks not measured. The P2 / R2 parallel board
  (58 x 100 mm on standoffs) and the S1 internal board are replaced and not in git.

## Boundaries

Shared tools stay in `../../opt/`. Raw reports and candidates go in ignored `research/`. Running
`build_layout.py` discards the routing; `route.py` redraws it (`build_layout.py --panel` only touches
the panel). After a board-frame change also rerun `panels/backer/build_backer.py`. Any copper or panel change after the export needs a re-export (the manifest in
`jlcpcb/source-sha256.json` is checked by `check`). No commits without permission, no merges,
pushes, orders or uploads.
