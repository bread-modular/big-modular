# Quick-release angled stand — permanent cleats + 3D-printed thumbscrews

**Prototype: CAD/mesh checked, not printed, fit-tested or load-rated.**

A tool-free, travel-friendly quick-release stand for two **42 HP** (single) or two **84 HP**
(**double-width / long**) skiff cases in a roomy **0° lower / 70° upper** stance (**`51.0 mm`**
clear middle gap — `24 mm` back, `45 mm` vertical lift — vs. `19.0 mm` on the
[bolt-on angle joiner](../angle-joiner/README.md)). Instead of undoing 16 Allen screws every
time you pack up, four extended-neck dovetail cleats stay permanently bolted to the cases'
existing side-panel sockets, and the two stand plates slide on and lock dead-tight with
**four 100% 3D-printed thumbscrews** (same proven 45° stub-thread family as the
[solder arm](../../../../solder-arm/README.md) — **zero new metal hardware, zero nuts, zero glue**).

**Upgrading from the 6.5 mm cleats?** Only reprint the four identical
[cleats (3MF)](parts/cleats-and-locks/cleat.3mf) ([STL](parts/cleats-and-locks/cleat.stl)).
The straight neck is 4 mm longer; both stand plates, thumbscrews, case panels, rail screws
and cleat fasteners stay as-is. The assembled stand is 8 mm wider overall. Do not mix
old and new cleats on a stand. Test one full-size cleat on an unloaded lower case first:
back off the thumbscrew and slide the original plate past the rear rail screw and base lip,
then check that it seats and locks. The small coupon alone cannot test that path.

![Double-width cases on quick-release stand](../../../renders/stands/quick-release/double-assembly.png)

![Quick-release slide-in loading](../../../renders/stands/quick-release/loading.png)

![Side view](../../../renders/stands/quick-release/side.png)

The flat grey sheets in the previews only indicate module faces. Covers are omitted so case
construction stays visible.

## How it works

![Cutaway through the printed thumbscrew and 45-degree detent lock](../../../renders/stands/quick-release/lock-section.png)

![Exploded joint assembly](../../../renders/stands/quick-release/parts-exploded.png)

1. **Permanent extended-neck cleat (`cleat`, 4 identical parts):**
   - `95.5 × 37.0 × 10.5 mm` smooth chamfered **45° dovetail shoe** bolted once onto each outer
     side panel using the existing `78.5 × 20 mm` M3 spacer sockets and existing `M3×8` screws
     (heads recessed `5.5 mm` below flush). The `Ø6.5 × 8.5 mm` counterbores keep the
     `2.0 mm` bearing wall and screw engagement unchanged. Use a straight Allen key.
   - Protrudes `7.35 mm` past the bottom plate's `3.15 mm` side lip. The receiver now sits
     `4.5 mm` from the panel, clearing `3.0 mm` rail screw heads by `1.5 mm` and the lip by
     at least `1.35 mm` nominally, even without relying on the plate's existing relief.
   - Features a clean **`2.5 mm` deep 45° conical detent pocket** (`Ø12.0 mm` mouth → `Ø7.0 mm`
     flat floor, `8.0 mm` solid wall behind it) at its centre — zero hex nuts, zero plugs, zero
     glue.
2. **Mirrored quick-release stand plates (`stand-left`, `stand-right`):**
   - Two `15.5 mm` tall captured **45° dovetail receiver channels** (`0.20 mm` normal clearance
     per face, `1.5 mm` flared entry mouths, solid `6.5 mm` hard stops) carry gravity, bending
     moments, and sideways splay loads across the full `95.5 mm` cleat length.
   - Each receiver has a **`9.3 mm` thick integral right-handed tapped back wall** (`Ø12.0 mm`,
     `3.0 mm` pitch, `0.35 mm` radial clearance) printed **vertical along Z** on the bed for
     clean, support-free threads (`2.39` full engaged turns past the 35° lead-in cone).
   - **Reinforced for heavy double-width (long) cases:** the connecting chords (`11 mm` wide),
     tapered rear leg (`18 → 12 mm`), and diagonal strut (`11 mm`) are **`10.5 mm` thick**
     with `6.35 mm` clearance past the bottom-plate lip (no base-relief thinning notch).
   - **Integral rear rubber-pad feet:** same `16 × 20 × 8 mm` coplanar `Z = 0` platforms for
     four `12 × 12 mm` adhesive rubber pads (two under the lower case front corners, two under
     the stand rear feet).
3. **One-piece 3D-printed thumbscrews (`thumbscrew`, 4 identical parts):**
   - Prints upright on its `Ø24 mm` 6-lobe grip head (`22.5 mm` tall, `4.54 cm³`), **zero
     supports, zero nuts, zero metal bolts, zero glue**.
   - **Locked:** finger-tightening drives the 45° tapered nose (`Ø6.4 mm` flat face) `2.5 mm`
     deep into the cleat's 45° conical detent pocket, **positively blocking slide-out** while
     wedging the cleat's 45° dovetail flanks dead-tight against the channel with zero wiggle.
     Because the screw works in **compression** (just like the solder-arm thumbscrews), the
     standing print layers never see tension.
   - **Unlocked (just 1.5 turns out = `4.5 mm`):** retracts the screw tip **`1.85 mm` inside**
     the channel floor while keeping **`7.45 mm`** of screw threaded inside the stand plate so
     the cleats glide straight out without removing the screws. For travel packing, turn them
     flush into the empty plates (nothing pokes out past the `16 mm` plate height).

