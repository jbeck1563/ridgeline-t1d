# Live pump data plan

How live t:slim X2 pump and CGM data gets from the pump to Ridgeline T1D and to ESP32 devices.

**This repo is the development hub for the plan:** this document, the Ridgeline endpoints (phase 2) and the ESP32 firmware (`firmware/`). Changes to the ControlX2 uploader live in a fork of [jwoglom/controlX2](https://github.com/jwoglom/controlX2), not here. The dirt bike reader firmware is in [`firmware/dirtbike-reader/`](../firmware/dirtbike-reader/README.md); the phase 1 to 3 endpoints and the fork do not exist yet.

## Starting point

- The owner does not run the Dexcom app, so Dexcom Share is not an option. The CGM sensor pairs straight to the pump, so the pump is the only live CGM source.
- Pump history reaches Ridgeline today through the USB cable upload to the computer, then Glooko, then the Glooko pull. That path is unaffected by anything below.
- No Tandem phone app is in use, so the pump's mobile Bluetooth connection is free. Whether the pump allows only one such connection is an open question (below).
- Pump: t:slim X2 on Control-IQ+ 7.10.2. Its Pair Device screen shows a 6-digit code, so pairing is EC-JPAKE (confirmed by the owner)[^legacy].

[^legacy]: PumpX2 also has a legacy path (16-character pairing code, `CentralChallenge` / `PumpChallenge`). It is a fallback only; this pump does not use it.

## Safety boundaries

- Every display here is a convenience. Pump and CGM alarms stay the primary alerts and nothing in this plan replaces them.
- Every display shows the age of its data and greys it out when stale. A stale reading must never look current.
- The dirt bike reader has no vibration motor, no LED and no buzzer. It only shows data.
- Any bolus-capable remote is the riskiest item in the plan: it needs a two-step confirm and a hard unit cap. It is not scheduled in any phase below.
- ControlX2 is experimental software and the owner accepts that risk. It is read-only here: current status only, no commands to the pump.

## Data flow

```
                      history (unchanged)
t:slim X2 ──USB──> computer ──> Glooko ──> Ridgeline (src/range.js pull)

t:slim X2 ──BLE──> phone + ControlX2 ──HTTP──> Ridgeline /api/v1/*  ──> ESP32 readers
   (CGM sensor pairs to the pump)                  (phase 1, 2)          (phase 3)

t:slim X2 ──BLE──> ESP32 pump bridge ──> its own screen   (phase 4, no phone, no network)
```

Phases 1 to 3 give Ridgeline live data and ESP32 displays that read it. Phase 4 is a separate path: the ESP32 talks to the pump itself and needs neither phone nor network.

## Phase 1: ControlX2 on a phone, uploading to Ridgeline

[ControlX2](https://github.com/jwoglom/controlX2) is an Android app built on the [PumpX2](https://github.com/jwoglom/pumpX2) library. Paired to the pump it reads current status: CGM reading and trend, IOB, insulin remaining, battery and basal. Its Nightscout upload is planned upstream (`NIGHTSCOUT.plan.md` in the ControlX2 repo). Build or adapt that uploader in a fork so it sends live data to Ridgeline's phase 2 endpoints.

Open points: how much of the upstream uploader plan is already built when the fork starts, and whether to upload as Nightscout `entries` plus `devicestatus` only (the minimum) or also `treatments`.

## Phase 2: Nightscout-compatible endpoints in Ridgeline

Goal: off-the-shelf Nightscout clients (for example the M5_NightscoutMon ESP32 firmware, watch faces, follower apps) work against Ridgeline without a separate Nightscout server.

### What Ridgeline ingests and exposes today

Read from `src/`:

- **Ingest is Glooko only.** `pullAndIngest` in `src/range.js` pulls Glooko ranges into SQLite (`src/store.js`), driven by `src/sync.js` (cold start, top-up, `POST /api/refresh`). The only other write path is the pasted pump settings (`POST /api/pump-settings`) and Google Health context (`src/health.js`).
- **No endpoint accepts live data.** Nothing takes a POSTed glucose reading, treatment or device status.
- **Stored CGM is thin.** The `cgm` table holds `epoch` (primary key, seconds), `val` (mmol/L) and `vel` (velocity), one row per 5-minute reading. Other tables cover bolus, basal state, pump mode, device events (site, cartridge, sensor), daily insulin and settings. There is no IOB-now, reservoir, battery or sensor-state record.
- **Data is as old as the last pump upload.** `src/sync.js` treats data older than 2 hours as stale and reports it; it never auto-refreshes mid-session. Live display needs minutes, not hours.
- **Exposed routes** (`src/http.js`): `/mcp` (Bearer token, MCP tools), `/` and `/api/*` for the report page (`/api/config`, `/report`, `/trends`, `/days`, `/export`, `/pump-settings`, `/refresh`; HTTP Basic via `OMNI_MYDATA_BASIC`, fail closed when unset), and `/my-data` (Basic, with `OMNI_MYDATA=1`). There is no `/api/v1/*`.

### The gap

1. Write endpoints that accept live entries, treatments and device status from the phone.
2. Read endpoints in the Nightscout shapes: `GET /api/v1/entries` (and `entries/current`, `.json`), `GET /api/v1/treatments`, `GET /api/v1/devicestatus`, plus `GET /api/v1/status` since clients probe it. Readings are mg/dL in Nightscout; Ridgeline stores mmol/L, so convert at the edge.
3. Nightscout auth: clients send `api-secret` (SHA-1 of the secret) as a header or a `?token=` query. Neither Basic nor the MCP Bearer fits, so add a separate credential for these routes, off by default and fail-closed like `/my-data`.
4. Storage for live rows that a Glooko re-pull cannot overwrite or wipe, and a rule for how a live reading and the later Glooko copy of the same 5-minute slot are reconciled. The Google Health tables are the existing pattern for data kept outside the Glooko self-heal.

Open questions: whether to implement the full Nightscout v1 surface or only what the target clients call; whether `devicestatus` needs fields (IOB, reservoir, battery, basal) beyond what `cgm` stores today; whether live data should also feed the MCP tools and report page or stay on the endpoints only.

## Phase 3: ESP32 devices reading Ridgeline

In order:

1. Bedside BG clock and a partner / night low alarm.
2. Later: ambient colour lamp, e-ink badge, site and cartridge change tracker, low-treatment logger button, insulin fridge temperature monitor, Home Assistant / MQTT bridge.

Each device shows data age and greys out or alarms on stale data. The partner alarm is an extra alert, never the primary one. Any device that logs (the low-treatment button, change tracker) writes to Ridgeline through phase 2 endpoints.

## Phase 4: standalone ESP32 pump bridge

Port the PumpX2 pairing, authentication and current-status messages to C++ on NimBLE, so an ESP32 takes the phone's place on the pump's mobile connection. Pairing is EC-JPAKE with the 6-digit code from the pump's Pair Device screen (PumpX2 `Jpake1a`, `Jpake1b`, `Jpake2`, `Jpake3SessionKey`, `Jpake4KeyConfirmation`). Pump alarm events (PumpX2 `QualifyingEvent`) could later drive a bedside buzzer.

This is the primary device path for the dirt bike reader below: local, direct to the pump, working with no cell or Wi-Fi.

Open questions:

Answered by the protocol investigation, [`docs/dirtbike-reader-protocol.md`](dirtbike-reader-protocol.md): ESP-IDF 5.5's mbedTLS has EC-JPAKE behind `CONFIG_MBEDTLS_ECJPAKE_C` (section 2.6, 5.1); the read-only screen needs the JPAKE login and a handful of unsigned CURRENT_STATUS requests, with no message signing (section 3); 6-digit pumps use JPAKE (section 10 #14). Its section 11 lists what only the real pump can answer.

## Dirt bike reader (lead ESP32 project)

A small standalone ESP32 on the handlebar that shows blood sugar while riding.

**Scope.** Ride-only and display-only: current glucose, trend arrow, data age, and a short on-screen graph of the current ride. Long-term history, LTE and anything off the bike are out of scope; they are separate, later tools. After the ride, from setup mode only, the reader can upload its ride log to Ridgeline over home Wi-Fi ([firmware README](../firmware/dirtbike-reader/README.md#ride-log-upload), moonshot G18). There is no vibration, no LED and no buzzer (a buzzer is inaudible over the engine in any case): pump and CGM alarms remain the alerts. The screen itself is the only extra signal: a low reading turns it fully black.

**Behaviour.**

- Talks to the pump directly over BLE (phase 4 firmware). No phone, no network.
- The pump only provides the current reading, so the firmware keeps a RAM ring buffer from the moment of connection and draws the ride graph from it. The screen starts a fresh graph at each power-on; the finished ride is kept only for the post-ride upload (G18).
- Reading older than a set age (for example 10 minutes) is greyed and labelled stale; connection loss is shown plainly, never as the last value.
- No touch input, so it works in gloves.
- Pairing setup over Wi-Fi: see the next section. Wi-Fi is used only for that and the post-ride upload, never while riding.
- Firmware power management: light sleep between BLE connection events, lower CPU clock, Wi-Fi off. It is a requirement, not an optimisation (see power).

### Board

| Role | Board | Notes |
| --- | --- | --- |
| Primary | [Heltec Vision Master E290](https://heltec.org/project/vision-master-e290), no-LoRa variant | ESP32-S3R8, BLE 5, 2.9 in e-paper 296 x 128 px (display area 29 x 67 mm), partial refresh, 16 MB flash and 8 MB PSRAM, onboard LiPo charging with USB / battery auto-switch, 18 uA deep sleep. 87.96 x 36.63 x 12 mm, 40 g. The SX1262 LoRa module is optional and left out. |
| Alternate | Waveshare ESP32-S3-LR1121-ePaper-2.9 | Same 2.9 in class. |
| Fallback | LilyGO T5 V2.4, 2.13 in | First candidate; the 2.9 in LilyGO T5 is hard to source. Check its flash size before committing. |

Battery connector: 1.25 mm 2-pin (SH1.25x2) socket, connector included, battery not included. The 2.4 GHz antenna is an onboard spring antenna with no external connector, so the case must not put metal over it.

E-paper cautions: it ghosts and slows in the cold, so plan partial refreshes with a periodic full refresh and test on a cold ride. Use a light-coloured case in the sun.

### Power

From the Heltec HT-VME290 datasheet Rev 1.0, Table 3.2 (battery at 3.8 V): BLE 108 mA, Wi-Fi scan 105 mA, sleep 18 uA; e-ink refresh 2 s. 108 mA is a worst case without firmware power management. Size the battery to survive it.

- **Chosen:** 3.7 V 3000 mAh LiPo, PL103665 (10 x 36 x 68 mm, protection circuit, PH-2.0 lead). Roughly 24 h at the 108 mA worst case, much longer with power management.
- The lead has a PH-2.0 plug and the board takes SH1.25-2P. Cut the PH-2.0 plug off and re-terminate the lead onto the board's 1.25 mm 2-pin pigtail (solder, or solder-seal connectors). Check polarity with a meter against the board's +/- marks before the first connection; a swapped pair can destroy the board.
- LiPo capacity drops in the cold, and the cell must not be charged below 0 C.
- Once hardware arrives, measure real draw with a USB power meter or power profiler and confirm the budget before relying on the runtime.

### Pairing setup over Wi-Fi

The owner now uses the Tandem t:slim mobile app (investigational) and will unpair it when dirt biking, so the reader will likely need the pump's 6-digit EC-JPAKE code entered again each ride. The E290 has one user button, which makes six digits awkward to enter. Instead, a phone types the code into a small setup page.

- **When.** On boot with no valid pump pairing, or on a button hold, the ESP32 starts its own Wi-Fi access point. No internet or home Wi-Fi is needed.
- **Page.** A captive-portal style page asks for the 6-digit code shown on the pump's Pair Device screen. The owner joins the AP on a phone and types it in.
- **Password.** The AP uses a password, so a passer-by cannot join it and submit a code. Show the password on the e-paper or print it on the case.
- **After pairing.** When pairing succeeds, Wi-Fi turns off. This saves battery and keeps the reader BLE-only while riding.
- **No concurrent radios.** A Heltec FAQ says the board cannot run Wi-Fi and BLE at once; that FAQ may refer to another board, so confirm it on the E290. Plan for the setup page and the pump link to run one after the other: Wi-Fi setup first, then Wi-Fi off, then BLE pairing and reading.
- **Trade-off.** Re-pairing each ride costs a minute at the pump and phone before riding. That is the price of using the Tandem app the rest of the time.

### Enclosure and mount

- **Mount.** The [XCGear XCDBP dashboard mounting plate](https://shop.xcgear.com/collections/accessories/products/dashboard-mounting-plate-xcmdb1) on the owner's [Mako360 handlebar vibration damper](https://xcgear.myshopify.com/products/mako360sr-xcm24wk2sr-stabilizer-ready). The plate needs the SR top clamp or EZ Mount. The case bolts to its threaded AMPS holes through a fixed printed mount: portrait M5 x 0.8 by default, landscape M4 x 0.7 as the alternative. Every screw goes in from above, because the underside cannot be reached on the bike: the mount onto the plate first, then the case's four feet onto the mount. The viewing angle is that of the plate.
- **Case.** 3D-printed ASA or PETG (the owner has a printer) with a sealed clear window over the display. The board sits on foam, the display ribbon cable is glued down, the LiPo is strapped in, and rubber grommets or a silicone gasket sit between case and plate.
- **Charging and updates.** Charging goes through the sealed USB-C jack below, and so do firmware updates if the jack carries the USB data lines; the case opens only for service: a screw-on lid with a silicone O-ring cord or printed TPU gasket in a groove, and M3 brass heat-set inserts for the lid screws. Optionally the case slides off the AMPS plate so it is charged indoors (not below 0 C). Otherwise firmware updates are by opening the case, or later over the air.
- **Sealed charging (default since the trail-hardening pass).** A threaded IP67 USB-C panel connector (female panel to male FPC, 0.1 m, D-shaped hole 15.8 mm diameter with a 15 mm flat) with a tethered dust cap is the charging port, so the lid opens only for service. A body without the hole is kept for building before the jack arrives.
- **Target IP rating:** IP67 for the sealed case.
- **Design files:** [hardware/enclosure/](../hardware/enclosure/README.md) (parametric OpenSCAD, STL exports, print settings, bill of materials and assembly).

### Open questions

- **Pairing in practice.** If the pump allows one mobile connection (unverified), how does pairing work when the reader is only used while riding? Does the reader re-pair or reconnect on each power-up, does it block the phone when the bike is off, and what happens to the phone's connection during a ride? Phase 1 and the bike reader may be mutually exclusive unless the pump allows two.
- **Tandem app vs stored pairing.** Does pairing the Tandem app on the pump drop the ESP32's stored pairing, so every ride needs a fresh code? Untested.
- **Temperature range.** The Heltec product page gives -20 to 70 C operating with 0 to 50 C optimal; the datasheet gives 0 to 50 C. Treat 0 to 50 C as the limit until tested.
- **XCDBP dimensions.** Thickness (sets the AMPS screw length) is not published. The outline, about 101 x 62 mm, is estimated from the product photo; no printed part depends on it.
- **Real BLE draw and runtime** after power management, from bench measurement.
- **Vibration.** Whether the handlebar damper keeps the board, ribbon and battery connector reliable over a real ride.

## Later, separate tools

Not part of the bike reader: LTE on the ESP32, uploading to Ridgeline, long-term history and any review off the bike. These use phases 1 to 3 or new tools.

## Order of work

1. Phase 2 endpoints in this repo (testable with synthetic data, no pump needed).
2. Phase 1 fork of ControlX2 pointing at them.
3. Phase 3 bedside clock.
4. Phase 4 bridge firmware: the dirt bike reader on the E290, built in [`firmware/dirtbike-reader/`](../firmware/dirtbike-reader/README.md) from the milestones in [`docs/dirtbike-reader-protocol.md`](dirtbike-reader-protocol.md) section 9. M0 (host protocol core and tests), M5 (display and staleness) and M7 (Wi-Fi setup page) are built; M1 to M4, M6 and M8 are bench work once the board arrives and the owner brings the pump (the README lists the checks).

The bike reader depends only on phase 4, so it can be built in parallel with 1 to 3 once the board is in hand.
