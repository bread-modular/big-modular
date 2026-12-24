# RV09 push-on knobs

Choose a **style** folder, then a width. All four styles use the same progressive grip for the
6 mm knurled shaft. The plain knob is the one-piece print. For a contrasting pointer without
paint, choose two-color for a multi-filament print or either of the two glued designs.

![Wide, slim, slimmer and slimmest from left to right](renders/knob-widths.png)

## Print files

The first column opens each style folder. The size columns link to STLs. For two-part
designs, use both files in the **same cell**.

| Style | Wide · Ø16 mm | Slim · Ø13 mm | Slimmer · Ø11.5 mm | Slimmest · Ø10 mm |
|---|---|---|---|---|
| [Plain](plain/) | [Knob](plain/knob-wide.stl) | [Knob](plain/knob-slim.stl) | [Knob](plain/knob-slimmer.stl) | [Knob](plain/knob-slimmest.stl) |
| [Two-color](two-color/) | [Body](two-color/knob-wide-two-color-body.stl) + [Pointer](two-color/knob-wide-two-color-pointer.stl) | [Body](two-color/knob-slim-two-color-body.stl) + [Pointer](two-color/knob-slim-two-color-pointer.stl) | [Body](two-color/knob-slimmer-two-color-body.stl) + [Pointer](two-color/knob-slimmer-two-color-pointer.stl) | [Body](two-color/knob-slimmest-two-color-body.stl) + [Pointer](two-color/knob-slimmest-two-color-pointer.stl) |
| [Glue-up](glue-up/) | [Body](glue-up/knob-wide-body.stl) + [Cap](glue-up/knob-wide-cap.stl) | [Body](glue-up/knob-slim-body.stl) + [Cap](glue-up/knob-slim-cap.stl) | [Body](glue-up/knob-slimmer-body.stl) + [Cap](glue-up/knob-slimmer-cap.stl) | [Body](glue-up/knob-slimmest-body.stl) + [Cap](glue-up/knob-slimmest-cap.stl) |
| [Solid pointer](solid-pointer/) | [Body](solid-pointer/knob-wide-solid-body.stl) + [Insert](solid-pointer/knob-wide-solid-insert.stl) | [Body](solid-pointer/knob-slim-solid-body.stl) + [Insert](solid-pointer/knob-slim-solid-insert.stl) | [Body](solid-pointer/knob-slimmer-solid-body.stl) + [Insert](solid-pointer/knob-slimmer-solid-insert.stl) | [Body](solid-pointer/knob-slimmest-solid-body.stl) + [Insert](solid-pointer/knob-slimmest-solid-insert.stl) |

[Knob puller](puller/knob-puller.stl) — one tool fits all four widths.

## Print and install

- Print at 100% scale, top face down and shaft opening up as supplied. Use a 0.4 mm nozzle,
  0.20 mm layers including the first, four walls and no supports. PLA or PETG. For the glued
  designs, print the matching part separately in a contrasting colour, without a brim.
- In the slicer preview the 20 teeth should show as bumps on the bore wall 2–8 mm above the
  bed. If missing, check hole compensation and small-feature filtering. Try one before a batch:
  thinner walls and different print settings can change how firmly the knob grips.
- **Plain:** fill the closed pointer pocket with a paint pen and wipe the face before it dries.
  The pocket is 1.6 mm wide and 0.6 mm deep, with 1.4 mm of plastic left above the bore.
- With the panel installed, line up the pointer and knurl, then press straight on **only until
  snug**. Check for slip, rocking and panel rub. Don't force the shaft against the bore roof.

## Two-color

Load the matching **body and pointer STLs together as one object with two parts**. Keep their
shared coordinates; don't centre or arrange them separately. Assign the body to filament 1
and the pointer to filament 2. Check the [first-layer preview](renders/knob-two-color-first-layer.png):
the pointer should be flush inside the body, not alongside it. The pointer is 1.8 mm wide,
stops 1 mm short of the edge and occupies only the first five 0.20 mm layers. No glue is needed.

## Glue-up

The window in the cap reveals the body colour as a recessed pointer. Use the matching body
with locating sockets, not the plain knob. [All four widths](renders/knob-glue-up-widths.png).

![Slim body, cap underside and assembled knob](renders/knob-glue-up.png)

1. **Print one pair first**, as exported, 100% scale. The body has its shaft hole up; the cap
   has its two keys up. Use a 0.4 mm nozzle, 0.20 mm layers including the first, four walls,
   35% infill, no supports or brim. Let the cap cool before lifting it. For batches, group
   bodies on one plate and caps on another. Clear the previous colour before starting the next plate.
2. **Dry-fit off the pot.** Match round to round and oblong to oblong. The cap should sit flat
   with its edge centred on the body's flat face. If tight, check for first-layer flare at the
   socket mouths or a strand across a socket before forcing anything. Don't scale the body to fit.
