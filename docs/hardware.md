# Hardware

Everything that goes into the display, how it connects, and the pins the firmware uses.

## Parts list

| Qty | Part | Notes |
| --- | --- | --- |
| 1 | Freenove ESP32 Display 4.0" (FNK0103S, board E32R40T) | ESP32-WROOM-32E, ST7796 480x320 IPS, XPT2046 resistive touch, no PSRAM |
| 1 | MPU6050 module, such as a GY-521 | Optional: only for the Level tab. Clone chips are fine (see below) |
| 1 | 4-pin 1.25 mm JST pigtail | Optional: to plug the level sensor into the board's I2C socket |
| 1 | 12 V to 5 V USB-C converter, rated for 12–24 V vehicle input | Lives in the wall. Picks in [wiring.md](wiring.md) |
| 1 | 90° **left/right** USB-C plug, adapter or cable | The cable must run flat along the board's short edge |
| 1 | Inline ATC/ATM fuse holder with a 2 A fuse, 18 AWG wire | On the 12 V side |
| 4 | M3 x 6 mm self-tapping screws | Board to the case |
| 1 | M2 x 8 mm self-tapping screw | Holds the case up on its wall plate |
| 2 | #6 or 3.5 mm countersunk wood screws | Wall plate to the wall, with anchors if there's no stud |
| — | PETG filament | For the printed case ([case/README.md](../case/README.md)) |

Plus, already in the camper:

- A LiFePO4 battery with a **JBD** BMS that has Bluetooth (the display reads it, nothing more).
  It was built and tested on a JBD DP04S007 (4S, 200 A).
- Optional: a **Mopeka Pro Check** propane sensor under a horizontal tank ([propane.md](propane.md)).

## The board

- **Freenove ESP32 Display 4.0"**: the screen, touch panel and an ESP32 on one board.
  ESP32 rev 3.1, 4 MB flash, 520 KB RAM, no PSRAM.
- It's powered and flashed through its **USB-C** socket, which sits on one short end, on the
  back of the board.
- The firmware turns the panel to landscape (480 wide, 320 tall).

### Pins the firmware uses

| What | Pins |
| --- | --- |
| Display (ST7796, SPI) | CLK GPIO14, MOSI GPIO13, MISO GPIO12, CS GPIO15, DC GPIO2 |
| Backlight (PWM) | GPIO27 |
| Touch (XPT2046, same SPI bus) | CS GPIO33, IRQ GPIO36 |
| I2C port (level sensor) | SDA GPIO32, SCL GPIO25 |
| Bluetooth | built in: the battery's BMS and the propane sensor |

Nothing else on the board is used. The config is in
[firmware/battery-display.yaml](../firmware/battery-display.yaml).

## Level sensor (MPU6050)

Optional. With it plugged in, a Level tab appears. Without it, the tab stays hidden and
everything else works the same. How to use it is in [level.md](level.md).

### Module

- Any **MPU6050** breakout. The cheap blue **GY-521** is the usual one.
- Many GY-521s sold now carry a clone chip that answers with ID **0x74** instead of 0x68.
  ESPHome's own driver refuses it, so `firmware/components/mpu6050` is a copy of that
  driver with 0x74 allowed. Nothing else is different.
- It runs from the board's 3.3 V. The module's address must be **0x68** (its AD0 pin
  left unconnected or tied to ground, the default).

### Wiring

The board's I2C socket is a 4-pin 1.25 mm JST, near the ESP32 module. Its pins, as printed
on the board:

| Board pin | Signal | GY-521 pad |
| --- | --- | --- |
| GND | ground | GND |
| IO25 | SCL | SCL |
| IO32 | SDA | SDA |
| 3.3V | power | VCC |

**Join the wires by name, not by position.** Most modules and their cables use a
different order (G, V, SDA, SCL), so a cable that's pin-for-pin on both ends swaps power
and a signal.

The simplest way: solder a 1.25 mm JST pigtail straight to the GY-521's pads (no header
pins), and plug it into the board.

### Mounting

- Tape the module flat to the **back of the display board** with thin, firm double-sided
  tape, clear of the USB plug.
- **Chip side toward the wall**, with the **X** arrow printed on the module pointing **up**
  as you look at the screen (its Y arrow then points to the screen's right). That's what the
  firmware expects. Turned the other way (X to the screen's right), set `level_right_axis`
  to `"1, 0, 0"` and `level_up_axis` to `"0, -1, 0"` in the YAML.
- With the module on, the whole board measured **13 mm** thick, glass to the top of the
  sensor. The case leaves 3 mm behind that.
- The I2C plug goes into the socket from the side and sticks out 2 mm past the board's
  edge. The case has a 3.5 mm border there.
- It doesn't have to be straight: **Settings > Set level** takes out any tilt once it's on
  the wall. If you mount it turned another way, change `level_right_axis` and
  `level_up_axis` in the YAML.

### Check it works

Plug the board into a computer and run `esphome logs battery-display.yaml`. A good sensor
logs `Level sensor answering`. If it logs `mpu6050 ... Communication failed`, check the
wiring order first.

## Power

The display draws under 0.5 A at 5 V. A small 12 V to 5 V USB-C converter sits in the wall
behind the case, fused on the 12 V side. Only its USB-C cable comes out, through a 2" hole
behind the wall plate. Details, converter picks and the plug type are in
[wiring.md](wiring.md).

## Case

A 3D-printed PETG case, 132.5 x 73.1 x 22.1 mm. It slides up onto a plate screwed to the
wall, and one small screw from below holds it there. Files and print settings are in
[case/README.md](../case/README.md).