![Permanent cleat on standard side panel](../../../renders/stands/quick-release/cleat-detail.png)

![Stand plate inside dovetail channels](../../../renders/stands/quick-release/plate-inside.png)

![Stand plate flat bed-contact outside face](../../../renders/stands/quick-release/plate-outside.png)

## Print files and quantities

Location: `mechanical/case/print/stands/quick-release/`.
See [all print sets](../../README.md).

Files are grouped into folders by purpose:

- **`fit-check/`** — Test coupons to print **first** (`fit-cleat`, `fit-channel`) before the full stand.
- **`parts/stand-plates/`** — The two main stand plates (**print 1× each**: `stand-left`, `stand-right`).
- **`parts/cleats-and-locks/`** — The permanent case cleats and one-piece printed thumbscrews (**print 4× each**: `cleat`, `thumbscrew`).
- **`reference/`** — Full-assembly STEP previews for CAD inspection only (**do not print**).

All printable parts are supplied as **STL, mesh-only 3MF, and STEP** in their ready-to-print
**support-free** orientations (`Z = 0` bed contact, `0.0 mm²` overhangs > 50°). The 3MF files
are geometry only, not saved slicer profiles. Do not print the files in `reference/`.

| Folder | Part | Quantity | Purpose | Supplied print bounds, mm | Volume, cm³ |
| --- | --- | ---: | --- | --- | ---: |
| `parts/stand-plates/` | `stand-left` | 1 | Left quick-release stand plate (2× integral threads) | 249.00 × 221.63 × 16.0 | 176.58 |
| `parts/stand-plates/` | `stand-right` | 1 | Right quick-release stand plate (2× integral threads) | 221.63 × 249.00 × 16.0 | 176.58 |
| `parts/cleats-and-locks/` | `cleat` | 4 | Permanent extended-neck case cleat with 45° detent | 37.0 × 95.5 × 10.5 | 30.50 |
| `parts/cleats-and-locks/` | `thumbscrew` | 4 | One-piece Ø24 mm 6-lobe printed thumbscrew | 23.21 × 24.00 × 22.5 | 4.54 |
| `fit-check/` | `fit-cleat` | 1 first | 32 mm dovetail + 45° detent test coupon | 37.0 × 32.0 × 10.5 | 10.51 |
| `fit-check/` | `fit-channel` | 1 first | 36 mm dovetail channel + tapped thread test coupon | 50.0 × 36.0 × 15.5 | 18.91 |

Both stand plates are pre-rotated (`83°` / `7°`) to fit comfortably inside the **256 × 256 mm**
Bambu Lab P2S bed (`3.5 mm` margin per side on the long axis, `17.2 mm` per side on the short
axis before brim). Preserve the supplied orientation and centre in the slicer; do not scale to fit.

Native CAD and reference previews:

- `../../../cad/quick-release-parts.FCStd` — all four printable parts in assembly coordinates.
- `../../../cad/quick-release-assembly.FCStd` — two single-width cases, stand plates, cleats,
  and all fasteners/thumbscrews.
- `../../../cad/quick-release-double-assembly.FCStd` — two **double-width (84 HP long)** cases
  with middle frames, stand plates, cleats, and fasteners/thumbscrews.
- `reference/assembly-preview.step` / `reference/double-assembly-preview.step` — multi-solid
  reference assemblies, **do not print**.

## Hardware BOM (for two single-width OR two double-width cases)

**New metal hardware required: NONE (0 screws, 0 nuts, 0 glue).**

**Reused from existing bolt-on stand:**
- **16 × M3×8 socket-head screws** (4 per cleat × 4 cleats; `4.2 mm` engagement in the case's
  existing side-panel spacers).
- **16 × M3×10 female-female hex spacers** (already installed inside the four outer
  [standard side panels](../../side-panels/README.md)).