3. **Glue off the pot.** Put a speck of adhesive suitable for the two plastics on the side of
   each key with a toothpick. Keep the pointer slot, rim and shaft bore clean. Press flat, centre
   the cap, let it cure fully, then install with the pointer aligned as for the other knobs.

The cap adds 0.8 mm (**14.3 mm assembled**). Its 1 mm keys have 0.20 mm clearance on each side
and at the ends. At least 0.8 mm of plastic separates the sockets from the bore.

## Solid pointer

For a bright mark on a dark face, the raised pointer is part of the light-coloured body, level
with its rim. The contrasting background is a flat notched insert. The pointer is 1.8 mm wide
and sits 0.4 mm above the insert before glue. [All four widths](renders/knob-solid-pointer-widths.png).

![Body with integral pointer, notched disc and assembled slim knob](renders/knob-solid-pointer.png)

1. **Print one pair** of the same width, separately at 100%. Leave the body pointer-down,
   shaft opening up, and the disc flat as exported. Use a 0.4 mm nozzle, 0.20 mm layers including
   the first, four walls, 35% infill, no supports or brim. The insert takes just four layers.
2. **Dry-fit off the pot.** Lower the disc into the rim with the notch around the pointer.
   The bed side can face out to match the rim texture. Use a tab of low-tack tape to handle it.
   Check that the disc sits flat below the pointer. If it rocks, inspect the hidden seat for
   sagging bridge strands or first-layer flare. Trim stray strands rather than forcing the disc.
3. **Glue** with a tiny dab of plastic-compatible adhesive on the seat away from the pointer
   and rim. Keep the film thin, press flat and let it cure before mounting.

Overall height is 13.5 mm. The 0.8 mm disc fits a 1.2 mm deep seat with 0.20 mm clearance
around the disc and notch. At least 0.8 mm of roof remains above the bore.

## Shared grip and dimensions

The plain print's approved grip is used on every body. These are **sections of one bore**,
measured from the open end. The teeth close in progressively; the round wall narrows over
1 mm, then both stay parallel for the last 2 mm. The 0.6 mm tooth lead-in starts at 4.9 mm.

| Depth, mm | Bore Ø, mm | Across tooth tips Ø, mm |
|---|---:|---:|
| 5.5 | 6.20 | 5.75 |
| 8.5 | 6.20 | 5.45 |
| 9.0 | 6.15 | 5.40 |
| 9.5–11.5 | 6.10 | 5.35 |

The shaft model is the Song Huei R0904N type KQ, Ø5.9–6.0 mm, with 40 grooves over the last
7 mm. The 20 teeth engage alternate grooves. Groove depth is assumed to be 0.2 mm, not
measured. The 11.5 mm bore leaves a 2.0 mm roof before the face details are cut.

| mm | `wide` | `slim` | `slimmer` | `slimmest` |
|---|---|---|---|---|
| Base / top diameter | 16.0 / 15.0 | 13.0 / 12.2 | 11.5 / 10.8 | 10.0 / 9.4 |
| Body height | 13.5 | 13.5 | 13.5 | 13.5 |
| Flutes (depth) | 20 (0.4) | 16 (0.3) | 14 (0.25) | 12 (0.2) |
| Plain pointer pocket, off the centre | 0.7 to 6.1 | 0.7 to 4.7 | 0.7 to 4.0 | 0.7 to 3.3 |
| Solid wall between the bore and a flute, minimum | 4.07 | 2.76 | 2.10 | 1.44 |
| Flat base face around the bore mouth | 4.15 | 2.65 | 1.90 | 1.15 |

## Space on the panel (nominal, `tools/reference/panel.json`)

Checked on a reference panel with four big knobs in a row on a 20.32 mm pitch, a smaller knob
above each, two M3 standoffs beside them and the rail screws; the panel data is a snapshot in
`tools/reference/panel.json`. The knob shapes do not depend on it.

| Clearance, mm | `wide` | `slim` | `slimmer` | `slimmest` |
|---|---|---|---|---|
| Inside the Ø18 big-knob reserve (radial) | 1.0 | 2.5 | 3.25 | 4.0 |
| Big knob to big knob (20.32 mm pitch) | 4.32 | 7.32 | 8.82 | 10.32 |
| To the small-knob shaft above, bare / with an Ø11 knob | 11.0 / 8.5 | 12.5 / 10.0 | 13.25 / 10.75 | 14.0 / 11.5 |
| To the standoff screw heads | 2.18 | 3.68 | 4.43 | 5.18 |
| To the rail screw heads / panel sides | 8.67 / 7.17 | 10.17 / 8.67 | 10.92 / 9.42 | 11.67 / 10.17 |
| Shaft tip above the panel, FR4 1.6 / printed 2.0 | 13.2 / 12.8 | 13.2 / 12.8 | 13.2 / 12.8 | 13.2 / 12.8 |
| Knob base above the panel, FR4 / printed | 1.7 / 1.3 | 1.7 / 1.3 | 1.7 / 1.3 | 1.7 / 1.3 |
| Knob top above the panel, FR4 / printed | 15.2 / 14.8 | 15.2 / 14.8 | 15.2 / 14.8 | 15.2 / 14.8 |

