# Ordering the Rev B board

What to send to the assembler (Makerfabs by email, or a JLCPCB online order: [Ordering from JLCPCB](#ordering-from-jlcpcb)), what to ask, what to fit by hand, and how to program and test a board when it arrives. The design itself is in [README.md](README.md) and [DESIGN-LOG.md](DESIGN-LOG.md).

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
| J1 | GCT USB4105-GF-A | Mouser has stock (640-USB4105-GF-A); LCSC had 5 at the check. The -120 stake variant is stocked (JLCPCB section) |
| L1 | TDK VLS3012HBX-1R5M | Mouser has stock (810-VLS3012HBX-1R5M); LCSC had 40. Sunlord SWPA3015S1R5MT fits the same land (JLCPCB section) |
| J3 | Hirose FH12-24S-0.5SH(55) | Mouser (798-FH12-24S-0.5SH55); LCSC had 0. J3's land also takes the stocked XUNPU FPC-05F-24PH20 (JLCPCB section) |
| L2 | Sunlord SWPA5040S470MT | LCSC only (C86617). A Mouser-only assembler needs the Bourns SRN5040-470M alternate, after a land check |
| Panel | Good Display GDEY029T94 | Not a distributor part: buy from Good Display (or ask the assembler) |

Stock was checked on 2026-12-21 (Mouser) and 2026-12-22 (LCSC/JLCPCB); check it again in the quote.

## Before you pay

**Before checkout, check that the order has PCB assembly selected (not bare boards), that the BOM and CPL files are attached to the assembly step, and that the quote shows the part count you expect. A bare-board order with the files in a comment is not an assembly order.**

## Ordering from JLCPCB

An online order on jlcpcb.com: PCB plus Economic PCBA, top side only. Every assembled part is a JLCPCB/LCSC part that was in stock on 2026-12-22. C1 and the panel are fitted by hand after delivery (see below).

Make the files with the commands in [README.md](README.md#regenerate-the-design-and-the-fab-outputs). `gen/jlcpcb.py` writes them to `/mnt/d/pcb_designs/dirtbike-reader/rev-b/jlcpcb/`, and prints a check of the board against JLCPCB's limits.

| File | Upload it at |
|---|---|
| `endo-reader-revb-jlcpcb-gerbers.zip` | "Add gerber file" (the PCB step). It is the same zip as the Makerfabs one |
| `endo-reader-revb-jlcpcb-bom.csv` | Assembly step, "Add BOM File". Columns: Comment, Designator, Footprint, JLCPCB Part # |
| `endo-reader-revb-jlcpcb-cpl.csv` | Assembly step, "Add CPL File". Columns: Designator, Mid X, Mid Y, Layer, Rotation. All parts are on the top side, coordinates from the board's lower-left corner |

### Order settings, step by step

1. **PCB.** Base material FR-4, Layers 2, Dimensions 100 x 37 mm (read from the Gerbers), PCB Qty 5, 10 or 100, Product type Industrial/Consumer electronics. Different design 1, Delivery format Single PCB. Thickness 1.6 mm, PCB color Green, Silkscreen White, Surface finish HASL (lead-free) or ENIG, Outer copper weight 1 oz. Via covering Tented. Leave the rest at the defaults (no castellated holes, no edge plating, no impedance control).
2. **Assembly.** Turn PCB Assembly on. PCBA type Economic, Assembly side Top side, PCBA Qty the same as the PCB qty (or fewer). Tooling holes: Added by JLCPCB. Confirm parts placement: Yes ($0.45; an engineer checks the placement before production).
3. **Files.** Upload the BOM and the CPL. On the parts page, check that all 36 lines match with no "part not found" and no "shortage". No line should be unchecked; C1 is not in the BOM on purpose.
4. **Placement preview.** Check each part in the list under "Check in the preview" below, U4 first (its rotation is the least certain). Rotate a part there if it is wrong, and fix `gen/jlcpcb.py` to match. Then save to cart.

Board against JLCPCB's limits (`gen/jlcpcb.py`, from jlcpcb.com/capabilities, read 2026-12-22):

| Item | Board | JLCPCB limit |
|---|---|---|
| Track width | 0.2 mm | 0.10 mm |
| Clearance (net classes) | 0.2 mm | 0.10 mm |
| Via drill / diameter | 0.3 / 0.6 mm | 0.15 / 0.25 mm |
| Via annular ring | 0.15 mm | 0.13 mm |
| PTH annular ring | 0.2 mm | 0.18 mm (0.25 recommended: only J1's shell stake pads are at 0.2) |
| Smallest drill | 0.3 mm | 0.15 mm |
| Copper to board edge | 0.5 mm (board rule) | 0.2 mm (routed edge) |
| Board size | 100 x 37 mm | Economic PCBA: 10 x 10 mm min |
| Assembly | top side only | Economic PCBA: one side |
| Edge rails, fiducials | none; 3 fiducials 1 mm, mask 2 mm, 3.5 mm in | Economic PCBA: rails and fiducials not necessary |

Rails: U1's antenna overhangs the top edge by 4.7 mm and J1's shell the right edge by 0.5 mm. If JLCPCB's review asks for rails, accept "Panel by JLCPCB" with 5 mm edge rails on the two long sides, joined by mouse bites (not V-cut). The panel stays within 100 x 100 mm, so the price tier does not change.

### Parts JLCPCB places instead of the Mouser part

JLCPCB had no or too little stock of four exact parts. Each alternate is in stock and fits the board as it is (`gen/sourcing.py`, `JLC`):

| Ref | Exact part (JLCPCB stock) | Placed instead (stock) | Why it fits |
|---|---|---|---|
| J1 | GCT USB4105-GF-A, C3020560 (5) | GCT USB4105-GF-A-120, C5184243 (3,956) | The same part with a 1.20 mm shell stake instead of 0.95 mm (GCT ordering grid). Same land and contacts. The stake suits a 1.6 mm board |
| J2 | JST S2B-PH-SM4-TB(LF)(SN), C295747 (0) | XUNPU WAFER-PH2.0-2PWB, C3029440 (252,148) | A JST PH clone that takes the same PH plug. Its drawn land: pads 1.0 x 3.5 mm at 2.0 mm pitch, nails 1.5 x 3.5 mm, 3.35 mm out and 5.70 mm back. J2's land: 1.5 x 3.4 mm, 3.35 mm, 5.75 mm. Body 7.6 mm deep and 5.6 mm high (JST: 8 and 6) |
| J3 | Hirose FH12-24S-0.5SH(55), C202112 (0, pre-order) | XUNPU FPC-05F-24PH20, C2856805 (51,214) | 24 pins at 0.5 mm, bottom contact, flip lock, 2.0 mm high. J3's land now takes either part: Hirose signal pads (0.3 x 1.3 mm; XUNPU asks for 0.3 x 1.25), and each nail pad grown to cover both nail lands (2.11 x 3.025 mm). Insert the panel tail contacts down, as with the Hirose |
| L1 | TDK VLS3012HBX-1R5M, C307871 (40) | Sunlord SWPA3015S1R5MT, C83434 (12,124) | L1's land is drawn for this part (L_Sunlord_SWPA3015S). 1.5 uH, Isat 2.30 A min, DCR 65 mOhm max (Sunlord data sheet). The TPS63031 needs 1.71 A: its 1.3 A max average switch limit, plus half the 0.25 A ripple at 1.8 V in, plus TI's 20 %. The TDK's 4.4 A was margin |

The plain resistors and capacitors go as JLCPCB Basic parts where one exists, with the same value, size and tolerance and an equal or better rating. A Basic part has no loading fee. Two of them differ slightly: C17 is a Fenghua part (Basic) in place of the Samsung, and R25 2.2R has a 400 ppm/C tempco (a 2.4 % shift over 60 C in the panel boost's current sense: harmless). Every other line is the exact MPN.

### Stock and class (jlcpcb.com/partdetail, 2026-12-22)

12 Basic lines and 24 Extended lines; 77 parts on a board. Stock moves daily. Check it on the parts page before paying: 100 boards need 100 of each single part, and 1,300 of the 100k resistors.

| Designators | Comment | JLCPCB Part # | MPN placed | Class | Stock |
|---|---|---|---|---|---|
| C2, C6, C10, C11, C14 | 10uF | C19702 | CL10A106KP8NNNC | Basic | 8,077,463 |
| C3, C8, C9, C12, C15, C16, C19 | 100nF | C1525 | CL05B104KO5NNNC | Basic | 27,832,024 |
| C4, C5, C7, C21, C22, C23, C24, C25, C26, C27 | 1uF | C15849 | CL10A105KB8NNNC | Basic | 12,221,238 |
| C13 | 22uF | C45783 | CL21A226MAQNNNE | Basic | 4,145,483 |
| C17 | 1nF | C1523 | 0402B102K500NT | Basic | 3,216,054 |
| C18, C20 | 4.7uF | C1779 | CL21A475KAQNNNE | Basic | 1,552,430 |
| D1 | SMF12A | C207255 | SMF12A | Extended | 10,302 |
| D2, D3, D4, D5 | MBR0530T1G | C82046 | MBR0530T1G | Extended | 127,555 |
| J1 | USB4105-GF-A-120 | C5184243 | USB4105-GF-A-120 | Extended | 3,956 |
| J2 | WAFER-PH2.0-2PWB | C3029440 | WAFER-PH2.0-2PWB | Extended | 252,148 |
| J3 | FPC-05F-24PH20 | C2856805 | FPC-05F-24PH20 | Extended | 51,214 |
| L1 | SWPA3015S1R5MT | C83434 | SWPA3015S1R5MT | Extended | 12,124 |
| L2 | SWPA5040S470MT | C86617 | SWPA5040S470MT | Extended | 19,001 |
| Q1 | DMG2305UX-13 | C144153 | DMG2305UX-13 | Extended | 17,085 |
| Q2, Q3 | 2N7002BK,215 | C282405 | 2N7002BK,215 | Extended | 101,749 |
| Q4 | SI1308EDL-T1-GE3 | C469327 | SI1308EDL-T1-GE3 | Extended | 20,063 |
| R1, R13, R14, R18 | 10k | C25744 | 0402WGF1002TCE | Basic | 38,786,948 |
| R2, R5, R6, R9, R10, R11, R12, R15, R17, R21, R22, R23, R24 | 100k | C25741 | 0402WGF1003TCE | Basic | 11,519,751 |
| R3, R4 | 5.1k | C25905 | 0402WGF5101TCE | Basic | 8,917,686 |
| R7 | 499R | C137970 | RC0402FR-07499RL | Extended | 624,078 |
| R8 | 13k | C138057 | RC0402FR-0713KL | Extended | 513,144 |
| R16 | 47R | C137268 | RC1206FR-0747RL | Extended | 536,496 |
| R19, R26 | 1M | C26083 | 0402WGF1004TCE | Basic | 3,848,383 |
| R20 | 49.9k | C137969 | RC0402FR-0749K9L | Extended | 643,033 |
| R25 | 2.2R | C22939 | 0603WAF220KT5E | Basic | 184,761 |
| R27 | 100R | C25076 | 0402WGF1000TCE | Basic | 8,217,178 |
| RT1 | NCP15XH103F03RC | C77131 | NCP15XH103F03RC | Extended | 1,520,663 |
| SW1 | SKRTLAE010 | C110293 | SKRTLAE010 | Extended | 47,054 |
| U1 | ESP32-S3-MINI-1-N8 | C2913206 | ESP32-S3-MINI-1-N8 | Extended | 13,568 |
| U2 | BQ25185DLHR | C19725033 | BQ25185DLHR | Extended | 3,454 |
| U3 | MAX17048G+T10 | C2682616 | MAX17048G+T10 | Extended | 35,280 |
| U4 | TPS63031DSKR | C15516 | TPS63031DSKR | Extended | 14,824 |
| U5 | LM66100DCKR | C2869734 | LM66100DCKR | Extended | 14,290 |
| U6 | TPL5010DDCR | C473912 | TPL5010DDCR | Extended | 124,570 |
| U7 | TPS22917DBVR | C2681320 | TPS22917DBVR | Extended | 24,875 |
| U8 | USBLC6-2SC6 | C7519 | USBLC6-2SC6 | Extended | 36,803 |
### Rotations in the CPL

JLCPCB places each part on its own EasyEDA footprint, whose zero rotation is not always KiCad's. `gen/jlcpcb.py` adds these corrections to KiCad's rotation. JLCPCB's CPL rotation is counter-clockwise positive, viewed from the top ([JLCPCB, Pick & Place File](https://jlcpcb.com/help/article/pick-place-file-for-pcb-assembly), read 2026-12-22), so a 90 degree clockwise turn in the preview is -90 in the CPL.

The values below come from the captain's check of the JLCPCB placement preview on 2026-12-22: each part's pin 1 dot on the silk pin 1 mark, the pins on the board's land. They replace the first values, taken from the community table ([JLCKicadTools `cpl_rotations_db.csv`](https://github.com/matthewlai/JLCKicadTools)), which were wrong for 8 parts. The correction follows the LCSC part's JLCPCB footprint, not the KiCad package: U6, U7 and U8 are all SOT-23-6, but U8 needs a different turn.

| Parts | LCSC | Footprint | Added | CPL | Change from the first upload |
|---|---|---|---|---|---|
| Q1 | C144153 | SOT-23 | +180 | 180 | turned 90 clockwise (-90 added before) |
| Q2, Q3 | C282405 | SOT-23 | +180 | 180 | turned 90 clockwise (-90 added before) |
| Q4 | C469327 | SOT-323 (SC-70) | +180 | 180 | turned 90 clockwise (-90 added before) |
| U6 | C473912 | SOT-23-6 | +180 | 180 | turned 90 clockwise (-90 added before) |
| U7 | C2681320 | SOT-23-6 | +180 | 180 | turned 90 clockwise (-90 added before) |
| U5 | C2869734 | SOT-363 (SC-70-6) | +270 | 270 | turned 90 counter-clockwise (+180 added before) |
| U4 | C15516 | WSON-10 | +90 | 90 | turned 180 (+270 added before). Less certain: the captain recalls two 90 degree counter-clockwise turns |
| U8 | C7519 | SOT-23-6 | +270 (-90) | 0 | none |
| U2, U3 | C19725033, C2682616 | Texas DLH WSON-10, TDFN-8 | +270 | 270 | none |
| everything else | | | 0 | | none. J2 is the XUNPU clone, drawn pins-first like KiCad's land |

`gen/jlcpcb.py` stops if a CPL value of Q1 to Q4 or U2 to U8 differs from this table, so a changed table or a moved part needs a new preview check. A part not in the table gets the footprint-family value from the community table, unchecked.

J3's CPL position is the middle of the XUNPU land (the Makerfabs CPL gives the Hirose body centre), 1.85 mm further from the board edge. The other centres are the body centres from `pcb-preflight fab`.

#### Check in the preview

The values above passed one preview check, but check again on each upload before saving the order. **Check U4 first: its value comes from a less certain recollection.**

- **U2, U3, U4, U5, U6, U7, U8** and **D1 to D5**: a part turned by 180 degrees still lands on its pads, so only the pin 1 dot (or the diode's cathode band) shows the error. Pin 1 must be on the pad that KiCad marks pin 1. For D1 to D5 the cathode band must be on pad 1 (the cathode, marked on the silk).
- **Q1 to Q4**: the single pin must be on the single pad.
- **J1, J2, J3, U1, SW1, L1, L2**: their lands are not symmetric (pegs, nails or antenna), so a wrong rotation shows plainly. U1's antenna must overhang the board edge. J3's FPC opening must face the board edge (x = 0).

### C1 and the panel

JLCPCB cannot place either of these from stock.

| Part | How it gets on the board | Cost and lead time |
|---|---|---|
| C1, Eaton PHV-5R4V155-R (not at LCSC or JLCPCB) | Hand-solder after delivery (README, Bring-up step 1, checks its polarity): two leads, laid flat in the bay. Buy from Mouser (504-PHV-5R4V155-R) | The Mouser price and shipping. No JLCPCB fee, no delay to the PCBA |
| | Or JLCPCB fits it: consign the parts (ship them to JLCPCB to put in your parts library), or ask JLCPCB's Global Sourcing to buy them. Then add a line `1.5F 5.4V,C1,...` with that part number to the BOM, and C1 to the CPL, by hand. JLCPCB solders it by hand | About $3.58 hand-soldering per order, plus 2 joints at $0.0164 per board. Adds the consignment shipping, or the sourcing fee and 1 to 2 weeks before the PCBA starts. Not worth it for 5 or 10 boards |
| Panel, Good Display GDEY029T94 | Bonded to the bare side and plugged into J3 at final assembly (Hand-fit steps below). It is not a PCBA part. Buy it from Good Display | Good Display's price, plus about 1 to 2 weeks of shipping from China. Order it with the boards |

### Expected price (estimate, not a quote)

No quote was run: getting a JLCPCB quote needs the files uploaded. These numbers use JLCPCB's published PCBA fees (jlcpcb.com/help/article/pcb-assembly-price, read 2026-12-22) and the part prices on 2026-12-22, in USD:

| | 5 boards | 10 boards | 100 boards |
|---|---|---|---|
| Parts (77 per board, quantity price breaks) | $66 | $116 | $908 |
| Setup $8.18, stencil $1.53, placement check $0.45 | $10 | $10 | $10 |
| Extended loading, $3.07 x 24 lines | $74 | $74 | $74 |
| SMT joints, 326 per board at $0.0016 (min $0.48 per board) | $3 | $5 | $52 |
| X-ray of U1, U2, U3, U4 (leadless), 4 per board | $16 | $33 | $132 |
| PCB, 2 layers 100 x 37 mm | about $2-5 | about $2-5 | about $15-25 |
| **Total before shipping and tax** | **about $175** | **about $245** | **about $1,200** |

Not included: shipping (DHL is usually $20-35 for a small box), import tax, C1 and the panel, and a few spare parts that JLCPCB may buy for attrition on small parts. Lead time: all parts are in stock, so 2 to 5 working days for the PCBA after the order is approved, plus shipping.

### Before you pay (JLCPCB)

**Before checkout, check that the quote shows PCB Assembly, Economic, Top side, and the board quantity you want; that the parts page shows 36 lines matched, none unchecked and none short of stock; that the placement preview passes the checks in "Check in the preview"; and that the parts total is close to the estimate above. If any line is short, do not let JLCPCB substitute it: choose the alternate in this section or wait.**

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
