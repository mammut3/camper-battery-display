# Tests

Three kinds of tests run on a PC, with no board needed.

## Logic tests

`firmware/include/bms_logic.h` holds everything that decides what to show: screen
choice (charging, full, on battery, resting, no connection), time left and time to
full, warnings and their levels, settings and their limits, dimming and auto-return
timers, the Bluetooth pause, the battery picker list, saved-battery storage, telling
the BMS brands apart, the charge ring and power history, the demo scenarios, the propane
tank maths, and the level maths (tilt, inches to raise, feet and inches, too steep). It has
no ESPHome or LVGL in it.

```
make -C tests
```

59 tests, 2619 checks.

## UI simulator

`tests/sim/` builds the real `bms_ui.h` against LVGL 9 on the PC, with a fake flash,
fake clock and fake touch. It plays through the whole flow and checks each step:
first boot opens the picker, picking and saving, reboot keeps the battery, no
connection after 30 seconds, tabs, editing settings (and that they survive a reboot),
auto-return, dimming (first tap only wakes), the phone-app pause, warnings, forgetting
the battery, demo mode with every scenario, no auto-cycling, demo off after reboot, the
propane picker and tab, and the Level tab (Set level, Screen faces, which way each bubble
moves, a shaking reading refused, feet and inches, too steep, all five tabs fitting).
It also saves a screenshot of each screen to `tests/sim/shots/`.

```
git clone --depth 1 -b v9.6.0 https://github.com/lvgl/lvgl /tmp/lvgl
make -C tests/sim run          # LVGL=/path/to/lvgl if it's elsewhere
```

522 checks, including that the fonts have every character shown. It builds with AddressSanitizer and UBSan.

## Propane sensor

`tests/mopeka/` sends fake sensor packets through ESPHome's own Bluetooth parser and Mopeka
decoder, then through the tank formula. Point it at the folder ESPHome is installed in:

```
make -C tests/mopeka ESPHOME=~/esphome-venv/lib/python3.13/site-packages
```

1118 checks.

## On the board

The things a PC can't check (colors, touch calibration, real Bluetooth, the real level
sensor, RAM) are in
[bench-checklist.md](bench-checklist.md).
