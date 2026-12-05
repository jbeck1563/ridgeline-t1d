# Dirt bike reader firmware

Read-only glucose display for the handlebar. A Heltec Vision Master E290 (ESP32-S3, 2.9 in e-paper) talks to the owner's t:slim X2 over Bluetooth by itself, with no phone, and shows the current CGM reading, the pump's trend arrow, the reading's clock time and age, and a 2-hour graph of the ride.

The specification is the protocol investigation in [`docs/dirtbike-reader-protocol.md`](../../docs/dirtbike-reader-protocol.md) ("the report" below). Section numbers in the code refer to it.

**It cannot change therapy.** The firmware can build only eleven requests: the five JPAKE login steps and six unsigned CURRENT_STATUS reads (report section 6). The table is fixed at compile time; a `_Static_assert` per row stops the build if a row targets anything but AUTHORIZATION or CURRENT_STATUS, or one of the two history requests. The CONTROL, CONTROL_STREAM and HISTORY_LOG characteristics have no UUID in the firmware, so no handle to them can exist. There is no HMAC-SHA1 signer. The host tests check every PumpX2 request class, including the 65 CONTROL or signed ones and the 14 that change insulin delivery, against the table.

## Layout

| Path | What |
| --- | --- |
| `components/core/` | Portable C, built for the ESP32 and for the host tests: framing and CRC (`proto.c`), the EC-JPAKE client on mbedTLS (`jpake.c`), one pump connection after encryption: login, status schedule, timeouts, ErrorResponse handling (`session.c`), staleness rules and the ride buffer (`view.c`), screen drawing (`render.c`), backoff, rate limits, the off button hold and the 3-hour auto-off (`policy.c`). |
| `src/` | ESP-IDF application: boot order (`main.c`), NimBLE central and link supervisor (`ble.c`), SSD1680 e-paper driver (`epd.c`) and refresh policy (`display.c`), battery and sleep (`power.c`), NVS and RTC storage (`store.c`), Wi-Fi setup page (`setup.c`), pins and tunables (`board.h`), the simulator's fake-pump riding mode (`sim_pump.c`). |
| `host_test/` | Host test suite (report milestone M0) and tools. |
| `velxio/` | The Velxio simulator project (README "Simulator"). |

## Build

Toolchain: PlatformIO with `platform = espressif32@6.12.0`, which ships ESP-IDF 5.5.0 and mbedTLS 3.6.3. ESP-IDF 6 is not usable: its mbedTLS 4 hides the EC-JPAKE API (report 5.1).

```sh
pip install platformio            # once
cd firmware/dirtbike-reader
pio run                           # build
pio run -t upload                 # flash over USB-C
pio device monitor                # logs, 115200 baud
```

`sdkconfig.defaults` turns on what ESP-IDF leaves off: `CONFIG_MBEDTLS_ECJPAKE_C`, `CONFIG_MBEDTLS_HKDF_C`, NimBLE bond persistence, MTU 185, the watchdogs, brown-out detection at 2.67 V, a core dump partition, and power management with BLE modem sleep on the main crystal. Delete `sdkconfig.e290` after changing `sdkconfig.defaults` so the change takes effect.

Plain ESP-IDF works too: `idf.py set-target esp32s3 && idf.py build` (the `src/` folder is the main component).

## Simulator (Velxio)

