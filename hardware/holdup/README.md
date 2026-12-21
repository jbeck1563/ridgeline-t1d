# Hold-up supercap for the reader (moonshot G9)

When the battery drops out (a connector shaken loose, a crash, a dead cell), the e-paper keeps showing the last screen with no power, including a calm-looking glucose value. That is the frozen-screen hazard (moonshot review W2). This add-on keeps the board running for a few seconds after the battery is lost. In that time the firmware sees the loss and draws `NO DATA`, `POWER LOST`, `CHECK BATTERY`. Then it sleeps until the battery comes back or the button is pressed.

DIY and at your own risk: this is a rework of a bought board. It does not change what the reader shows about glucose, and the pump and CGM alarms stay primary.

The Rev B board ([../rev-b](../rev-b/README.md)) has this circuit on board; this page is for the Heltec build.

Board: Heltec Vision Master E290, schematic V0.3.1. Reference designators below are from that schematic. Check them on your board before cutting anything.

## How the board is powered today

```
            JP1 pin 1                         Q1 AO3401 (P-FET)
 battery ── VBAT ──┬──────────────────────── D (pad 3)   S (pad 2) ── VSYS ──┬── U2 LDO ── VDD_3V3 (ESP32-S3, panel)
                   │                         G (pad 1) = VDD_5V, R9 100k     │
                   ├── U6 LGS4056H BAT (charger)                             └── U3 LDO ── Ve_3V3 (GPIO18)
                   └── R13 390k / R15 100k ── VBAT_Read (GPIO7), gated by GPIO46
 USB 5V ── D1 1N5819WS ─────────────────────────────────────────────── VSYS
```

Q1 connects the battery to VSYS whenever USB is absent. A supercap on VSYS alone would not work. When the battery goes, Q1 stays on, and the cap would drain backwards into the charger, the divider and the empty connector. The battery side also stays high, so nothing could tell that the battery has gone.

## The change

```
                       new: low-Vf Schottky D2 in Q1's place
 battery ── VBAT ──┬──────────────|>|──────────────────── VSYS ──┬── U2, U3 (as before)
 (JP1 pin 1)       │        anode pad 3   cathode pad 2          │
                   │                                             ├── R1 22R ──┐
                   ├── R2 10k ── GND (bleed)                     │            ├── C1 3 F 5.4 V supercap ── GND
                   │                                             └── U1 LM66100 VOUT
                   └── R3 1k ── Q2 2N7002 gate                       U1 VIN ──┘   (U1 CE = VOUT, ST = GND, GND = GND)
                                Q2 source = GND
                                Q2 drain ──┬── GPIO17 (header P4 pin 35)
                                           └── R4 100k ── 3V3
```

- **D2 replaces Q1.** The battery feeds VSYS through the diode, and nothing feeds back. The charger stays on VBAT, so charging is unchanged. With USB in, VSYS is about 4.7 V from D1, so D2 is reverse-biased, as Q1 was off before. Cost: the diode's forward drop, about 0.25-0.3 V at the reader's current, comes off the LDO's headroom.
- **C1 charges from VSYS through R1** (inrush at most about 0.2 A; time constant 66 s for 3 F). It discharges into VSYS through U1, an ideal diode, with no resistor drop. With CE tied to VOUT, U1 blocks current from VSYS into the cap and conducts once VSYS falls below the cap. This is the LM66100 datasheet's always-on reverse-blocking connection. ST is grounded, as the datasheet says when it is not used. A second low-Vf Schottky in U1's place also works, at the cost of another 0.3 V.
- **Q2 senses the battery side.** With the battery present, Q2 is on and GPIO17 reads low. With the battery gone, R2 pulls VBAT to 0 V, Q2 turns off and R4 pulls GPIO17 high. R2 is needed: without it, D2's reverse leakage could hold VBAT high enough to keep Q2 on.
- **GPIO17** is free on schematic V0.3.1 and on the V1 pin map. It is pin 35 of header P4. Other free pins on P4 are GPIO40, 41, 42 (41 and 42 are JTAG), 47 and 48. To use another pin, change `PIN_HOLDUP_SENSE` in `firmware/dirtbike-reader/src/board.h`. Pick an RTC-capable pin (GPIO0-21) so it can wake the board from deep sleep.

Why not something simpler:

- **A diode in the battery lead** would block charging: the charger feeds the battery through that lead.
- **An ideal-diode IC in Q1's place** does not block reverse current into a floating, lightly loaded input (its reverse blocking needs a load to pull the input down). The battery side would then follow VSYS, and the sense could not see the loss.
- **A memory-in-pixel display** (moonshot G15) blanks without power and is the cleaner fix in a board revision, but it means a different panel and driver. It is not built.

## Parts

