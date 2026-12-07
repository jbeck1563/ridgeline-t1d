# Ride reader enclosure

A sealed, printable case for the Heltec Vision Master E290 (HT-VME290) and a 3000 mAh PL103665 LiPo, with a flush polycarbonate window and an angle-adjustable AMPS mount for the dashboard perch on the Mako360 damper. Background and decisions: [docs/live-pump-data-plan.md](../../docs/live-pump-data-plan.md).

Everything is generated from one parametric file, [`enclosure.scad`](enclosure.scad). The STL files in [`stl/`](stl) and the previews in [`images/`](images) are exports of the default parameters.

![Exploded assembly](images/assembly.png)

## Parts

| File | Part | Material | Qty |
|---|---|---|---|
| `stl/body.stl` | Case body: E290 on four pillars with EPDM pads, battery behind it on foam tape, battery fences, pigtail clip, gasket ridge, six insert holes for the lid and four blind insert bosses underneath for the mount adapter | ASA or PETG | 1 |
| `stl/body_usb_panel.stl` | Body variant with the D-shaped hole (15.8 mm dia, 15 mm flat) for the IP67 USB-C panel jack in the USB end wall. Use instead of `body.stl` only when fitting the jack | ASA or PETG | (1) |
| `stl/lid.stl` | Screw-on front bezel: window 33 x 71 mm with a 45 degree flare to the outer face, pocket for the 45 x 85 x 2 mm pane (fitted from inside), gasket groove, recess over the e-paper; flat outer face | ASA or PETG, light colour | 1 |
| `stl/mount_adapter.stl` | Plate screwed under the body, with the serrated tongue of the tilt joint | ASA or PETG | 1 |
| `stl/amps_base.stl` | AMPS base plate, 30 x 38 mm pattern, grommet holes, serrated ears and M5 nut trap | ASA or PETG | 1 |
| `stl/amps_base_8-32_no_grommets.stl` | Base variant: plain #8-32 clearance holes, no grommets | ASA or PETG | (1) |
| `stl/button_boot_TPU.stl` | Sealed dome boot over the GPIO21 user button | TPU 95A | 1 |
| `stl/button_plunger.stl` | Square plunger from the boot to the user button | PETG | 1 |
| `stl/pane_template.stl`, `stl/pane_template.svg` | Cut template for the pane: outer line = pane, inner opening = window (keep tape outside it). Print the STL, or print the SVG at 100 % | any | 1 |

Default overall size: body 117.6 x 56.7 x 24.9 mm, lid 7.1 mm (flat). The pane sits 1.8 mm above the e-paper; the whole active area stays visible up to about 23 degrees off-axis (the window is in the outer face, 4.6 mm above the e-paper at its narrowest).

## Bill of materials

| Item | Qty | Notes |
|---|---|---|
| Heltec Vision Master E290, no-LoRa | 1 | |
| PL103665 LiPo, 3000 mAh, MX1.25 2-pin pigtail | 1 | Check the polarity against the board's silkscreen before plugging in |
| Polycarbonate sheet 2 mm | 45 x 85 mm | Cut with the template, corners R2 |
| Acrylic foam tape 0.8 mm (VHB type) | ~300 mm | Pane to lid (a 5 mm ring outside the window) and battery to floor |
| EPDM foam strip 30 x 3 mm | ~340 mm | Cut a 3 mm wide strip for the gasket (about 330 mm, butt-joined), plus four pads about 3 x 4 mm for the board pillars and two 3.3 x 2 mm pads for the USB-end board corners |
| M3 brass heat-set inserts, 4.0 mm hole x 5.7 mm | 10 | 6 lid, 4 mount adapter |
| M3 x 12 socket head screws, stainless | 6 | Lid |
| M3 x 6 socket head screws, stainless | 4 | Mount adapter to body (an M3 x 8 bottoms out in the 6.2 mm blind hole) |
| M5 x 30 bolt, M5 nyloc nut, 2 washers | 1 | Tilt pivot |
| AMPS screws to the perch, M5 (default) or #8-32, with washers | 4 | Thread size unconfirmed; check it on the perch. Length depends on the perch thread depth; about 16 mm with grommets |
| Rubber grommets for a 3/8 in (9.5 mm) hole, 1/16 in (1.6 mm) panel groove, about 14 mm flange | 4 | Vibration isolation between plate and perch. Prefer the kind with a metal sleeve so the screw clamps the sleeve, not the rubber |
| Optional: threaded IP67 USB-C panel jack, D-hole 15.8 mm / 15 mm flat, with dust cap | 1 | Later add-on; print `body_usb_panel.stl` |

