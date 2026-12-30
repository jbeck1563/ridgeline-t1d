// Dirt bike glucose reader enclosure for the Heltec Vision Master E290 (HT-VME290), or, with
// board = "revb", for the custom Rev B board (hardware/rev-b).
// Units: mm. Render one part with:  openscad -D 'part="body"' -o body.stl enclosure.scad
// Parts: body, lid, usb_clamp (E290 only), amps_mount, mount_bar, button_boot (TPU), button_plunger,
//        visor, pane_template, pane_template_2d, assembly. Each part is exported in its print orientation:
//        the face that goes on the bed is at z = 0 (see the README, Print settings).
//
// Board frame used throughout (looking at the display, as mounted):
//   x along the board, 0 = display-ribbon (FPC) end, brd_l = USB-C end;
//   y across the board, 0 = button edge (bottom, rider side), brd_w = header/antenna edge (top);
//   z up out of the display. The body sits with its floor at z = 0.
// E290 sources: "Heltec drawing" is the image in the HT-VME290 datasheet Rev 1.0, section 4 (PDF page 11);
// "DKE drawing" is the panel maker's DEPG0290BNS800F6 V2.1 spec, page 6. Values marked UNCONFIRMED are
// estimates from photos or inference. The Heltec drawing shows an older board layout than the V0.3.1 board
// in the photos (battery socket elsewhere). Check your board before printing (README, Measure before you print).

/* [Part] */
part = "assembly"; // [assembly, body, lid, usb_clamp, amps_mount, mount_bar, button_boot, button_plunger, visor, pane_template, pane_template_2d]
explode = 0;       // assembly only: gap between parts

/* [Board variant] */
board = "e290";    // [e290, revb] Heltec Vision Master E290, or the Rev B board of hardware/rev-b
revb = board == "revb";

/* [Print tolerances] */
tol = 0.25;        // clearance per side on sliding/drop-in fits
hole_tol = 0.3;    // added to every printed hole diameter (FDM holes print small)
$fn = 48;          // a multiple of 8, so the 45 degree tangent of every teardrop is a vertex

/* [Board: E290, or Rev B where the two differ] */
// Rev B values come from hardware/rev-b/kicad (outline, part bodies on F.Fab); its parts face the battery
// (PCB back), the GDEY029T94 panel is bonded to the other face, the FPC wraps round the x = 0 edge.
brd_l = revb ? 100 : 87.96;          // Heltec drawing / Rev B outline
brd_w = revb ? 37 : 36.63;           // Heltec drawing / Rev B outline
// E290 UNCONFIRMED: Heltec drawing 12.01 overall - 9.00 header - brd_panel_stack = 1.61; Rev B ordered at 1.6
brd_pcb_t = 1.6;
brd_panel_stack = 1.4;  // EPD 1.20 +-0.10 (DKE drawing; GDEY029T94 about the same) + 0.2 adhesive, UNCONFIRMED adhesive
// PCB back to the lowest part over the battery: E290 2x20 header tips (Heltec drawing); Rev B the J2 battery socket
// (JST S2B-PH-SM4-TB, height UNCONFIRMED: taken as 6.0)
brd_back_h = revb ? 6.0 : 9.0;
// Mounting slots of the V0.3.1 board, UNCONFIRMED: the Heltec drawing (83.62 x 28.99 between centres) shows an older
// board; two photos, a printed case and a reference model give 83.6..84.8 x 30.0..30.5 (README, Check the slots first)
slot_x = 2.0;           // slot centre from each short end
slot_len = 3.3;         // slot length along y
slot_wid = 2.3;         // slot width along x
slot_cy = 3.2;          // slot centre from each long edge (slot spans 1.55..4.85)
slot_y = 3.05;          // peg centre: low in the slot, clear of the battery socket
panel_l = 79.0;         // EPD glass length (DKE drawing; GDEY029T94 the same)
// EPD glass start on the board: Rev B bonding line (hardware/rev-b/README.md); E290 glass centred on the board,
// seen by eye on the real board, not measured
panel_x0 = revb ? 3.5 : (brd_l - panel_l) / 2;
panel_x1 = panel_x0 + panel_l;
aa_l = 66.9;            // active area (DKE drawing)
aa_w = 29.06;
// active-area centre: E290 3.00 from the glass end away from the FPC (DKE drawing), so it follows panel_x0;
// Rev B UNCONFIRMED, 8.1 FPC-end border
aa_cx = revb ? panel_x0 + 8.1 + aa_l / 2 : panel_x1 - 3.0 - aa_l / 2;
aa_cy = brd_w / 2;      // DKE drawing: equal 3.82 margins
fpc_y0 = revb ? 11 : 6; fpc_y1 = revb ? 26 : 30.6; // display ribbon wrapping the FPC end (E290 UNCONFIRMED, photo; Rev B J3 +-1.5)
// 2.4 GHz antenna zone at the top edge, USB end (E290 UNCONFIRMED, photo). Rev B: the ESP32-S3-MINI-1
// antenna overhangs the board edge by 4.7 mm, on the PCB back.
ant_x0 = revb ? 70 : 67; ant_x1 = revb ? 86 : 84;
ant_y0 = revb ? 36.6 : 30; ant_y1 = revb ? 41.7 : brd_w;
jst_x0 = 81.8; jst_x1 = 87;  // battery socket (1.25 mm 2-pin, Heltec: SH1.25-2P) on the PCB back, UNCONFIRMED (photo)
jst_y0 = 4.2;  jst_y1 = 12.5;
usb_cy = revb ? 27.5 : 18.5;  // USB-C centre on the USB end, on the PCB back (E290 UNCONFIRMED, photo)
btn_x = revb ? [50] : [62.7, 69.7, 76.6];  // E290: RST, GPIO21 user button, BOOT on the bottom edge, UNCONFIRMED (photos, reference model); Rev B: SW1
btn_i = revb ? 0 : 1;   // the user button the plunger presses
// Rev B part bodies on the PCB back (F.Fab outlines, board frame): [x0, x1, y0, y1, height]
rb_parts = [[59.0, 67.0, 25.55, 33.25, 6.0],  // J2 battery socket
            [71.25, 93.35, 1.95, 19.35, 9.0],  // C1 1.5 F hold-up supercap, lying flat
            [70.25, 85.75, 21.1, 41.65, 2.6],  // U1 ESP32-S3-MINI-1, antenna past the top edge
            [92.57, 100.0, 22.98, 32.02, 3.3], // J1 USB-C receptacle (GCT USB4105), mouth flush with the board end
            [13.95, 19.05, 3.45, 8.55, 4.0]];  // L2 panel boost inductor
rb_low = 2.0;           // every other part: 2 mm or less, outside the corner clamp squares
rb_corner = 1.5;        // Rev B: board supported and clamped at its four corners (no mounting holes)
rb_clamp = 3.2;         // part-free square at each corner (CORNER-n rule areas in hardware/rev-b)
// 2x20 female header (top edge, PCB back): length from the Heltec drawing, start UNCONFIRMED (scaled off that drawing)
hdr_x0 = 4.1; hdr_l = 51.36;

/* [Battery] */
// E290: the thickness of the cell in hand, seen by eye, not measured: MEASURE IT before printing. (A cell marked 103665
// is nominally 10 mm thick.) Each mm here is a mm of case. Rev B: PL103665, 3000 mAh.
bat_t = revb ? 10 : 6;
bat_w = 36; bat_l = 68;
bat_x0 = 4.0;           // stops against the FPC-end pillars and bosses
bat_tape_t = 0.8;       // acrylic foam tape under the battery
// header tips (Rev B: J2) to battery top. Rev B is raised to 3.6 so the end wall is tall enough for the
// IP67 jack's 20 mm nut: the jack, not the board, sets the Rev B case height.
bat_hdr_clear = revb ? 3.6 : 1.0;
bat_clear = 0.4;        // fence clearance per side
fence_t = 1.2; fence_h = 4;

