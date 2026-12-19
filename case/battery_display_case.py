"""
Wall case for the camper battery display (Freenove ESP32 Display 4.0", E32R40T board).

Landscape, about 22 mm deep. The 12 V to USB-C converter lives in the wall; only the
USB-C cable comes through, from a 2" hole behind the board.

Two printed parts:
  * shell      front bezel and walls; the board screws onto four bosses inside it. Its end
               walls have 45 degree lips at the back, against the wall, open at the top.
  * backplate  a flat plate screwed to the wall. Its two short ends are bevelled 45 degrees
               (a dovetail), wider at the front than at the wall. A pilot hole in its
               bottom edge takes the one screw that holds the shell up.
Hang the shell: line it up below the plate and slide it straight up (there's a panel right
above it on the wall). The lips run behind the bevelled ends and hold it to the wall; its
bottom wall comes to rest under the plate's bottom edge. One small screw up through the
bottom wall into the plate's edge keeps it from sliding back down.
To flash new firmware: take out the screw and slide the shell down and off.

Coordinates: X = width (left to right as you face the screen), Y = up, Z = depth
(Z = 0 is the front face, +Z toward the wall).

Run `python3 battery_display_case.py` (needs `pip install cadquery`). It writes 3MF files
ready for Bambu Studio, already in print orientation and centred at X128 Y128, plus a preview.
Every size is a named number below.
"""
import os
import cadquery as cq

OUT = os.path.dirname(os.path.abspath(__file__))

# ---------------------------------------------------------------- the board (lcdwiki / Freenove E32R40T drawing)
PCB_W, PCB_H, PCB_T = 111.11, 60.88, 1.60
HOLE_DX, HOLE_DY = 104.11, 53.28       # M3 hole spacing (holes are Ø3.2, pad Ø5.6)
STACK_FRONT = 4.05                     # glass + tape + touch panel, in front of the PCB
BACK_PARTS = 5.09                      # tallest part on the back of the PCB
BOARD_THICK = 13.0                     # whole board, glass to the top of the level sensor taped on its back (measured)
AA_W, AA_H = 83.52, 55.68              # visible pixels
AA_SHIFT = 2.935                       # pixels sit this far off the board centre, AWAY from the USB end (seen on the first print)
USB_W = 9.5                            # USB-C receptacle is centred on a short end, on the back of the board

# ---------------------------------------------------------------- case
FRONT_T = 2.0          # bezel thickness
WALL = 2.2             # side walls
END_CLR = 1.0          # clearance at the plain short end (LCD flex may wrap the edge)
SIDE_CLR = 0.4         # clearance at the long edges
USB_BAY = 16.0         # room past the USB end for the right-angle (left/right) USB-C plug body
PLUG_BODY = 7.0        # right-angle plug body behind the board (EST); its cable bends back into the wall hole
PLUG_Y = 20.0          # plug envelope height inside the case (EST, generous), centred on the board
I2C_BAY = 3.5          # room past each long edge: the I2C plug sticks out 2 mm on one (measured) + 1.5 to spare; the same on the other keeps the screen centred
I2C_FROM_END = 16.0    # that socket's centre, in from the board's plain (non-USB) end (from Freenove's picture)
I2C_PLUG = (16.0, 2.0, 6.0)   # plug envelope: along the edge, out past it (measured), behind the board (EST)
PLATE_T = 4.0          # wall plate
BACK_CLR = 3.0         # past the sensor, to the plate: wiggle room for tape, wires and sag
CASE_DEPTH = 22.1      # front face to wall (was 28.1 with the converter inside)
REAR_CAVITY = CASE_DEPTH - 7.75 - PLATE_T       # board back to the plate front (7.75 = bezel, glass, gap, PCB)
R_OUT = 5.0            # corner radius seen from the front
EDGE_CHAMFER = 1.2     # front edge chamfer (prints clean face-down)
BOSS_D, BOSS_PILOT, BOSS_DEPTH = 6.0, 2.5, 5.0   # board bosses for M3x6 self-tappers
BOSS_GAP = 0.10        # glass sits 0.1 mm clear of the bezel so screws can't press it
WIN_MARGIN_Y = 0.6
WIN_MARGIN_X = 0.8     # past the pixels at each end
WIN_R, WIN_CHAMFER = 1.0, 1.2

# dovetail slide: the plate's short ends are bevelled 45 degrees, the shell's lips match
CLR = 0.3              # gap on every sliding face