| Ref | Part | Notes |
| --- | --- | --- |
| D2 | Low-Vf Schottky, at least 1 A, SOD-123 or SOD-323 (e.g. PMEG2010 or a 1N5819WS like D1) | Fits across Q1's SOT-23 pads 3 (anode) and 2 (cathode). Leave pad 1 (gate) open. |
| C1 | Eaton PHV-5R4V305-R, 3 F, 5.4 V, about 80 mOhm ESR | Or PHV-5R4V155-R (1.5 F), or any 5.5 V two-cell module with balancing. The case in `hardware/enclosure` takes only the 1.5 F PHV-5R4V155-R (see Enclosure). |
| U1 | TI LM66100DCKR ideal diode, SC-70-6 | Pins: 1 VIN, 2 GND, 3 CE, 4 N/C, 5 ST, 6 VOUT. |
| R1 | 22 Ohm, 0603 or 0805 | |
| R2 | 10 kOhm | Bleed. See the bench test for a higher value. |
| Q2 | 2N7002, SOT-23 | |
| R3 | 1 kOhm | Gate series resistor. |
| R4 | 100 kOhm to 3V3 | From the always-on VDD_3V3 (a 3V3 pin on the header). |

Build it on a small piece of perfboard: about 7.6 x 22.9 mm (3 x 9 holes) and no more than 4 mm thick with the parts fits the case (see Enclosure). Use short, thick wires from VSYS (Q1 pad 2) and GND to C1 and U1: the hold-up current flows through them.

## Energy

- The reader needs the cap for about 0.5 s to confirm the loss (5 samples at 100 ms), plus one full e-paper refresh with the radio still on. Budget about 50 mA for 6 s: 0.3 C. A cold refresh takes longer: allow for it.
- The usable window is from VSYS at loss (about 3.15 V at the 3.45 V low-battery cut, after D2) down to the point where the 3.3 V rail sags under the ESP32-S3 and the panel (about 2.9 V on VSYS; brown-out is set at 2.67 V).
- 1 F gives 0.3 V for 0.3 C. That is marginal near the low-battery cut. 3 F gives 0.1 V, with room for the cold and the cap's tolerance. **Fit 1.5-3 F.**
- Standing cost: R2 draws about 0.4 mA at 4 V (about 10 mAh a day, also while `OFF`). Q2 and R4 draw about 35 µA with the battery present. Disconnect the battery for storage longer than a few weeks.

## Firmware

1. Open the setup page (hold the button while powering on).
2. Under **Hold-up supercap**, check that "Battery side" reads **present**.
3. Tick **fitted** and save.

The setting is off by default, because GPIO17 reads "absent" when nothing is fitted. If you tick it without the hardware, the reader stops at every boot with `POWER LOST`. To recover, hold the button while powering on: the boot check is skipped while the button is down, so the setup page opens and you can untick the box.

While riding, the reader reads GPIO17 every 100 ms. After 5 "absent" readings in a row it draws `NO DATA`, `POWER LOST`, `CHECK BATTERY` and goes to deep sleep. It wakes when GPIO17 goes low (battery back) or on a button press. The ride summary on the setup page counts these stops ("power lost").

## Bench test

1. **Before the rework**, pull the battery while the reader shows a reading. Look at the frozen screen from riding distance. That is what the hold-up prevents.
2. After the rework, power it from the battery alone. Measure VSYS (about 0.3 V below the battery) and C1 (equal to VSYS after a few minutes).
3. Plug in USB: the battery charges as before (charger LED, rising voltage), and VSYS rises to about 4.7 V.
4. Battery in, USB out, setup page: "Battery side" reads present. Battery out, the board running from C1 alone: it reads absent. Then refresh the page while it lasts.
5. Tick **fitted**. Ride mode, pull the battery: `NO DATA`, `POWER LOST` must be fully drawn. Repeat 10 times, including right after a reading arrives, so the pull falls during a refresh.
6. Repeat step 5 with the battery near the low-battery cut (a bench supply at 3.5 V in place of the battery), and once after 1 h in a freezer.
7. Put the battery back: the reader wakes and reconnects by itself.
8. Optional, to reduce the standing drain: with the battery out and the board on C1, warm D2 with a hair dryer and measure VBAT. If it stays below 0.3 V with R2 at 47 kOhm, use 47 kOhm.

## Enclosure

The case in `hardware/enclosure` has a 25 x 9.6 x 21.8 mm hold-up bay (`holdup_bay()` in `enclosure.scad`) in the USB-end corner on the button side, outside the antenna keep-out zone. It takes C1 as the **1.5 F PHV-5R4V155-R** (at most 9.0 x 17.3 x 22.0 mm, Eaton [PHV data sheet](https://www.eaton.com/content/dam/eaton/products/electronic-components/resources/data-sheet/eaton-phv-supercapacitors-cylindrical-pack-data-sheet.pdf), Technical Data 4403), laid on its side, with the perfboard on top of it. The 3 F PHV-5R4V305-R is 32.5 mm long and does not fit; it would need the case another 10.5 mm longer. With 1.5 F, the step down from loss to the 2.9 V sag point leaves less margin in the cold than 3 F: run bench test step 6 (low battery, freezer) before relying on it. See "Hold-up power (G9) space" in `hardware/enclosure/README.md` for the layout.
