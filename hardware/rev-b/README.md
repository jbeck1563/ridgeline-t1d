# Dirt bike reader, Rev B board

A custom board that replaces the Heltec Vision Master E290 (the Rev A build in [../build-guide](../build-guide/index.html)). It carries everything the Heltec build adds by hand: the hold-up supercap and battery-loss sense ([../holdup](../holdup/README.md)), plus a fuel gauge, an NTC-qualified charger, an external watchdog and a switched panel supply. The Rev A build and its documents are unchanged.

- Board: 100 x 37 mm, 2 layers, 1.6 mm, all parts on one side. KiCad 9 project in [kicad/](kicad/).
- Panel: Good Display GDEY029T94 (2.9 in, 296 x 128, SSD1680), bonded to the board's bare side, FPC wrapped round the x = 0 edge into J3.
- Firmware: `pio run -e revb` in [../../firmware/dirtbike-reader](../../firmware/dirtbike-reader) (8 MB flash, no PSRAM).
- Case: `board = "revb"` in [../enclosure/enclosure.scad](../enclosure/enclosure.scad); STLs in `../enclosure/stl/revb/`.
- Ordering, hand-fit steps and the factory test: [ORDERING.md](ORDERING.md). Design rounds, power budget and hold-up time: [DESIGN-LOG.md](DESIGN-LOG.md).

## Blocks

| Block | Parts | Notes |
|---|---|---|
| USB in | J1 USB4105-GF-A, R3/R4 5.1k CC, D1 SMF12A, U8 USBLC6-2SC6 | 5 V only (no PD). D1 clamps VBUS surges, U8 the data lines |
| Charger | U2 BQ25185, RT1 10k NTC, R7 499R (601 mA), R8 13k (4.2 V, 1.1 A input limit) | Hardware NTC window about 1.4-60 C; firmware narrows charging to 5-45 C through /CE (GPIO6). A charge from empty can run into the 6 h safety timer: unplug and replug USB to finish |
| Battery | J2 JST PH, Q1 DMG2305UX P-FET (reverse block), U3 MAX17048 (I2C 0x36) | Gauge gives voltage and percent; the low-battery stop still uses the voltage |
| Hold-up | D2, C1 1.5 F, R16 47R, U5 LM66100, Q2 + R17/R18/R19 sense | Battery lost: VSYS falls, HOLDUP_SENSE (GPIO17) goes high, C1 runs the board for the NO DATA screen |
| 3.3 V | U4 TPS63031 buck-boost, L1 1.5 uH | Runs from 1.8 V, so C1 is used down to its last useful volt |
| Watchdog | U6 TPL5010 (7.1 min), Q3 arm gate | Firmware feeds DONE (GPIO14) after each completed refresh; the reset reaches EN only while WDT_ARM (GPIO15) is high (riding) |
| Panel | U7 TPS22917 switch (GPIO13), L2/Q4/D3-D5 boost per the Good Display reference, J3 FH12-24S | Panel and its SPI lines are unpowered between refreshes. J3's land also takes the XUNPU FPC-05F-24PH20 (JLCPCB's stocked part) |
| Programming | J4 TC2030-NL pads (top side), native USB on J1 | |
| Test pads | TP1 VBAT, TP2 VSYS, TP3 VHOLD, TP4 3V3, TP5 GND, TP6 VCAP, TP7 EPD_VCC, TP8 CHG_TS | |

Pin map: [`board_revb.h`](../../firmware/dirtbike-reader/src/board_revb.h).

## Regenerate the design and the fab outputs

Everything in `kicad/` comes from the Python in `gen/` (parts and nets in `gen/design.py`, positions in `gen/placement.py`, sourcing in `gen/sourcing.py`). Run from the repo root, with KiCad 9's Python (`pcbnew`) and the `pcb-preflight` tool (NextPCB rules, Freerouting wrapper and fab export) on the PATH:

```sh
python3 hardware/rev-b/gen/gen_sch.py hardware/rev-b/kicad      # schematic, symbol and footprint libraries
python3 hardware/rev-b/gen/gen_pcb.py hardware/rev-b/kicad      # outline, placement, keepouts, pre-wiring, pours
pcb-preflight setup hardware/rev-b/kicad/endo-reader-revb.kicad_pro   # NextPCB rules (first time only; gen_pcb keeps them)
pcb-preflight route hardware/rev-b/kicad/endo-reader-revb.kicad_pcb --jar freerouting.jar --passes 40
python3 hardware/rev-b/gen/fix_acute.py hardware/rev-b/kicad/endo-reader-revb.kicad_pcb   # chamfer acute track corners
python3 hardware/rev-b/gen/stitch.py hardware/rev-b/kicad/endo-reader-revb.kicad_pcb      # stitch cut-off GND pour pieces
kicad-cli sch erc hardware/rev-b/kicad/endo-reader-revb.kicad_sch
kicad-cli pcb drc --schematic-parity --severity-all hardware/rev-b/kicad/endo-reader-revb.kicad_pcb
pcb-preflight hardware/rev-b/kicad/endo-reader-revb.kicad_pro --details
```

