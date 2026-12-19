# Propane sensor

**Working on the real tank** (December 2026): set to match the Mopeka app's own settings
(horizontal, 7.9" inside diameter, max fill 100%), so the two read the same. Still to check from the
[checklist](#when-the-sensor-arrives): the warnings, and the percent as the tank empties.

Works with one Mopeka Pro Check (the bottom-up kind) under a 20 lb horizontal tank.

## Using it

1. **Settings > Propane** lists the sensors nearby, strongest first. The name ends in the
   last six characters of its address, the same ones Mopeka's app shows.
2. Tap one to see a live reading, then **Save**.

After that, **Settings > Propane** has:

- **Show propane:** off removes the level, the tab and the warnings, and the display stops
  listening. The sensor and its limits stay saved.
- **Low propane:** the amber and red limits, 25% and 10% to start with.
- **Sensor:** pick another one, or **Forget** it.

After 10 minutes without a good reading, the Propane tab says so. That's never an alarm, so
**a low warning goes away if the sensor goes quiet.** The tab still shows the last level.

## Tank size: needs your measurement

Set these at the top of `firmware/battery-display.yaml`, then flash:

| Setting | Now | What it is |
| --- | --- | --- |
| `tank_diameter_mm` | 201 | Inside diameter, 7.9" as set in the Mopeka app |
| `tank_empty_mm` | 0 | Sensor height that should read 0% |
| `tank_full_mm` | 201 | Sensor height that reads 100%: the top of the tank, like the app's max fill 100%. 0 means 80% of the tank, the legal fill |

The percent is worked out from the volume of a cylinder on its side, because the middle
holds far more than the top or bottom. Its rounded ends are ignored, which can put it off
by a percent or two.

The sensor may struggle with very shallow liquid. If it stops reading before the tank is
empty, set `tank_empty_mm` to the lowest height it reads well.

## Checking it without a sensor

- **Demo:** tap the DEMO tag and pick Propane, Propane low, Propane very low, No propane
  data or Propane off.
- **On the display:** `esphome run propane-fake-test.yaml` is the normal display plus a
  made-up sensor that goes through every state. It saves nothing. Flash
  `battery-display.yaml` again afterwards.
- **On a PC:** see [testing.md](testing.md).

## When the sensor arrives

- [ ] Measure the tank's inside diameter, set `tank_diameter_mm`, and flash.
- [ ] The sensor shows up in **Settings > Propane** while the battery is connected.
- [ ] The last six characters of its name match the sensor.
- [ ] The preview shows a level and "Good" or "Fair" read quality.
- [ ] The height matches Mopeka's app within a few mm.
- [ ] After **Save**, the level shows under the battery ring. Restart: it comes back by itself.
- [ ] The percent makes sense against a known fill, by weight or just after a refill. If
      not, adjust `tank_empty_mm` and `tank_full_mm`.
- [ ] Tank temp and sensor battery look right.
- [ ] Raise the low limit above the current level: the amber warning appears. Put it back.
- [ ] Turn **Show propane** off: the level, tab and warning go away. Turn it on: they come
      back without picking again.
- [ ] Take the sensor off the tank for 10 minutes: "No propane reading" on the tab, and no alarm.
- [ ] Drive with it: the level stays steady while the propane sloshes.
- [ ] After a day, the battery is still connected and the log shows steady free memory.
