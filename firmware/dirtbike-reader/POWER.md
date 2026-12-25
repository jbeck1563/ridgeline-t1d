# Reader power audit

What costs battery while riding, what this firmware does about it, and how to test automatic light sleep. No current has been measured yet: every mA figure below is an **estimate** from the ESP32-S3 datasheet, ESP-IDF's `power_save` example (17.9 mA modem sleep, 3.3 mA light sleep on the main crystal, 0.23 mA on a 32 kHz crystal) and protocol report 5.3. Refresh counts were counted by running the real view and render code for a simulated hour.

**The light-sleep figure is probably too low.** It assumes the 50-100 ms connection interval the reader asks for. On the bench the pump moved the link to 30 ms after 15 s, and ESP-IDF then finds too little idle time to sleep. Expect little saving until that is changed.

| Build | Average while linked (estimate) | 2,700 mAh usable |
| --- | --- | --- |
| `e290` | 18-30 mA | 4-6 days |
| `e290-lightsleep` | 5-8 mA | 14-22 days |

The chip idling awake is nearly all of the `e290` figure, so the savings in the first table are small beside light sleep.

## Changed

| Item | Cost before | Change | Risk |
| --- | --- | --- | --- |
| Panel refreshes nobody could see | 132 refreshes an hour, about 0.7-1.1 mA. The reading's age ticks over at a different second than `NOW`, and each tick refreshed the panel even when the top bar had no room to draw the age, which is the normal riding screen. | A change of an undrawn age no longer refreshes: 84 an hour, saves about 0.25-0.4 mA | None to the display: same pixels. New readings, `NOW`, IOB, battery, `OLD` and alerts refresh as before, and the strip still jumps at least once a minute. |
| Main loop at 10 Hz | About 0.05-0.1 mA awake, 0.3-0.5 mA with light sleep | 1 Hz when the link is up (or being scanned for) and nothing is pending; 10 Hz otherwise, and always with the hold-up fitted and during a `batlog` dump | Pump notifications and the button (now an interrupt) wake the loop at once. Minute changes can show up to 1 s later. |
| Serial logging | About 0.01-0.02 mA | NimBLE's line for every write is off; the pairing-debug lines (GATT handles, write and notify headers, subscriptions) are `ESP_LOGD`, compiled out | Less detail if pairing breaks again: see "Pairing log" below. |
| Chip temperature sensor always on | Under 0.1 mA | On only for the read before each refresh | The driver waits the 300 us settling time ESP-IDF recommends. |

## Checked, no change

- **Wi-Fi**: the driver starts only in setup mode, which always ends in a restart or deep sleep. It is never initialised while riding.
- **60 s glucose poll**: three short exchanges a minute, about 0.02 mA. It is the safety net that shows a new reading within a minute when a pump event is missed, so it stays.
- **CPU clock**: an earlier comment said 40-80 MHz. In fact ESP-IDF runs every task and interrupt at the configured 240 MHz maximum and idles at 40 MHz. A lower maximum makes the work take longer, for about the same energy.
- **Panel**: supply off and controller in deep sleep between refreshes.
- **`OFF`**: deep sleep powers the crystal and radio down even though the Bluetooth driver asks for the crystal in light sleep.

## Recommended, not done

| Item | Saving (estimate) | Why not now |
| --- | --- | --- |
| 32 kHz crystal as the Bluetooth sleep clock, on top of light sleep | Up to 3 mA | Needs proof that the E290 has the crystal fitted. Then: `CONFIG_RTC_CLK_SRC_EXT_CRYS=y` and `CONFIG_BT_CTRL_LPCLK_SEL_EXT_32K_XTAL=y`. Not for Rev B, which uses those two pins. |
| Connection interval 200-400 ms instead of 50-100 ms | 0.5-1.5 mA | Changes the pump link. Try it only after light sleep passes. |
| Scan less often when the pump has been gone for 10 minutes | Scanning costs about 25 mA (radio on 30 % of the time), for up to 3 hours | Slows the reconnect. Until then, turn the reader `OFF` when the pump is away. |
| TX power 0 dBm instead of +9 dBm | Under 0.1 mA: the radio transmits about 0.1 % of the time | **Keep +9 dBm.** It buys link margin through a body for almost nothing. |
| One CPU core (`CONFIG_FREERTOS_UNICORE=y`) | Unknown, perhaps 1-3 mA without light sleep | Login and Bluetooth would share a core: needs a pairing test. |
| Release the battery ADC between readings | Unknown, under 1 mA; nothing with light sleep, which already powers it down | It would change the battery readings while the discharge tests depend on them. |
| Panel lines low while its supply is off (Rev B does this) | Unknown | Changes the panel driver; needs a bench check on the E290. |

## Light sleep build

`pio run -e e290-lightsleep` is `e290` plus `-DLIGHT_SLEEP=1` (`src/power.c`). The chip sleeps between Bluetooth events and wakes for the pump, the timers and the button. It stays awake during the login and during every refresh.

Tested so far: login, readings and `batlog` with a PC connected, which keeps it awake. Sleep itself is untested. Watch for:

- **Link drops**: the reason it is off by default. Compare drops and longest gap in the ride summary with the `e290` run.
- **USB**: with a PC connected this build stays awake, so serial, `batlog` and flashing work as in `e290`, and it saves nothing. A sleeping reader is invisible to the PC: after plugging in, press the button once and it stays findable for 10 s. If the port still does not appear, reset the reader with the cable in. Until then the battery log's `usb` column reads 0.
- **`NOW` against the pump**: during sleep the time comes from the chip's internal oscillator, corrected by the pump every 30 minutes. A 1 % error would be 18 s. Compare them after an hour.
- **`OFF`**: it must stay off, and a press must wake it.
- **Button**: a short press must still refresh the screen, and two holds must turn the reader off.

### Test (M6)

1. Power the USB meter from a plain charger or power bank, **not a PC**: a PC keeps the light-sleep build awake. Unplug the battery, or charge it fully first, or the meter also counts the charging current. A run on battery alone, read from the battery log afterwards, works too.
2. Run `e290` for 24 h with the pump in range. Note the average current, and the drops and longest gap in the ride summary.
3. Repeat with `e290-lightsleep`. Keep it only if the drops do not increase.

### Flash without losing the pairing

Write only the application, at `0x20000`. The pairing is in NVS at `0x9000` and the battery log at the end of the `ota_0` slot: this leaves both alone. Do not use `erase_flash`.

```sh
esptool.py --chip esp32s3 --port COM4 write_flash 0x20000 firmware.bin
```

## Pairing log

To get the pairing-debug lines back, add `CONFIG_LOG_MAXIMUM_LEVEL_DEBUG=y` to `sdkconfig.defaults`, delete `sdkconfig.e290` and build.