WALL_SCREW_D, WALL_CSK = 4.0, 8.4                # #6 / 3.5 mm countersunk wood screws
# the screw that holds the shell up: M2 x 8 self-tapper, up through the bottom wall into the
# plate's bottom edge (it only has to stop the shell sliding down). Nothing can stand out of
# the plate's front: the shell's top wall sweeps past it on the way up.
LOCK_X = 45.0                                     # from the board centre, toward the plain end
LOCK_PILOT, LOCK_CLEAR, LOCK_DEPTH = 1.6, 2.4, 6.0
WIRE_HOLE_D = 50.8     # 2" plate hole for the USB-C cable (drill the wall to match)
WIRE_X = -10.0         # its centre, from the board centre (+ is toward the USB end); matches a hole already drilled for an earlier plate
WIRE_Y = -1.0

# ---------------------------------------------------------------- derived
IN_H = PCB_H + 2 * SIDE_CLR + 2 * I2C_BAY
DEPTH = FRONT_T + STACK_FRONT + BOSS_GAP + PCB_T + REAR_CAVITY + PLATE_T
Z_PCB_FRONT = FRONT_T + STACK_FRONT + BOSS_GAP
Z_PCB_BACK = Z_PCB_FRONT + PCB_T
Z_PLATE = DEPTH - PLATE_T
WIN_W = AA_W + 2 * WIN_MARGIN_X
WIN_H = AA_H + 2 * WIN_MARGIN_Y
Z_SENSOR = FRONT_T + BOSS_GAP + BOARD_THICK  # top of the level sensor
assert abs(DEPTH - CASE_DEPTH) < 0.01
assert Z_SENSOR + BACK_CLR <= Z_PLATE + 0.01        # sensor clears the plate
assert Z_PCB_BACK + PLUG_BODY < Z_PLATE             # plug body stays in front of the plate (the shell slides down over it)



def layout(usb_side):
    """usb_side +1: USB-C end of the board on the right (seen from the front); -1: on the left."""
    in_x0 = -PCB_W / 2 - (USB_BAY if usb_side < 0 else END_CLR)
    in_x1 = PCB_W / 2 + (USB_BAY if usb_side > 0 else END_CLR)
    return in_x0, in_x1


def layout_y(usb_side):
    """Inside bottom and top: the same border on both long edges, so the board (and the
    screen) sit centred. The I2C plug uses the one on its edge. The board is centred on Y = 0."""
    y0 = -PCB_H / 2 - SIDE_CLR - I2C_BAY
    return y0, y0 + IN_H


def box(x0, x1, y0, y1, z0, z1):
    x0, x1 = sorted((x0, x1)); y0, y1 = sorted((y0, y1)); z0, z1 = sorted((z0, z1))
    return cq.Workplane("XY").box(x1 - x0, y1 - y0, z1 - z0, centered=False).translate((x0, y0, z0))


def rr_prism(w, h, r, z0, z1, cx=0.0, cy=0.0):
    return (cq.Workplane("XY").workplane(offset=z0).center(cx, cy).rect(w, h)
            .extrude(z1 - z0).edges("|Z").fillet(r))


def shell(usb_side):
    in_x0, in_x1 = layout(usb_side)
    in_w = in_x1 - in_x0
    cx = (in_x0 + in_x1) / 2
    in_y0, in_y1 = layout_y(usb_side)
    cy = (in_y0 + in_y1) / 2
    out_w, out_h = in_w + 2 * WALL, IN_H + 2 * WALL
    s = rr_prism(out_w, out_h, R_OUT, 0, DEPTH, cx=cx, cy=cy)
    s = s.faces("<Z").edges().chamfer(EDGE_CHAMFER)
    s = s.cut(rr_prism(in_w, IN_H, R_OUT - WALL, FRONT_T, DEPTH + 0.1, cx=cx, cy=cy))
    # window over the pixels (the board is centred on X = 0)
    wx = -usb_side * AA_SHIFT     # window centred on the pixels, not the board
    win = (cq.Workplane("XY").workplane(offset=-0.01).center(wx, 0).rect(WIN_W + 2 * WIN_CHAMFER, WIN_H + 2 * WIN_CHAMFER)
           .workplane(offset=WIN_CHAMFER).rect(WIN_W, WIN_H).loft())
    s = s.cut(win)
    s = s.cut(rr_prism(WIN_W, WIN_H, WIN_R, -0.1, FRONT_T + 0.1, cx=wx))
    # board bosses
    for sx in (-1, 1):
        for sy in (-1, 1):
            x, y = sx * HOLE_DX / 2, sy * HOLE_DY / 2
            boss = (cq.Workplane("XY").workplane(offset=FRONT_T - 0.01).center(x, y)
                    .circle(BOSS_D / 2).extrude(Z_PCB_FRONT - FRONT_T + 0.01))
            s = s.union(boss)
            s = s.cut(cq.Workplane("XY").workplane(offset=Z_PCB_FRONT - BOSS_DEPTH).center(x, y)
                      .circle(BOSS_PILOT / 2).extrude(BOSS_DEPTH + 0.1))
    # dovetail lips along the back of each end wall, then cut the path the plate takes (from
    # below the shell up to the top wall) with no clearance: the plate's own sets the fit.
    # What's left of each lip is a 45 degree wedge behind the plate's edge, against the wall.
    # The path also opens the bottom wall where the plate passes.
    outer = rr_prism(out_w, out_h, R_OUT, 0, DEPTH, cx=cx, cy=cy)
    for e, d in ((in_x1, 1), (in_x0, -1)):
        lip = box(e, e - d * (PLATE_T + 1.0), in_y0 - WALL, in_y1, Z_PLATE, DEPTH)
        s = s.union(lip.intersect(outer))
    s = s.cut(plate_prism(usb_side, 0.0, in_y0, in_y1 + WALL + 5))
    # clearance hole for the lock screw, up through the bottom wall
    bx, bz = lock_xz(usb_side)
    s = s.cut(cq.Workplane("XZ").workplane(offset=-(in_y0 + 0.1)).center(bx, bz)
              .circle(LOCK_CLEAR / 2).extrude(WALL + 1.2))
    return s