Previews on the panel: `knob-panel.png`, `knob-slim-panel.png`, `knob-slimmer-panel.png`,
`knob-slimmest-panel.png`; sections on the shaft: `knob-section.png` and `-slim-`,
`-slimmer-`, `-slimmest-section.png`.

Heights follow the shaft the user measured (2026-11-10): 18 mm above the pot body top and about
13 mm above the panel front. The script stretches the RV09 proxy's shaft from 16 to 18 mm (tip
24.8 mm above the carrier with the nominal 6.8 mm body) and asserts that both panels then land
within 0.3 mm of the 13 mm. The table excludes the glue-up cap and assumes the shaft tip reaches the bore
roof; on a shaft exactly 13 mm proud the gap under the knob is then 1.5 mm. A knob that seats
earlier sits higher. The proxy model (`tools/reference/RV09_proxy.step`, a copy of the modules' pot
model) is unchanged and still 2 mm short.

## Puller

Print the [puller](puller/knob-puller.stl) flat on its side as supplied, with no supports.
Use a 0.4 mm nozzle and four or more walls or solid infill. Trim any first-layer flare off the hooks.

Spring tongs, 28.6 x 57.8 x 10 mm: two 2.8 mm legs under an arch, a 0.8 mm hook 2 mm long on each
foot, grip ridges on the legs. The opening is 18 mm, so it drops over every knob width.

1. Stand it over the knob with one leg above and one below it (in line with the pots in its column),
   feet on the panel. That is the only way round with room for it: the neighbouring big knobs
   are in the way sideways.
2. Squeeze the ridges: the hooks slide under the knob base from both sides.
3. Keep squeezing and pull straight up. The knob comes off in the tongs.

| Nominal, mm | `wide` | `slim` | `slimmer` | `slimmest` |
|---|---|---|---|---|
| Hook tips closed, off the shaft axis | 6.2 | 4.7 | 3.95 | 3.5 |
| Squeeze force (PLA, E 2.5 GPa) | 3.9 N | 6.1 N | 7.1 N | 7.8 N |
| Hook top to knob base, FR4 / printed panel | 0.9 / 0.5 | 0.8 / 0.4 | 0.75 / 0.35 | 0.7 / 0.3 |
| Hooks to the pot shaft | 3.2 | 1.7 | 0.95 | 0.5 |
| Knob base over the two hooks | 17 mm² | 15 mm² | 14 mm² | 9 mm² |
| Hook tip-up when closed | 0 deg | 1.8 deg | 2.7 deg | 3.2 deg |

- The hooks pull at two opposite points, so the knob lifts straight and the shaft is not levered.
  They are loaded at the root, beside the knob, which is why 0.8 mm is enough under it.
- Free tongs on the panel: 2.2 mm to the small knob above (Ø11 assumed) and to the rail screw heads,
  2.5 mm to the standoff screw heads.
- The hooks hang 3.3 deg when free and are level once closed on the Ø16 knob. Legs and arch are
  one spring: 0.4 % to 0.7 % strain closed on the knobs, 1.2 % with the hook tips squeezed
  together (beam model in the script, not measured).
- **On the slimmest knob the hooks have the least to hold**: its base face is 1.15 mm wide, so
  they stop 0.5 mm from the shaft with 9 mm² under the knob (asserted >= 8 mm²). Squeeze until the
  legs touch the knob, not harder. Sections: `renders/knob-puller-section.png` and
  `-slim-`, `-slimmer-`, `-slimmest-section.png`.

## Rebuild and checks

From the repository root, run `TZ=UTC mechanical/knobs/tools/build_knobs.sh` with headless
FreeCAD. The four style folders and `puller/` contain only STLs. `tools/reference/` holds the
pot and panel inputs. The build writes sections, a log and `report.json` under ignored `research/`.
Set `KNOB_GLUE_ONLY=1` or `KNOB_SOLID_ONLY=1` for a partial build. For slicers that can't
keep the two-color STL pair aligned, `KNOB_3MF=1` on a full build also writes one pre-aligned
multipart file per width in `research/`, without adding anything to the print folders.

The generator checks five bore sections in each body, the shell thickness, the pointer and
cap joints, mesh solidity, shaft and panel clearances and the puller on each width. All four
plain STLs match the approved files byte for byte. All 16 body meshes have identical internal
bore triangles. An OrcaSlicer strict-mode check (0.4 mm nozzle, 0.20 mm layers, four walls)
retained 20 teeth on all 30 toothed layers in each of the 16 bodies. This verifies geometry,
not physical seating force on each print.
