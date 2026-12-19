# Wall case

A landscape case that slides up onto a wall plate. The 12 V to USB-C converter lives in
the wall; only the USB-C cable comes out, through a 2" hole behind the board.

![preview](preview.png)

- **Outside size:** 132.5 wide x 73.1 tall x 22.1 deep (about 7/8"), plate included. Behind the
  board it leaves 3 mm past the level sensor (whole board 13 mm thick) for tape, wires and sag.
- **Centred screen:** a 3.5 mm border along both long edges. The level sensor's I2C plug
  sticks out 2 mm past the board's edge into one of them; the other matches it.
- **Two printed parts:**
  - **Shell:** front bezel and walls. The board screws to four bosses inside it.
  - **Wall plate:** a flat plate screwed to the wall. Its two short ends are bevelled 45°
    (a dovetail), wider at the front than at the wall.
- **How it hangs:** the shell's end walls have matching 45° lips at the back, open at the
  top. Line the shell up below the plate and slide it straight up (it goes on from below, so
  a panel right above it is no problem). The lips run behind the plate's bevelled ends, so it
  can't pull off the wall, and the plate's bottom edge comes to rest on the shell's bottom
  wall. One M2 screw up through the bottom wall into the plate's edge stops it sliding down.

## Which files to print

The board's USB-C socket is on one short end. Which end lands on the right with the
screen upright depends on how the panel is mounted, so there are two sets of files:

| If the USB-C is on the... | Print |
| --- | --- |
| right end (facing the screen) | `shell_usb_right`, `backplate_usb_right` |
| left end | `shell_usb_left`, `backplate_usb_left` |

Each comes as `.3mf` here and `.stl` in `stl/`. The shell and plate are a matched pair:
print both from the same version.

Check on the bench with the picture the right way up (docs/bench-checklist.md).

**Print the fit test first** (`fit_test_usb_*.3mf`). It's just the front of the shell with
the bosses, so it prints quickly. Screw the board in and check that the screen sits square in the window and the
holes line up.

`assembly_usb_right.step` is the whole assembly for checking in CAD. Edit sizes in
`battery_display_case.py` and run `python3 battery_display_case.py` (needs
`pip install cadquery`, Python 3.12 or older) to regenerate everything. It also checks that
the board, shell and plate don't overlap, that the shell (with the board, sensor and plug)
slides up over the plate the whole way without touching it, and that the lips stop it
pulling off the wall.

## Printing (PETG; settings from a Bambu X1C)

- Files are already in print orientation and centred on the plate. Open them in Bambu
  Studio as they are.
- Shell prints face down, so the front is smooth and flat. Wall plate prints wall side down.
- 0.2 mm layers, 3 walls, 15% infill. No supports needed.
- Generic PETG or Bambu PETG HF profile. A textured PEI plate gives the front a nice finish.

## Hardware

| Qty | Part | Where |
| --- | --- | --- |
| 4 | M3 x 6 mm self-tapping screws | board to the shell's bosses |
| 1 | M2 x 8 mm self-tapping screw | up through the shell's bottom wall into the plate, holds the shell up |
| 2 | #6 or 3.5 mm countersunk wood screws | plate to the wall (use anchors if there's no stud) |
| 1 | 90° **left/right** USB-C plug or adapter | at the board; its cable runs along the board's short edge, flat. A straight or up/down plug won't fit |

## Mounting

1. Hold the plate where you want the display, level it, and mark both screw holes and the
   2" cord hole. Leave room below the plate: the shell goes on from underneath.
2. Cut a **2" (51 mm)** hole on the cord mark (a hole saw) and bring the USB-C cable from the
   converter in the wall through it. Screw the plate to the wall.
3. Plug the left/right 90° USB-C into the board so its cable runs down the board's short
   edge, then along the bottom edge behind the board (about 10 mm deep there) to the hole.
   Leave enough slack in the wall to slide the shell off.
4. Slide the shell straight up over the plate, then put the M2 screw in from below.

**Updating firmware:** take out the screw underneath, slide the shell down and off, unplug
the USB-C and plug in your laptop.

## Assumptions to check

- The board numbers come from Freenove's own drawing (E32R40T). The pixels sit about
  2.9 mm off the board centre, away from the USB end (the first print showed a blank strip
  at the USB end). The window is centred on the pixels with 0.8 mm to spare at each end.
- The USB-C socket is centred on the short end, on the back of the board. The case
  leaves a 16 mm bay past that end for the right-angle plug.
- The left/right 90° USB-C plug sticks out no more than 7 mm behind the board (estimated),
  so it clears the plate as the shell slides on. An up/down plug points its cable at the
  wall and needs about 15 mm behind the board, which this case doesn't have.
- The board with the level sensor taped on is 13 mm thick. If yours is thicker, raise
  `BOARD_THICK` and `CASE_DEPTH` in `battery_display_case.py`.
