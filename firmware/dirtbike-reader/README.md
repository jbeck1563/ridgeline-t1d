# Dirt bike reader firmware

Read-only glucose display for the handlebar. A Heltec Vision Master E290 (ESP32-S3, 2.9 in e-paper) talks to the owner's t:slim X2 over Bluetooth by itself, with no phone, and shows the current CGM reading, the pump's trend arrow, the reading's clock time and age, the pump's clock now, and a 2-hour graph of the ride. A low reading turns the whole screen black. The screen is the only alert channel: no LED, buzzer or sound, and the pump and CGM alarms stay primary.

The specification is the protocol investigation in [`docs/dirtbike-reader-protocol.md`](../../docs/dirtbike-reader-protocol.md) ("the report" below). Section numbers in the code refer to it.

**It cannot change therapy.** The firmware can build only eleven requests: the five JPAKE login steps and six unsigned CURRENT_STATUS reads (report section 6). The table is fixed at compile time; a `_Static_assert` per row stops the build if a row targets anything but AUTHORIZATION or CURRENT_STATUS, or one of the two history requests. The CONTROL, CONTROL_STREAM and HISTORY_LOG characteristics have no UUID in the firmware, so no handle to them can exist. There is no HMAC-SHA1 signer. The host tests check every PumpX2 request class, including the 65 CONTROL or signed ones and the 14 that change insulin delivery, against the table.

## Layout

| Path | What |
| --- | --- |
| `components/core/` | Portable C, built for the ESP32 and for the host tests: framing and CRC (`proto.c`), the EC-JPAKE client on mbedTLS (`jpake.c`), one pump connection after encryption: login, status schedule, timeouts, ErrorResponse handling (`session.c`), staleness rules, glucose alerts and the ride buffer (`view.c`), screen drawing (`render.c`), backoff, rate limits, the two-hold off, the 3-hour auto-off, the debounced low battery and the hold-up sense (`policy.c`), the ride summary (`stats.c`), the post-ride upload body and the upload settings check (`ridelog.c`), the battery log records and ring (`battlog.c`). |
| `src/` | ESP-IDF application: boot order (`main.c`), NimBLE central and link supervisor (`ble.c`), SSD1680 e-paper driver (`epd.c`) and refresh policy (`display.c`), battery and sleep (`power.c`), NVS and RTC storage (`store.c`), Wi-Fi setup page (`setup.c`), the ride log upload (`upload.c`), the battery log's flash area and serial commands (`battflash.c`), pins and tunables (`board.h`), the simulator's fake-pump riding mode (`sim_pump.c`). |
| `host_test/` | Host test suite (report milestone M0) and tools. |
| `velxio/` | The Velxio simulator project (README "Simulator"). |
| [`../../hardware/holdup/`](../../hardware/holdup/README.md) | The optional hold-up supercap that makes a lost battery show `NO DATA` (G9). |
| [`../../hardware/build-guide/`](../../hardware/build-guide/index.html) | Step-by-step build guide with colour-coded wiring diagrams: parts, wiring, assembly, flashing, first power-on checks. |

## Build

Toolchain: PlatformIO with `platform = espressif32@6.12.0`, which ships ESP-IDF 5.5.0 and mbedTLS 3.6.3. ESP-IDF 6 is not usable: its mbedTLS 4 hides the EC-JPAKE API (report 5.1).

```sh
pip install platformio            # once
cd firmware/dirtbike-reader
pio run                           # build
pio run -t upload                 # flash over USB-C
pio device monitor                # logs, 115200 baud
```

`sdkconfig.defaults` turns on what ESP-IDF leaves off: `CONFIG_MBEDTLS_ECJPAKE_C`, `CONFIG_MBEDTLS_HKDF_C`, NimBLE bond persistence, MTU 185, the watchdogs, brown-out detection at 2.67 V, a core dump partition, power management with BLE modem sleep on the main crystal (automatic light sleep is off until M6), and a fixed BLE TX power of +9 dBm. Delete `sdkconfig.e290` after changing `sdkconfig.defaults` so the change takes effect.