/* [Case] */
floor_t = revb ? 2.5 : 2.0;
wall_lo = 3.0;          // lower wall
fpc_gap = 2.0;          // board FPC end to end wall (ribbon bend)
usb_gap = revb ? 22.0 : 26.0; // board USB end to end wall: the 90-degree USB-C plug, the pigtail and (E290) the G9 hold-up bay (c1_l)
in_r = 2.0;             // interior corner radius
pad_t = 3.0;            // EPDM pad under each board corner, free
pad_c = 2.0;            // pad when the lid is closed (33% compression)
post_wx = 3.0;          // board support pillar footprint at each slot
post_wy = revb ? 2.8 : 2 * (jst_y0 - 0.2 - slot_y); // E290: 0.2 mm off the battery socket (photo-derived position)
peg_x = 1.7; peg_y = 1.8; peg_proud = 1.0; // locating pegs through the slots
peg_chamfer = 0.5;      // lead-in on the peg tips
clip_x0 = 76; clip_y = 6.0; clip_gap = 2.0; clip_h = 6; // pigtail clip on the floor

/* [Gasket and lid] */
gasket_w = 3.0;         // EPDM cut to 3 mm wide from the 30 x 3 mm strip
gasket_t = 3.0;
groove_w = gasket_w + 0.4;
groove_d = 2.8;
ridge_w = 1.6;
ridge_h = 0.8;          // compressed gasket = groove_d - ridge_h
g_in = 1.2;             // groove inner edge from the interior wall line
rim_w = g_in + groove_w + 1.2; // wall at the rim
rim_h = 6;              // height of the thick rim band
face_proud = 0.05;      // the flat faces at the jack and the boot stand this far proud of the rim, so no face of the
                        // exported mesh is coplanar with another (coplanar unions export as self-intersecting STL)
lid_lip = 1.1;          // window frame on the outer face; the pane seats against it from inside
pane_gap = 1.8;         // pane to EPD glass
pane_w = 45; pane_l = revb ? 83 : 85; pane_t = revb ? 3.0 : 2.0; pane_r = 2.0; // UV-stabilised polycarbonate
tape_t = 0.8;           // acrylic foam tape pane-to-lip
win_w = 34; win_l = 72; win_r = 1.0; // 5.5 mm tape border on the pane; keeps ~28 deg off-axis view with the 2 mm pane
pocket_d = pane_t + tape_t;              // pane + tape under the lip
recess_d = brd_panel_stack + pane_gap;   // PCB front to the pane
// The rim stands this far above the PCB front, and the lid is thinner by the same amount: the overall thickness stays
// the same, but the end wall gets tall enough for the jack's 20 mm nut. Two feet under the lid reach down to the board.
lid_drop = revb ? 0 : 2.8;
lid_t = pocket_d + recess_d + lid_lip - lid_drop;
lid_skin = 1.5;                          // least plastic left over the gasket groove
// The pane pocket opens to the underside, so the lid cannot reach the USB-end board corners (under the
// pane). A printed clamp (usb_clamp) sits on those corners, located by the two USB-end peg tips and the
// board's end, and the pane presses it down: it is recess_d thick, so it clamps at the same height as the
// lid's FPC-end feet. The EPDM pads under the board are the spring at both ends.
clamp_x0 = panel_x1 + 0.5;              // clear of the e-paper glass
clamp_foot = 6.6;                       // foot length along each USB-end corner, across the board
clamp_lift = peg_proud + 0.3;           // underside lift between the feet and over the peg tips
clamp_finger = 0.8;                     // end finger: reaches this far below the PCB front, over the board end
clamp_x1 = brd_l + 0.15 + 0.9;          // 0.15 off the board end, 0.9 thick

/* [Lid screws: M3 + brass heat-set inserts] */
ins_d = 4.0;            // insert hole (M3 x 5.7 short insert)
ins_l = 5.7;
m3_clear = 3.4;
screw_e = g_in + groove_w + 1.2 + ins_d / 2; // screw centre outside the interior line
lobe_r = ins_d / 2 + 2.4;
screw_l = 14;           // M3 x 14: the lid, and the AMPS mount at the ribbon end
screw_tip = 3.0;        // clearance hole past the insert for the screw tip
antenna_keepout = 15;   // no brass within this distance of the antenna zone
mid_screw_x = 38;       // Rev B only: clear of the antenna (top row) and the button boot (bottom row)

/* [Sealed charging: IP67 USB-C panel jack] */
usb_panel = "hole";     // [none, knockout, hole] D-hole for the IP67 USB-C panel jack in the USB end wall
usb_d = 15.8; usb_flat = 15.0; usb_z = revb ? 13 : 11.7; usb_skin = 0.6;
jack_wall = 3.0;        // wall left at the jack by an inside counterbore: match the jack's panel range, UNCONFIRMED
jack_floor = 1.2;       // least plastic under the counterbore, which reaches below the floor's top face
jack_nut_d = 20; jack_nut_t = 3;   // jack nut across corners and thickness, UNCONFIRMED (measure your jack)
jack_rear_d = 14; jack_rear_l = 10; // jack body behind the panel face, where the FPC leaves it, UNCONFIRMED
usb_plug_l = 10; usb_plug_w = 11; usb_plug_h = 4.5; // jack's FPC USB-C plug in the board socket, UNCONFIRMED

/* [Vent, desiccant and hold-up bay] */
vent = true;            // hole for an adhesive ePTFE vent on the outside of the bottom (rider-side) long wall
vent_x = revb ? 20 : 30; vent_z = revb ? 9 : 7.5; vent_hole = 3.0;
vent_pad_d = 12;        // flat needed around the hole for the vent's adhesive ring, UNCONFIRMED (check your vent)
rib_t = 1.0; rib_h = 8; // floor ribs closing the desiccant pocket and the hold-up bay
// G9 hold-up (hardware/holdup): C1 lies on its side along the bottom long wall, the two cells one above
// the other, leads toward the board, bent up into the perfboard, which lies on top of C1.
// C1 = Eaton PHV-5R4V155-R (1.5 F), maximum body size from the Eaton PHV data sheet (Technical Data 4403, Sept 2024).
// The 3 F PHV-5R4V305-R has the same cross-section but is 32.5 long: it needs usb_gap = 36.5.
c1_t = 9.0; c1_w = 17.3; c1_l = 22.0;  // across the case, height, along the case
c1_lead = 2.5;          // lead bend at the end of the body
perf_t = 4.0;           // perfboard 7.6 x 22.9 (3 x 9 holes, 2.54 mm): 1.6 board, SMD parts above, solder below; assumed
cap_h = c1_w + 0.5 + perf_t; // hold-up bay height above the floor; the perfboard's top is in a relief in the lid
perf_l = 22.9;

/* [Other ports] */
button21 = true;        // sealed glove button for GPIO21: TPU dome boot outside, PETG plunger inside
// E290: the buttons sit on the PCB back and are pressed up toward the PCB. All UNCONFIRMED: midway
// between the V0.3.1 photos (Heltec's FCC report and product page, +-0.2 mm) and a reference model of the board (README,
// Measure before you print); btn_travel is typical. check.sh tests the wedge against both sources' figures.
btn_h = 2.65;           // PCB back to the actuator's face
btn_prot = 0.55;        // actuator proud of the switch body
btn_travel = 0.25;      // actuator travel to the click
btn_act_y = 1.7; btn_act_w = 3.0; btn_act_l = 2.5;    // actuator centre from the board edge, size along x and y
btn_body_w = 4.0; btn_body_y0 = 0.1; btn_body_y1 = 3.3; // switch body: size along x, and its two faces along y
// Rev B SW1 (SKRTLAE010) is pressed sideways, by a paddle
btn_z = -0.8;           // side button centre relative to the PCB back face, UNCONFIRMED
btn_face_y = -0.4;      // side button actuator face, past the board edge, UNCONFIRMED
btn_gap = 0.3;          // plunger paddle to button at rest
btn_rod = 3.6;          // square plunger rod (square = cannot turn)
paddle_t = 2.0; paddle_w = 5.0; // Rev B paddle; the E290 wedge has the same width
btn_stroke = 2.8;       // full boot press; the dome is flush with the wall at boot_dome_h - boot_flange_t
wedge_ang = 18;         // press face of the wedge, behind its 45 degree lead-in (see button_plunger)
boot_flange_d = 12; boot_flange_t = 1.2;
boot_dome_d = 10; boot_dome_h = 4.2; boot_wall = 0.9; // the height also sets the nub, which must enter the rod hole

