# Ride reader enclosure

A sealed, printable case for the Heltec Vision Master E290 (HT-VME290) and a LiPo cell up to 6 x 36 x 68 mm (`bat_t`, `bat_w`, `bat_l`), with a flush polycarbonate window and a fixed AMPS mount that bolts onto the XCGear dashboard mounting plate (XCDBP) of the Mako360 damper. It charges through a sealed IP67 USB-C panel jack, so the lid opens only for service. Background and decisions: [docs/live-pump-data-plan.md](../../docs/live-pump-data-plan.md).

For the whole build in order (parts, colour-coded wiring, assembly, flashing, first power-on), see the [build guide](../build-guide/index.html).

DIY and at your own risk. The reader is a glance display: the pump and CGM stay the source of truth, and nothing on it is for dosing decisions.

Everything is generated from one parametric file, [`enclosure.scad`](enclosure.scad). The STL files in [`stl/`](stl) and the previews in [`images/`](images) are exports of the default parameters. Every STL is exported in its print orientation, print face down, and prints on a Bambu Lab P1S in PETG HF without support (see Print settings).

![Exploded assembly](images/assembly.png)

## Parts

| File | Part | Material | Qty |
|---|---|---|---|
| `stl/body.stl` | Case body: E290 on four pillars with EPDM pads, chamfered locating pegs, battery behind it on foam tape, battery fences, pigtail clip, gasket ridge, six insert holes for the lid, four 5 mm feet at floor level for the screws into the AMPS mount, lanyard tab at the ribbon end. USB end wall: D-hole (15.8 mm dia, 15 mm flat, flat at the top) for the IP67 USB-C panel jack, counterbored inside to a 3 mm wall for the nut. Bottom long wall: 3 mm hole for the adhesive vent, keyed hole for the button plunger, with a guide shelf under it inside. Floor ribs closing the hold-up bay and the desiccant pocket at the USB end | PETG HF | 1 |
| `stl/body_no_jack.stl` | Body without the jack hole, for building before the jack arrives. Charging then means opening the lid | PETG HF | (1) |
| `stl/lid.stl` | Screw-on front bezel: window 34 x 72 mm with a 45 degree flare to the outer face, pocket for the 45 x 85 x 2 mm pane (fitted from inside), gasket groove, two feet that clamp the board's FPC-end corners, relief over the hold-up perfboard, `USB END` mark on the inner face; flat outer face | PETG HF, light colour | 1 |
| `stl/usb_clamp.stl` | USB-end board clamp: a bar that lies across the board's USB end beside the glass, located by the two peg tips and the board's end, and clamped by the pane | PETG HF | 1 |
| `stl/amps_mount.stl` | Fixed AMPS mount for the XCDBP plate's **portrait M5** holes: one flat 9 mm plate, 90 x 74.3 mm, between the case and the XCDBP. Hole pattern 30 mm along the case, 38 mm across it, with grommet holes and pockets that hide the screw heads under the case. Four M4 insert holes in the corners for the case's feet | PETG HF | 1 |
| `stl/amps_mount_landscape_M4.stl` | The same for the plate's **landscape M4** holes: 38 mm along the case, 30 mm across it. Print it instead of `amps_mount.stl`, not as well | PETG HF | (1) |
| `stl/button_boot_TPU.stl` | Sealed boot over the GPIO21 user button: flange, 45 degree cone, nub that presses the plunger | TPU 95A | 1 |
| `stl/button_plunger.stl` | Keyed wedge plunger from the boot to the user button on the underside of the board: pushed in, its ramp lifts the button. The rod has a pointed top and fits the wall only ramp-up | PETG HF | 1 |
| `stl/visor.stl` | Optional clip-on sun visor, one segment. Clips onto the top long edge between two screw lobes; the lid stays flat | PETG HF | (2) |
| `stl/pane_template.stl`, `stl/pane_template.svg` | Cut template for the pane: outer line = pane, inner opening = window (keep tape outside it). Print the STL, or print the SVG at 100 % | any | 1 |

Default overall size: 127.6 x 56.7 x **27.5 mm** closed: body 23.2 mm, lid 4.3 mm (flat outside; two feet reach 2.8 mm down inside the body). The six screw lobes make it 69.5 mm wide, the four feet 74.3 mm, and the lanyard tab reaches 9 mm past the ribbon end. The pane sits 1.8 mm above the e-paper; the whole active area stays visible up to about 28 degrees off-axis (the window is in the outer face, 4.6 mm above the e-paper at its narrowest).

## AMPS mount

![The case, the mount and the XCDBP plate, with every screw going in from above](images/assembly_mount.png)

