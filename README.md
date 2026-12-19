# Camper battery display

A wall-mounted touch screen for a camper. It shows the LiFePO4 battery at a glance, plus
propane and how level the camper is.

It runs [ESPHome](https://esphome.io) on a Freenove ESP32 Display 4.0" and reads the
battery's JBD BMS over Bluetooth. It doesn't need Home Assistant, the cloud or WiFi. It
only reads, so nothing on it can switch the BMS.

| Main screen | Cells | Level |
| --- | --- | --- |
| ![Main screen](tests/sim/shots/20_demo_on_battery.png) | ![Cells](tests/sim/shots/06_details_cells.png) | ![Level](tests/sim/shots/67_level_tilted.png) |

The screenshots come from the simulator, which runs the real UI code on a PC.

## What it shows

- **Main screen:** a ring fills with the charge. Time left, watts, amps and the last 2 hours
  of power sit beside it, and a pulse runs around the ring, faster the more power is moving.
- **Time left:** counts down to your low-charge warning (then the red one, then empty),
  from your average power over the last 15 minutes. **Settings > Time left** changes that
  window, up to 2 hours, or to what you're using right now.
- **Charging:** the ring turns blue and violet, and time to full leads.
- **Full:** a green ring.
- **Warnings:** an amber or red bar, ring and pulsing frame, with what's wrong in plain
  words (low charge, uneven cells, too hot or cold).
- **No connection:** its own screen after 30 seconds without the BMS.
- **Details:** tap anywhere for the **Cells**, **Battery** and **Settings** tabs. It goes back
  home on its own after 30 seconds.
- **Propane (optional):** one Mopeka Pro Check under a horizontal tank. A small level under
  the ring, its own tab and low warnings. See [docs/propane.md](docs/propane.md).
- **Level (optional):** with an MPU6050 taped behind the board, a **Level** tab shows how
  many inches to raise each side, with a bubble for each direction. See
  [docs/level.md](docs/level.md).
- **Picking the battery:** on first boot it scans for JBD BMSes. Tap one, check the live
  reading, then tap Save. Nothing to type into the config.
- **Phone app:** the BMS takes one Bluetooth connection at a time. **Settings > Phone app**
  pauses the display for 5 minutes so the battery's app can connect.
- **Demo:** a pretend battery you drive from the screen, for showing it off or testing
  without a BMS.

## Hardware

- Freenove ESP32 Display 4.0" (ESP32, ST7796 480x320, resistive touch)
- A battery with a Bluetooth **JBD** BMS (built and tested on a DP04S007, 4S 200 A)
- Optional: a GY-521 (MPU6050) module for the level, and a Mopeka Pro Check for propane
- A 12 V to 5 V USB-C converter, fuse and wire
- A 3D-printed PETG case that slides onto a wall plate

The full parts list, pins and level-sensor wiring are in
[docs/hardware.md](docs/hardware.md).

## Getting started

1. [docs/hardware.md](docs/hardware.md): parts, pins, wiring the level sensor
2. [docs/setup.md](docs/setup.md): install ESPHome, flash over USB, pick your battery
3. [docs/bench-checklist.md](docs/bench-checklist.md): what to check before it goes on the wall
4. [docs/wiring.md](docs/wiring.md): 12 V power
5. [case/README.md](case/README.md): print and mount the case
6. [docs/level.md](docs/level.md) and [docs/propane.md](docs/propane.md): the optional sensors

## Folders

| Folder | What's in it |
| --- | --- |
| `firmware/` | ESPHome config, the BMS (`bms/`), the propane sensor (`propane.yaml`), the UI and logic (`include/`), the MPU6050 driver (`components/`), fonts |
| `tests/` | Unit tests for the logic, a propane decoder test, and a simulator that runs the real UI on a PC ([docs/testing.md](docs/testing.md)) |
| `case/` | The printable case (3MF and STL), its CadQuery source and a preview |
| `docs/` | Hardware, setup, wiring, level, propane, testing and the bench checklist |

## Status

Checked on real hardware with a JBD battery, a Mopeka Pro Check and a GY-521 level sensor.
Only JBD is built in. JK and Daly support was taken out to free flash; how to add one back
is in [docs/setup.md](docs/setup.md#4-which-bms-this-works-with).

MIT licensed ([LICENSE](LICENSE)), including the case files. Third-party parts are listed in
[NOTICE.md](NOTICE.md).