## Print settings

- **Material.** ASA for the case if you can print it (UV stable, holds shape in a hot sun); PETG is fine. Use a light colour: a dark case in the sun heats the e-paper and the LiPo.
- 0.4 mm nozzle, 0.2 mm layers, 4 perimeters (1.6 mm walls), 5 top and bottom layers, 40 % gyroid infill. Walls and the floor around the insert holes need solid plastic for the inserts to grip.
- **Body:** floor down. No supports needed (the button counterbore and the USB D-hole are small horizontal holes).
- **Lid:** as exported (flat outer face on the bed). No supports and no bridges: from the bed up, the window (with its 45 degree flare), then the pane pocket, then the e-paper recess, groove and screw holes each open upward and are as wide as or wider than what is below them. `check.sh` tests the exported `stl/lid.stl` for overhangs steeper than 45 degrees.
- **Mount adapter:** as exported (plate on the bed, tongue up). No supports.
- **AMPS base:** plate down, ears up. No supports; the nut trap is oriented to print without them.
- **Button boot:** TPU, 100 % infill, slow. **Plunger:** PETG, flat.
- **Tolerances** are parameters: `tol` (0.25 mm per side on fits) and `hole_tol` (0.3 mm added to every printed hole). Print the pane template first: if the pane does not drop into the lid pocket cleanly, raise `tol`; if the inserts are loose or too tight, adjust `ins_d` (the insert hole, 4.0 mm).

## Assembly

1. **Inserts.** With a soldering iron at about 220 C (PETG) or 245 C (ASA), press the six M3 inserts into the rim holes of the body and the four into the bosses under the floor. Keep them square and flush.
2. **Pane.** Cut the polycarbonate with the template (score and snap, or a fine saw; keep the protective film on until the end). Run 0.8 mm foam tape around the window on the lip inside the lid's pane pocket, keeping it outside the window, and press the pane in from the inside onto the tape. Water pressure pushes the pane onto this seal. A thin bead of neutral-cure silicone around the pane edge, inside the pocket, adds a second seal.
   Then cut two 3.3 x 2 mm pads from the 3 mm EPDM and stick each to the pane's inner face with a piece of 0.8 mm foam tape, at the pocket end next to the lid's wide flat area (the USB end): 1.2 mm in from the pane's short edge and 8.6 mm in from each long edge, the 3.3 mm side along the pane. The pane covers the board's USB-end corners, so these pads clamp them through the pane; they sit beside the locating pegs, clear of the peg tips and the e-paper glass.
3. **Gasket.** Cut a 3 mm wide strip from the EPDM, lay it into the lid's groove without stretching it, and butt-join the ends with a dot of CA glue. Put the joint on a long side, away from a corner.
4. **Battery.** Stick the battery to the floor with foam tape, between the fences, against the FPC-end pillars, pigtail toward the USB end. Press the twisted pigtail into the floor clip so a pull on the cable stops at the clip, not at the connector.
5. **Board.** Put a small EPDM pad on each of the four pillar tops beside the peg. Plug the pigtail into the board's MX1.25 socket, then lower the board face up onto the pillars so the pegs go through the four mounting slots. Keep the display ribbon at the FPC end free of the wall; a dab of hot glue or Kapton holds it down against vibration.
6. **Button (optional, `button21 = true`).** Push the plunger into the square hole from inside, paddle facing the user button; seat the TPU boot in the counterbore outside, with a ring of silicone under its flange.
7. **Lid.** Screw the lid on with six M3 x 12 screws, tightening in a cross pattern until the lid lands on the rim. The lid's two flat FPC-end corners and the two pads on the pane (3.8 mm compressed to 3.2 mm) clamp the board onto the EPDM pads (3 mm compressed to 2 mm); do not overtighten.
8. **Mount.** Screw the mount adapter under the body with four M3 x 6 screws. Fit the grommets into the AMPS base, screw it to the perch, then join the adapter tongue between the base ears with the M5 bolt, set the tilt (15 degree serration steps), and tighten the nyloc nut.
9. **Charging.** Undo the six lid screws, lift the lid, and plug the USB-C cable into the board; there is 16 mm of room for a right-angle plug at the USB end. Charge above 0 C. Check the gasket is seated before closing.