/* [AMPS mount: fixed plate between the case and the XCGear dashboard mounting plate, XCDBP] */
// The XCDBP is an aluminium plate with threaded AMPS holes: portrait M5 x 0.8 and landscape M4 x 0.7 are used here.
mount_t = 9;            // plate thickness: holds the AMPS screw heads under the floor, and still leaves M3 x 14 5 mm in the insert
// inserts in floor bosses (board frame); y leaves the hold-up bay c1_t wide, x keeps the FPC-end bosses off the battery
mount_ins = [[-0.3, 10.2], [-0.3, 26.4], [92, 10.2], [92, 26.4]];
boss_d = 7.6;           // 1.8 mm of plastic round the 4.0 mm insert hole
boss_top = 10.7;        // boss height above the case underside: 9.5 mm blind hole and a 1.2 mm roof
m3_head_d = 5.5;        // socket head; heads under the mount stay outside the XCDBP
amps_pattern = "portrait_M5"; // [portrait_M5, landscape_M4] XCDBP holes: 30 along the case x 38 across it, or 38 x 30
grommets = true;        // rubber grommet holes (bottom flange isolates the mount from the XCDBP)
grommet_hole = 9.5;     // 3/8 in panel hole
grommet_panel = 1.6;    // grommet groove width
grommet_flange_d = 14;
grommet_l = 6.4;        // overall grommet length, UNCONFIRMED (measure yours)
grommet_squash = 1.0;   // the plate may drop this far on the grommets before a screw head meets the case
amps_seat = 4.0;        // no grommets: plastic under the screw head
amps_m4 = amps_pattern == "landscape_M4";
amps_d = amps_m4 ? 4 : 5;
amps_wash_d = amps_m4 ? 9 : 10; amps_wash_t = amps_m4 ? 0.8 : 1.0; // washer (ISO 7089)
amps_head_h = amps_m4 ? 2.2 : 2.75; // BUTTON head (ISO 7380). A socket cap head does not fit
lug_hole = 4.0;         // lanyard hole in the tab past the case's FPC end
lug_wall = 4;           // plastic round it
xcdbp_half = 51;        // XCDBP reach from the pattern's centre along the case, ESTIMATED from the product photo (about 50)
// The XCDBP covers the two USB-end case screws, so a bar carries them: it is screwed to the case first, lies in a
// step in the mount, and is screwed to the mount from below, past the XCDBP's end.
bar_t = 6;              // holds an insert; the mount is mount_t - bar_t thick under it
bar_seat = 2.8;         // plastic under the recessed heads of the bar's case screws
bar_screw_l = 8;        // M3 x 8: two into the case, two up into the bar
bar_out = 57;           // the bar's outer screws, from the pattern's centre
bar_dy = 12;            // the same, from the centreline
bar_rail = 7;           // rail of full mount thickness on each side of the bar

/* [Visor: optional clip-on sun shade, two segments] */
visor_t = 2.0; visor_h = 22; visor_ang = 20; // blade thickness, length, lean over the window from the lid normal
visor_lip = 4;          // top jaw on the lid's outer face
visor_hook = 1.2;       // lower jaw hooks this far under the rim, on the rim chamfer
visor_preload = 0.2;    // jaws closed this much tighter than the lid + rim stack

// ---------------- derived ----------------
in_x0 = -fpc_gap;
in_x1 = brd_l + usb_gap;
in_l = in_x1 - in_x0;
pocket_w = pane_w + 2 * tol;
pocket_l = pane_l + 2 * tol;
// pane pocket stays 1 mm inside the groove; Rev B also clears the module's antenna overhang by 0.8 mm
in_w = max(brd_w + 3, pocket_w - 2 * (g_in - 1.0), revb ? 2 * (ant_y1 + 0.8 - brd_w / 2) : 0);
in_y0 = aa_cy - in_w / 2;
in_y1 = aa_cy + in_w / 2;
z_bat = floor_t + bat_tape_t;
z_pcb_back = z_bat + bat_t + bat_hdr_clear + brd_back_h;
z_pcb_front = z_pcb_back + brd_pcb_t;
body_h = z_pcb_front + lid_drop; // the lid lands on the rim and on the PCB corners together
z_post = z_pcb_back - pad_c;
btn_cz = z_pcb_back + btn_z;                    // button centre height
// boot axis: as high as the rim allows; E290: at the depth below the button that gives the wedge its height
btn_az = min(body_h - boot_flange_d / 2 - tol - 0.5, revb ? body_h : z_pcb_back - btn_h - 2.5);
btn_face = in_y0 - rim_w - face_proud;          // flat outer face at the boot
btn_cb = btn_face + boot_flange_t;              // counterbore floor
paddle_y1 = btn_face_y - btn_gap;
paddle_y0 = paddle_y1 - paddle_t;
// E290 wedge profile (y, z), plunger at rest and centred in its hole. Under load the rod drops by tol onto the guide shelf.
act_z = z_pcb_back - btn_h;
act_y0 = btn_act_y - btn_act_l / 2;             // actuator edge on the wall side: the ramp meets it first
wedge_rest = tol + 0.15;                        // ramp below that edge at rest: clear of the switch even with the rod at the top of its hole
wedge_yt = act_y0 - wedge_rest - tol;           // lead-in ends, press face starts: level with the actuator once the rod has dropped
wedge_top = act_z + tol + (wedge_yt - act_y0 + btn_stroke) * tan(wedge_ang);
wedge_nose = 1.0;                               // the wedge reaches this far past the actuator's edge at rest
wedge_back = in_y0 + 0.4;                       // its shoulders are wider than the hole: the plunger cannot fall out
btn_click = act_y0 - wedge_yt + btn_travel / tan(wedge_ang); // boot stroke at which the switch clicks
shelf_y1 = aa_cy - bat_w / 2 - bat_clear;       // the guide shelf under the rod ends in line with the battery fence
mid_x = (in_x0 + in_x1) / 2;
scr_x = [in_x0 + 6, revb ? mid_screw_x : mid_x, in_x1 - 6];
screws = [for (x = scr_x) for (y = [in_y0 - screw_e, in_y1 + screw_e]) [x, y]];
mount_c = [mid_x, aa_cy];                       // the AMPS pattern is centred under the case
amps_clear = amps_d + 0.5;
// USB-end corners beside the jack: hold-up bay on the button side, desiccant pocket on the antenna side
end_x0 = brd_l + (revb ? tol + fence_t + 0.3 : 0.4); // past the board and its USB-end pillars (Rev B: corner fences)
cap_y1 = mount_ins[2][1] - boss_d / 2 - 0.4;   // stops short of the mount boss
desic_y0 = mount_ins[3][1] + boss_d / 2 + 0.4;
jack_in = in_x1 + rim_w + face_proud - jack_wall; // inner face of the wall at the jack (nut seats here)
visor_len = scr_x[1] - scr_x[0] - 2 * lobe_r - 1; // fits between two screw lobes
amps_panel = grommets ? grommet_panel : amps_seat; // plastic the AMPS screws clamp
amps_pocket_d = grommets ? grommet_flange_d + 1 : amps_wash_d + 2;
amps_top = (grommets ? (grommet_l + grommet_panel) / 2 : amps_seat) + amps_wash_t + amps_head_h; // head top above the plate underside
amps_pts = [for (sx = [-1, 1]) for (sy = [-1, 1])
            mount_c + (amps_m4 ? [sx * 38, sy * 30] : [sx * 30, sy * 38]) / 2];
ribbon_ins = [for (p = mount_ins) if (p[0] < mid_x) p]; // screwed through the mount
usb_ins = [for (p = mount_ins) if (p[0] > mid_x) p];    // screwed through the bar
bar_pts = [for (s = [-1, 1]) [mid_x + bar_out, aa_cy + s * bar_dy]]; // bar to mount
bar_x0 = usb_ins[0][0] - 4.75; bar_x1 = mid_x + bar_out + 4.5;
bar_hy = bar_dy + 4.5;                          // half width
lug_x = in_x0 - rim_w - face_proud - 0.7 - lug_hole / 2; // the cord passes the rim with 0.7 mm to spare
perf_x0 = aa_cx + pocket_l / 2 + 0.1;            // the perfboard stands higher than the pane's inner face: keep it past the pane
desic_h = z_pcb_front - floor_t - 1;            // under the USB-end clamp's finger
lid_ins_h = max(ins_l + 1.5, screw_l - lid_t + 0.5); // lid screw hole: insert, then room for the tip

