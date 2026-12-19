# Third-party parts and licenses

- **esphome-jbd-bms** by syssi (Apache License 2.0). Pulled at build time by ESPHome from
  GitHub at a pinned commit; not copied into this repo. https://github.com/syssi
- **Inter** typeface by The Inter Project Authors (SIL Open Font License 1.1).
  The font files in `firmware/fonts/` are unmodified; the license is in
  `firmware/fonts/OFL.txt`. ESPHome subsets them at build time.
- **LVGL** (MIT) and **ESPHome** (MIT/GPLv3 parts, including the Mopeka decoder) are used as build tools and
  libraries. The host simulator in `tests/sim/` builds against a separate LVGL checkout.
- **`firmware/components/mpu6050/`** is a copy of ESPHome's `mpu6050` component with one
  change: it also accepts chip ID 0x74 (clone MPU6050s). Like ESPHome's other C++ code, it is
  under the **GNU GPL v3**, not this repo's MIT license. Its Python part (`__init__.py`,
  `sensor.py`) is under ESPHome's MIT license. https://github.com/esphome/esphome
- **Everything else** (the UI, logic, tests, docs and the 3D-printed case) was made for this
  project and is under the MIT license in [LICENSE](LICENSE).
