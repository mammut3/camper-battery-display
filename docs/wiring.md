# Power wiring

The display runs on 5 V USB-C. A small 12 V to USB-C converter sits in the wall behind the
case, so only its USB-C cable comes out, through the 2" hole behind the plate.

```
House 12 V (+) ── 2 A blade fuse ── converter IN+     converter USB-C ── 90° left/right USB-C ── display
House 12 V (−) ─────────────────── converter IN−
```

- Fuse within a few inches of where you tap the 12 V circuit (an inline ATC/ATM
  holder with a 2 A fuse).
- 18 AWG for the 12 V run is plenty; the display draws under 0.5 A at 5 V.
- Use a converter that's rated for vehicle 12–24 V input (it'll see 14.6 V while
  charging and spikes from the alternator).
- The USB-C cable comes through a 2" (51 mm) hole behind the wall plate, and runs along
  the bottom edge behind the board to the plug.
- The USB-C plug must be **right-angle, left/right (90° sideways)** at the display end, so
  its cable runs flat along the board's short edge. A straight or up/down plug won't fit
  the 22 mm case. If the converter's own cable isn't angled that way, add a short
  left/right 90° USB-C adapter or extension.
- Leave enough slack on the USB lead to pull the display off the wall plate, unplug
  it, and plug in a laptop for updates.

## Converter picks

| Converter | Input | Output | Size | Notes |
| --- | --- | --- | --- | --- |
| Envistia Mall F23J5V3A1S-C | 8–23 V | 5 V 3 A, USB-C plug on a 30 cm cable | 46 x 27 x 14 mm | Potted, IP68. Small enough to drop through the hole. Recommended. |
| Grid Connect GC-PS-24V5V-USBC | 12/24 V | 5 V 3 A, USB-C on 1.2 m cable | 46 x 32 x 18 mm | −40 to 80 °C. Long cable to coil in the wall. |
| CPT 400503 style, "Right Angle Type-C" (DIANN, YIPIN HEXHA, Konnected) | 8–23 V | 5 V 3 A, right-angle USB-C plug on about a 35 cm, 24 AWG cable | 46 x 27 x 14 mm, ears on the ends | Plug is already angled, so no adapter if it angles the right way (see below). 24 AWG is fine at under 0.5 A. |
| Generic IP67 12/24 V to 5 V 3 A Type-C (uxcell and similar) | 12/24 V | 5 V 3 A | about 45 x 30 x 15 mm | Cheapest; check the listing says USB-C *plug* and 5 V, not 9/12 V PD. |

Any of these needs a short left/right 90° USB-C adapter unless its plug is already angled that way.

### Using a converter with a built-in right-angle plug

- **Where it goes:** in the wall, behind the plate. Only its USB-C cable comes out.
- **Which way the plug turns:** the cable has to leave the plug sideways, along the
  screen's short edge, parallel to the plug's flat face. That kind is called left/right
  angled. An up/down plug points the cable at the wall and needs about 15 mm behind the
  board, which the 22 mm case doesn't have. Use a straight plug with a left/right 90°
  adapter in that case.
- **Size of the plug head:** the case leaves room for a head that sticks out up to about
  14 mm past the edge of the board and is up to 12 mm wide. Most molded right-angle USB-C
  heads are about that size, but measure yours. If it's bigger, the case's USB bay
  (`USB_BAY` in case/battery_display_case.py) can be made longer.

## Parts for the power

| Qty | Part |
| --- | --- |
| 1 | 12 V to 5 V USB-C converter (above) |
| 1 | Short left/right 90° USB-C adapter, or a cable with that plug |
| 1 | Inline ATC/ATM fuse holder, 18 AWG, with a 2 A fuse |
| — | 18 AWG two-conductor wire, crimp butt splices or Wago connectors |

The full parts list is in [hardware.md](hardware.md).