function dist_rect(p, x0, x1, y0, y1) =
    let(dx = max(x0 - p[0], 0, p[0] - x1), dy = max(y0 - p[1], 0, p[1] - y1)) sqrt(dx * dx + dy * dy);

for (s = screws) assert(dist_rect(s, ant_x0, ant_x1, ant_y0, ant_y1) >= antenna_keepout,
    str("lid screw at ", s, " is inside the antenna keepout"));
assert(lid_t - groove_d >= lid_skin - 0.001, "lid too thin over the gasket groove: lower lid_drop");
assert(lid_t >= pocket_d + lid_lip, "the pane stands out of the lid: lower lid_drop");
echo(str("pane to e-paper air gap = ", pane_gap, " mm"));
// the window is chamfered 45 degrees outward, so the lip's inner edge is the first thing to hide the active area
echo(str("active area fully visible up to ", atan(min(win_l - aa_l, win_w - aa_w) / 2 / (pane_gap + pocket_d)),
         " deg off-normal (across the short side)"));
if (!revb) { // Rev B's USB-end corners are past the pane: the lid clamps them directly
    assert(brd_l - slot_x - peg_x / 2 - clamp_x0 >= 0.4, "USB-end clamp foot is too short between the glass and the peg");
    assert(aa_cx + pocket_l / 2 - clamp_x1 >= 0.3, "USB-end clamp runs past the pane pocket");
}
if (revb) assert(paddle_y0 > in_y0 + 0.8, "plunger paddle does not fit between wall and button");
else {
    assert(btn_travel + (act_y0 - btn_body_y0) * tan(wedge_ang) <= btn_prot, "the wedge hits the switch body before the switch clicks");
    assert(wedge_top - tol - act_z >= btn_travel + 0.2, "the wedge lifts the actuator too little");
    assert(act_y0 - btn_stroke >= wedge_back, "the wedge is longer than the space inside the wall");
    echo(str("button: clicks at ", btn_click, " mm of boot stroke; full stroke ", btn_stroke, " mm lifts ", wedge_top - tol - act_z,
             " mm (switch travel ", btn_travel, " mm)"));
}
assert(btn_stroke <= boot_dome_h - boot_flange_t, "full stroke is past flush with the wall");
echo(str("body ", in_l + 2 * rim_w, " x ", in_w + 2 * rim_w, " x ", body_h, " mm, lid ", lid_t, " mm, overall ", body_h + lid_t, " mm thick"));
assert(screw_l - mount_t >= 0.75 * ins_l && screw_l - mount_t + 0.5 <= boss_top - 1.2, "mount screw does not suit the plate and the insert");
assert(amps_top + (grommets ? grommet_squash : 0) <= mount_t, "AMPS screw heads reach the case: raise mount_t");
assert(min([for (p = concat(ribbon_ins, bar_pts)) abs(p[0] - mount_c[0])]) - m3_head_d / 2 >= xcdbp_half + 2, "mount screw heads are over the XCDBP");
assert(bar_screw_l - bar_seat >= 0.75 * ins_l && bar_screw_l - bar_seat + 0.5 <= boss_top - 1.2, "bar screw does not suit the bar and the case insert");
assert(bar_screw_l - (mount_t - bar_t) >= 0.75 * ins_l && bar_screw_l <= mount_t - 0.5, "bar screw does not suit the mount and the bar's insert");
assert(bar_t - bar_seat >= 3.1 && bar_t >= ins_l, "bar too thin for the screw heads or its inserts");
// AMPS screws are under the antenna: straight-line height from their heads to the lowest antenna part
assert(z_pcb_back - (revb ? rb_parts[2][4] : 0) + mount_t - amps_top >= antenna_keepout, "AMPS screw heads are inside the antenna keepout");
echo(str("screws: M3 x ", screw_l, " (lid, AMPS mount ribbon end), ", screw_l - mount_t, " mm into the mount inserts; AMPS head top ",
         mount_t - amps_top, " mm below the case"));
assert(body_h - lid_ins_h >= floor_t && screw_l - lid_t >= 0.75 * ins_l, "lid screw does not suit the insert depth");
if (usb_panel != "none") {
    assert(usb_z - jack_nut_d / 2 - 0.5 >= jack_floor - 0.001 && usb_z + jack_nut_d / 2 + 0.5 <= body_h - 1 + 0.001,
           "jack nut does not fit the end wall height: raise bat_hdr_clear by the missing height");
    echo(str("USB jack: ", jack_wall, " mm wall at the jack, jack body ", dist_rect([jack_in - jack_rear_l, aa_cy + jack_rear_d / 2], ant_x0, ant_x1, ant_y0, ant_y1),
             " mm from the antenna zone"));
}
if (vent) assert(vent_z - vent_pad_d / 2 >= 0.5 && vent_z + vent_pad_d / 2 <= body_h - rim_h - (rim_w - wall_lo)
                 && abs(vent_x - (in_x0 + 6)) > lobe_r + vent_pad_d / 2 && abs(vent_x - mid_x) > lobe_r + vent_pad_d / 2,
                 "vent flat runs into the rim chamfer, the floor or a screw lobe");
if (!revb) { // Rev B carries C1 on the board: no bay; the desiccant takes the button-side corner
    assert(in_x1 - 0.6 - end_x0 >= c1_l + c1_lead + 0.5 && cap_y1 - in_y0 - 0.6 >= c1_t + 0.5
           && floor_t + 0.05 + cap_h <= body_h + lid_t - 2.5 && in_x1 - 0.6 - perf_x0 >= perf_l, "hold-up bay too small for C1 and the perfboard");
    assert(dist_rect([end_x0, cap_y1], ant_x0, ant_x1, ant_y0, ant_y1) >= antenna_keepout, "hold-up bay is inside the antenna keepout");
    echo(str("hold-up bay ", in_x1 - 0.6 - end_x0, " x ", cap_y1 - in_y0 - 0.6, " x ", cap_h, " mm; desiccant pocket ",
             in_x1 - 0.6 - end_x0, " x ", in_y1 - 0.6 - desic_y0 - rib_t, " x ", desic_h, " mm; hold-up bay to antenna ",
             dist_rect([end_x0, cap_y1], ant_x0, ant_x1, ant_y0, ant_y1), " mm"));
} else {
    assert(z_pcb_back - rb_parts[1][4] > floor_t + fence_h, "C1 hits the battery fence");
    echo(str("Rev B: desiccant pocket ", in_x1 - 0.6 - end_x0, " x ", cap_y1 - in_y0 - 0.6, " x ", desic_h,
             " mm; C1 underside ", z_pcb_back - rb_parts[1][4] - floor_t - fence_h, " mm above the battery fence"));
}