def lock_xz(usb_side):
    """Centre of the lock screw (x, z): toward the plain end, in the middle of the plate's
    thickness."""
    return -usb_side * LOCK_X, Z_PLATE + PLATE_T / 2




def plate_prism(usb_side, clr, y0, y1):
    """The plate's dovetail section (x, z), from y0 up to y1: full width at its front face,
    narrowing 45 degrees toward the wall. clr = 0 is the space the shell leaves for it; the
    plate itself is that moved in by clr square to each bevel."""
    in_x0, in_x1 = layout(usb_side)
    t, c = DEPTH - Z_PLATE, clr * 2 ** 0.5
    pts = [(in_x1 - c, Z_PLATE), (in_x1 - c - t, DEPTH), (in_x0 + c + t, DEPTH), (in_x0 + c, Z_PLATE)]
    w = cq.Workplane("XZ").polyline(pts).close().extrude(y1 - y0)   # XZ extrudes toward -Y
    bb = w.val().BoundingBox()
    return w.translate((0, y1 - bb.ymax, 0))


def backplate(usb_side):
    in_x0, in_x1 = layout(usb_side)
    cx = (in_x0 + in_x1) / 2
    in_y0, in_y1 = layout_y(usb_side)
    out_w, out_h = in_x1 - in_x0 + 2 * WALL, IN_H + 2 * WALL
    p = plate_prism(usb_side, CLR, in_y0, in_y1 + WALL)   # flush with the shell's top; its bottom edge rests on the bottom wall
    p = p.intersect(rr_prism(out_w - 2 * CLR, out_h - 2 * CLR, R_OUT - CLR, 0, DEPTH + 1, cx=cx, cy=(in_y0 + in_y1) / 2))
    # hole for the 12 V pair
    p = p.cut(cq.Workplane("XY").workplane(offset=Z_PLATE - 1).center(usb_side * WIRE_X, WIRE_Y)
              .circle(WIRE_HOLE_D / 2).extrude(PLATE_T + 2))
    # two countersunk wall screws (heads sit in the plate's front face)
    for wx in wall_screws_x(usb_side):
        p = p.cut(cq.Workplane("XY").workplane(offset=Z_PLATE - 1).center(wx, 0).circle(WALL_SCREW_D / 2).extrude(PLATE_T + 2))
        p = p.cut(cq.Workplane("XY").workplane(offset=Z_PLATE - 0.01).center(wx, 0).circle(WALL_CSK / 2)
                  .workplane(offset=(WALL_CSK - WALL_SCREW_D) / 2).circle(WALL_SCREW_D / 2).loft())
    # pilot for the lock screw, up into the bottom edge
    bx, bz = lock_xz(usb_side)
    p = p.cut(cq.Workplane("XZ").workplane(offset=-(in_y0 - 0.1)).center(bx, bz)
              .circle(LOCK_PILOT / 2).extrude(-LOCK_DEPTH))
    return p


def wall_screws_x(usb_side):
    return (-usb_side * 45.0, usb_side * 36.0)