Before the first ride, check the BLE link through the closed case (see Antenna below) and do a hose-down test with the case powered off.

## Measure before you print

The Heltec datasheet's "Physical dimensions" page is empty and Heltec publishes no mechanical drawing for the E290, so only the outline (87.96 x 36.63 x 12 mm, Heltec product page) and the display's active area (66.9 x 29.06 mm, the panel maker's drawing) are confirmed. Every other board position was taken from product photos and is marked `UNCONFIRMED` in `enclosure.scad`. Measure these on your board with calipers and edit the parameter before printing; then run `check.sh`.

| Parameter | Default | What it is |
|---|---|---|
| `brd_pcb_t` | 1.0 | PCB thickness (1.0 or 1.2) |
| `brd_panel_stack` | 1.4 | E-paper glass plus adhesive above the PCB |
| `slot_x`, `slot_cy`, `slot_len`, `slot_wid` | 1.6, 3.1, 3.7, 2.3 | Four mounting slots: centre from the short end and long edge, size. Sets the pillars and pegs |
| `panel_x0`, `panel_x1` | 3.85, 84.1 | Ends of the e-paper glass on the board. Sets the lid's clamp corners and the USB-end pads |
| `aa_cx` | 46.6 | Centre of the active area along the board. Sets the window and pane position |
| `fpc_y0`, `fpc_y1` | 6, 30.6 | Display ribbon where it wraps the FPC end |
| `ant_x0`, `ant_x1`, `ant_y0` | 67, 84, 30 | 2.4 GHz spring antenna zone, top edge at the USB end |
| `jst_x0` .. `jst_y1` | 81.8–87, 4.2–12.5 | Battery MX1.25 socket on the PCB back |
| `usb_cy` | 18.5 | USB-C centre across the USB end |
| `btn_x` | 62.5, 69.2, 76.6 | RST, user button (GPIO21), BOOT along the bottom edge |
| `btn_z`, `btn_face_y` | -1.0, -0.5 | Button height relative to the PCB back, and how far its actuator stands past the board edge |
| `hdr_x0` | 3.3 | Start of the 2 x 20 header on the PCB back |
| AMPS screw | M5 | `amps_screw = "M5"` or `"8-32"`; the perch thread is unconfirmed. `amps_rot` turns the pattern 90 degrees |

## Antenna

The board's 2.4 GHz antenna is a spring antenna on the top edge at the USB end. No lid screw or insert sits within `antenna_keepout` (15 mm) of that zone; `enclosure.scad` asserts this and refuses to render if a parameter change moves a screw into it. The only metal nearby is two mount-adapter inserts under the floor, beyond the board's end and about 20 mm below the antenna. The battery pouch overlaps about 5 mm of the antenna zone from about 10 mm below the PCB; if the BLE link to the pump is weak, check RSSI with the lid on and off before changing anything.

## Changing the design

Install OpenSCAD 2021.01 or later. Edit parameters in the Customizer (they are grouped by section) or with `-D`:

```sh
openscad -D 'part="body"' -D 'usb_panel="hole"' -o body.stl hardware/enclosure/enclosure.scad
```

- `hardware/enclosure/render.sh` regenerates every STL, the pane SVG and the PNG previews.
- `hardware/enclosure/check.sh` intersects the parts with each other and with a model of the board and battery (body vs lid, body vs board and battery, lid vs board, button parts vs body, lid and board, adapter vs body, USB-end pads vs body, board and lid), and fails if any pair overlaps. It then runs `overhang.py` on `stl/lid.stl` and fails if the lid, as exported, has a downward face above the first layer steeper than 45 degrees from vertical. Run it after any parameter change, after `render.sh`.

Set `OPENSCAD=/path/to/openscad` for either script if OpenSCAD is not on the `PATH`.