// ---------------- helpers ----------------
module rrect(x0, y0, x1, y1, r) {
    translate([x0 + r, y0 + r]) offset(r = r) square([x1 - x0 - 2 * r, y1 - y0 - 2 * r]);
}
module irect(o = 0) { rrect(in_x0 - o, in_y0 - o, in_x1 + o, in_y1 + o, in_r + o); }
module ring2d(o0, o1) { difference() { irect(o1); irect(o0); } }
module lobes2d() {
    for (s = screws) hull() {
        translate(s) circle(lobe_r);
        translate([s[0], s[1] < aa_cy ? in_y0 : in_y1]) circle(lobe_r);
    }
}
module outline2d() { union() { irect(rim_w); lobes2d(); } }
// Horizontal holes print without support as teardrops: the roof rises at 45 degrees to a point, or,
// capped at `cap` above the centre, to a short flat bridge (overhang.py allows up to 10 mm).
module teardrop2d(d, cap = 1e3) {
    intersection() {
        hull() { circle(d / 2); polygon([[-d / 2 / sqrt(2), d / 2 / sqrt(2)], [d / 2 / sqrt(2), d / 2 / sqrt(2)], [0, d / 2 * sqrt(2)]]); }
        translate([-d, -d]) square([2 * d, d + cap]);
    }
}
// the jack's D-hole, flat on top: the 45 degree roof runs up to the flat
module dtear2d(d, flat) { teardrop2d(d, flat - d / 2); }
// prisms along +x and along -y with a 2D profile whose y is world z (teardrop point up)
module along_x(l) { rotate([90, 0, 90]) linear_extrude(l) children(); }
module along_neg_y(l) { rotate([90, 0, 0]) linear_extrude(l) children(); }
// keyed plunger rod: a square with a 45 degree roof, so it fits only one way up and prints without support
module rod2d(o = 0) {
    offset(delta = o) union() {
        square(btn_rod, center = true);
        translate([0, btn_rod / 2]) polygon([[-btn_rod / 2, 0], [btn_rod / 2, 0], [0, btn_rod / 2]]);
    }
}
// pane pocket / window centred on the active area
module pocket2d(extra = 0) {
    rrect(aa_cx - pocket_l / 2 - extra, aa_cy - pocket_w / 2 - extra,
          aa_cx + pocket_l / 2 + extra, aa_cy + pocket_w / 2 + extra, pane_r + tol + extra);
}
module window2d() {
    rrect(aa_cx - win_l / 2, aa_cy - win_w / 2, aa_cx + win_l / 2, aa_cy + win_w / 2, win_r);
}
// slot positions: [x, y, side] side = -1 bottom edge, +1 top edge
// Rev B has no slots: the same list gives its four corner supports and lid clamps
slots = revb ? [[rb_corner, rb_corner, -1], [rb_corner, brd_w - rb_corner, 1],
                [brd_l - rb_corner, rb_corner, -1], [brd_l - rb_corner, brd_w - rb_corner, 1]]
             : [[slot_x, slot_y, -1], [slot_x, brd_w - slot_y, 1],
                [brd_l - slot_x, slot_y, -1], [brd_l - slot_x, brd_w - slot_y, 1]];

// ---------------- body ----------------
module body_shell() {
    chamfer = rim_w - wall_lo;
    difference() {
        union() {
            linear_extrude(body_h) irect(wall_lo);
            translate([0, 0, body_h - rim_h]) linear_extrude(rim_h) irect(rim_w);
            hull() {
                translate([0, 0, body_h - rim_h - chamfer]) linear_extrude(0.01) irect(wall_lo);
                translate([0, 0, body_h - rim_h]) linear_extrude(0.01) irect(rim_w);
            }
            linear_extrude(body_h) lobes2d();
            if (usb_panel != "none") // flat outer face for the panel jack flange
                translate([in_x1, aa_cy - 12, 0]) cube([rim_w + face_proud, 24, body_h]);
            if (button21) // flat outer face for the button boot
                translate([btn_x[btn_i] - boot_flange_d / 2 - 3, btn_face, 0]) cube([boot_flange_d + 6, rim_w + face_proud + 0.01, body_h]);
        }
        translate([0, 0, floor_t]) linear_extrude(body_h) irect(0);
    }
}

module body_internals() {
    // board pillars: footprint at each slot, tied to the nearest side wall (and end wall at the FPC end)
    for (s = slots) {
        px0 = s[0] < brd_l / 2 ? in_x0 : s[0] - post_wx / 2;
        px1 = s[0] + post_wx / 2;
        py0 = s[2] < 0 ? in_y0 : s[1] - post_wy / 2;
        py1 = s[2] < 0 ? s[1] + post_wy / 2 : in_y1;
        translate([px0, py0, 0]) cube([px1 - px0, py1 - py0, z_post]);
        // locating peg through the slot (E290); Rev B: an L of two fences round the corner, stopping
        // 0.2 under the lid
        if (!revb) translate([s[0], s[1], 0]) hull() {
            translate([-peg_x / 2, -peg_y / 2, 0]) cube([peg_x, peg_y, z_pcb_front + peg_proud - peg_chamfer]);
            translate([-peg_x / 2 + peg_chamfer, -peg_y / 2 + peg_chamfer, 0])
                cube([peg_x - 2 * peg_chamfer, peg_y - 2 * peg_chamfer, z_pcb_front + peg_proud]);
        }
        else {
            fx = s[0] < brd_l / 2 ? -tol - fence_t : brd_l + tol;
            fy = s[2] < 0 ? -tol - fence_t : brd_w + tol;
            translate([fx, s[2] < 0 ? fy : brd_w - 3, 0]) cube([fence_t, 3 + tol + fence_t, z_pcb_front - 0.2]);
            translate([s[0] < brd_l / 2 ? fx : brd_l - 3, fy, 0]) cube([3 + tol + fence_t, fence_t, z_pcb_front - 0.2]);
        }
    }
    // battery fence: long sides, and the USB end with a gap for the pigtail
    by0 = aa_cy - bat_w / 2; by1 = aa_cy + bat_w / 2; bx1 = bat_x0 + bat_l;
    for (y = [by0 - bat_clear - fence_t, by1 + bat_clear])
        translate([bat_x0 + 4, y, 0]) cube([bat_l - 8, fence_t, floor_t + fence_h]);
    for (y = [by0 - bat_clear - fence_t, by1 - 8])
        translate([bx1 + bat_clear, y, 0]) cube([fence_t, 8 + bat_clear + fence_t, floor_t + fence_h]);
    // pigtail clip: press the twisted pair between two ribs
    for (y = [clip_y - clip_gap / 2 - 1.2, clip_y + clip_gap / 2])
        translate([clip_x0, y, 0]) cube([5, 1.2, floor_t + clip_h]);
    // blind boss for the AMPS mount inserts (no hole through the floor)
    for (p = mount_ins) translate(p) cylinder(d = boss_d, h = boss_top);
    // guide shelf under the plunger, up to the button: takes the wedge's down force within 1 mm of the
    // actuator, so the rod can only tip by its play in the hole (check.sh tests that). It stops where the battery starts. Its top is level with the floor of the rod hole.
    if (button21 && !revb) translate([btn_x[btn_i] - paddle_w / 2 - 1, in_y0, 0])
        cube([paddle_w + 2, shelf_y1 - in_y0, btn_az - btn_rod / 2 - tol]);
    // ribs closing the hold-up bay (button side) and the desiccant pocket (antenna side) at the USB end
    for (y = revb ? [cap_y1] : [cap_y1, desic_y0]) translate([end_x0, y, 0]) cube([in_x1 - end_x0 + 0.5, rib_t, floor_t + rib_h]);
}

module body() {
    difference() {
        union() {
            body_shell();
            intersection() { body_internals(); linear_extrude(body_h + 5) irect(0.01); }
            // gasket ridge on the rim
            translate([0, 0, body_h])
                linear_extrude(ridge_h) ring2d(g_in + groove_w / 2 - ridge_w / 2, g_in + groove_w / 2 + ridge_w / 2);
        }
        // lid screw inserts
        for (s = screws) translate([s[0], s[1], 0]) {
            translate([0, 0, body_h - ins_l - 1.5]) cylinder(d = ins_d, h = ins_l + 2);
            translate([0, 0, body_h - lid_ins_h]) cylinder(d = screw_tip + hole_tol, h = lid_ins_h);
        }
        // AMPS mount inserts, blind from below, with a 0.5 mm lead-in chamfer and room for the M3 x 14 tip
        for (p = mount_ins) translate([p[0], p[1], -0.01]) {
            cylinder(d = ins_d, h = ins_l + 0.5);
            cylinder(d1 = ins_d + 1, d2 = ins_d, h = 0.5);
            cylinder(d = screw_tip + hole_tol, h = boss_top - 1.2);
        }
        if (usb_panel != "none") {
            translate([usb_panel == "knockout" ? in_x1 - 0.01 : in_x1 - 1, aa_cy, usb_z])
                along_x(usb_panel == "knockout" ? rim_w + face_proud - usb_skin : rim_w + 2)
                    offset(delta = hole_tol / 2) dtear2d(usb_d, usb_flat);
            // inside counterbore: thins the wall to the jack's panel range and seats the nut (flat roof at the old top)
            translate([in_x1 - 1, aa_cy, usb_z]) along_x(jack_in - in_x1 + 1) teardrop2d(jack_nut_d + 1, (jack_nut_d + 1) / 2);
        }
        if (vent) translate([vent_x, in_y0 + 1, vent_z]) along_neg_y(rim_w + 2) teardrop2d(vent_hole);
        if (button21) {
            translate([btn_x[btn_i], btn_face + boot_flange_t, btn_az]) along_neg_y(boot_flange_t + 1)
                teardrop2d(boot_flange_d + 2 * tol, boot_flange_d / 2 + tol);
            translate([btn_x[btn_i], in_y0 + 1, btn_az]) along_neg_y(rim_w + 2) rod2d(tol);
        }
    }
}