- **4 × matching 12 × 12 mm adhesive rubber feet** (two under the lower case front corners,
  two under the stand plates' rear feet).

## Printing and fit test

Every part prints **100% support-free** (`0.0 mm²` overhangs > 50°, zero bridges) in its
supplied orientation.

Suggested starting prototype profile (not a validated load rating): **PETG** (or PLA), 0.20 mm
layers, 6 perimeters, 6 top/bottom layers, 40–50% infill (6 walls or solid for `thumbscrew`).

1. **Print the 3-piece coupon set first:** `1 × fit-cleat` and `1 × fit-channel` from
   `fit-check/`, plus `1 × thumbscrew` from `parts/cleats-and-locks/` (you reuse that
   thumbscrew on the final stand).
2. Verify smooth, low-play dovetail sliding (`0.20 mm` normal clearance per face — rebuild with
   `QUICK_DOVETAIL_CLEARANCE=0.25` or `0.15` if needed, never scale parts).
3. Spin `thumbscrew` into `fit-channel` by hand (`0.35 mm` radial thread clearance, matching
   `solder-arm` — rebuild with `QUICK_THREAD_CLEARANCE=0.40` or `0.30` if needed) and verify
   it clamps `fit-cleat` dead-tight with zero wiggle and retracts clear in ~1.5 turns.

## Initial one-time assembly

1. **Bolt the 4 permanent cleats onto the two cases:** hold each `cleat` flat against an outer
   side panel (cleats are symmetric — either orientation works) and bolt it down with
   **4 × M3×8 socket-head screws** into the existing side-panel hex spacers. Snug evenly.
2. **Thread the 4 printed thumbscrews into the stand plates** from the flat outside face.
3. Apply the four matching `12 × 12 mm` rubber feet (two under the lower case front corners,
   two centred on the stand plates' `16 × 20 mm` rear platforms).

## Daily travel setup & teardown (~10 seconds, zero tools)

- **Setup:**
  1. Set the lower long case flat on the desk. With the 4 thumbscrews backed out ~1.5 turns so
     their tips sit behind the channel floors, slide `stand-left` and `stand-right` **forward
     from behind** onto the lower cleats until they hit the rear hard stops → finger-tighten
     both lower thumbscrews.
  2. Hold the upper long case over the stand and slide both upper cleats **straight down** the
     70° dovetail channels until seated on the bottom hard stops (the stand supports the case
     immediately) → finger-tighten both upper thumbscrews.
- **Teardown:**
  1. Turn the two upper thumbscrews **1.5 turns out** and lift the upper case straight up and
     out along the 70° channels.
  2. Turn the two lower thumbscrews **1.5 turns out** and slide both stand plates straight
     backward off the lower case. Turn the 4 thumbscrews flush into the empty plates so they
     travel flat inside the `16 mm` profile with zero loose parts.

This stand is for stationary desk use, **not for carrying joined cases by the plates** or
transporting assembled racks with modules installed.

## Verification and limits

`verification.json` and `mesh-verification.json` record the verified build and SHA-256 hashes
of all 23 CAD/print outputs:

- Source solids agree with `cad/assembly.FCStd` (`0.0 mm³` diff) and `cad/middle-frame.FCStd`.
- **120** single-width and **276** double-width (long case) structural assembly pairs checked:
  zero volumetric clashes.
- Stock covers, full module rows, and 10 mm above-face envelopes clear (`51.0 mm` min case
  envelope separation; `43.851 mm` min 10 mm above-face separation).
- Both sides and rows: full `140 mm` continuous swept envelopes for all eight rail screw
  heads and the bottom-plate lips, with at least `1.14 mm` margin allowing `0.20 mm` inward
  float and `0.01 mm` CAD tolerance. Straight 50 mm Allen driver access checked when seated.
  The original check tested rail heads only when seated, missing interference mid-slide.
- **Slide-in paths checked** at 10 offsets (`0.2..140 mm`) for both the lower stand slide and
  the upper 70° case slide, plus positive dovetail capture checks in all non-slide directions.
- **Printed threads and detent lock checked on all 4 locks (`stand-left` and `stand-right`):**
  - Genuine right-handed internal threads on both left and right plates (`0.247 mm` normal
    flank gap on all 4 holes; axial load-catch negative control passes on all 4).
  - Positive slide-out detent interlock (`53.2..53.4 mm³` interference if slid while locked).
  - Clear in locked, clamped (`2.22 mm` knob clearance to plate), unlocked (`1.85 mm` tip
    retraction inside wall, `7.45 mm` shaft still engaged), and travel-packed flush poses.
- Independent stdlib-only STL/3MF readback (`check_quick_release.py`): all 6 printable parts
  are closed, manifold, outward-oriented single components touching `Z = 0`, `0.0 mm²`
  overhangs > 50°, within the 256 mm bed, with `< 0.001 mm` STL/3MF vertex parity.
- All four `12 × 12 mm` rubber-pad lands are solid and coplanar at `Z = 0` (rear pad centre at
  `Y = 258.0 mm`, `7.74 mm` behind the 90% upper-case point-load bound; `4.25 mm` minimum
  static point-load margin inside the pad-centre interval).

**Limits:** CAD geometry and mesh checks are not a physical print test, creep test, or load
rating. Print the 3-piece fit coupon set first and verify thread smoothness and clamping before
printing the full stand plates.

## Rebuild

```sh
LC_ALL=C.UTF-8 TZ=UTC mechanical/case/tools/build_quick_release.sh
python3 -B mechanical/case/tools/check_quick_release.py
python3 -B mechanical/case/tools/render_quick_release.py \
  mechanical/case/research/quick-release mechanical/case/renders/stands/quick-release

# Optional clearance adjustments after coupon test:
QUICK_DOVETAIL_CLEARANCE=0.25 QUICK_THREAD_CLEARANCE=0.40 \
  LC_ALL=C.UTF-8 TZ=UTC mechanical/case/tools/build_quick_release.sh
```