The mount fits the [XCGear Dashboard Mounting Plate, XCDBP](https://shop.xcgear.com/collections/accessories/products/dashboard-mounting-plate-xcmdb1), an aluminium plate with threaded AMPS holes. **The plate needs XCGear's SR top clamp or EZ Mount.** It cannot be mounted on the standard or SX Mako360 top clamp.

**Every screw goes in from above; nothing is under the mount.** The mount is bolted to the plate first, with the case off. The case then stands on the mount, and four M4 x 12 screws go down through its feet, beside the case, into inserts in the mount's top face.

There is no pivot, so **the display sits at the angle of the plate**. The case's underside is 9 mm plus the lower grommet flange (about 2.4 mm) above the plate.

| Print | XCDBP holes | Pattern, case across the bike | Screws |
|---|---|---|---|
| `amps_mount.stl` (default) | AMPS portrait, M5 x 0.8 | 30 mm across the bike, 38 mm fore and aft | M5 button head |
| `amps_mount_landscape_M4.stl` | AMPS landscape, M4 x 0.7 | 38 mm across the bike, 30 mm fore and aft | M4 button head |

The plate also has portrait M4 holes. The default mount uses the larger, M5 ones.

- **Screw length.** The screws go into the plate's own threads, and **must not come out below the plate**, where the top clamp is. XCGear does not publish the plate's thickness, so measure it. Longest screw = washer + grommet sleeve + plate thickness: 7.4 mm + plate for M5, 7.2 mm + plate for M4 (with a 6.4 mm sleeve; measure yours). Take the next standard length down. Aim for at least one screw diameter of thread in the plate (5 mm for M5, 4 mm for M4). For example, M5 x 16 puts 8.6 mm into the plate, so it needs a plate at least 8.6 mm thick.
- **Order.** Mount onto the plate, then the case onto the mount: the case covers the AMPS screws. To take the case off, unclip the visor (it covers the two far-side screws) and undo the four M4 screws. The lid stays shut and the seal is not touched. The lid can also come off with the case still mounted.
- **Tool.** 3 mm hex key or driver for the M4 screws. The space straight above each one is 7.4 mm wide, down 18 mm beside the case: a long key or a thin driver fits, a 1/4 in bit holder does not.
- **The plate's size does not matter to the printed parts.** It is about 101 x 62 x 9 mm: the outline is **estimated from the product photo** and the thickness from the listed weight, neither is measured. The mount is about 6 mm wider than the plate on each long side. Only the AMPS screw length depends on the plate: measure its thickness.
- **Button-head screws only.** The M5 heads are 1.25 mm under the case floor (M4: 2.0 mm), so that the mount can move on its grommets. A socket cap head is too high: M5 would hit the floor, and M4 would leave almost no room to move.
- **Earlier parts.** The body and the mount are new and go together: a body without feet cannot be fixed to this mount. `mount_bar` is gone. The lid, USB-end clamp, visor, plunger, boot and pane of the 27.5 mm case still fit.

## Thickness

The case was 33.0 mm thick (body 24.9, lid 8.1) and is now 27.5 mm:

| Change | Saved |
|---|---|
| Battery space 10 to 6 mm (`bat_t`) | 4.0 mm |
| Lid made for a 2 mm pane instead of 3 mm (`pane_t`) | 1.0 mm |
| Floor 2.5 to 2.0 mm, all solid layers (`floor_t`) | 0.5 mm |

> **Measure the battery before you print the body.** 6 mm was judged by eye. A cell marked 103665 is nominally 10 mm thick, and it does not fit this body. Set `bat_t` to the measured thickness: each millimetre more makes the body 1 mm taller, and the lid stays the same. The model keeps 1.0 mm between the battery and the header tips for swelling (`bat_hdr_clear`): do not use it up.

Two stacks now need the same 27.5 mm, so shrinking only one of them saves nothing:

- **Board stack:** floor 2.0, tape 0.8, battery 6.0, clearance 1.0, header 9.0, PCB 1.6, e-paper 1.4, air 1.8, pane 2.0, tape 0.8, lip 1.1.
- **USB-C jack:** 1.2 mm of floor, the 21 mm counterbore for the 20 mm nut, 1.0 mm of rim, the 2.8 mm gasket groove, 1.5 mm of lid over it. To fit this, the lid joint sits 2.8 mm above the board (`lid_drop`) and the lid is thinner by as much.

Not trimmed: the EPDM pads (they sit beside the header's height and add nothing), the air gap (a 2 mm pane bends more than a 3 mm one, so it needs the 1.8 mm), the lip and the gasket groove.

What each further change would take off the board stack:

| Change | Board stack |
|---|---|
| Thinner battery | 1 mm per mm |
| 9 mm header desoldered | up to about 6 mm (the user button and other parts under the board then set the height) |
| Battery beside the board | up to about 7 mm, but the case grows by about 38 mm in width or 70 mm in length |

**With this jack, none of them makes the case thinner.** First the jack must go: a smaller nut (measure yours, `jack_nut_d`), another position, or no jack. After that the G9 hold-up bay is the next limit, at about 26.7 mm, because C1 lies with its 17.3 mm side upright. At 27.5 mm the bay adds nothing: the top of its perfboard sits in a shallow relief in the lid.

## Bill of materials

| Item | Qty | Notes |
|---|---|---|
| Heltec Vision Master E290, no-LoRa | 1 | Comes with a plug lead for its 1.25 mm 2-pin battery socket (Heltec: SH1.25-2P) |
| LiPo cell with protection circuit, up to 6 x 36 x 68 mm | 1 | The design started from a PL103665 (3000 mAh), nominally 10 mm thick: measure yours (see Thickness). Sold with a PH-2.0 plug, which does not fit the board: re-terminate it (see Battery connector). Check polarity with a meter against the board's +/- marks |
| Polycarbonate sheet 2 mm, UV-stabilised or hard-coated (Makrolon UV or Lexan Margard type) | 45 x 85 mm | Cut with the template, corners R2. Plain PC yellows and goes brittle in sun. For another thickness see Pane thickness |
| Anti-glare screen-protector film (matte PET) | a few 34 x 72 mm pieces | Replaceable tear-off on the pane's outer face, inside the window |
| IP67 USB-C panel jack, female panel to male FPC (0.1 m), D-hole 15.8 mm / 15 mm flat, with tethered dust cap | 1 | The charging port. Measure the nut and body behind the panel before printing (see Measure before you print) |
| Adhesive ePTFE protective vent, IP67 or better, outer diameter up to 12 mm, for a 3 mm hole | 1 | Gore adhesive-vent type. Stops pressure pumping and fogging; keep pressure-washer jets off it |
| Silica-gel sachet, up to 15 x 21 x 6 mm (about 0.5 g) | 1 + spares | Or loose indicating beads in a small Tyvek or coffee-filter pouch. Replace at every service |
| Acrylic foam tape 0.8 mm (VHB type) | ~300 mm | Pane to lid (a ring outside the window) and battery to floor |
| Closed-cell EPDM sponge strip 30 x 3 mm, adhesive-backed if available | ~340 mm | Cut a 3 mm wide strip for the gasket (about 330 mm, butt-joined), plus four pads about 3 x 4 mm for the board pillars |
| M3 brass heat-set inserts, 4.0 mm hole x 5.7 mm | 6 | Lid |
| M4 brass heat-set inserts, 5.6 mm hole x 8.1 mm | 4 | In the top face of the AMPS mount. A shorter insert fits too, but the screws pull it out of the top, so the long one holds better |
| M3 x 14 socket head screws, stainless | 6 | Lid (4.3 mm thick; the tip runs 4.0 mm past the insert into a clearance hole) |
| M4 x 12 socket head screws (ISO 4762), stainless, with M4 washers (9 mm outer diameter, 0.8 mm) | 4 | Case feet to AMPS mount, from above: 6.2 mm of thread in the mount. Do not use longer than M4 x 14: the tip would come close to the plate |
| AMPS screws into the XCDBP, **button head** (ISO 7380), stainless: M5 x 0.8, or M4 x 0.7 for the landscape mount | 4 | Length from the plate's thickness: see Screw length under AMPS mount |
| Washers: M5 (10 mm outer diameter, 1 mm thick), or M4 (9 mm, 0.8 mm) | 4 | |
| XCGear XCDBP plate, with the SR top clamp or EZ Mount it needs | 1 | See AMPS mount |
| Rubber grommets for a 3/8 in (9.5 mm) hole, 1/16 in (1.6 mm) panel groove, about 14 mm flange, with a metal sleeve | 4 | Vibration isolation between mount and plate. At most 6.4 mm long (`grommet_l`). The screw must clamp the sleeve, not the rubber: sleeve bore about 5.3 mm for M5, about 4.3 mm for M4. The printed holes are the same for both |
| Lanyard: 1.5-2 mm braided stainless cable with crimp loops, or 3 mm cord, about 250 mm | 1 | Tab on the case to the handlebar |
| Hot glue or neutral-cure silicone | | Battery connector lock, ribbon hold-down |
| Low-strength threadlocker (purple) | | Lid and feet screw tips, see Assembly |
| Hold-up parts (G9, see Hold-up power) | | Optional; parts in `hardware/holdup/README.md`. The bay takes C1 as the 1.5 F PHV-5R4V155-R, not the 3 F PHV-5R4V305-R |

## Print settings

Bambu Lab P1S, 0.4 mm nozzle, textured PEI plate (PETG bonds too well to smooth PEI; use glue stick there as a release layer). Start from the presets `Bambu Lab P1S 0.4 Std` and `0.20mm PETG HF` with Bambu PETG HF, and change only:

- **Support: off.** No part needs it. `check.sh` runs `overhang.py` on every exported STL: nothing above the first layer leans more than 45 degrees from vertical, and the only flat roofs are short bridges (longest 8.7 mm, the roof of the jack counterbore), which the default bridge settings print.
- Wall loops 4 (1.6 mm walls), top and bottom shell layers 5, sparse infill 40 % gyroid. Four walls make the plastic round every insert hole (1.8 to 2.4 mm wide) solid.
- Light colour for the body and lid: a dark case in the sun heats the e-paper and the LiPo.
- Nothing needs a brim or a raft.

| File (3MF of the same name) | Print face on the plate | Notes |
|---|---|---|
| `body.stl` | Floor | The feet and the lanyard tab lie on the plate with the floor. The jack D-hole (flat on top), the jack counterbore, the boot counterbore and the vent are teardrop-topped |
| `lid.stl` | Flat outer face | From the plate up, the window (45 degree flare), the pane pocket, groove, screw holes and the `USB END` mark each open upward; the two feet stand up |
| `usb_clamp.stl` | The long flat face that meets the pane | Feet and the end finger stand up |
| `amps_mount.stl`, `amps_mount_landscape_M4.stl` | The face that meets the plate | Every hole is vertical, and the grommet pockets open upward: no overhang and no bridge |
| `button_boot_TPU.stl` | Flange | **TPU 95A** (Bambu TPU 95A HF or similar, external spool, not the AMS), 100 % infill, 0.20 mm layers |
| `button_plunger.stl` | Blunt nose of the wedge | Rod stands up. 100 % infill, 0.12 mm layers for a smooth ramp |
| `visor.stl` | One end (the profile) | Straight extrusion. Print two |
| `pane_template.stl` | Flat | Or print `pane_template.svg` at 100 % on paper |

**Tolerances** are parameters: `tol` (0.25 mm per side on fits) and `hole_tol` (0.3 mm added to every printed hole). Print the pane template first: if the pane does not drop into the lid pocket cleanly, raise `tol`; if the inserts are loose or too tight, adjust `ins_d` (the insert hole, 4.0 mm).

## Battery connector

The board's battery socket is a 1.25 mm pitch 2-pin friction connector (Heltec calls it SH1.25-2P; earlier versions of this README called it MX1.25). The PL103665 is sold with a PH-2.0 plug. A connector that shakes out leaves the e-paper frozen on its last screen with no warning, so fix it in place:

1. **Re-terminate.** Cut the PH-2.0 plug off the cell and solder its leads to the plug lead that came with the board. Stagger the two joints by about 10 mm, cover each with heat-shrink and a sleeve over both. Check polarity with a meter before the first connection: a swapped pair can destroy the board. The G9 hold-up does not change this lead: its diode replaces Q1 on the board (see Hold-up power).
2. **Strain relief.** Twist the lead and press it into the floor clip, leaving a 10-15 mm slack loop between the clip and the socket. A pull then stops at the clip, and vibration does not load the socket.
3. **Lock (default).** After plugging in, run a bead of hot glue or neutral-cure silicone over the plug and socket and onto the PCB. Both peel off for service.
4. **Soldered option.** The most vibration-proof choice is to solder the leads straight to the board's battery pads, if your board exposes them (UNCONFIRMED: check the silkscreen and a meter). Keep the clip for strain relief. The cell then comes out only with a soldering iron.

## Assembly

The order matters in two places: the plunger goes in before the board, and the clamp goes on after it. The lid screws take a 2.5 mm hex key, the M4 feet screws 3 mm, and the AMPS button heads 3 mm (M5) or 2.5 mm (M4).

![The USB-end clamp on the board, lid off](images/usb_clamp.png)

1. **Inserts.** With a soldering iron at about 220 C (PETG), press six M3 inserts into the rim holes of the body. Press four M4 inserts into the corner holes of the AMPS mount, from its top face (the side with the wide pockets; the holes have a lead-in chamfer), at the same temperature. Keep them square and flush: an M4 insert that stands proud keeps the foot off the mount.
2. **USB-C jack.** Fit the jack from outside through the D-hole, its flat at the top, with its sealing washer or O-ring against the outer face; put the dust cap's tether ring over the thread under the flange, and tighten the nut inside the counterbore. The FPC lead's plug goes into the board in step 10.
3. **Vent.** Degrease the outer face of the bottom (rider-side) long wall around the 3 mm hole with isopropyl alcohol, centre the vent over the hole and press it down firmly for 10 s. It goes outside so water pressure pushes it onto the wall, and on the bottom wall so it faces down when mounted.
4. **Pane.** Cut the polycarbonate with the template (score and snap, or a fine saw; keep the protective film on until the end). Run 0.8 mm foam tape around the window on the lip inside the lid's pane pocket, keeping it outside the window, and press the pane in from the inside onto the tape. Water pressure pushes the pane onto this seal. A thin bead of neutral-cure silicone around the pane edge, inside the pocket, adds a second seal.
5. **Anti-glare film.** Cut a piece of matte screen-protector film 0.5 mm inside the template's inner opening (33 x 71 mm, round the corners) and apply it to the pane's outer face through the window. It is the tear-off: peel it and fit a new one when it is scratched or muddy.
6. **Gasket.** Cut a 3 mm wide strip from the EPDM sponge. Lay it into the lid's groove without stretching it and fix it there: use adhesive-backed strip, or a few dots of contact adhesive or CA along the groove floor. A gasket glued into the lid cannot fall out or twist when the lid is off, which is the usual reason a re-closed case leaks. Butt-join the ends with a dot of CA, with the joint on a long side away from a corner.
7. **Button (optional, `button21 = true`).** Before the board: push the plunger's rod through the keyed hole in the bottom long wall from inside. The rod's pointed side goes up, so it only fits with the wedge's ramp facing up, toward the underside of the board; the wedge lies on the guide shelf. Put a smear of silicone grease on the ramp and under the wedge (not on the rod's end). Seat the TPU boot in the counterbore outside, nub inward, with a ring of silicone under its flange, and **glue its nub to the rod's end** with a drop of gel CA (keep it out of the hole). The boot is the return spring: the ramp is too shallow for the button to push the plunger back, so an unglued plunger can stay in and hold the button down. Once cured, push the boot in and let go: the wedge must come back until its shoulders are about 0.4 mm from the wall.
8. **Hold-up (optional, G9).** Lay C1 on its side in the hold-up bay (USB-end corner, button side), the two cells one above the other against the long wall, leads toward the board, on a strip of foam tape; the perfboard lies flat on top of it on another strip, pushed against the end wall. Wire it as in `hardware/holdup/README.md`.
9. **Battery.** Stick the battery to the floor with foam tape, between the fences, against the FPC-end pillars, pigtail toward the USB end. Fit the lead into the floor clip (see Battery connector).
10. **Board.** Put an EPDM pad (about 3 x 4 mm) on each of the four pillar tops beside the peg. Plug the battery lead into the board's socket and the jack's FPC lead into the board's USB-C socket, then lower the board face up onto the pillars: the chamfered peg tips lead into the four mounting slots. The wedge must end up under the edge of the user button (the middle one, marked 21) without touching it. Hold the board down with a finger at the USB end (the wedge pushes it up, and only the closed lid holds it down) and push the boot: the button must click at about 1.4 mm of boot travel, before the boot is flush, and release when you let go. If it does not, see Button fit. Check it again with the lid on. Lock the battery plug (see Battery connector). Keep the display ribbon at the FPC end free of the wall; a dab of hot glue or Kapton holds it down against vibration.
11. **USB-end clamp.** Lay the clamp across the board's USB end, flat face up: the two USB-end peg tips go into the slots in its feet and its end finger hooks over the board's end at the antenna-side corner. It must not touch the glass (0.5 mm gap by design): the glass position is by eye, so if the foot lies on the glass, correct `panel_x0` and reprint the clamp. The closed lid's pane presses it onto the board's corners, so these corners are clamped like the FPC-end ones (which the lid clamps directly).
12. **Desiccant.** Drop the sachet into the pocket in the USB-end corner on the antenna side (between the floor rib, the end wall and the long wall).
13. **Lid.** The `USB END` mark on the inner face goes at the jack end. Check it: the wrong way round the lid can still land on the rim, but the window is then about 18 mm off the display and the board is loose. Screw it on with six M3 x 14 with a small drop of low-strength threadlocker on the thread tips only (keep it off the plastic and the pane: anaerobic threadlockers can crack polycarbonate). Tighten in a cross pattern until the lid lands on the rim. The landing sets the gasket compression (3 mm to 2 mm) and clamps the board onto the EPDM pads (3 mm compressed to 2 mm): at the FPC end by the lid's two feet, at the USB end through the pane and the clamp. Do not overtighten.
14. **Mount.** Fit the grommets into the AMPS mount. Put the mount on the XCDBP with its pockets up and fix it from above with four button-head screws and washers of the right length (see AMPS mount). Tighten until the washers clamp the grommet sleeves. The plate's threads are metal, so use threadlocker, but keep it off the PETG. Check that every screw head sits below the mount's top face and that no screw comes out below the plate. Set the case on the mount, the lanyard tab on the left as you read the display, its feet over the four inserts. Drive the four M4 x 12 screws with washers down through the feet, with a small drop of low-strength threadlocker on the tips only. Start all four before you tighten any, then tighten until each washer is held firmly: more only crushes the foot.
15. **Lanyard.** Loop the cable or cord through the hole in the case's tab and around the handlebar, short but not tight. If a foot or the mount breaks, the case hangs on the lanyard instead of falling.
16. **Visor (optional).** Last, because it covers the two far-side feet screws. Push each visor segment onto the top long edge (the antenna side), between two screw lobes, until the lower jaw clicks under the rim. If one works loose on rough ground, put a strip of foam tape inside its upper jaw.

## Pane thickness

The lid is made for a 2 mm sheet (`pane_t`). The pane hangs from the tape on the lip and its inner face presses on the USB-end clamp, so its thickness matters: a thinner sheet leaves the USB end of the board loose, a thicker one keeps the lid off the rim.

- **Another sheet:** measure it, set `pane_t` and reprint the lid. 3 mm makes the lid and the case 1 mm thicker. Nothing else changes.
- **`pane_spacer`** (a 1 mm frame that made a 2 mm sheet fit the earlier 3 mm lid) is gone: do not use one in this lid.
- **If the board moves:** check that `usb_clamp` is fitted, that all four EPDM pads are there (3 mm thick before squashing), and that the lid lands on the rim. The pegs only locate the board (about 0.6 mm of play across it and 0.3 mm along it, each way); the squashed pads are what hold it still. The FPC end does not depend on the pane: the lid's feet clamp it directly.
- **Rev B** is still made for a 3 mm pane. Its lid clamps all four corners, and nothing rests on the pane.

**Parts from the earlier 33 mm case:** the body, lid and visor are new, and fit only each other. The USB-end clamp, plunger and boot are unchanged and can be reused.

## Button fit

![Section through the user button: at rest and clicked](images/button_wedge.png)

The user button (red) is on the underside of the board and is pressed up, toward the PCB. The boot pushes the wedge in, and its ramp lifts the button.

- **Ramp.** The first part is at 45 degrees and only closes the gap. The part that presses is at 18 degrees (`wedge_ang`), because the switch body starts up to 0.5 mm nearer the wall than its actuator and stands only about 0.5 mm behind the actuator's face: a 45 degree ramp would hit the body before the button clicked.
- **Travel.** By design it clicks at 1.4 mm of boot travel. A full press (2.8 mm) lifts 0.70 mm, against 0.25 mm of switch travel. The spare covers a button 2.45 to 2.8 mm tall, the range between the two sources below.
- **Forces.** The rod's hole and the guide shelf, which ends 0.5 mm short of the actuator, take the down force. The board cannot lift: the closed lid already clamps it at all four corners (directly at the FPC end, through the pane and the clamp at the USB end). Press until it clicks, not harder: past the click only the switch stops your thumb.

If the button does not click, or is held down at rest, change one value, run `render.sh` and `check.sh`, and reprint **only the plunger**:

| What you see | Change |
|---|---|
| The boot goes in fully, no click | The button is shorter than modelled: lower `btn_h` by 0.2 |
| It stops early without a click, or clicks at rest | The button is taller: raise `btn_h` by 0.2 |

Better: measure from the PCB back to the button's face and set `btn_h` to that.

## Charging and service

- **Charging:** open the jack's cap, plug in a USB-C cable, and close the cap again afterwards. The lid stays shut. Charge above 0 C: the board's charger cannot sense the cell temperature. Firmware updates use the same port if your jack carries the USB data lines (check before relying on it).
- **Service** is the only reason to open the lid: battery, desiccant, a gasket check. Each time, replace the sachet, check that the gasket is still glued in, unbroken and springs back (replace it if it stays flat or has torn), and check the battery lock and the ribbon. Close it dry: not straight after a wet ride, and not in a humid room.
- **Washing:** hose only. IP67 covers immersion, not high-pressure jets: keep a pressure washer off the case, and especially off the vent and the jack, or take the reader off the bike first.

## Hold-up power (G9) space

A battery lead that comes out or a protection trip leaves the e-paper showing a stale screen as if it were current. The G9 hold-up keeps the board running for a few seconds after the battery goes, so the firmware can draw `NO DATA`, `POWER LOST`, `CHECK BATTERY`. The design is in [`hardware/holdup/README.md`](../holdup/README.md), and the firmware reads it on GPIO17 (`PIN_HOLDUP_SENSE` in `firmware/dirtbike-reader/src/board.h`). In short: D2, a low-Vf Schottky, replaces the board's Q1; C1 (1.5-3 F, 5.4 V) charges from VSYS through R1 and feeds VSYS back through U1, an LM66100 ideal diode; a 2N7002 (Q2) senses the battery side on GPIO17; about 50 mA for 6 s. Follow that README for the parts, the rework and the bench test. The battery lead itself is not changed: a diode in it would block charging.

- **Bay:** the USB-end corner on the button side, between the end wall, the bottom long wall, the board's USB-end pillar and a floor rib: 25 x 9.6 x 21.8 mm (`holdup_bay()` in `enclosure.scad`; `check.sh` tests it against the body, the board and the jack). It is about 24 mm from the antenna zone, and `enclosure.scad` asserts that it stays outside `antenna_keepout`, so the metal parts in it do not detune the antenna.
- **What goes in it:**
  - C1: the **1.5 F PHV-5R4V155-R**. Its body is at most 9.0 x 17.3 x 22.0 mm (two 8.5 mm cells side by side; Eaton, [PHV Supercapacitors data sheet](https://www.eaton.com/content/dam/eaton/products/electronic-components/resources/data-sheet/eaton-phv-supercapacitors-cylindrical-pack-data-sheet.pdf), Technical Data 4403, September 2024). Lay it on its side against the bottom long wall, the two cells one above the other, with the leads toward the board, bent up at the end of the body (2.5 mm allowed for the bend).
  - The perfboard lies flat on top of C1, against the end wall: it must stop 1.5 mm short of the board-side end of the bay, because the pane and the USB-end clamp reach down there. Its top sits in the relief in the lid. Bend C1's leads back to its first hole row. Size assumed: 3 x 9 holes at 2.54 mm, cut to about 7.6 x 22.9 mm, 1.6 mm thick, no more than 4.0 mm thick with U1 (SC-70-6), Q2 (SOT-23) and R1-R4 (0603 or 0805) on top and the solder joints and wire ends below. C1's leads go straight into it. If yours is larger, it does not fit: `perf_t` and the bay asserts in `enclosure.scad` set the limit.
  - D2 needs no bay space: it sits on the board, across Q1's pads.
  - Fix C1 to the floor with a strip of the acrylic foam tape, and the perfboard to C1 the same way, so neither rattles.
- **Why 1.5 F and not 3 F:** the PHV-5R4V305-R has the same cross-section but is 32.5 mm long. The 1.5 F bay already needed the case 10 mm longer (`usb_gap` 16 to 26 mm; the case was 117.6 mm long), and 3 F would need 10.5 mm more (`usb_gap = 36.5`). 1.5 F is inside the holdup README's 1.5-3 F range. The USB-C jack's 0.1 m FPC spans the extra length.

## Tests before the first ride

Run these with the reader fully assembled. Write down the results; they are the evidence behind the IP67 target.

1. **Submersion (IP67 check).** Powered off, dust cap on. Put a folded dry paper towel inside in place of the board if you want to test the case before risking the electronics. Hold the case 1 m under water (a bucket or a water butt, weighted) for 30 min. Dry the outside, open it, and look for any wet spot on the towel, the pane edge, the gasket line, the jack and the vent.
2. **Hose test.** Garden hose from all sides and from below for 2 min, powered off, cap on. Check inside.
3. **Fog test.** Leave the closed case in a warm room for an hour, then in a fridge for an hour, then in the sun. No mist should form inside the pane. Mist means wet air got in or was sealed in: dry the case, replace the sachet and check the vent.
4. **Shaker.** Run the reader powered and connected (faketandem or the pump) on a DIY shaker for 2 h: a random-orbit sander clamped upside down with the reader strapped to its pad by the AMPS mount, or a jigsaw with the blade removed clamped to a board. Pass: no new entries in the reset ring and no `NO PUMP LINK` from vibration alone. Afterwards check the lid screws, the AMPS and mount screws, the battery lock, the ribbon, the visors and the inside for loose parts.
5. **Drop.** Drop the powered reader in its case from handlebar height onto grass and onto gravel. It must reboot to `NO DATA` if it resets, and press the button: a full refresh that does not visibly redraw the whole screen means the panel is damaged.
6. **Link.** Check the BLE link through the closed case with the jack fitted (see Antenna).

After each of the first five rides: read the reset ring, check that the AMPS and mount screws are tight, and look inside for moisture after the first wet ride.

## In a crash

The fixed mount has no part that slips or breaks first on purpose; the earlier tilt joint did. A hard knock goes through the grommets into the mount and the case, and any of them can give way **(untested)**. The feet stick out and are the likeliest part to crack. The lanyard holds the case itself, so it still catches the case if a foot, an insert or the mount breaks. After any crash, check the feet, the lanyard tab, the mount, the grommets and the M4 inserts, and replace a cracked part: do not glue it.

## Measure before you print

Sources for the E290 values:

- **Heltec drawing:** the image in the HT-VME290 datasheet Rev 1.0 (May 2023), section 4 "Physical dimensions", PDF page 11.
- **DKE drawing:** the panel maker's DEPG0290BNS800F6 V2.1 specification, page 6.
- **V0.3.1 photos:** the ruler photos in Heltec's FCC report ([HT-VME290 FCC ID archive](https://resource.heltec.cn/download/HT-VME290/CT), "EUT Photos") and the back view on the [product page](https://heltec.org/project/vision-master-e290), scaled to the board outline, about +/- 0.2 mm.
- **Reference model:** a printable model of the board, "Heltec VisionMaster E290 LoRa mesh node fitting model" ([Printables 1146321](https://www.printables.com/model/1146321-heltec-visionmaster-e290-lora-mesh-node-fitting-mo)). Used for measurements only; not included here.
- **By eye:** seen on the real board, not measured.
- **Estimate:** from product photos or inference, marked `UNCONFIRMED` in `enclosure.scad`.

Measure the estimates on your board and parts with calipers and edit the parameter before printing; then run `render.sh` and `check.sh`.

**Check the slots first.** The Heltec drawing puts the slot centres 83.62 x 28.99 mm apart, but it shows an older board layout (battery socket near the middle) than the V0.3.1 board (battery socket at the USB end). For the V0.3.1 board: the reference model says 83.62 x 30.5, the locating pins of a case made for it ([Epook case](https://github.com/Marsara54/epook/tree/HEAD/case) by Marsara54, CC BY 4.0) 84.0 x 30.0, the FCC photos about 84.3 x 30.0 and the product photo about 84.8 x 30.2. The case uses 83.96 x 30.23, with 1.7 mm pegs in 2.3 mm slots, so any spacing from 83.4 to 84.5 mm along the board fits. Before the full print, measure yours; if it differs, set `slot_x` and `slot_cy`, and keep the peg (`slot_y`, `peg_y`) inside the slot and clear of the battery socket.

| Parameter | Default | What it is | Source |
|---|---|---|---|
| `brd_l`, `brd_w` | 87.96, 36.63 | Board outline | Heltec drawing |
| `brd_back_h` | 9.0 | PCB back to the header tips | Heltec drawing |
| `brd_pcb_t` | 1.6 | PCB thickness | Estimate: 12.01 overall (Heltec drawing) less the header, glass and adhesive; reference model 1.7 (the EPDM pads take up 0.1) |
| `brd_panel_stack` | 1.4 | E-paper glass plus adhesive above the PCB | Glass 1.20 +/- 0.10: DKE drawing. Adhesive 0.2: estimate |
| `bat_t` | 6 | Battery thickness, at its thickest point (see Thickness) | By eye |
| `slot_x`, `slot_cy` | 2.0, 3.2 | Centres of the four mounting slots from the short end and long edge. `slot_x` sets the pillars and pegs | Estimate: between the sources above |
| `slot_len`, `slot_wid` | 3.3, 2.3 | Slot size, long axis across the board | Estimate: reference model |
| `panel_l` | 79.0 | E-paper glass length | DKE drawing |
| `panel_x0`, `panel_x1` | 4.48, 83.48 | Ends of the glass on the board: centred. Set the lid's clamp corners and the USB-end clamp | By eye |
| `aa_l`, `aa_w` | 66.9, 29.06 | Active area | DKE drawing |
| `aa_cx` | 47.03 | Centre of the active area along the board. Sets the window and pane position | DKE drawing (3.00 mm from the glass end away from the ribbon), from `panel_x1` |
| `fpc_y0`, `fpc_y1` | 6, 30.6 | Display ribbon where it wraps the FPC end | Estimate |
| `ant_x0`, `ant_x1`, `ant_y0` | 67, 84, 30 | 2.4 GHz spring antenna zone, top edge at the USB end | Estimate |
| `jst_x0` .. `jst_y1` | 81.8–87, 4.2–12.5 | Battery socket (1.25 mm 2-pin) on the PCB back | Estimate |
| `usb_cy` | 18.5 | USB-C centre across the USB end | Estimate |
| `btn_x` | 62.7, 69.7, 76.6 | RST, user button (GPIO21), BOOT along the bottom edge | Estimate: V0.3.1 photos 63.1, 70.0, 76.8; reference model 62.5, 69.5, 76.5 |
| `btn_h` | 2.65 | PCB back to the button's face. The plunger works from 2.45 to 2.8, so measure this one | Estimate: V0.3.1 photos about 2.4-2.5 (a 2.5 mm part); reference model 2.8 |
| `btn_prot` | 0.55 | How far the actuator stands proud of the switch body | Estimate: typical part 0.5; reference model 0.7 |
| `btn_travel` | 0.25 | Actuator travel to the click | Estimate: typical part |
| `btn_act_y`, `btn_act_w`, `btn_act_l` | 1.7, 3.0, 2.5 | Actuator centre from the bottom long edge, and its size along and across the board | Estimate: V0.3.1 photos 1.65, 3.0, 2.0; reference model 1.75, 4.2, 3.0 |
| `btn_body_w`, `btn_body_y0`, `btn_body_y1` | 4.0, 0.1, 3.3 | Switch body: length along the board, and its two sides from the bottom long edge | Estimate: V0.3.1 photos 4.0, 0.15, 3.15; reference model 5.0, 0.1, 3.4 |
| `hdr_x0`, `hdr_l` | 4.1, 51.36 | Start and length of the 2 x 20 header on the PCB back | Length: Heltec drawing. Start: estimate, scaled off it |
| `jack_wall` | 3.0 | Wall thickness left at the jack by the inside counterbore: set it inside your jack's panel-thickness range | Estimate |
| `jack_nut_d`, `jack_nut_t` | 20, 3 | Jack nut across corners and thickness | Estimate |
| `jack_rear_d`, `jack_rear_l` | 14, 10 | Jack body behind the panel's inner face, up to where the FPC leaves it | Estimate |
| `usb_plug_l`, `usb_plug_w`, `usb_plug_h` | 10, 11, 4.5 | The jack's FPC plug in the board's USB-C socket | Estimate |
| `vent_pad_d`, `vent_hole` | 12, 3 | Your vent's outer diameter and the hole it needs | Estimate |
| `amps_pattern` | `portrait_M5` | Which XCDBP holes the mount uses; `landscape_M4` is exported as `amps_mount_landscape_M4.stl` | XCGear listing: hole types. 30 x 38 mm is the standard AMPS pattern |
| `xcdbp_l`, `xcdbp_w`, `xcdbp_t` | 101, 62, 9 | XCDBP plate outline and thickness, for the preview images only | Estimate: outline scaled off the product photo from the M5 holes; thickness from the listed weight |
| `foot_ins_d` | 5.6 | Hole for your M4 heat-set inserts | Typical for an M4 x 8.1 insert: check yours |
| `grommet_hole`, `grommet_panel`, `grommet_flange_d`, `grommet_l` | 9.5, 1.6, 14, 6.4 | Your grommets: hole, groove width, flange diameter, overall length | Estimate |

## Antenna

The board's 2.4 GHz antenna is a spring antenna on the top edge at the USB end. No lid screw or insert sits within `antenna_keepout` (15 mm) of that zone; `enclosure.scad` asserts this and refuses to render if a parameter change moves a screw into it. The nearest metal apart from the lid screws is the far-side M4 foot screw at the USB end, about 18 mm from the zone (17 mm on Rev B; the same assert covers the feet), and the USB-C jack's body, about 23 mm away at the end wall. The AMPS screw heads are about 20 mm below the PCB, and the aluminium XCDBP about 30 mm: nearer than with the earlier tilt mount, so check the link again on the bike. The hold-up bay is on the far side, about 24 mm away; the desiccant pocket beside the antenna holds no metal. The battery pouch overlaps about 5 mm of the antenna zone from about 10 mm below the PCB. If the BLE link to the pump is weak, check RSSI with the lid on and off before changing anything.

## Rev B board

`board = "revb"` sizes the case for the custom board in [../rev-b](../rev-b/README.md) (100 x 37 mm, parts on the battery side, panel bonded to the other side). The STLs are in `stl/revb/` (body, lid, visor, plunger, AMPS mount for the portrait M5 holes, pane template); the button boot is the same as for the E290. Its user button (SW1) is pressed sideways, so its plunger has a flat paddle instead of the wedge.

- **Board fixing.** No slots or pegs: a foam pad on a pillar under each corner and the lid on top clamp the board's corners, and an L-shaped fence at each corner locates it (0.25 mm clearance). The board keeps parts out of a 3.2 mm square at each corner for this.
- **Size.** 135.6 x 59.6 x 24.5 mm body, lid 8.1 mm: 32.6 mm overall. The slimming of the E290 case (see Thickness) is not applied here: Rev B keeps the 10 mm battery space, the 3 mm pane and the 2.5 mm floor.
- **Mount and vent.** The same four feet, 80 x 67.2 mm between the screws, so Rev B needs its own `stl/revb/amps_mount.stl`. The vent moved from x = 20 to x = 75 mm, between the button boot and the USB-end foot, because the ribbon-end foot now stands where it was.
- **Hold-up.** C1 is on the board, so there is no hold-up bay; the desiccant pocket moves to the button side of the USB end.
- **Antenna.** The ESP32-S3-MINI-1 antenna overhangs the board's top edge by 4.7 mm (x 70-86 mm); the inside is 0.8 mm wider than that overhang and the middle lid screw moves to x = 38 mm, so every screw stays 15 mm from the antenna (asserted).
- **Print orientation** is the same as for the E290 (Print settings above): every STL as exported, no supports. `check.sh` runs every interference test for both boards and the overhang test on every STL in `stl/revb/`. Rev B needs no USB-end clamp.
- The J2 battery socket height (6 mm) and the panel position on the board (3.5 mm from the FPC end) are UNCONFIRMED until the first boards are measured.

## Changing the design

Install OpenSCAD 2021.01 or later. Edit parameters in the Customizer (they are grouped by section) or with `-D`:

```sh
openscad -D 'part="body"' -D 'usb_panel="none"' -o body_no_jack.stl hardware/enclosure/enclosure.scad
```

- `hardware/enclosure/render.sh` regenerates every STL (Rev B ones in `stl/revb/`), the pane SVG and the PNG previews (`images/print_*.png` show each part as it sits on the plate).
- `hardware/enclosure/check.sh` intersects the parts with each other and with models of the board, battery, USB-C jack and plug, hold-up bay, desiccant sachet, pane and screws, and fails if any pair overlaps; it also checks that the USB-end clamp touches both the board and the pane, moves the button wedge from rest to full stroke (clear of the button at rest, clicks it without touching the switch body, still clicks for the button positions of both sources and with the rod tipped by all its play), and checks the AMPS mount in each variant (portrait M5, landscape M4, and without grommets): AMPS screws clear of the case with the grommets squashed 1 mm, a straight way in from above for the AMPS screws (case off) and for the feet screws with a 7.4 mm driver (case closed, visor off), no feet screw coming out under the mount, and the lanyard clear of the case. It also tests that the vent's disc has a flat place on the wall. It first runs a self-test that a known overlap is reported, so a broken OpenSCAD setup cannot pass silently. It runs every test for both boards (`board = "e290"` and `"revb"`), then runs `overhang.py` on every STL in `stl/` and `stl/revb/` and fails if one, as exported, has a downward face above the first layer steeper than 45 degrees from vertical, or a flat roof longer than 10 mm. Run it after any parameter change, after `render.sh`.
- `hardware/enclosure/export.sh <folder>` writes the print files for the E290 parts into a folder: a 3MF per part (print orientation, centred on the P1S plate, opens the right way up in Bambu Studio), a STEP per part (FreeCAD, faceted from the STL; set `FREECADCMD`, for example to `/mnt/c/Program Files/FreeCAD 26.3/bin/freecadcmd.exe` under WSL) and the pane SVG.

Set `OPENSCAD=/path/to/openscad` for either script if OpenSCAD is not on the `PATH`.