// ---------------- lid (modelled underside-down, outer face up; exported outer face down) ----------------
// Printed outer face down, every cavity is as wide as or wider than the one below it (window,
// then pane pocket, then recess), so nothing overhangs; check.sh tests the exported STL.
module lid_recess2d() {
    // clearance over the e-paper glass and the ribbon; the FPC-end slot corners stay flat and clamp the board
    // (the USB-end corners sit under the pane pocket and are clamped through the pane, see usb_clamp)
    difference() {
        intersection() { irect(-0.01); rrect(in_x0 - 1, -1, brd_l + 1, brd_w + 1, 1); }
        for (s = slots) {
            // Rev B USB end: only the corners (C1 leads and the USB-C shell tabs come through further in)
            usb_corner = revb && s[0] > brd_l / 2;
            x0 = s[0] < brd_l / 2 ? in_x0 - 1 : usb_corner ? brd_l - 3 : panel_x1 + 0.5;
            x1 = s[0] < brd_l / 2 ? panel_x0 - 0.5 : brd_l + 2;
            y0 = s[2] < 0 ? -2 : usb_corner ? brd_w - 2.5 : fpc_y1;
            y1 = s[2] < 0 ? (usb_corner ? 2.5 : fpc_y0) : brd_w + 2;
            translate([x0, y0]) square([x1 - x0, y1 - y0]);
        }
    }
}

// feet under the lid that clamp the board's FPC-end corners, beside the glass and the ribbon
module lid_feet() {
    translate([0, 0, -lid_drop]) linear_extrude(lid_drop + 0.01) intersection() {
        irect(-tol);
        for (y = [[-2, fpc_y0], [fpc_y1, brd_w + 2]]) translate([in_x0, y[0]]) square([panel_x0 - 0.5 - in_x0, y[1] - y[0]]);
    }
}

module lid() {
    difference() {
        union() {
            linear_extrude(lid_t) outline2d();
            if (lid_drop > 0) lid_feet();
        }
        // gasket groove
        translate([0, 0, -0.01]) linear_extrude(groove_d) ring2d(g_in, g_in + groove_w);
        // recess over the display
        translate([0, 0, -0.01]) linear_extrude(recess_d - lid_drop) lid_recess2d();
        // pane pocket, open to the underside: the pane goes in from inside and seats against the lip
        translate([0, 0, -1]) linear_extrude(lid_t - lid_lip + 1) pocket2d();
        // window, flared 45 degrees to the outer face
        translate([0, 0, -1]) linear_extrude(lid_t + 2) window2d();
        hull() {
            translate([0, 0, lid_t - lid_lip]) linear_extrude(0.01) window2d();
            translate([0, 0, lid_t + 0.01]) linear_extrude(0.01) offset(r = lid_lip + 0.01) window2d();
        }
        // screws
        for (s = screws) translate([s[0], s[1], -1]) cylinder(d = m3_clear + hole_tol, h = lid_t + 2);
        // peg tips (E290)
        if (!revb) for (s = slots) translate([s[0], s[1], -lid_drop - 0.01])
            linear_extrude(peg_proud + 0.6) square([peg_x + 0.6, peg_y + 0.6], center = true);
        // relief over the hold-up perfboard, 0.3 clear all round
        if (!revb) translate([perf_x0 - 0.3, in_y0 + 0.3, -0.01])
            cube([in_x1 - 0.3 - perf_x0 + 0.3, cap_y1 - in_y0, floor_t + 0.05 + cap_h + 0.3 - body_h]);
        // orientation mark on the inner face: the screw pattern is symmetric, the lid is not
        translate([(brd_l + 1 + in_x1) / 2, aa_cy, -0.01]) linear_extrude(0.5) mirror([1, 0, 0]) rotate(90)
            text("USB END", size = 3.5, halign = "center", valign = "center");
    }
}

// ---------------- AMPS mount: fixed plate, case on top, XCDBP below ----------------
// In place its top is at z = 0 (the case underside). Printed XCDBP face down: every pocket opens upward.
module amps_mount() {
    xs = [for (p = mount_ins) p[0]]; ys = [for (p = mount_ins) p[1]];
    ax = [for (p = amps_pts) p[0]]; ay = [for (p = amps_pts) p[1]];
    e = amps_pocket_d / 2 + 2;
    translate([0, 0, -mount_t]) difference() {
        linear_extrude(mount_t) offset(r = -5) offset(r = 5) { // rounds the inside corners
            rrect(min(xs) - 5, min(ys) - 5, mid_x, max(ys) + 5, 4);          // under the ribbon-end inserts
            rrect(mid_x, aa_cy - bar_hy - bar_rail, bar_x1, aa_cy + bar_hy + bar_rail, 4); // under the bar, with its rails
            rrect(min(ax) - e, min(ay) - e, max(ax) + e, max(ay) + e, 6);    // round the AMPS pattern
            hull() {                                                         // lanyard tab
                translate([lug_x, aa_cy]) circle((lug_hole + hole_tol) / 2 + lug_wall);
                translate([min(xs) - 5, min(ys) - 1]) square([1, max(ys) - min(ys) + 2]);
            }
        }
        translate([lug_x, aa_cy, -1]) cylinder(d = lug_hole + hole_tol, h = mount_t + 2);
        translate([bar_x0 - tol, aa_cy - bar_hy - tol, mount_t - bar_t]) cube([100, 2 * (bar_hy + tol), bar_t + 1]); // step for the bar, open at the end
        for (p = concat(ribbon_ins, bar_pts)) translate([p[0], p[1], -1]) cylinder(d = 3.2 + hole_tol, h = mount_t + 2);
        for (p = amps_pts) translate([p[0], p[1], 0]) {
            translate([0, 0, -1]) cylinder(d = grommets ? grommet_hole : amps_clear + hole_tol, h = mount_t + 2);
            translate([0, 0, amps_panel]) cylinder(d = amps_pocket_d, h = mount_t);
        }
    }
}

// Bar between the case's USB end and the AMPS mount. In place its top is at z = 0, against the case.
// Printed case face down: the head recesses open upward.
module mount_bar() {
    translate([0, 0, -bar_t]) difference() {
        linear_extrude(bar_t) rrect(bar_x0, aa_cy - bar_hy, bar_x1, aa_cy + bar_hy, 2);
        for (p = usb_ins) translate([p[0], p[1], -1]) {
            cylinder(d = 3.2 + hole_tol, h = bar_t + 2);
            cylinder(d = m3_head_d + 0.5 + hole_tol, h = bar_t - bar_seat + 1);
        }
        for (p = bar_pts) translate([p[0], p[1], 0]) { // inserts, pressed in from the case side
            translate([0, 0, -1]) cylinder(d = ins_d, h = bar_t + 2);
            translate([0, 0, bar_t - 0.5]) cylinder(d1 = ins_d, d2 = ins_d + 1.04, h = 0.52);
        }
    }
}

