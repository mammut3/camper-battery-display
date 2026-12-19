# Setup and flashing

Flashing is over USB, the first time and every update after (there's no WiFi in the
firmware: taking it out freed the memory Bluetooth needs and a third of the flash).

## 1. Install ESPHome on your computer

```
python3 -m venv ~/esphome-venv
~/esphome-venv/bin/pip install "esphome>=2026.6"
```

## 2. Build and flash

1. Plug the board into the computer with a USB-C data cable.
2. From the `firmware/` folder:

```
~/esphome-venv/bin/esphome run battery-display.yaml
```

3. Pick the USB serial port when asked. The first build downloads ESP-IDF and
   syssi's JBD decoder (pinned to one commit), so it takes a while.
4. If it can't connect, hold **BOOT**, tap **RESET**, let go of **BOOT**, and run it again.

Nothing personal goes in the YAML: no WiFi password, no addresses. The battery and propane
sensor are picked on the screen and saved on the board.

If you have a level sensor plugged in, the log should say `Level sensor answering`
([hardware.md](hardware.md#check-it-works)).

## 3. Pick your battery on the screen

On first boot the screen opens **Pick your battery**.

1. Make sure the battery's app on your phone is closed. The BMS takes one Bluetooth
   connection at a time.
2. The list fills with nearby BMSes, strongest signal first. Each row shows the
   name the BMS advertises, its brand and its address.
3. Tap a row to connect and see a live reading (percent, volts, cells). Check that
   it matches the app.
4. Tap **Save**. The battery is stored in flash and the display opens the main screen.

To change or remove it later: tap the screen, **Settings > Battery**. **Forget**
needs a second tap to confirm.

### Finding the BMS address another way

You only need this if the picker doesn't list your BMS.

- **Smart BMS app:** the device list shows each BMS's name; the address is shown on
  Android (on iPhone it's hidden).
- **USB log:** run `esphome logs battery-display.yaml` with the board plugged in. The
  picker logs each BMS it lists and what it saves. To log every Bluetooth device it
  hears, set the logger `level` to `DEBUG` and flash again.
- **Optional default:** put the address in `bms_mac` and its brand in `bms_type` under `substitutions` in the
  YAML. It's used only when nothing is saved in flash. Keep it out of git.

## 4. Which BMS this works with

| Brand | How the picker spots it | Status |
| --- | --- | --- |
| JBD (Jiabaida) | service `0xFF00`, or a name starting `JBD` or `xiaoxiang` | Works on a DP04S007 (4 cells, 200 A) |

JK and Daly used to be built in too (never tried on a real one). They were taken out to
save flash; the logic still knows them (`Bms::JK`, `Bms::Daly` in `bms_logic.h`). To bring
one back, write a package in `firmware/bms/` for syssi's
[esphome-jk-bms](https://github.com/syssi/esphome-jk-bms) or
[esphome-daly-bms](https://github.com/syssi/esphome-daly-bms) modelled on `jbd.yaml`, add
it under `packages:`, and undo the JBD-only lines in `battery-display.yaml` (the client
list and the line after `identify_bms`).

- The screen shows up to 8 cells, so 12 V and 24 V batteries.
- JBD: one with a Bluetooth password won't work.

The DP04S007 has one temperature probe. When a second probe or the BMS's own
temperature is missing, the Battery tab shows the cell gap and average cell instead.

To add a brand: copy a file in `firmware/bms/`, list it under `packages` and in
`hooks.connect` in `battery-display.yaml`, and add it to `Bms` and `identify_bms` in
`bms_logic.h`, with a test.

## 5. After it's on the wall

- **Settings > Screen faces** and **Settings > Set level**, if you have the level sensor
  ([level.md](level.md#setting-it-up)).
- **Settings > Propane**, if you have a Mopeka sensor ([propane.md](propane.md)).

## 6. Updating

Take out the screw under the case, slide the shell down off its wall plate, unplug the
USB-C and plug in your computer. Then `esphome run battery-display.yaml` again. Saved
settings stay.

## 7. Demo mode

On the picker screen, tap **Demo**. The display runs a pretend battery with no
Bluetooth. Tap the **DEMO** tag at the bottom to choose a scenario: on battery, resting,
charging, full, battery low, very low, too cold, cells uneven, no connection. Nothing
moves on its own. Demo turns off when the board restarts.

## Build size (ESPHome 2026.11.3, ESP-IDF 5.5.6)

- **Flash:** 1.13 MB, 62% of the 1.75 MB app slot.
- **RAM:** 54 KB of static RAM used, 43%. While connected, about 86 KB is free, 80 KB at the
  lowest. Cells, Battery, Settings, Propane and Level are built only while open (about
  15 KB each). The log prints free memory and the reading once a minute.
- **Partitions:** still the default two app slots, so saved settings survive every flash.
  If it ever outgrows one slot, a single bigger slot is possible, but that new partition
  table wipes the saved battery, propane sensor and level setting once.
- **Chip:** built for ESP32 revision 3.1 or later (this board's). An older board would
  need `minimum_chip_revision` removed.

## Limits worth knowing

- **One connection at a time.** While the display is connected, the battery's app
  can't connect. Use **Settings > Phone app > Pause 5 min**; the display lets go and
  reconnects by itself after 5 minutes.
- **One battery.** The address is changed at runtime (no rebuild needed), but the
  display connects to one at a time. Showing two would need a second
  `ble_client` and decoder for that brand, and RAM on this board (no PSRAM)
  is the limit.
- **Read-only.** There are no charge, discharge or balancer switches in this build.
- **If you turn discharge off in the app, the display goes dark**, because it runs
  from the same battery. It comes back when discharge is on again (or a charger is
  feeding the system and the BMS allows it).
- **No clock.** The display is offline, so there's no time of day anywhere.
