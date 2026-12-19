# Bench checklist

Run through this on the bench before the display goes on the wall.

## Screen and touch

- [ ] Picture is right way up in landscape. If upside down: in the YAML set both
      display `mirror_x` and `mirror_y` to true, and flip both touchscreen mirrors.
- [ ] In Demo > Charging the ring is blue, not orange. If orange: `color_order: rgb`.
- [ ] Background is black, not white. If white: `invert_colors: true`.
- [ ] Tap each corner and the middle; the tap lands where you touched. If off, adjust
      the touchscreen `calibration` numbers (watch the log for raw values).
- [ ] Backlight dims after the dim delay and the first tap only wakes it.

## Battery picker

- [ ] First boot with nothing saved opens **Pick your battery**.
- [ ] Your BMS shows in the list (Smart BMS app closed).
- [ ] Tapping it shows a live reading that matches the app.
- [ ] **Save** goes to the main screen; restart the board and it reconnects by itself.
- [ ] **Settings > Battery > Forget** (two taps) clears it; restart goes back to the picker.

## Live readings

- [ ] Percent, volts, amps, watts and temperature match the app.
- [ ] Cells tab shows every cell; high, low and delta match the app.
- [ ] With a charger on, the Charging screen appears with time to full.
- [ ] With the charger off and a load on, the On battery screen shows time left.
- [ ] Turn the BMS off or walk out of range: **No connection** after about 30 seconds,
      and it comes back on its own.

- [ ] Set the low charge limit above the current charge: the amber warning appears. Put it back.

## Propane

- [ ] Not possible until there's a sensor. See the list in [propane.md](propane.md).

## Level sensor

- [ ] The boot log says `Level sensor answering`, and a **Level** tab shows.
- [ ] Unplug it and restart: no Level tab, everything else normal.
- [ ] With **Screen faces** on Rear, lift the right end of the board: side to side says
      "Raise driver side" and its bubble moves right.
- [ ] On the wall: **Set level** with the camper level, then a block under one side.
      See [level.md](level.md#setting-it-up).

## Phone app pause

- [ ] **Settings > Phone app > Pause 5 min**: the app can connect within the 5 minutes.
- [ ] After the countdown, the display reconnects (close the app first).

## Demo

- [ ] **Demo** on the picker starts demo with the **DEMO** tag showing.
- [ ] Each scenario from the DEMO tag shows the matching screen and colors.
- [ ] Nothing changes by itself over a minute or two.
- [ ] Restart: demo is off.

## Settings

- [ ] Change each setting with − and +; restart; it kept the value.
- [ ] °F / °C switch changes the temperature everywhere.
- [ ] Details goes back home after the return time.

## Fit and power

- [ ] Which end the USB-C sits on with the screen upright: pick `usb_right` or
      `usb_left` case files to match.
- [ ] Print the fit test first; the board's screen lines up with the window.
- [ ] The shell slides up onto the plate with the board, sensor and USB plug in, and the
      M2 screw from below holds it.
- [ ] Runs from the 12 V converter with no flicker or resets.
- [ ] After a few hours, the log shows no low-memory warnings.