// ---------------- GPIO21 button: PETG plunger + TPU boot ----------------
// Both modelled in print orientation; place_* puts them in the board frame.
paddle_z0 = btn_az - btn_rod / 2 - 1;
paddle_z1 = min(btn_cz + 1.5, body_h - 0.4);
module button_plunger() {
    if (revb) {
        // paddle flat on the bed (local z = board -y, local y = board z), keyed rod up
        translate([-paddle_w / 2, 0, 0]) cube([paddle_w, paddle_z1 - paddle_z0, paddle_t]);
        translate([0, btn_az - paddle_z0, 0]) linear_extrude(paddle_y1 - btn_cb) rod2d();
    } else {
        // wedge nose on the bed (same axes), keyed rod up. The 45 degree lead-in only brings the wedge up to the
        // actuator. The press face is shallow because the switch body reaches out past the actuator: a 45 degree face
        // would hit the body before the actuator had moved. It also clicks over a range of button heights.
        nose = act_y0 + wedge_nose; z0 = btn_az - btn_rod / 2;
        translate([0, -z0, nose]) rotate([-90, 0, 0]) rotate([90, 0, 90]) linear_extrude(paddle_w, center = true)
            polygon([[nose, z0], [nose, act_z - wedge_rest - wedge_nose], [wedge_yt, act_z + tol],
                     [act_y0 - btn_stroke, wedge_top], [wedge_back, wedge_top], [wedge_back, z0]]);
        // the rod ends just inside the wedge: its pointed top is higher than the ramp
        translate([0, btn_rod / 2, nose - wedge_back - 0.5]) linear_extrude(wedge_back + 0.5 - btn_cb) rod2d();
    }
}
// push = boot stroke, drop = how far the rod has moved down in its hole (tol = resting on the shelf)
module place_plunger(push = 0, drop = 0) {
    translate([btn_x[btn_i], (revb ? paddle_y1 : act_y0 + wedge_nose) + push, (revb ? paddle_z0 : btn_az - btn_rod / 2) - drop])
        rotate([90, 0, 0]) button_plunger();
}
// worst case under load: dropped onto the shelf and tipped over the shelf's end until the rod's outer end meets the
// roof of its hole (`extra` degrees further). The 45 degree roof gives tol * sqrt(2) of play above the rod.
module place_plunger_tipped(push, extra = 0) {
    translate([0, shelf_y1, btn_az - btn_rod / 2 - tol])
        rotate([-atan(tol * (1 + sqrt(2)) / (shelf_y1 - btn_cb - push)) - extra, 0, 0])
            translate([0, -shelf_y1, -(btn_az - btn_rod / 2 - tol)]) place_plunger(push, tol);
}
// E290 user button on the PCB back, its actuator pressed in by `pressed`
module button_actuator(x, pressed = 0) {
    translate([x - btn_act_w / 2, act_y0, act_z + pressed]) cube([btn_act_w, btn_act_l, btn_prot]);
}
module button_body(x) {
    translate([x - btn_body_w / 2, btn_body_y0, act_z + btn_prot]) cube([btn_body_w, btn_body_y1 - btn_body_y0, btn_h - btn_prot]);
}
// nub: the inner cone (r = c - z, see button_boot) meets it under the top wall
boot_c = boot_dome_d / 2 + boot_flange_t - boot_wall * sqrt(2);
nub_r = boot_c - (boot_dome_h - boot_wall);
assert(nub_r <= btn_rod / 2 + tol - 0.2, "the boot's nub does not fit into the rod hole: the boot could not push the plunger");
// the nub pushed in by `push`, for check.sh
module boot_nub(push = 0) {
    translate([btn_x[btn_i], btn_cb + push, btn_az]) rotate([90, 0, 0]) cylinder(r = nub_r, h = boot_dome_h, $fn = 64);
}
module button_boot() {
    // flange ring on the bed and a 45 degree cone above it, hollow, with a solid nub in the middle that
    // presses the rod: every inside and outside face is at 45 degrees or steeper, so TPU prints it unsupported
    dr = boot_dome_d / 2; fr = boot_flange_d / 2; ft = boot_flange_t; dh = boot_dome_h; w = boot_wall;
    ri = dr - w;                                // cavity radius inside the flange
    c = boot_c;                                 // inner cone: r = c - z, the outer cone (r = dr + ft - z) less the wall
    nr = nub_r;
    assert(nr > 1.5 && c - ri > 0, "button boot cone does not close");
    rotate_extrude($fn = 64) polygon([[0, 0], [nr, 0], [nr, dh - w], [ri, c - ri], [ri, 0], [fr, 0], [fr, ft],
                                      [dr, ft], [dr + ft - dh, dh], [0, dh]]);
}
module place_boot() {
    translate([btn_x[btn_i], btn_cb, btn_az]) rotate([90, 0, 0]) button_boot();
}

// ---------------- pane cut template ----------------
module pane2d() { rrect(0, 0, pane_l, pane_w, pane_r); }
module pane_template_2d() {
    // outer line = pane cut size; inner opening = lid window (keep tape outside it)
    difference() {
        pane2d();
        translate([(pane_l - win_l) / 2, (pane_w - win_w) / 2]) rrect(0, 0, win_l, win_w, win_r);
    }
}
module pane_template() {
    difference() {
        linear_extrude(1.2) pane_template_2d();
        translate([pane_l / 2, pane_w - 3, 0.8]) linear_extrude(1)
            text(str(pane_t, " mm UV PC pane"), size = 3, halign = "center", valign = "center");
    }
}

// ---------------- visor (optional clip-on sun shade) ----------------
// 2D profile across the top (antenna-side) long edge: u = board y, v = board z. A C-clip whose upper
// jaw sits on the lid's outer face and whose lower jaw hooks the 45 degree rim chamfer, plus a blade
// leaning over the window. Printed profile-down (a plain extrusion: no overhangs).
module visor2d() {
    // the hook's top face runs parallel to the chamfer, visor_preload above it (negative = clearance)
    y0 = in_y1 + rim_w + tol; zb = body_h - rim_h + tol + visor_preload; zt = body_h + lid_t + max(0, -visor_preload);
    t = visor_t; h = visor_hook;
    union() {
        translate([y0, zb - h - 1.2]) square([t, zt - zb + h + 1.2 + t]);              // back
        translate([y0 - tol - visor_lip, zt]) square([visor_lip + tol + t, t]);        // upper jaw
        polygon([[y0 + t, zb - h - 1.2], [y0 + t, zb], [y0, zb], [y0 - h, zb - h], [y0 - h, zb - h - 1.2]]); // hook on the chamfer
        hull() {                                                                       // blade
            translate([y0, zt]) square([t, t]);
            translate([y0 - visor_h * sin(visor_ang), zt + visor_h * cos(visor_ang)]) square([t, t]);
        }
    }
}
module visor() { linear_extrude(visor_len) visor2d(); }
module place_visors() {
    for (x0 = [scr_x[0] + lobe_r + 0.5, scr_x[1] + lobe_r + 0.5]) translate([x0, 0, 0]) rotate([90, 0, 90]) visor();
}

// ---------------- reserved space (check.sh tests these against the parts) ----------------
// IP67 USB-C panel jack inside the wall (nut + body) and its FPC plug in the board's USB-C socket
module usb_jack() {
    translate([jack_in - jack_nut_t, aa_cy, usb_z]) rotate([0, 90, 0]) cylinder(d = jack_nut_d, h = jack_nut_t);
    translate([jack_in - jack_rear_l, aa_cy, usb_z]) rotate([0, 90, 0]) cylinder(d = jack_rear_d, h = jack_rear_l);
    translate([brd_l + 0.01, usb_cy - usb_plug_w / 2, z_pcb_back - 1.6 - usb_plug_h / 2]) cube([usb_plug_l, usb_plug_w, usb_plug_h]);
}
// G9 hold-up pack (supercap + diode + sense divider) and the desiccant sachet
// (0.05 off the ribs and floor so touching faces do not count as overlaps)
module holdup_bay() {
    if (!revb) for (b = [[end_x0, c1_w + 0.5], [perf_x0, cap_h]]) // C1 and its leads; the perfboard on top
        translate([b[0], in_y0 + 0.6, floor_t + 0.05]) cube([in_x1 - 0.6 - b[0], cap_y1 - in_y0 - 0.65, b[1]]);
}
module desiccant() {
    if (revb) translate([end_x0, in_y0 + 0.6, floor_t + 0.05]) cube([in_x1 - 0.6 - end_x0, cap_y1 - in_y0 - 0.65, desic_h]);
    else translate([end_x0, desic_y0 + rib_t + 0.05, floor_t + 0.05]) cube([in_x1 - 0.6 - end_x0, in_y1 - 0.65 - desic_y0 - rib_t, desic_h]);
}

