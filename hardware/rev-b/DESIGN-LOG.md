# Rev B design log

Design rounds, the numbers behind the design, and what is still open. Each round is: place, route (Freerouting through `pcb-preflight route`), ERC/DRC, a KiCad 3D render, and a review of power paths, hold-up timing, thermal, RF keep-out, connector access, panel FPC fit, enclosure fit, DFM and assembly cost. Renders are kept out of the repo (`renders/round-N-top.png` in the task's data folder).

## Open items resolved

| Item | Resolution |
|---|---|
| Fuel gauge temperature range | MAX17048G+T10 is rated -40 to +85 C (ADI datasheet); the DigiKey -20 to +70 C listing is the ModelGauge accuracy range. The panel (0-50 C) and the cell (charge 0-45 C) are the real limits, not the gauge |
| BQ25185 JEITA defaults | The BQ25185 has no I2C, so there are no JEITA registers to set: its TS input stops charging outside a fixed window, about 1.4-60 C with a 10k B3380 NTC and the 38 uA TS current. The firmware narrows it to 5-45 C with 3 C hysteresis by driving /CE from the NTC reading (`charge_allowed()` in `policy.c`) |
| Cold-weather charging cutoff | As above: firmware 5-45 C through /CE, hardware about 1.4-60 C as the backstop. The NTC (RT1) sits beside the battery socket, away from the charger's heat |
| Antenna keep-out | ESP32-S3-MINI-1 at the top edge, its antenna overhanging the edge by 4.7 mm (Espressif's preferred placement). No copper on either layer in a strip 10 mm either side of the module centre from the antenna's start to the edge (`ANTENNA-KEEPOUT` rule area). Case: no metal within 15 mm (asserted in `enclosure.scad`) |
| Panel FPC pinout | GDEY029T94 24-pin, 0.5 mm, from Good Display's reference circuit: pins 1, 4, 19 open; 6-7 (TSCL/TSDA) open; boost (GDR, RESE) through Q4/L2/D3-D5; VGH, VGL, VSH1, VSH2, VCOM, VDD decoupled with 1 uF 25 V (C21-C27). FH12-24S-0.5SH(55), bottom contact |
| SMD supercap option | None found at 1-1.5 F in an SMD package rated 5 V that a pick-and-place can fit. Kept the leaded Eaton PHV-5R4V155-R laid flat on the board; hand-soldered or consigned (ORDERING.md) |
| ESD and reverse protection | USB: SMF12A TVS on VBUS, USBLC6-2SC6 on D+/D-. Battery: DMG2305UX P-FET in the + lead, gate to GND, so a reversed pack sees an off FET (body diode reversed). Panel lines are internal (no ESD parts) |
| NO DATA on every reset | `main.c` draws `NO DATA` / `CONNECTING` (or `POWER LOST` after a battery loss) before anything else on every boot. The external watchdog (TPL5010) resets through EN only while riding (Q3 arm gate), so every watchdog reset passes through that screen |

## Rounds

### Round 1: first complete layout

- Placement: 90 footprints, 0 courtyard overlaps, pre-route DRC 0.
- Route: Freerouting 2.6.0, 40 passes: 0 unrouted. 1000 tracks, 195 vias, F.Cu 1417 mm, B.Cu 1183 mm.
- ERC 0. DRC 0 errors, 0 unconnected (warnings: silk at edge 4, dangling 2, modified library footprints 2).
- Preflight: FAIL DRC (fiducials not in the schematic), FAIL THT (J1 0.65 mm NPTH for 0.50 mm pegs); WARN 7 acute corners.
- Fixes inside the round: U2's 0.4 mm pins fanned out with a 45 degree stagger before routing; U4's GND pins tied to its pad; C5/R10 moved off the STAT1 escape; a 0.5 mm copper-free ring at the edge (Freerouting only knows net-class clearance); antenna keep-out.
- Review: U2's thermal pad had one via. Charging at 600 mA dissipates 0.78-1 W in U2, enough to reach its thermal regulation and stretch the charge towards the 6 h safety timer.

### Round 2: DFM

- Changes: fiducials board-only (not BOM parts); J1 NPTH 0.70 mm; U2 thermal pad to two vias through a 0.5 mm track; vias placed by the pre-wiring step check hole-to-hole clearance; post-route chamfer of acute corners (`fix_acute.py`).
- Route: 0 unrouted. 972 tracks, 200 vias, F.Cu 1300 mm, B.Cu 1279 mm (-6 % track length).
- DRC 0 / 0. Preflight: no FAIL; acute corners 0.
- Review: preflight's DRC counted 207 warnings: 199 were schematic-parity mismatches (`/GND` vs `GND`), hidden because preflight reports parity as a warning. The schematic used local labels.

### Round 3: parity and BOM consolidation

- Changes: global labels in the schematic (nets now match the board by name); unused pins carry KiCad's `unconnected-(...)` nets; silk outside the outline dropped. BOM merged from 41 to 36 lines: R6 47k to 100k (VBUS divider 100k/100k, 5 V to 2.5 V at the ADC, firmware constants updated), R13/R14 4.7k to 10k, R18 1k to 10k, C8 10 nF to 100 nF, C4 0402 to 0603.
- DRC parity: 0 (was 199).
- Route: 1 unrouted (CHG_ILIM, R8 to U2's fan-out stub), 987 tracks, 201 vias. A regression from Freerouting's randomness in a crowded spot.
- Review: several parts were not orderable from Mouser or DigiKey (HRO USB-C, Sunlord L1) or out of stock (2N7002,215, DMG2305UX-7); no distributor numbers on the symbols; the case clamps the board corners but nothing kept parts out of them.

### Round 4: orderable parts and the case clamp

- Changes: J1 HRO TYPE-C-31-M-12 to GCT USB4105-GF-A (Mouser stock; same datum and pegs, pads 0.37 mm nearer the edge, KiCad footprint); L1 Sunlord to TDK VLS3012HBX-1R5M (same 3 x 3 land, Isat 4.4 A); Q2/Q3 to 2N7002BK,215, Q1 to DMG2305UX-13 (the earlier variants had no Mouser stock); Mouser, LCSC, alternate and height fields on every symbol and footprint (`gen/sourcing.py`); a 3.2 mm part-free square at each corner for the case's foam pads and lid clamp (`CORNER-n` rule areas), so C1 moved 0.7 mm in and FID1/FID3 moved clear. R17 (VSYS bleed) 10k to 100k and R19 (sense pull-up) 100k to 1M: standing drain 0.43 mA to 0.04 mA (Power budget).
- Route: 0 unrouted. 999 tracks, 196 vias, F.Cu 1262 mm, B.Cu 1193 mm (-5 % on round 3).
- DRC: 0 errors, parity 0, but 1 unconnected: SW1's GND pad and its via were boxed in by the BUTTON net on F.Cu and two panel SPI tracks on B.Cu, leaving a pour island.
- Review: the island is a placement problem (R2 sat under the switch, so BUTTON looped round the GND pad). Added a post-route check (`gen/stitch.py`) that finds GND pour pieces cut off from the main ground and drops a stitching via where there is room; it could not find room here, which is the right answer: fix the placement.

### Round 5: SW1 ground escape

- Changes: SW1's GND pad gets a locked 0.3 mm track straight inward to a via 3.4 mm from the pad, where both pours are wide; R2 (button pull-up) moved off the switch's centre line to (47.0, 5.6).
- Route: 0 unrouted. 1017 tracks, 205 vias, F.Cu 1257 mm, B.Cu 1247 mm.
- ERC 0. DRC (NextPCB rules): 0 errors, 0 unconnected, schematic parity 0. Warnings: 3 modified library footprints (U1 silk trimmed at the edge, SW1 mask bridge allowed, J1 0.70 mm peg holes, all on purpose) and one 0.23 mm CHG_ILIM stub at U2's fan-out.
- Preflight: 0 FAIL, 6 WARN (below). Vias on SMD pads: 0.
- Found on the way: `gen_pcb.py` let `pcbnew.SaveBoard` overwrite the project's NextPCB rules with defaults (min track 0, mask clearance 0), so rounds 4-5 were routed under the net-class rules only. Fixed (`gen_pcb.py` keeps the `board` section); round 5 re-checked under the kit rules: still 0 errors.
- Stop: round 5 fixed a real defect (the SW1 island), and its review found nothing left that a re-route would improve; the open items are purchasing and first-article measurements, not layout. Five rounds is also the brief's limit.

### Round 6: JLCPCB orderability

- Stock check of every BOM line on jlcpcb.com/partdetail (2026-12-22). Short at JLCPCB: J1 USB4105-GF-A (5), J2 JST S2B-PH-SM4-TB (0), J3 Hirose FH12-24S (0, pre-order), L1 TDK VLS3012HBX-1R5M (40). C1 is not at LCSC.
- Changes: J3 footprint to `endo:FPC_0.5mm_24P_Hirose-FH12_XUNPU-FPC-05F_Dual` (`customlib.fpc_dual_footprint`): the Hirose land with each nail pad grown to 2.11 x 3.025 mm to also cover the XUNPU FPC-05F-24PH20 land. Signal pads unchanged, so the routed tracks stay; `sync_fields.py` swapped the footprint in place and refilled the pours. The other three take stocked alternates on their existing lands (J1 -120 stake variant, J2 XUNPU PH clone, L1 Sunlord SWPA3015S1R5MT, which L1's land was drawn for); `sourcing.JLC` lists them with the land and current checks, ORDERING.md the order.
- New `gen/jlcpcb.py`: BOM and CPL in JLCPCB's upload formats (Basic equivalents for plain R and C, CPL rotation corrections per LCSC part, from a check of JLCPCB's placement preview (ORDERING.md, Rotations in the CPL), J3 centred on the XUNPU land), and a check against JLCPCB's PCB and assembly limits: all pass.
- ERC 0. DRC: 0 errors, 0 unconnected, parity 0; the same 4 warnings as round 5. Preflight: 0 FAIL, 6 WARN (unchanged).

### Preflight warnings accepted

| Warning | Why it stays |
|---|---|
| Local rule exceptions (5) | Parts that must sit at an edge (U1 antenna, J1 USB, SW1 button, J3 FPC) and the 0.2 mm fine-pitch pads inside U2/U3/U4/J3/J1 footprints (the manufacturers' land patterns) |
| Breakaway rails on all edges | Parts are within 4 mm of every edge, and U1's antenna and J1's shell overhang. ORDERING.md asks for 5 mm rails with routed gaps and mouse bites (no V-score) |
| Pad count vs pins | J1 A8/B8 (SBU) unused; J2, J3, SW1 mounting pads have no pin |
| BOM not in the NextPCB parts list | The list is a reference for NextPCB stock; the ordering BOM carries Mouser and LCSC numbers. The matcher offered a GOODWORK clone for U8: rejected (ST USBLC6-2SC6 only) |
| THT pin size unknown (C1) | The checker's pin table (read-only) has no PHV entry; the footprint hole is from Eaton's drawing |

## Fab outputs and checks

- `pcb-preflight fab`: 78 fitted parts, 37 BOM lines, Gerbers + drill, CPL with body centres from the board's lower-left corner.
- `gen/bom.py`: the ordering BOM (CSV, XLSX) from `design.py` + `sourcing.py`, cross-checked against the schematic BOM and the CPL: every fitted designator in all three with the same MPN.
- `gen/jlcpcb.py`: the JLCPCB BOM and CPL (77 parts, 36 lines; C1 hand-fitted) and the JLCPCB limits check (ORDERING.md, Ordering from JLCPCB).

## Power budget

Battery-side currents at 3.8 V. Datasheet typicals; to be measured on the first boards (README, Bring-up step 7).

| Load | Deep sleep (`OFF`, or between rides) | Riding |
|---|---|---|
| ESP32-S3-MINI-1 | 8 uA (RTC timer and GPIO wake) | 20-40 mA average: BLE link with modem sleep, a refresh every 1-6 min |
| TPS63031 quiescent (power-save mode) | 25-35 uA in, 4-6 uA out | same |
| BQ25185, battery only | 4 uA | 4 uA |
| MAX17048 (auto-hibernate) | 3 uA | 3-23 uA |
| TPL5010 | 0.05 uA | 0.05 uA |
| TPS22917 (off), LM66100 | 0.6 uA | 0.6 uA |
| R17 VSYS bleed (100k) | 38 uA | 38 uA |
| R19 sense pull-up (1M), battery present | 3.3 uA | 3.3 uA |
| Panel, during a refresh only | 0 | 5-8 mA for 1-3 s |
| **Total** | **about 85 uA (2 mAh a day)** | **20-40 mA** |

With the 3000 mAh pack: about 3 years in `OFF` (self-discharge comes first), and 75-150 h of riding. The bleed was 10k in round 3 (0.4 mA, 10 mAh a day, like the Heltec hold-up add-on); at 100k it still pulls VSYS under Q2's threshold within about 2 s of a battery loss, well inside the hold-up time below.

## Hold-up time

- C1: 1.5 F, -20 % worst case 1.2 F. Charged through R16 (47R) from VHOLD, which is VSYS less D2's drop (about 0.3 V): with the battery at its 3.5 V low stop, C1 sits at about 3.2 V.
- Usable: down to 2.0 V (TPS63031 runs from 1.8 V; 0.2 V margin). Energy = 0.5 x 1.2 x (3.2^2 - 2.0^2) = 3.7 J; at 85 % converter efficiency, 3.2 J at 3.3 V.
- Needed after a loss: the bleed pulls VSYS below Q2's threshold in about 2 s, the firmware confirms in 0.5 s (5 samples at 100 ms), then one full refresh with the radio on. Budget 3 s at 0.17 W (50 mA at 3.3 V) plus a cold refresh of up to 6 s at 0.25 W: 0.5 + 1.5 = 2.0 J.
- Margin: 3.2 J available vs 2.0 J needed at the worst corner (low battery, -20 % cap, cold panel). With a full battery (C1 at 3.9 V), 6.2 J.
- Recharge after the battery comes back: tau = 47 x 1.5 = 70 s; 95 % in about 3.5 min. The bench test waits 5 min between pulls.
- C1 charge current peak: 3.9 V / 47R = 83 mA, through a 1206 resistor (0.33 W peak, falling with tau 70 s).

## Thermal

- BQ25185 (U2) charging at 601 mA from 5 V: (5.0 - 3.6) x 0.6 = 0.84 W at a 3.6 V cell, about 1 W at 3.3 V. Its theta-JA is 68 C/W on the JEDEC board; on this 2-layer board with two thermal vias, expect 60-80 C/W: a 50-80 C rise. When the die gets hot the BQ25185 reduces the charge current (thermal regulation), so a hot day stretches the charge rather than damaging anything.
- Charge time: 3000 mAh at 0.6 A is 5 h constant current plus about 0.5-1 h constant voltage, close to the 6 h safety timer. If the timer expires the charger stops and STAT shows a fault: unplug and replug USB to finish (README, Blocks). A firmware auto-retry was not added (it would hide a real fault).
- TPS63031: under 0.1 W at riding loads. C1 and the panel boost: negligible.

## Watchdog timing

- R20 49.9k: 7.2 min interval (TPL5010 table: 49.38k = 7 min, 52.24k = 8 min). The cold-mode refresh gap is up to 6 min, so a healthy reader always feeds in time. 47k (the nearest Basic value) would give 6.2 min, too close.
- A hung reader is reset 1-2 intervals after its last feed: 7-15 min. The reset is armed only while riding (Q3 gate on WDT_ARM), so setup mode and deep sleep are not reset.

## Limits (accepted, documented)

- **TS factory mode.** With USB plugged in and the NTC above about 68 C (VTS under 90 mV for 10 s) the BQ25185 can enter its factory (ship) mode. Recovery: unplug USB, press the button. A board that hot is already outside every other part's rating.
- **Reverse battery with USB plugged in.** Q1 blocks a reversed pack only when USB is unplugged. With USB plugged in, VSYS is up and Q1's gate-source sees it: the charger would see a reversed cell. The battery plug is keyed (JST PH) and the hand-fit step checks polarity with a meter.
- **Heights.** The J2 socket height (6 mm) and the panel bonding line are taken from drawings, not measured: the case model uses them (enclosure README).
- **Watchdog reset path** is tested on the first article only (no firmware command stops the feed).
