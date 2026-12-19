# Level

A **Level** tab shows how many inches to raise the low wheels, side to side and front to
back, with a bubble for each direction. It reads an MPU6050 accelerometer taped to the
back of the display board.

**Status:** working on real hardware with a GY-521 (clone chip). Not used to level on a
trip yet.

![Level tab](../tests/sim/shots/67_level_tilted.png)

## Parts, wiring and mounting

See [hardware.md](hardware.md#level-sensor-mpu6050): which module, which wire goes to
which pin, and how it's taped to the board. In short:

- A GY-521 (MPU6050) on the board's I2C socket: GND, IO25 (SCL), IO32 (SDA), 3.3V.
  **Join the wires by name**, not by position.
- Taped to the back of the display board, chip toward the wall, X arrow pointing up.

## Setting it up

Do this once the display is on the wall:

1. With the sensor plugged in, a **Level** tab appears beside the others.
2. **Settings** (page 2) > **Screen faces**: tap until it says which way the screen faces,
   meaning where you stand to read it. On the front wall, read while looking forward,
   that's **Rear**. This tells it which side is the driver's.
3. Park the camper dead level (check with a bubble level). Then **Settings > Set level**,
   and confirm. It waits for a steady reading, so nothing should be moving.
4. Check it: put a block under one side. The screen should say to raise the other side.

Set level and Screen faces are saved and kept through restarts and updates. Run Set level
again if the display is ever moved.

## Reading the screen

Each direction has its own panel:

- **The number:** inches to raise the low wheels, rounded to a whole inch. From 12 inches
  it shows feet and inches, like `1' 6"`. Off level by less than half an inch still
  shows `1`, never `0` next to "Raise...".
- **The words:** which side or end to raise ("Raise driver side", "Raise back"), or
  **Level**.
- **The angle:** degrees off level, under the words.
- **The bubble:** side to side is a horizontal tube (driver left, passenger right), front
  to back a vertical one (front at the top). The bubble floats to the high end and reaches
  it at 3°. Inside the green band is level.
- **Level:** within 0.3° the number, words and bubble turn green.
- **Too steep:** past 10° the number shows `--` and the words say **Too steep**. That's
  already 12 in of blocks side to side.

The Level tab doesn't dim or go home on its own, so you can watch it while you level.

## Inches to raise

Inches = the distance between the wheels that pivot × the slope: the rear track width for
side to side, the wheelbase for front to back. The defaults are for a 3/4-ton crew-cab
pickup with the short bed, from published figures: 68.3 in track, 158.9 in wheelbase.

Change `truck_track_in` and `truck_wheelbase_in` at the top of
`firmware/battery-display.yaml` for your truck or trailer, then flash:

- **Track:** tyre centre to tyre centre across the back.
- **Wheelbase:** front axle to rear axle. For a trailer, the hitch to the axle.

## If something's off

- **No Level tab:** the sensor isn't answering. See the check in
  [hardware.md](hardware.md#check-it-works).
- **"Raise driver side" when the driver side is high:** check **Screen faces** first. If
  that's right, the module is turned: flip the sign in `level_right_axis`.
- **Side to side and front to back swapped** (tipping it left and right moves Front to back):
  the module is turned 90° from what the YAML says. Swap the two settings to the other pair
  given in the YAML comment, flash, and run Set level again.
- **"Not set yet: Settings > Set level":** Set level hasn't been done on this board.