// ---------------- USB-end board clamp (E290) ----------------
// Modelled in place (board frame). It lies on the board's two USB-end corners beside the glass, with the
// peg tips in slots across its feet (locates it across the board) and a finger over the board's end at the
// antenna-side corner (stops it sliding onto the glass); the closed lid's pane presses it down.
module usb_clamp() {
    if (!revb) {
        z0 = z_pcb_front; x1 = clamp_x1;
        difference() {
            union() {
                translate([clamp_x0, 0, z0 + clamp_lift]) cube([x1 - clamp_x0, brd_w, recess_d - clamp_lift]);
                for (y = [0, brd_w - clamp_foot]) translate([clamp_x0, y, z0]) cube([x1 - clamp_x0, clamp_foot, recess_d]);
                translate([brd_l + 0.15, brd_w - clamp_foot, z0 - clamp_finger]) cube([0.9, clamp_foot, recess_d + clamp_finger]);
            }
            for (s = slots) if (s[0] > brd_l / 2)
                translate([clamp_x0 - 1, s[1] - peg_y / 2 - 0.3, z0 - 1]) cube([brd_l - clamp_x0 + 1.1, peg_y + 0.6, clamp_lift + 1]);
        }
    }
}

// ---------------- assembly preview ----------------
// board and battery envelope: used for the preview and by check.sh for interference tests
module board_envelope(user_button = true) {
    color("DimGray") difference() {
        translate([0, 0, z_pcb_back]) cube([brd_l, brd_w, brd_pcb_t]);
        if (!revb) for (s = slots) translate([s[0] - slot_wid / 2, (s[2] < 0 ? slot_cy : brd_w - slot_cy) - slot_len / 2, 0]) cube([slot_wid, slot_len, 50]);
    }
    color("WhiteSmoke") translate([panel_x0, revb ? (brd_w - 36.7) / 2 : 0, z_pcb_front]) cube([panel_x1 - panel_x0, revb ? 36.7 : brd_w, brd_panel_stack]);
    if (revb) {
        color("Black") for (p = rb_parts) translate([p[0], p[2], z_pcb_back - p[4]]) cube([p[1] - p[0], p[3] - p[2], p[4]]);
        color("Black") difference() { // the low parts: anywhere but the corner clamp squares
            translate([0, 0, z_pcb_back - rb_low]) cube([brd_l, brd_w, rb_low]);
            for (x = [-1, brd_l - rb_clamp], y = [-1, brd_w - rb_clamp]) translate([x, y, 0]) cube([rb_clamp + 1, rb_clamp + 1, 50]);
        }
        color("White") translate([btn_x[0] - 2.3, btn_face_y, z_pcb_back - 1.6]) cube([4.6, 3.95, 1.6]); // SW1
    } else {
        color("Black") translate([hdr_x0, brd_w - 5.2, z_pcb_back - brd_back_h]) cube([hdr_l, 5.2, brd_back_h]);
        color("White") translate([jst_x0, jst_y0, z_pcb_back - 4.5]) cube([jst_x1 - jst_x0, jst_y1 - jst_y0, 4.5]);
    }
    if (revb) color("White") translate([btn_x[0] - 1.5, btn_face_y, btn_cz - 1]) cube([3, 1, 2]);
    else for (i = [0 : 2]) if (user_button || i != btn_i) {
        color("Silver") button_body(btn_x[i]);
        color("White") button_actuator(btn_x[i]);
    }
    color("SlateGray") translate([bat_x0, aa_cy - bat_w / 2, z_bat]) cube([bat_l, bat_w, bat_t]);
}
module pane() { // held by its outer face, on the tape
    translate([aa_cx - pane_l / 2, aa_cy - pane_w / 2, z_pcb_front + recess_d]) linear_extrude(pane_t) rrect(0, 0, pane_l, pane_w, pane_r);
}
// M3 screws (shank 3.0, socket head 5.5 x 3): lid screws from the top, the others from below
module lid_screws() {
    for (s = screws) translate([s[0], s[1], body_h + lid_t - screw_l]) {
        cylinder(d = 3, h = screw_l); translate([0, 0, screw_l]) cylinder(d = m3_head_d, h = 3);
    }
}
module m3_up(p, z, l) { translate([p[0], p[1], z - 3]) { cylinder(d = m3_head_d, h = 3); cylinder(d = 3, h = 3 + l); } } // head seats at z
module mount_screws() { // through the mount: ribbon end into the case, USB end into the bar
    for (p = ribbon_ins) m3_up(p, -mount_t, screw_l);
    for (p = bar_pts) m3_up(p, -mount_t, bar_screw_l);
}
module bar_screws() { for (p = usb_ins) m3_up(p, -bar_seat, bar_screw_l); } // through the bar into the case
module mount_keys() { for (p = concat(ribbon_ins, bar_pts)) translate([p[0], p[1], -60]) cylinder(d = 3, h = 60 - mount_t); } // 2.5 mm hex key
// the XCDBP and the top clamp under it, at their worst: grommets fully squashed, any width across the case
module xcdbp() { translate([mount_c[0] - xcdbp_half, aa_cy - 50, -60]) cube([2 * xcdbp_half, 100, 60 - mount_t]); }
// AMPS screws with their washers; `up` = how far the plate has dropped on its grommets
module amps_screws(up = 0, d = amps_d) {
    for (p = amps_pts) translate([p[0], p[1], -mount_t + up]) {
        translate([0, 0, -10]) cylinder(d = d, h = 10 + amps_top);
        translate([0, 0, amps_top - amps_head_h - amps_wash_t]) cylinder(d = amps_wash_d, h = amps_wash_t + amps_head_h);
    }
}
// a 3 mm cord through the lanyard hole, past the closed case
module lanyard() { translate([lug_x, aa_cy, -50]) cylinder(d = 3, h = 150); }
module assembly() {
    translate([0, 0, 0]) {
        translate(-[mount_c[0], mount_c[1], 0]) {
            color("SteelBlue") body();
            board_envelope();
            color("Orange") translate([0, 0, explode / 2]) usb_clamp();
            color("LightSteelBlue") translate([0, 0, body_h + explode]) lid();
            color("LightCyan", 0.5) translate([0, 0, explode]) pane();
            color("Teal") translate([0, 0, -explode]) amps_mount();
            color("Tomato") translate([0, 0, -explode / 2]) mount_bar();
            color("Khaki") translate([0, explode, explode]) place_visors();
            if (button21) {
                color("Gold") translate([0, explode, 0]) place_plunger();
                color("Black") translate([0, -explode, 0]) place_boot();
            }
        }
    }
}

// half space for the section preview through the user button
module cut() { intersection() { translate([btn_x[btn_i] - 10, btn_face - 5, z_pcb_front - 12]) cube([10, 20, 30]); children(); } }

if (part == "body") body();
else if (part == "lid") rotate([180, 0, 0]) translate([0, 0, -lid_t]) lid(); // outer face on the bed
else if (part == "usb_clamp") rotate([180, 0, 0]) translate([0, 0, -z_pcb_front - recess_d]) usb_clamp(); // pane face on the bed
else if (part == "amps_mount") translate([0, 0, mount_t]) amps_mount(); // XCDBP face on the bed
else if (part == "mount_bar") rotate([180, 0, 0]) mount_bar(); // case face on the bed
else if (part == "button_boot") button_boot();
else if (part == "button_plunger") button_plunger();
else if (part == "visor") visor();
else if (part == "pane_template") pane_template();
else if (part == "pane_template_2d") pane_template_2d();
else if (part == "usb_clamp_view") { // preview: the clamp on the board's USB end, lid off
    color("SteelBlue") body(); board_envelope(); color("Orange") usb_clamp();
}
else if (part == "button_view") { // preview: section through the user button, at rest (left) and clicked (right)
    for (v = [[0, 0, 0, 0], [22, btn_click, tol, btn_travel]]) translate([0, v[0], 0]) {
        color("SteelBlue") render() cut() body();
        color("DarkGreen") render() cut() translate([0, 0, z_pcb_back]) cube([brd_l, brd_w, brd_pcb_t]);
        color("Silver") render() cut() button_body(btn_x[btn_i]);
        color("Red") render() cut() button_actuator(btn_x[btn_i], v[3]);
        color("Gold") render() cut() place_plunger(v[1], v[2]);
        color("DimGray") render() cut() { if (v[1] == 0) place_boot(); else boot_nub(v[1]); } // the pressed dome is not modelled
    }
}
else if (part == "assembly") assembly();