**Power**: [POWER.md](POWER.md) has the audit, and `pio run -e e290-lightsleep` builds the same firmware with automatic light sleep on, for the M6 test.

**Rev B board** ([hardware/rev-b](../../hardware/rev-b/README.md)): `pio run -e revb` (and `-t upload`). Same code with `BOARD_REVB` defined: the pin map in `src/board_revb.h`, 8 MB flash and no PSRAM (`sdkconfig.revb.defaults`), the MAX17048 fuel gauge (`src/fuelgauge.c`) for the battery voltage and percent, and `src/revb.c` for the charger status (STAT1/STAT2), the 5-45 C charge window through the charger's /CE, the TPL5010 watchdog (armed while riding, fed after each completed refresh) and the panel power switch (`src/epd.c` powers the SPI bus up and down with the panel). Delete `sdkconfig.revb` after changing either defaults file.

Plain ESP-IDF works too: `idf.py set-target esp32s3 && idf.py build` (the `src/` folder is the main component).

## Simulator (Velxio)

`pio run -e e290-sim` builds the reader for the [Velxio](https://github.com/davidmonterocrespo24/velxio) simulator, to see the screens without the board or a pump. It is not for the real board. It differs from `e290` only under `SIM`:

- 4 MB flash in DIO mode with no spare OTA slot (`partitions-sim.csv`, `sdkconfig.sim.defaults`): Velxio's ESP32-S3 has a fixed 4 MB flash.
- The panel on the S3's default FSPI pins (MOSI 11, SCK 12, CS 10); Velxio's panel sees nothing on GPIO 1-3.
- `src/sim_pump.c` instead of `src/ble.c`: no radio. The real session code logs in (rounds 3 and 4) to the host tests' fake pump in process, and the real view and render code draw the screen. A clock 30 times faster than real time runs a 2-minute cycle: readings with the ride graph and trend arrow (0-40 s), the pump out of range until the value goes OLD and then to dashes (40-85 s), readings with the battery at 3.50 V, `LOW BATT` (85-120 s). The glucose curve dips to 3.3 mmol/L, so the low screen shows in some cycles.
- Three Velxio limits worked around in `epd.c` and `display.c`:
  - Its S3 SPI model sends only the 64-byte CPU buffer and never sets `SPI_TRANS_DONE`, so ESP-IDF's `spi_device_polling_transmit()` never returns, with DMA or without. The SIM build writes the buffer registers itself and drives CS as a GPIO.
  - The chip temperature sensor never becomes ready, so `temperature_sensor_get_celsius()` spins forever. The SIM build does not install it (20 °C).
  - The panel decoder reads an uploaded waveform (`0x32`) as an inverted greyscale panel, so the SIM build uses full refreshes only.

The battery reading is a fixed value from the demo cycle. Bluetooth pairing, the Wi-Fi setup page and deep sleep are not simulated, nor is the 3-hour auto-off. A short press of the button still forces a full refresh, and two 3 s holds draw the `OFF` screen.

To run it:

```sh
cd firmware/dirtbike-reader
pio run -e e290-sim
python3 ~/.platformio/packages/tool-esptoolpy/esptool.py --chip esp32s3 merge_bin -o e290-sim.bin \
  --flash_mode dio --flash_size 4MB 0x0 .pio/build/e290-sim/bootloader.bin \
  0x8000 .pio/build/e290-sim/partitions.bin 0x20000 .pio/build/e290-sim/firmware.bin
docker run -d --name velxio -p 127.0.0.1:3080:80 -v velxio-data:/app/data -v velxio-build:/var/lib/velxio-build \
  ghcr.io/davidmonterocrespo24/velxio:master   # once; then: docker start velxio
```

Bind it to `127.0.0.1` only: the image has no login. Open http://127.0.0.1:3080/editor, then:

1. **Open project**: a zip of `velxio/diagram.json` (an ESP32-S3, the 2.9 in SSD1680 panel and the button on GPIO 21).
2. **Upload firmware**: `e290-sim.bin`.
3. **Run**, and open **Serial** for the log (`sim: demo: ...`).

## Host tests

```sh
cd firmware/dirtbike-reader/host_test
make test                         # or: make test BUILD=/tmp/reader-build
```

They compile the ESP-IDF copy of mbedTLS for the host (from `~/.platformio/packages/framework-espidf`, or `IDF_PATH`), so the host runs the same mbedTLS as the firmware, with AddressSanitizer and UBSan. They cover:

- Framing: the report 1.1 vectors, re-encoding the official Tandem app's five JPAKE requests packet for packet, CRC rejection, reassembly keyed by txId. `tools/crosscheck.py` compares 240 random frames and 40 HKDF outputs with the report's independent Python.
- Safety: every PumpX2 request class (from `pumpx2_data.h`, generated by `tools/extract_pumpx2.py` from PumpX2 `6c3f824c`) is allowed only if it is one of the eleven; all 256 opcodes on the other characteristics are refused; the encoder refuses wrong cargo sizes.
- JPAKE interop: the real pump's round 1 and the official app's round 1 verify in mbedTLS; PumpX2's simulated session (Java `EcJpake`) verifies in both directions for rounds 1 and 2; its session key and server digest match.
- 2,000 full handshakes against a simulated pump on mbedTLS's server side, alternating short and zero-padded server rounds (report 2.6); the short-scalar rewrite on the client side.
- The session: status schedule, 60 s EGV poll, CGM_CHANGE events, ErrorResponse dropping one request type, stored-secret reconnect (rounds 3 and 4 only), wrong secret and ErrorResponse 9 during login as the only reasons to erase the secret (ErrorResponse 9 to a status read only reconnects), an unanswered Jpake3 as a retry, request timeout with one retry, a reply to a foreign txId, also after the 8-bit txId has wrapped.
- The staleness table of report 7.2 with a fake clock, the trend fallback, the ride buffer (with `LO`/`HI` on the floor and ceiling, and points from a later clock dropped after a reset).
- The glucose alerts: the low threshold on the displayed value in both units, `LO`, `HI`, the pump's alert icons only for the current reading, `FALLING FAST`, the bar order, and a sweep that `PUMP OK` never shows beside an alert.
- The debounced, cold-aware low-battery stop, the two-hold off, the hold-up sense, the secret retry count, the ride summary and its text.
- The ride log upload body against `host_test/ride_upload.fixture.json` (the same file Ridgeline's `test-rides.mjs` posts), refusal of a buffer too small, the widest possible record within `RIDELOG_JSON_MAX`, damaged rings sent empty, the 10-minute power samples, the setup form decoding (a CR/LF in the token is refused) and the upload settings check.
- The battery log: record encoding, every single-bit error, the ring over two and a half turns with a reboot at each edge, a write cut by a power loss, foreign data in the flash, the CSV row and the serial commands.
- Every screen state, written as PBM images to `<build>/screens/` for a person to look at, with pixel checks of the low screen and the live strip.

### Interop run against PumpX2's simulated pump (report 2.8)

Not run yet: the build environment refused to download a JDK, so PumpX2's `cliparser` could not be built. The driver is ready and self-tested against the C fake pump (`python3 -I tools/jpake_interop.py <build>/test_core <build>/test_core --runs 20`). To run it for real, on a machine with JDK 17 or newer:

```sh
git clone https://github.com/jwoglom/pumpX2 && cd pumpX2 && git checkout 6c3f824c355ec54bb397fe3c9089845f961fd182
# sampleapp and androidLib need the Android SDK; the CLI needs neither:
sed -i "s/include ':sampleapp', ':androidLib', ':messages', ':shared', ':cliparser'/include ':messages', ':shared', ':cliparser'/" settings.gradle
./gradlew :cliparser:shadowJar
cd <this repo>/firmware/dirtbike-reader/host_test && make test BUILD=/tmp/rb
python3 -I tools/jpake_interop.py /tmp/rb/test_core java -jar <pumpX2>/cliparser/build/libs/cliparser.jar --runs 2000
```

Pass: `jpake-server: 2000/2000 ok`, `jpake-server-resume: ok`, `wrong code: fails cleanly`.

## First pairing

The reader has no stored pairing out of the box, so it starts in setup mode.

1. Power the reader. The screen shows `SETUP WIFI`, the network name (`DIRTBIKE-xxxx`) and a password that is new on every setup boot.
2. On the phone, join that network. The setup page opens by itself (or browse to `http://192.168.4.1`).
3. On the pump, open the Pair Device screen. Unpair the Tandem app first: the pump is believed to keep one mobile pairing (report 4).
4. Type the 6 digits the pump shows and press Pair. Wi-Fi turns off and the reader restarts.
5. The screen shows `CONNECTING`, `BONDING`, `JPAKE 1/4` to `4/4`, then `PAIRED` and the first reading.

After that the reader reconnects by itself at every power-up with rounds 3 and 4 of the login only, no code. To re-pair, or to change the settings below, hold the button while powering on (a reset or power cycle, not the press that wakes it from `OFF`). The setup page turns itself off after 10 minutes. Wi-Fi and Bluetooth are never on together.

The setup page also has:

- **Units**: mmol/L or mg/dL.
- **Low glucose screen**: the threshold for the black low screen, default 3.9 mmol/L (70 mg/dL), from 3.0 to 6.0 mmol/L (54 to 108 mg/dL). The comparison is on the value as shown, so in mmol/L everything that displays as 3.9 or less counts.
- **Battery**: the voltage, a rough charge estimate, and the calibration (see the bench checklist).
- **Hold-up supercap**: tick only when [the hold-up](../../hardware/holdup/README.md) is fitted. It shows whether the battery side is present right now.
- **Status**: the pump, the last ride's summary (time with a link, drops, longest gap, RSSI, low screens, lowest battery and temperature, resets, power losses), and the last resets.
- **Ride log upload**: see the next section.

## Ride log upload

After a ride, the reader can send what it recorded to Ridgeline (moonshot G18): the ride graph's glucose points, the ride summary (link time, drops, longest gap, RSSI, low screens, resets, power losses), a battery and air-temperature sample every 10 minutes, and the firmware version. The Rides tab of the Ridgeline page shows them. It is for reviewing the device and the link, display only.

It happens only in setup mode, over your home Wi-Fi. Bluetooth never starts in that boot, so the pump link and the riding screen are never involved. While riding the reader only adds to RTC memory; when it stops (off, low battery, 3 hours without the pump, or at the next boot after a power loss) the ride is frozen into one record in flash, with a random id. Up to 8 rides wait; a ninth drops the oldest. Rides shorter than a minute are not kept.

Set it up once:

1. On the Ridgeline server, set `OMNI_READER_TOKEN` to a long random secret (for example `openssl rand -hex 24`) and restart it. Use a new secret, not `OMNI_TOKEN`: the reader keeps it in its flash and it only allows uploads. The server must be reachable from your home Wi-Fi at `/reader/rides`; if a reverse proxy sits in front, forward that path too.
2. Hold the button while powering on the reader, join `DIRTBIKE-xxxx` and open the setup page.
3. Under **Ride log upload**, enter the home Wi-Fi name and password, the Ridgeline address with the path (`https://your-host/reader/rides`, or `http://192.168.x.y:3033/reader/rides` on the home network) and the token, then Save. An empty password or token keeps the saved one; an empty Wi-Fi name turns upload off and erases the saved password and token.
4. Press **Upload now**. The reader leaves its setup Wi-Fi, shows `UPLOADING`, joins the home Wi-Fi, sends the rides, shows `UPLOAD OK` or `UPLOAD FAILED` with the count, then opens its setup Wi-Fi again. Rejoin it and reload the page: **Last upload** says what happened (Wi-Fi not joined, server not reached, token refused, or the HTTP status).

After that, entering setup mode with rides waiting uploads them first, before the setup Wi-Fi opens. A ride leaves the reader only when Ridgeline answers 200 or 201 with that ride's id; anything else (no network, a hotel login page, a server error) keeps it for the next try, and sending the same ride twice stores it once. `https://` addresses are checked against ESP-IDF's certificate bundle; redirects are not followed.

To view rides: open the Ridgeline page and the **Rides** tab (newest upload first, times on the pump clock).

## Battery log

The reader keeps its own record of the battery, for a discharge run away from the PC. While it is on (riding mode, with or without the pump) it writes one record to flash every 2 minutes, plus one at boot, when USB is plugged in or out (noticed within about a minute), at the low-battery shutdown and at switch-off. Each record is in flash as soon as it is taken, so the last ones survive the shutdown, a flat battery and a reboot. The log holds at least 6,324 records (8.7 days); after that the oldest go first.

To read it, connect USB, open a serial terminal at 115200 baud (`pio device monitor`) while the reader is in riding mode, and send a line:

| Send | Reader does |
| --- | --- |
| `batlog` | Prints the whole log as CSV, oldest first, then `batlog end, N records`. A full log takes about a minute. The display and the pump link keep running. |
| `batlog clear` | Erases the log for good and prints `batlog cleared`. Read it out first. |

`pio device monitor` does not show what you type; add `--echo` to see it. If the port does not appear when you plug in while riding, press the reader's button once: it keeps USB on for 10 s so the PC can find it. The light-sleep build always needs that press. Every CSV line starts with `batlog,`, so other log lines are easy to drop: save the terminal output and run `grep '^batlog,' capture.txt > battery.csv`.

| Column | Meaning |
| --- | --- |
| `seq` | Record number. A gap is a record lost to a power cut. |
| `event` | Empty for the 2-minute record, or `boot`, `usb` (plugged in or out, see `usb`), `lowbatt` (the shutdown), `off` (button, or 3 hours without the pump). |
| `uptime_s` | Seconds since the last boot. It starts again after every `boot`. |
| `pump_time` | The pump's clock, empty until the pump has sent it. It carries on across reboots. |
| `mv`, `pct` | Battery voltage of this reading, and the percentage the top bar shows. |
| `usb` | 1 with USB connected. Rev A sees only a computer, not a plain charger; Rev B sees any supply. |
| `charger` | Rev B: `charging`, `done_or_off`, `fault`, `latched_fault`. Always empty on Rev A. |
| `link` | 1 while the pump link is up. |
| `reset` | On a `boot` row, why the reader started: `power-on`, `software` (the reader restarted itself, or left setup), `deep-sleep wake` (from `OFF`), `USB` (flashing), `brown-out`, `panic` or a watchdog. Empty on other rows and in records from older firmware. |

For a run: charge fully, connect to the PC, send `batlog clear`, unplug, and carry the reader with the pump (3 hours without the pump link turns it off). The run starts at the `usb` row with `usb` 0 and ends at the `lowbatt` row. Afterwards, charge it before reading: below 3.60 V it stays asleep, and it checks again every 10 minutes.

The log uses the last 128 KB of the empty `ota_0` slot, so the partition table is unchanged and flashing the app keeps the log and the pairing.

## Reading the screen

| Screen | Meaning |
| --- | --- |
| Big number, arrow, top bar `14:32 IOB 2.4U 78% ... PUMP OK`, `NOW 14:34` on the right | Current: the reading taken at 14:32 on the pump's clock. `IOB` is the insulin on board the pump shows (`IOB --` once it is over 6 minutes old). `78%` is the reader's battery. The reading's age (`2m`) follows only when the bar has room. `NOW` is the pump's clock now. |
| **Whole screen black, white digits, bar `LOW GLUCOSE`** | The value shown is at or below the low threshold (default 3.9 mmol/L), or `LO`, or the pump shows its own low alert icon for this reading. It stays black while the value is shown at all (up to 15 minutes old). |
| Bar `FALLING FAST` | The pump's arrow is the steepest down arrow and the value is below 5.5 mmol/L (99 mg/dL), but not low yet. |
| Bar `HIGH GLUCOSE` | `HI`, or the pump shows its own high alert icon for this reading. |
| Hollow digits, no arrow, black bar `OLD 9 MIN` | The reading is 6 to 15 minutes old. |
| `---`, `LAST 14:32 (23 MIN)`, black bar `NO CURRENT DATA` | Older than 15 minutes: no value is shown. |
| Black bar `NO PUMP LINK 4m` | Bluetooth link down for 4 minutes; the value still ages out by the rules above. |
| `LO` / `HI` | Below or above the sensor's range. |
| `---` with `SENSOR OFF`, `WARMUP` or `NO CGM` | The CGM has no current reading. A sensor that stopped after its last reading shows `SENSOR OFF`, not `NO CURRENT DATA`. |
| Black band `NO DATA` | Boot, restart, setup, or a controlled stop. |
| `OFF - BATTERY` | Shut down for low battery; it wakes only once the cell recovers or is charged. |
| Bar `HOLD AGAIN = OFF` | The button was held for 3 s once. Hold it again within 10 s to turn off; otherwise the bar goes away. |
| `OFF`, `PRESS BUTTON` | Turned off: the button was held twice, or with `NO PUMP 3 HOURS`, no pump link for 3 hours. Deep sleep; the e-paper keeps the screen at no power. A press wakes it and it reconnects with the stored pairing, no code. |
| `NO DATA`, `POWER LOST`, `CHECK BATTERY` | Only with the hold-up fitted: the battery was lost. It wakes when the battery is back, or on a press. |
| `PAIR AGAIN`, `PAIRING FAILED`, `OTHER APP` | See troubleshooting. |

The top bar shows only the most important message: the off request, pairing steps, link problems, then the glucose alerts. The black low screen does not depend on the bar. `PUMP OK` shows only when nothing else is wrong.

A black strip along the full height of the screen jumps between the left and right edges on every refresh (at least once a minute), and `NOW` shows the pump's time. If the strip stops jumping or `NOW` is behind the pump's clock, the screen is frozen: trust the pump. A short press of the button forces a full refresh to clear ghosting. To turn the reader off, hold the button for 3 s, let go, and hold it again within 10 s; let go once `OFF` shows (it sleeps only after the release).

## Bench checklist (hardware and pump needed)

Hardware first, before the pump:

- [ ] Boot screen shows `NO DATA` within about 2 s of power-on (measure); the image is the right way up (else set `EPD_FLIP` in `src/epd.c`).
- [ ] Button: GPIO21 reads low when pressed (internal pull-up assumed).
- [ ] Off: one 3 s hold shows `HOLD AGAIN = OFF`, which clears after 10 s; a second hold within 10 s shows `OFF` and sleeps after the release (measure the sleep current). A press wakes it straight back to riding, not setup, and it reconnects without a code.
- [ ] Battery calibration: open the setup page, measure the battery at the board's battery connector with a meter, type the reading in mV and press Calibrate. The page shows the new voltage; measure again and compare. The nominal divider scale is 4.900; a result outside 4.0-6.0 is refused as a wrong reading or a wiring fault.
- [ ] Battery cut: discharge under load to the end and confirm `OFF - BATTERY` shows **before** the cell's protection circuit trips (read `battery N mV` in the log). If not, raise `VBAT_LOW_MV` in `components/core/include/policy.h`. The stop needs 3 low readings a minute apart, 100 mV lower below 0 °C.
- [ ] Temperature: put a thermometer in the closed case next to the board, ride mode for 30 min, and compare it with the log line `air ~N C (die M C)`, at room temperature and in a fridge. Set `DIE_TO_AIR_OFFSET_C` in `src/board.h` to die minus air.
- [ ] Frozen-screen look: pull the battery while a reading shows, and look from riding distance at what a frozen screen looks like (the strip stops jumping, `NOW` falls behind). The next boot erases the old value.
- [ ] With [the hold-up](../../hardware/holdup/README.md) fitted: its bench test, ending with a battery pull that draws `NO DATA`, `POWER LOST`.
- [ ] Partial refresh is clean (the LUT comes from heltec-eink-modules); full refresh every 5 partials or on a state change.
- [ ] Brown-out at 2.67 V does not trip during refresh plus radio on a sagging cell.

**M1** (ESP32 as JPAKE client): flash, pair against faketandem (M2) or the pump (M3), and read the per-step timing in the log. The full handshake runs at 240 MHz; expect 1 to 2 s.

**M2** ([jwoglom/faketandem](https://github.com/jwoglom/faketandem) on a Linux laptop or Raspberry Pi, report 9):

- [ ] Scan, connect, MTU 185, subscribe, full JPAKE with the code faketandem prints, then the EGV / HomeScreenMirror / TimeSinceReset loop for 8 h.
- [ ] Inject `drop_response` and power-cycle the simulator every 10 minutes: the reader recovers without help, and reconnects use rounds 3 and 4 only (the log shows no Jpake1a; it needs the pairing log, [POWER.md](POWER.md)).
- [ ] faketandem's README does not mention BLE bonding; if it does not bond, the reader stops at `SECURE`. That step then has to be proven on the pump (M3).

**M3** (first contact with the real pump, at the desk, owner present, Tandem app unpaired):

- [ ] Bond succeeds; log the SMP method. The firmware starts with Just Works (NoInputNoOutput, LE Secure Connections). If the pump demands a passkey, that is a code change (report 11 item 1).
- [ ] Full pairing; log `ApiVersionResponse` (first X2 7.10.2 data point, report 10), every connection parameter update and every qualifying event for 2 h.
- [ ] Only FFF6, FFF7 and FFF9 are subscribed. If the pump refuses to answer without the other subscriptions PumpX2 makes, add them as notify-only in `ble.c` (report 2.2).
- [ ] If the pump advertises with a resolvable private address, the stored-address scan filter will not match after a reconnect: check the logged address type and add address resolution if needed.
- [ ] Reset the ESP32: reconnect uses rounds 3 and 4.
- [ ] Walk 30 m away with the pump and back: recovery within 60 s.
- [ ] Compare the arrow with the pump's own (report 11 item 6).
- [ ] Alert icons: log the HomeScreenMirror `cgmAlertIcon` while the pump shows its low and high alerts. The firmware assumes 16 = low and 17 = high (PumpX2); if the pump sends other codes, fix `ALERT_ICON_LOW`/`ALERT_ICON_HIGH` in `view.h`.
- [ ] Low screen: with the threshold raised above the current value on the setup page, the screen turns black; set it back.
- [ ] A G7 sensor, if used: repeat the sensor checks through warm-up and the end of a session, and compare `WARMUP`, `SENSOR OFF` and `NO CGM` with the pump (see Known limits).
- [ ] RSSI by position: sit on the bike in riding position with the pump in a chest pocket, a trouser pocket and a hip pack. Read the `rssi` log lines (once a minute), or the last ride summary on the setup page.
- [ ] Reconnect time: reset the reader and time rounds 3 and 4 in the log against the 5 s step timeout (they now run at 240 MHz).

**M4** (open questions, report 11), before deciding the pairing workflow:

1. Pair the reader, then pair the Tandem app: does the reader still connect?
2. The reverse order.
3. Pump reboot. A rejected secret is now kept for 3 tries, 5 minutes apart, before it is erased: log what happens.
4. The secret still works after 7 days.
5. Count the pairings needed per ride, and note any pump Bluetooth errors.

**M6** (power): 24 h on a USB power meter, connected to faketandem or the pump: average current and link drops (from the ride summary). Automatic light sleep is off in `e290`. Repeat with the `e290-lightsleep` build, and keep it only if the drops do not increase. Steps and what to watch: [POWER.md](POWER.md).

**Trail tests** (moonshot review section 3), powered and riding unless stated:

- [ ] Shaker: 2 h clamped to a board on an orbital sander or a jigsaw with the blade removed. Pass: no new entries in the reset log and no `NO PUMP LINK` from vibration alone.
- [ ] Freezer: 1 h at -10 °C. Log the refresh times, BUSY timeouts and battery sag; `COLD` shows below 0 °C (air estimate).
- [ ] Sun soak on a hot day with a thermometer in the case: the panel is rated to 50 °C.
- [ ] Submersion: powered off, a paper towel inside, 1 m for 30 min; then a garden hose from all sides. Check the towel. Fridge to sun for fogging.
- [ ] Drop: from bar height onto grass and gravel, in the case. It reboots to `NO DATA` and redraws. After any crash, press the button: if a full refresh does not visibly redraw, the panel is dead.
- [ ] Glance test: midday sun at the riding tilt, standing, with gloves and goggles. Tell current, `OLD`, `---` and the black low screen apart in under 1 s.

**M8** (rides):

1. A short local loop with the pump in a chest pocket.
2. The same loop with the pump in a trouser pocket.
3. A ride below 5 °C.
4. A wet or muddy ride, then check inside the case for moisture.

After each ride, open the setup page and read the last ride summary (link time, drops, longest gap, RSSI, low battery, resets; vibration resets show as brown-out or watchdog in the reset log). Check the mount's pivot paint mark.

## Troubleshooting

- **`PAIR AGAIN`**: the pump rejected the stored secret during login (step 4 mismatch or ErrorResponse 9), or the Bluetooth bond was lost twice. The reader keeps the secret and tries again every 5 minutes; after the third rejection in a row it erases it. A pump reboot can cause a rejection that clears on the next try. If it stays: on the pump, remove the reader from the paired devices, then pair again from the setup page.
- **`PAIRING FAILED`**: the code was wrong or expired, or three attempts in 10 minutes failed. Open Pair Device on the pump again for a fresh code and restart setup. The limit protects the pump's Bluetooth module (report 10 #13).
- **`PAIRING PROBLEM`**: five logins in a row with the stored secret failed; the reader keeps trying. A pump reboot can cause this for a while. Right after pairing it means the pairing could not be saved to flash: the reader works until it is switched off, then needs pairing again.
- **`OTHER APP`**: another app answered on the link. The reader backs off for a minute at a time; unpair or close the other app.
- **`NO PUMP LINK` that never clears with the pump close**: the reader reinitialises Bluetooth after 10 minutes and restarts after 30. If it still fails, restart the pump: repeated pair/unpair cycles are reported to leave the X2's Bluetooth module stuck until a pump restart (ControlX2 issue 159).
- **Stuck at bonding after a pump-side unpair**: on the pump, remove the paired device; on the reader, use Forget pump on the setup page; pair again.

## Known limits

- Unverified until the bench: panel orientation, button polarity, battery scale, the partial-refresh LUT on this panel, the pump's alert icon codes, everything in report section 11.
- The cold-refresh policy reads the ESP32-S3's own temperature sensor (the panel's sensor needs a SPI read the board does not wire). It runs warmer than the air; `DIE_TO_AIR_OFFSET_C` (5 °C until calibrated) is subtracted.
- The ride graph and the ride summary are kept in RTC memory with a checksum, so a watchdog, panic or brown-out reset carries them on. A power loss or a wake from `OFF` starts a new ride. The summary and the upload record are written to flash once, when the reader stops.
- Without the hold-up, a sudden battery loss freezes the last screen. The strip and `NOW` are the only clue.
- CGM session states (`CGMStatus.sessionState` 0-3) are mapped from G6-era captures. A value that is valid and at most 15 minutes old is shown whatever the session state says; the state only names the reason when no value is shown (0 or 3 `SENSOR OFF`, 1 `WARMUP`, anything else `NO CGM`). On a G7, warm-up and the grace period may map differently, and the screen could show `NO CGM` where `WARMUP` is meant. That fails toward `---`, which is safe: check it at M3.
- NimBLE is built with the peripheral role (its GATT server) although the reader never advertises: in ESP-IDF 5.5.0 only the GATT server registers the ATT handlers for incoming notifications and indications. A central-only build drops every pump reply without a log line; `ble.c` refuses to build without it.
