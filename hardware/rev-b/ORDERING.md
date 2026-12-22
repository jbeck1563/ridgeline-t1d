# Ordering the Rev B board

What to send to the assembler (Makerfabs, or JLCPCB as the fallback), what to ask, what to fit by hand, and how to program and test a board when it arrives. The design itself is in [README.md](README.md) and [DESIGN-LOG.md](DESIGN-LOG.md).

The fab outputs are generated, not stored in the repo. Make them with the commands in [README.md](README.md#regenerate-the-design-and-the-fab-outputs); they land in `/mnt/d/pcb_designs/dirtbike-reader/rev-b/`.

## Files to attach

| File | What it is |
|---|---|
| `endo-reader-revb-gerbers.zip` | Gerbers (2 copper layers, paste, mask, silk, outline) and Excellon drill files, plated and non-plated separate |
| `endo-reader-revb-bom-order.xlsx` (and `.csv`) | The BOM to quote: designator, qty, value, footprint, manufacturer, MPN, Mouser PN, LCSC PN, LCSC Basic equivalent, no-substitution flag, alternate |
| `endo-reader-revb-bom.csv` | The same parts in the assembler's usual column order (one line per MPN and footprint), written by `pcb-preflight fab` from the schematic |
| `endo-reader-revb-cpl.csv` | Pick and place: designator, X, Y, layer, rotation (body centres, all on the top side) |
| `endo-reader-revb-schematic.pdf` | Schematic |
| `endo-reader-revb-assembly.pdf` | Assembly drawing: outlines and designators of the top side, with the board outline |

Board spec: 100 x 37 mm, 2 layers, 1.6 mm FR-4, 1 oz copper, green mask, white silk, HASL lead-free or ENIG, 0.2 mm min track and gap, 0.3 mm min drill. All parts on one side (the top, which faces the battery in the case). Fiducials: 3, on the top side.

Panelisation: ask for 5 mm breakaway rails on all four edges, joined by routed gaps and mouse bites, not V-score: U1's antenna overhangs the top edge by 4.7 mm and J1's shell the right (USB) edge by 0.5 mm, and parts sit within 2 mm of every edge.

## Email (copy, fill the brackets)

> Subject: PCBA quote: dirt bike reader Rev B, 100 x 37 mm, 2 layers, single-sided SMT
>
> Hello,
>
> Please quote PCB fabrication and assembly for the attached design at 10, 20 and 100 units. Attached: Gerbers (zip), BOM (xlsx, with Mouser and LCSC part numbers), pick-and-place (CPL), schematic and assembly drawing (PDF).
>
> - PCB: 2 layers, 1.6 mm FR-4, 1 oz, HASL lead-free (or ENIG), green mask, 100 x 37 mm.
> - Assembly: top side only, 77 SMT parts (37 BOM lines) plus one leaded supercap (C1).
> - Turnkey sourcing please. The BOM marks the lines that must not be substituted ("No substitution: yes"). Please mark each line Y or N (original brand or not) in your quote.
> - Questions: see below.
>
> Thank you, [name]

### Questions for the assembler

From the Makerfabs report, section 7 step 4, adjusted for this board:

1. Will you source the Good Display **GDEY029T94** (2.9 in, 296 x 128, SSD1680, 24-pin FPC) and insert it into J3? If not, we insert it at final assembly (see Hand-fit steps).
2. C1, the Eaton PHV-5R4V155-R 1.5 F supercap, is leaded and is not stocked by LCSC. Will you hand-solder it, or should we consign it (or fit it ourselves)?
3. Please confirm the no-substitution lines in the BOM are quoted as the exact MPN.
4. Stencil price, and the price of a test jig for the TC2030 pads (J4) if you build one.
5. Price at 10, 20 and 100 units, and lead time for each.
6. Conformal coating: can you coat the top side with J1, J2, J3, J4 and the antenna end of U1 (the 16 x 6 mm strip at the board's top edge, x 70-86 mm) masked? Quote it as an option.
7. FCC / CE: a quote from your partner lab for a 2.4 GHz BLE device built on the ESP32-S3-MINI-1 modular grant (information only; not ordering it now).
8. Programming and functional test: will you flash a factory-test image and run the test below at $0.10 per minute? We supply the image and the pass criteria.

### No-substitution parts

These lines must be the exact MPN. The rest (resistors and ceramic capacitors) may be swapped for an equal or better part of the same value, size, tolerance, voltage and dielectric (the BOM gives the LCSC Basic equivalent).

| Ref | MPN | Why |
|---|---|---|
| U1 | ESP32-S3-MINI-1-N8 | Firmware is built for 8 MB flash, no PSRAM, PCB antenna |
| U2 | BQ25185DLHR | Charger: resistor-set current and voltage, TS input |
| U3 | MAX17048G+T10 | Fuel gauge, I2C 0x36 |
| U4 | TPS63031DSKR | Buck-boost: keeps 3.3 V down to 1.8 V in (the hold-up runs to the end of C1) |
| U5 | LM66100DCKR | Ideal diode for the supercap |
| U6 | TPL5010DDCR | External watchdog: R20 sets its interval |
| U7 | TPS22917DBVR | Panel power switch |
| U8 | USBLC6-2SC6 (ST) | USB ESD array: reject clone-brand matches (a GOODWORK part was offered by a BOM matcher) |
| D2 | MBR0530T1G | Blocks the supercap from VSYS (the battery-loss sense depends on it) |
| C1 | PHV-5R4V155-R | 1.5 F hold-up supercap |
| RT1 | NCP15XH103F03RC | NTC: the firmware's temperature table is for this B-value (3380) |
| J1 | USB4105-GF-A | USB-C land pattern |
| J2 | S2B-PH-SM4-TB(LF)(SN) | Mates the battery plug |
| J3 | FH12-24S-0.5SH(55) | Mates the panel FPC (bottom contact) |
| SW1 | SKRTLAE010 | Side-push height and position match the case button |
| L1 | VLS3012HBX-1R5M | Saturation current (4.4 A) for the buck-boost |
| L2 | SWPA5040S470MT | Panel boost inductor (the Bourns alternate in the BOM needs a land check first) |
| Q1, Q2, Q3, Q4 | as in the BOM | Threshold and on-resistance are part of the design |

### Parts that may need consigning or a special order

| Ref | Part | Why |
|---|---|---|
| C1 | Eaton PHV-5R4V155-R | Not at LCSC; at Mouser (504-PHV-5R4V155-R). Leaded: hand-solder |
| J1 | GCT USB4105-GF-A | Mouser has stock (640-USB4105-GF-A); LCSC had 3 at the check (pre-order) |
| L1 | TDK VLS3012HBX-1R5M | Mouser has stock (810-VLS3012HBX-1R5M); LCSC stock was 0 |
| J3 | Hirose FH12-24S-0.5SH(55) | Mouser (798-FH12-24S-0.5SH55); JLC showed it out of stock |
| L2 | Sunlord SWPA5040S470MT | LCSC only (C86617). A Mouser-only assembler needs the Bourns SRN5040-470M alternate, after a land check |
| Panel | Good Display GDEY029T94 | Not a distributor part: buy from Good Display (or ask the assembler) |

Stock was checked on 2026-12-21; check it again in the quote.

## Before you pay

**Before checkout, check that the order has PCB assembly selected (not bare boards), that the BOM and CPL files are attached to the assembly step, and that the quote shows the part count you expect. A bare-board order with the files in a comment is not an assembly order.**

## Hand-fit steps (after the boards arrive)

1. **Panel.** Clean the board's back (the side without parts) where the panel goes. Put a 79 x 36.7 mm piece of 0.1 mm double-sided tape on it, its left edge 3.5 mm from the FPC end of the board (the end with J3) and centred across the board. Lay the panel face up on the tape with its FPC tail at the J3 end, the tail hanging off the board edge. Fold the tail round the board edge (no crease: keep a 1 mm radius) and slide it into J3, contacts towards the board. Push the J3 latch closed. Check the tail is square in the connector before closing.
2. **Battery.** Check polarity with a meter before plugging in: J2 pin 1 (marked +) is positive. A reversed pack is blocked by Q1 when USB is unplugged, but with USB plugged in the charger would see it (see DESIGN-LOG.md, Limits). Plug the pack into J2. The pack's 10k NTC lead is not used: the board has its own NTC (RT1) beside J2.
3. **USB jack.** Fit the IP67 USB-C panel jack in the case end wall (enclosure README) and plug its pigtail into J1. The jack's nut seats on the inside of the wall.
4. **Case.** Board into the body with the panel facing the window; the four corner fences locate it, the corner foam pads support it. Close the lid (enclosure README, Rev B).

## Programming and functional test (TC2030 pads, J4)

J4 is a Tag-Connect TC2030-NL footprint on the top side (the side that faces the battery), so program the board before the battery and case go on. Pin 1 is marked by the square pad.

| J4 pin | Signal |
|---|---|
| 1 | +3V3 (feed 3.3 V from the adapter, or power the board from USB and leave it unconnected) |
| 2 | EN (reset) |
| 3 | U0TXD (board transmits) |
| 4 | U0RXD (board receives) |
| 5 | IO0 (BOOT: low at reset = download mode) |
| 6 | GND |

Use a 3.3 V USB-UART with esptool auto-reset (RTS to EN, DTR to IO0, as on Espressif's dev boards), wired to a TC2030-NL cable. Then:

1. **Flash.** `pio run -e revb -t upload --upload-port /dev/ttyUSB0` from `firmware/dirtbike-reader`. Or, with USB-C plugged into J1: `pio run -e revb -t upload` (native USB: esptool resets the ESP32-S3 into download mode itself).
2. **Currents.** Battery on J2 through a meter (or a bench supply at 3.8 V). Deep sleep (the reader `OFF`): under 80 µA. Riding with the BLE link up: note the average (expect 20-50 mA).
3. **Fuel gauge and charger.** Open the setup page (README, Bring-up). It shows the MAX17048 voltage (compare to a meter on TP1, within 50 mV) and the charger state: plug USB, it must say charging; unplug, it must say off.
4. **Hold-up pull test.** While riding (screen live), pull the battery plug. Within 3 s the screen must show `NO DATA`, `POWER LOST`, `CHECK BATTERY`, and the reader must go to sleep. Plug the battery back: it must wake and reconnect. Leave the battery on 3 minutes before the next pull (C1 recharges).
5. **Panel.** A full refresh must show the whole test screen with no missing rows (photograph it).
6. **BLE.** The reader's advert RSSI at 1 m from a reference phone must be within 6 dB of a golden unit.
Not tested on the line: the TPL5010 reset path. The firmware has no command that stops the feed, so check it on the first article only (README, Bring-up, watchdog step: halt the CPU over USB-JTAG).

A board that fails any step is set aside, not reworked on the line.
