"""Ve anh xem truoc out/preview.png: lap rap, tach roi, mat cat doc, nhin tu tren."""
from pathlib import Path
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np
from mpl_toolkits.mplot3d.art3d import Poly3DCollection
from build123d import Align, Box, Pos
import enclosure as e


def tris(shape):
    out = []
    for s in shape.solids():
        v, f = s.tessellate(0.05, 0.3)
        if f:
            out.append(np.array([(p.X, p.Y, p.Z) for p in v])[np.array(f)])
    return np.concatenate(out)


def shaded(shape, color, alpha=1.0):
    t = tris(shape)
    n = np.cross(t[:, 1] - t[:, 0], t[:, 2] - t[:, 0])
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-9
    shade = 0.45 + 0.55 * np.abs(n @ np.array([0.3, -0.5, 0.8]))
    rgb = np.array(matplotlib.colors.to_rgb(color))
    return t, np.c_[np.outer(shade, rgb), np.full(len(t), alpha)]


def cut(shape):
    """Bo nua y<0 de nhin mat cat doc qua tam."""
    half = Pos(0, -50, -20) * Box(200, 50, 100, align=(Align.CENTER, Align.MIN, Align.MIN))
    return shape - half


base, lid, disp, esp = e.make_base(), e.make_lid(), e.make_display(), e.make_esp32()
C = {"base": "#2b6cb0", "lid": "#e0a030", "disp": "#2f9e44", "esp": "#c92a2a"}

fig = plt.figure(figsize=(16, 12))
views = [
    ("Lap rap", 28, -55, [(base, "base"), (disp, "disp"), (esp, "esp"), (lid, "lid")]),
    ("Tach roi", 24, -55, [(base, "base"), (esp, "esp"), (Pos(0, 0, 14) * disp, "disp"),
                           (Pos(0, 0, 30) * lid, "lid")]),
    ("Mat cat doc (cat qua tam, nhin ngang)", 2, -90,
     [(cut(base), "base"), (cut(disp), "disp"), (cut(esp), "esp"), (cut(lid), "lid")]),
    ("Nhin tu tren, bo nap (xanh la = man hinh, do = ESP32 ben duoi)", 89.9, -90,
     [(base, "base"), (esp, "esp"), (disp, "disp")]),
]
for i, (title, elev, azim, parts) in enumerate(views):
    ax = fig.add_subplot(2, 2, i + 1, projection="3d")
    # Gop tat ca tam giac vao 1 collection de matplotlib sap xep do sau dung
    ts, cs = zip(*[shaded(sh, C[k], 0.35 if (i == 3 and k == "disp") else 1.0) for sh, k in parts])
    ax.add_collection3d(Poly3DCollection(np.concatenate(ts), facecolors=np.concatenate(cs),
                                         edgecolors="none"))
    ax.set_xlim(-30, 30); ax.set_ylim(-30, 30); ax.set_zlim(-12, 48)
    ax.set_box_aspect((1, 1, 1)); ax.view_init(elev, azim); ax.set_axis_off(); ax.set_title(title)
fig.tight_layout()
out = Path(__file__).parent / "out" / "preview.png"
fig.savefig(out, dpi=100)
print(out)