`pio run -e e290-sim` builds the reader for the [Velxio](https://github.com/davidmonterocrespo24/velxio) simulator, to see the screens without the board or a pump. It is not for the real board. It differs from `e290` only under `SIM`:

- 4 MB flash in DIO mode with no spare OTA slot (`partitions-sim.csv`, `sdkconfig.sim.defaults`): Velxio's ESP32-S3 has a fixed 4 MB flash.
- The panel on the S3's default FSPI pins (MOSI 11, SCK 12, CS 10); Velxio's panel sees nothing on GPIO 1-3.
- `src/sim_pump.c` instead of `src/ble.c`: no radio. The real session code logs in (rounds 3 and 4) to the host tests' fake pump in process, and the real view and render code draw the screen. A clock 30 times faster than real time runs a 2-minute cycle: readings with the ride graph and trend arrow (0-40 s), the pump out of range until the value goes OLD and then to dashes (40-85 s), readings with the battery at 3.50 V, `LOW BATT` (85-120 s).
- Three Velxio limits worked around in `epd.c` and `display.c`:
  - Its S3 SPI model sends only the 64-byte CPU buffer and never sets `SPI_TRANS_DONE`, so ESP-IDF's `spi_device_polling_transmit()` never returns, with DMA or without. The SIM build writes the buffer registers itself and drives CS as a GPIO.
  - The chip temperature sensor never becomes ready, so `temperature_sensor_get_celsius()` spins forever. The SIM build does not install it (20 °C).
  - The panel decoder reads an uploaded waveform (`0x32`) as an inverted greyscale panel, so the SIM build uses full refreshes only.

The battery reading is a fixed value from the demo cycle. Bluetooth pairing, the Wi-Fi setup page and deep sleep are not simulated, nor is the 3-hour auto-off. A short press of the button still forces a full refresh, and a 3 s hold draws the `OFF` screen.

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
- The staleness table of report 7.2 with a fake clock, the trend fallback, the ride buffer.
- Every screen state, written as PBM images to `<build>/screens/` for a person to look at.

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

After that the reader reconnects by itself at every power-up with rounds 3 and 4 of the login only, no code. To re-pair, or to change units or read the reset log, hold the button while powering on (a reset or power cycle, not the press that wakes it from `OFF`). The setup page turns itself off after 10 minutes. Wi-Fi and Bluetooth are never on together.

## Reading the screen

| Screen | Meaning |
| --- | --- |
| Big number, arrow, top bar `14:32 2m ... PUMP OK` | Current: the reading taken at 14:32 on the pump's clock, 2 minutes old. |
| Hollow digits, no arrow, black bar `OLD 9 MIN` | The reading is 6 to 15 minutes old. |
| `---`, `LAST 14:32 (23 MIN)`, black bar `NO CURRENT DATA` | Older than 15 minutes: no value is shown. |
| Black bar `NO PUMP LINK 4m` | Bluetooth link down for 4 minutes; the value still ages out by the rules above. |
| `LO` / `HI` | Below or above the sensor's range. |
| `---` with `SENSOR OFF`, `WARMUP` or `NO CGM` | The CGM has no reading. |
| Black band `NO DATA` | Boot, restart, setup, or a controlled stop. |
| `OFF - BATTERY` | Shut down for low battery; it wakes only once the cell recovers or is charged. |
| `OFF`, `PRESS BUTTON` | Turned off: the button was held for 3 s, or with `NO PUMP 3 HOURS`, no pump link for 3 hours. Deep sleep; the e-paper keeps the screen at no power. A press wakes it and it reconnects with the stored pairing, no code. |
| `PAIR AGAIN`, `PAIRING FAILED`, `OTHER APP` | See troubleshooting. |

The reading's clock time is always on screen, and a small block along the bottom edge moves on every refresh. If either looks wrong against the pump, the screen is frozen: trust the pump. A short press of the button forces a full refresh to clear ghosting. Holding it for 3 s turns the reader off; let go once `OFF` shows (it sleeps only after the release).

## Bench checklist (hardware and pump needed)

Hardware first, before the pump:

- [ ] Boot screen shows `NO DATA` within about 2 s of power-on (measure); the image is the right way up (else set `EPD_FLIP` in `src/epd.c`).
- [ ] Button: GPIO21 reads low when pressed (internal pull-up assumed).
- [ ] Off: a 3 s hold while riding shows `OFF` and sleeps after the release (measure the sleep current); a press wakes it straight back to riding, not setup, and it reconnects without a code.
- [ ] Battery: compare `battery N mV` in the log with a meter; adjust `VBAT_SCALE` in `src/board.h`. Then measure the voltage under load where the cell is nearly empty and set `VBAT_LOW_MV`.
- [ ] Pull the battery mid-refresh: the next boot erases the old value.
- [ ] Partial refresh is clean (the LUT comes from heltec-eink-modules); full refresh every 5 partials or on a state change.
- [ ] Brown-out at 2.67 V does not trip during refresh plus radio on a sagging cell.

**M1** (ESP32 as JPAKE client): flash, pair against faketandem (M2) or the pump (M3), and read the per-step timing in the log. The full handshake runs at 240 MHz; expect 1 to 2 s.

**M2** ([jwoglom/faketandem](https://github.com/jwoglom/faketandem) on a Linux laptop or Raspberry Pi, report 9):

- [ ] Scan, connect, MTU 185, subscribe, full JPAKE with the code faketandem prints, then the EGV / HomeScreenMirror / TimeSinceReset loop for 8 h.
- [ ] Inject `drop_response` and power-cycle the simulator every 10 minutes: the reader recovers without help, and reconnects use rounds 3 and 4 only (log shows no Jpake1a).
- [ ] faketandem's README does not mention BLE bonding; if it does not bond, the reader stops at `SECURE`. That step then has to be proven on the pump (M3).

**M3** (first contact with the real pump, at the desk, owner present, Tandem app unpaired):

- [ ] Bond succeeds; log the SMP method. The firmware starts with Just Works (NoInputNoOutput, LE Secure Connections). If the pump demands a passkey, that is a code change (report 11 item 1).
- [ ] Full pairing; log `ApiVersionResponse` (first X2 7.10.2 data point, report 10), every connection parameter update and every qualifying event for 2 h.
- [ ] Only FFF6, FFF7 and FFF9 are subscribed. If the pump refuses to answer without the other subscriptions PumpX2 makes, add them as notify-only in `ble.c` (report 2.2).
- [ ] If the pump advertises with a resolvable private address, the stored-address scan filter will not match after a reconnect: check the logged address type and add address resolution if needed.
- [ ] Reset the ESP32: reconnect uses rounds 3 and 4.
- [ ] Walk 30 m away with the pump and back: recovery within 60 s.
- [ ] Compare the arrow with the pump's own (report 11 item 6).

**M4** (open questions, report 11): re-pair the Tandem app afterwards and see whether the reader's secret still works; pump reboot; the secret still works after 7 days.

**M6** (power): measure the average current with BLE connected on a USB power meter. Automatic light sleep is on from the start (main crystal as the BLE sleep clock, so it works whether or not the 32.768 kHz crystal is fitted). If a 24 h soak shows more link drops than with it off, set `.light_sleep_enable = false` in `src/power.c`.

**M8** (rides): three real rides including one below 5 C. Afterwards, read the reset log on the setup page (vibration resets show as brown-out or watchdog).

## Troubleshooting

- **`PAIR AGAIN`**: the pump rejected the stored secret during login (step 4 mismatch or ErrorResponse 9), or the Bluetooth bond was lost twice. On the pump, remove the reader from the paired devices, then pair again from the setup page.
- **`PAIRING FAILED`**: the code was wrong or expired, or three attempts in 10 minutes failed. Open Pair Device on the pump again for a fresh code and restart setup. The limit protects the pump's Bluetooth module (report 10 #13).
- **`PAIRING PROBLEM`**: five logins in a row with the stored secret failed; the reader keeps trying. A pump reboot can cause this for a while. Right after pairing it means the pairing could not be saved to flash: the reader works until it is switched off, then needs pairing again.
- **`OTHER APP`**: another app answered on the link. The reader backs off for a minute at a time; unpair or close the other app.
- **`NO PUMP LINK` that never clears with the pump close**: the reader reinitialises Bluetooth after 10 minutes and restarts after 30. If it still fails, restart the pump: repeated pair/unpair cycles are reported to leave the X2's Bluetooth module stuck until a pump restart (ControlX2 issue 159).
- **Stuck at bonding after a pump-side unpair**: on the pump, remove the paired device; on the reader, use Forget pump on the setup page; pair again.

## Known limits

- Unverified until the bench: panel orientation, button polarity, battery scale, the partial-refresh LUT on this panel, everything in report section 11.
- The cold-refresh policy reads the ESP32-S3's own temperature sensor (the panel's sensor needs a SPI read the board does not wire). It reads warmer than the air.
- The ride graph lives in RAM and is lost on any restart (report 7.5's RTC mirror is not built).
- `ble_gatts_stop` is stubbed in `ble.c` to work around an ESP-IDF 5.5.0 link error in central-only NimBLE builds.