def board(usb_side):
    """A block model of the board and plug, for the preview and interference checks."""
    pcb = (cq.Workplane("XY").workplane(offset=Z_PCB_FRONT).rect(PCB_W, PCB_H).extrude(PCB_T)
           .edges("|Z").fillet(3.5))
    glass = box(-94.57 / 2, 94.57 / 2, -PCB_H / 2, PCB_H / 2, FRONT_T + BOSS_GAP, Z_PCB_FRONT)
    parts = box(-PCB_W / 2 + 6, PCB_W / 2 - 6, -PCB_H / 2 + 6, PCB_H / 2 - 6, Z_PCB_BACK, Z_SENSOR)  # parts + sensor, all as tall as the sensor
    # right-angle (left/right) USB-C plug: body past the board end; its cable runs along the edge to the wall hole
    ex = usb_side * PCB_W / 2
    plug = box(ex, ex + usb_side * 12.0, -PLUG_Y / 2, PLUG_Y / 2, Z_PCB_BACK - 2.0, Z_PCB_BACK + PLUG_BODY)
    # I2C plug, in from the side on the long edge, and its wires bending back behind the board
    ix, ey = -usb_side * (PCB_W / 2 - I2C_FROM_END), usb_side * PCB_H / 2
    i2c = box(ix - I2C_PLUG[0] / 2, ix + I2C_PLUG[0] / 2, ey - usb_side * 6.0, ey + usb_side * I2C_PLUG[1],
              Z_PCB_FRONT, Z_PCB_BACK + I2C_PLUG[2])
    return pcb.union(glass).union(parts).union(plug).union(i2c)


def place(shape, flip=False):
    """Print orientation, centred on the Bambu plate (X128 Y128), resting on Z = 0."""
    sh = shape.val() if isinstance(shape, cq.Workplane) else shape
    if flip:
        sh = sh.rotate(cq.Vector(0, 0, 0), cq.Vector(1, 0, 0), 180)
    bb = sh.BoundingBox()
    return sh.translate(cq.Vector(128 - (bb.xmin + bb.xmax) / 2, 128 - (bb.ymin + bb.ymax) / 2, -bb.zmin))


def export(usb_side, tag):
    s, p = shell(usb_side), backplate(usb_side)
    fit = s.intersect(box(-200, 200, -200, 200, -1, Z_PCB_FRONT + 1.5))
    os.makedirs(os.path.join(OUT, "stl"), exist_ok=True)
    for name, part, flip in (("shell", s, False), ("backplate", p, True), ("fit_test", fit, False)):
        w = cq.Workplane().add(place(part, flip=flip))
        cq.exporters.export(w, os.path.join(OUT, f"{name}_{tag}.3mf"))
        cq.exporters.export(w, os.path.join(OUT, "stl", f"{name}_{tag}.stl"), tolerance=0.02, angularTolerance=0.1)
    return s, p


def usb_side_note():
    in_x0, in_x1 = layout(1)
    return (f"centre {in_x1 + WALL - WIRE_X:.1f} mm in from the USB-end outside edge, "
            f"{WIRE_Y - layout_y(1)[0] + WALL:.1f} mm up from the bottom outside edge (USB right; "
            f"{WIRE_Y - layout_y(-1)[0] + WALL:.1f} for USB left)")


def overlap(a, b):
    i = a.intersect(b)
    return round(sum(v.Volume() for v in i.solids().vals()), 3)


def check(usb_side):
    """Interference checks with the shell home, and the whole slide up from below the
    plate. The board and plug move with the shell."""
    s, p, b = shell(usb_side), backplate(usb_side), board(usb_side)
    inside = b
    out = {"inside_hits_shell_mm3": overlap(inside, s), "inside_hits_plate_mm3": overlap(inside, p),
           "shell_hits_plate_mm3": overlap(s, p)}
    sb = s.union(inside)
    out["sliding_hits_plate_mm3"] = max(overlap(sb.translate((0, -t, 0)), p) for t in (0.5, 2, 5, 10, 15, 22, 30, 38, 45, 52, 60, 68, 75, 80))
    out["lips_hold_mm3"] = overlap(s.translate((0, 0, -1.0)), p)
    return out


if __name__ == "__main__":
    in_x0, in_x1 = layout(1)
    out_x1 = in_x1 + WALL
    print(f"outside: {in_x1 - in_x0 + 2 * WALL:.1f} wide x {IN_H + 2 * WALL:.1f} tall x {DEPTH:.1f} deep (mm)")
    print(f"power cord hole: {WIRE_HOLE_D} mm, {usb_side_note()}")
    for side, tag in ((1, "usb_right"), (-1, "usb_left")):
        export(side, tag)
        print(tag, check(side))
    # preview: shell, plate and board in place, seen from behind and from the front
    s, p, b = shell(1), backplate(1), board(1)
    cq.exporters.export(s.union(p).union(b), os.path.join(OUT, "assembly_usb_right.step"))
    print("wrote 3MF + STEP to", OUT)
