# Third-party parts and licenses

- **esphome-jbd-bms** by syssi (Apache License 2.0). Pulled at build time by ESPHome from
  GitHub at a pinned commit; not copied into this repo. https://github.com/syssi
- **Inter** typeface by The Inter Project Authors (SIL Open Font License 1.1).
  The font files in `firmware/fonts/` are unmodified; the license is in
  `firmware/fonts/OFL.txt`. ESPHome subsets them at build time.
- **LVGL** (MIT) and **ESPHome** (MIT/GPLv3 parts, including the Mopeka decoder) are used as build tools and
  libraries; neither is copied here. The host simulator in `tests/sim/` builds
  against a separate LVGL checkout.
- **The 3D-printed case** was made for this project.
