"""Objets que Luca prend en main pendant les missions (plateau du prologue...).

  python tools/objets.py

Ecrit assets/models/objets/<nom>.mdl (partie opaque) et <nom>_verre.mdl (verre, dessine transparent).
Repere : x a droite, y vers l'avant, h en haut ; origine au centre du dessous de l'objet.
"""
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import details  # noqa: E402
from citymesh import Mesh, circle, local  # noqa: E402

F0 = local(0, 0, 1, 0)
OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "models" / "objets"
SILVER = (0.78, 0.78, 0.80)


def rounded_rect(w, d, r, n=4):
    ring = []
    for cu, cv, start in ((w / 2 - r, -d / 2 + r, -90), (w / 2 - r, d / 2 - r, 0), (-w / 2 + r, d / 2 - r, 90), (-w / 2 + r, -d / 2 + r, 180)):
        for k in range(n):
            t = math.radians(start + 90 * k / (n - 1))
            ring.append((cu + r * math.cos(t), cv + r * math.sin(t)))
    return ring


def wine_glass(solid, glass, x, y, wine):
    glass.prism(circle(x, y, 0.034, 10), 0.012, 0.016, "carglass", (0.85, 0.88, 0.9))
    details.tube(glass, (x, y, 0.016), (x, y, 0.09), 0.005, "carglass", (0.85, 0.88, 0.9), 5)
    glass.rounded = True
    glass.prism(circle(x, y, 0.022, 10), 0.09, 0.11, "carglass", (0.85, 0.88, 0.9), taper=1.7, cap=False)
    glass.prism(circle(x, y, 0.037, 10), 0.11, 0.19, "carglass", (0.85, 0.88, 0.9), taper=0.9, cap=False)
    glass.rounded = False
    if wine:
        solid.rounded = True
        solid.prism(circle(x, y, 0.030, 10), 0.105, 0.135, "fabric", wine, taper=1.15)
        solid.rounded = False


def tray():
    solid, glass = Mesh(), Mesh()
    w, d = 0.56, 0.38
    solid.rounded = True
    solid.prism(rounded_rect(w, d, 0.06, 5), 0.0, 0.012, "bronze", SILVER)  # fond
    outer = rounded_rect(w, d, 0.06, 5)
    inner = rounded_rect(w - 0.02, d - 0.02, 0.05, 5)
    for a, b, c, e in zip(outer, outer[1:] + outer[:1], inner[1:] + inner[:1], inner):  # rebord
        solid.face([(*a, 0.0), (*b, 0.0), (*b, 0.035), (*a, 0.035)], "bronze", SILVER)
        solid.face([(*e, 0.035), (*c, 0.035), (*c, 0.012), (*e, 0.012)], "bronze", SILVER)
        solid.face([(*a, 0.035), (*b, 0.035), (*c, 0.035), (*e, 0.035)], "bronze", (0.85, 0.85, 0.86))
    solid.rounded = False
    for s in (-1, 1):  # anses
        x = s * (w / 2 + 0.02)
        details.tube(solid, (s * w / 2 - s * 0.005, -0.06, 0.03), (x, -0.05, 0.045), 0.007, "bronze", SILVER, 6)
        details.tube(solid, (x, -0.05, 0.045), (x, 0.05, 0.045), 0.007, "bronze", SILVER, 6)
        details.tube(solid, (x, 0.05, 0.045), (s * w / 2 - s * 0.005, 0.06, 0.03), 0.007, "bronze", SILVER, 6)
    # bouteille de vin
    bx, by = -0.16, 0.06
    glass.rounded = True
    glass.prism(circle(bx, by, 0.038, 12), 0.012, 0.21, "carglass", (0.10, 0.22, 0.10))
    glass.prism(circle(bx, by, 0.038, 12), 0.21, 0.25, "carglass", (0.10, 0.22, 0.10), taper=0.42, cap=False)
    glass.prism(circle(bx, by, 0.016, 10), 0.25, 0.33, "carglass", (0.10, 0.22, 0.10), cap=False)
    glass.rounded = False
    solid.rounded = True
    solid.prism(circle(bx, by, 0.0395, 12), 0.07, 0.15, "fabric", (0.90, 0.85, 0.72))  # etiquette
    solid.prism(circle(bx, by, 0.0175, 10), 0.30, 0.34, "fabric", (0.45, 0.06, 0.08))  # capsule
    solid.prism(circle(bx, by, 0.034, 12), 0.013, 0.19, "fabric", (0.18, 0.03, 0.05))  # le vin
    solid.rounded = False
    for x, y in ((0.02, 0.09), (0.14, 0.08), (0.03, -0.08), (0.16, -0.07)):
        wine_glass(solid, glass, x, y, None)
    # serviette pliee et coupelle d'olives
    solid.box(F0, -0.24, -0.08, -0.15, -0.04, 0.012, 0.022, "fabric", (0.93, 0.91, 0.86), bottom=True)
    solid.rounded = True
    solid.prism(circle(-0.04, -0.10, 0.05, 12), 0.012, 0.04, "trim", (0.96, 0.95, 0.92), taper=1.3)
    solid.rounded = False
    for k in range(6):
        t = 2 * math.pi * k / 6
        x, y = -0.04 + 0.025 * math.cos(t), -0.10 + 0.025 * math.sin(t)
        solid.prism(circle(x, y, 0.011, 6), 0.035, 0.05, "clay", (0.30, 0.36, 0.12), taper=0.4)
    OUT.mkdir(parents=True, exist_ok=True)
    print("plateau", solid.write(OUT / "plateau.mdl"), "verre", glass.write(OUT / "plateau_verre.mdl"))


if __name__ == "__main__":
    tray()