`kicad/endo-reader-revb.kicad_pcb` in the repo is the routed board. Re-running `gen_pcb.py` replaces it with an unrouted one: route it again before ordering. A value-only change does not need a re-route: `python3 hardware/rev-b/gen/sync_fields.py hardware/rev-b/kicad/endo-reader-revb.kicad_pcb` copies values and part fields onto the routed board. It also swaps in a changed footprint whose numbered pads stay where they were (J3's dual land), and refills the pours; run DRC after it.

Fab outputs (Gerbers, BOMs, CPL, schematic PDF, assembly drawing; the JLCPCB BOM and CPL in `jlcpcb/`):

```sh
OUT=/mnt/d/pcb_designs/dirtbike-reader/rev-b
pcb-preflight fab hardware/rev-b/kicad/endo-reader-revb.kicad_pro --out $OUT
python3 hardware/rev-b/gen/bom.py $OUT $OUT      # ordering BOM (CSV, XLSX with openpyxl) + BOM/CPL consistency check
python3 hardware/rev-b/gen/jlcpcb.py $OUT $OUT/jlcpcb   # JLCPCB BOM + CPL (upload formats), Gerbers, JLCPCB limits check
kicad-cli sch export pdf -o $OUT/endo-reader-revb-schematic.pdf hardware/rev-b/kicad/endo-reader-revb.kicad_sch
kicad-cli pcb export pdf --layers F.Fab,Edge.Cuts --include-border-title -o $OUT/endo-reader-revb-assembly.pdf \
  hardware/rev-b/kicad/endo-reader-revb.kicad_pcb
```

## Bring-up

Do these in order on the first boards. Stop at the first failure.

1. **Look.** Check C1's polarity (the longer lead and the stripe: + to the pad marked +), J2's polarity mark, and that U2, U3, U4 have no bridges (magnifier).
2. **First power, no battery.** Bench supply 5.0 V, 200 mA limit, into J1 (a USB-C breakout). Expect under 60 mA after a second. Measure: TP2 VSYS about 4.4-4.6 V, TP3 VHOLD about 0.3 V below it, TP4 3.30 V (3.2-3.4), TP6 VCAP rising towards VHOLD (it takes about 4 minutes through R16). TP7 EPD_VCC 0 V (panel switch off).
3. **Flash.** From `firmware/dirtbike-reader`: `pio run -e revb -t upload` over J1 (native USB), or over the TC2030 pads ([ORDERING.md](ORDERING.md#programming-and-functional-test-tc2030-pads-j4)). `pio device monitor` shows the boot log: the MAX17048 version line and the reset reason.
4. **Battery.** Unplug USB. Check the pack's polarity with a meter, then plug it into J2. The reader boots to `NO DATA` / `CONNECTING`. TP1 VBAT is the pack voltage; the setup page shows the gauge voltage (within 50 mV of TP1) and percent. Plug USB: the setup page's charger line says charging (in 5-45 C); TP8 CHG_TS about 0.38 V at 25 C.
5. **Hold-up pull test.** Let C1 charge for 5 minutes with the battery in. With the reader riding (pump paired, or the screen live after `CONNECTING`), pull the battery plug. Within 3 s the screen shows `NO DATA`, `POWER LOST`, `CHECK BATTERY` and the reader sleeps. TP6 VCAP stays above 2 V until the refresh is done. Plug the battery back: the reader wakes (GPIO17 low) and reconnects. Repeat once with the reader cold (from the freezer, 1 h at -10 C): the cold refresh is the longest.
6. **Watchdog (first article only).** With the reader riding and USB plugged in, halt the CPU over the built-in USB-JTAG: `openocd -f board/esp32s3-builtin.cfg -c init -c halt`. The TPL5010 stops being fed and pulls EN low within 15 minutes (1-2 intervals of 7.1 min). The board resets, and the boot log shows it; the screen shows `NO DATA` first, as on every reset.
7. **Sleep current.** Battery through a meter (or a 3.8 V supply with a µA range), reader `OFF` (two holds of the button): under 80 µA. Expected about 50 µA (DESIGN-LOG.md, Power budget).
8. **Case.** Fit the board in the Rev B case ([../enclosure](../enclosure/README.md#rev-b-board)) and repeat step 5 with the lid closed.
