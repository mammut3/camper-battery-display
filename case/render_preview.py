"""Draws preview.png (shaded views of the case) with matplotlib. Run after battery_display_case.py."""
import numpy as np, matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
import battery_display_case as c
import cadquery as cq

def tris(wp, tol=0.2):
    v, f = wp.val().tessellate(tol, 0.3)
    V = np.array([(p.x, p.y, p.z) for p in v]); return V[np.array(f)]

def draw(ax, parts, elev, azim, title):
    light = np.array([0.3, 0.8, -0.6]); light /= np.linalg.norm(light)
    allv = []
    for T, col in parts:
        n = np.cross(T[:, 1] - T[:, 0], T[:, 2] - T[:, 0]); n /= (np.linalg.norm(n, axis=1)[:, None] + 1e-9)
        shade = 0.45 + 0.55 * np.clip(np.abs(n @ light), 0, 1)
        cols = np.clip(np.array(col)[None, :] * shade[:, None], 0, 1)
        # matplotlib: X right, Y = depth, Z = up
        TT = T[:, :, [0, 2, 1]]
        ax.add_collection3d(Poly3DCollection(TT, facecolors=cols, edgecolors="none"))
        allv.append(TT.reshape(-1, 3))
    A = np.vstack(allv); mn, mx = A.min(0), A.max(0); ctr = (mn + mx) / 2; r = (mx - mn).max() / 2
    ax.set_xlim(ctr[0] - r, ctr[0] + r); ax.set_ylim(ctr[1] - r, ctr[1] + r); ax.set_zlim(ctr[2] - r, ctr[2] + r)
    ax.view_init(elev=elev, azim=azim); ax.set_axis_off(); ax.set_title(title, fontsize=10)
    ax.set_box_aspect((1, 1, 1))

s, p, b = c.shell(1), c.backplate(1), c.board(1)
S, P, B = tris(s), tris(p), tris(b)
fig = plt.figure(figsize=(12, 8), dpi=110)
draw(fig.add_subplot(2, 2, 1, projection="3d"), [(S, (0.25, 0.27, 0.3))], 15, -70, "Shell, from the front")
draw(fig.add_subplot(2, 2, 2, projection="3d"), [(S, (0.25, 0.27, 0.3))], 35, 120, "Shell from behind: bosses, slide channels in the end walls, USB-C bay (right end)")
draw(fig.add_subplot(2, 2, 3, projection="3d"), [(P, (0.75, 0.6, 0.3))], 20, -60, "Wall plate: rails on both short ends, slot for the lead")
ax = fig.add_subplot(2, 2, 4)
for part, col in ((s, "#3a3f46"), (p, "#c09a4c"), (b, "#2f9a66")):
    sec = part.intersect(c.box(40, 80, 19.95, 20.05, -10, 60))
    for e in sec.edges().vals():
        pts = np.array([(v.x, v.z) for v in [e.positionAt(t) for t in np.linspace(0, 1, 12)]])
        ax.plot(pts[:, 0], pts[:, 1], color=col, lw=1.2)
ax.set_aspect("equal"); ax.invert_yaxis(); ax.set_xlabel("mm across (USB end on the right)"); ax.set_ylabel("depth from the front face (mm), wall at the bottom")
ax.set_title("Cut across the USB end: the shell's lip (grey) holds the plate's rail (gold)", fontsize=9)
plt.tight_layout(); plt.savefig("preview.png")
