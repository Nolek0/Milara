"""La Villa Ferrante, d'apres le dossier de niveau de Yrn (parcelle 58 x 50 m, villa 32 x 16 m, trois niveaux).

Les cotes sont celles du dossier : x vers la droite, y vers le haut, z vers la rue. X() et Y() passent dans le repere des lieux.
"""
import math
import random

import numpy as np

import details
import villa_vie
from citymesh import Mesh, circle

E = 0.12  # le sol de la maison, un rien au-dessus de la cour
STONE, STONE_D = ("stone", (0.92, 0.93, 0.98)), ("stone", (0.66, 0.65, 0.66))
PLASTER, WOOD, MARBLE = (0.86, 0.80, 0.68), (0.46, 0.30, 0.21), (0.92, 0.90, 0.86)
IRON, BRASS, SHUTTER = (0.09, 0.10, 0.11), (0.80, 0.58, 0.22), (0.17, 0.23, 0.18)
VELVET, LINEN = (0.38, 0.07, 0.11), (0.90, 0.87, 0.80)


def X(x):
    return x - 1.0


def Y(z):
    return -z - 3.0


def villa(p):
    def box(x1, x2, y1, y2, z1, z2, what, tint, solid=True):
        x1, x2 = sorted((x1, x2))
        z1, z2 = sorted((z1, z2))
        p.simple(X((x1 + x2) / 2), Y((z1 + z2) / 2), y1 + E, x2 - x1, z2 - z1, y2 - y1, what, tint, solid=solid)

    def column(x, z, r, y1, y2, layer, tint, solid=True, sides=16, taper=1.0):
        m = Mesh()
        m.rounded = True
        m.prism(circle(0, 0, r, sides), 0, y2 - y1, layer, tint, taper=taper)
        p.put(m, X(x), Y(z), y1 + E, 0, (r * 0.8, r * 0.8, y2 - y1) if solid else None)

    def wall(way, f, a1, a2, y0, h, openings=(), ext=STONE, t=0.3):
        """openings : (centre, largeur, bas, haut, genre)."""
        cuts = [(c - w / 2 - a1, c + w / 2 - a1, low, high, kind) for c, w, low, high, kind in openings]
        line = (X(a1), Y(f), X(a2), Y(f)) if way == "x" else (X(f), Y(a1), X(f), Y(a2))
        p.wall(*line, y0 + E, h, cuts, t, ext)

    def door(c, w, h=2.8):
        return (c, w, 0.0, h, "porte")

    def window(c, w=1.3, low=0.8, high=3.2):
        return (c, w, low, high, "fenetre")

    def floor(x1, x2, z1, z2, layer, tint, up=0.0):
        p.quad(p.shell, [(X(x1), Y(z2), up), (X(x2), Y(z2), up), (X(x2), Y(z1), up), (X(x1), Y(z1), up)], layer, tint)

    def dress(face, a, f, y, w=1.3, h=2.4, blind=False):
        """Volets, appui et linteau d'une fenetre ; blind : fenetre peinte, sans piece derriere."""
        n = {"s": (0, 1), "n": (0, -1), "e": (1, 0), "w": (-1, 0)}[face]
        flat = face in "sn"

        def slab(u1, u2, y1, y2, d1, d2, layer, tint):
            if flat:
                box(u1, u2, y1, y2, f + n[1] * d1, f + n[1] * d2, layer, tint, False)
            else:
                box(f + n[0] * d1, f + n[0] * d2, y1, y2, u1, u2, layer, tint, False)

        if blind:
            slab(a - w / 2, a + w / 2, y - h / 2, y + h / 2, 0.15, 0.18, "carglass", (0.8, 0.8, 0.8))
            for k in (-w / 6, w / 6):
                slab(a + k - 0.025, a + k + 0.025, y - h / 2, y + h / 2, 0.18, 0.20, "leather", (0.82, 0.78, 0.70))
            slab(a - w / 2, a + w / 2, y - 0.03, y + 0.03, 0.18, 0.20, "leather", (0.82, 0.78, 0.70))
        for s in (-1, 1):
            c = a + s * (w / 2 + w / 4 + 0.06)
            slab(c - w / 4, c + w / 4, y - h / 2, y + h / 2, 0.16, 0.22, "shutter", SHUTTER)
        slab(a - w / 2 - 0.15, a + w / 2 + 0.15, y - h / 2 - 0.15, y - h / 2, 0.14, 0.34, *STONE_D)
        slab(a - w / 2 - 0.2, a + w / 2 + 0.2, y + h / 2, y + h / 2 + 0.3, 0.14, 0.30, *STONE_D)

    # ------------------------------------------------------------ sous-sol
    p.cellars = [(X(-5.35), Y(-1.65), X(25.35), Y(-10.35))]
    dark = dict(amb=0.22)
    bricks = ("brick", (0.80, 0.68, 0.60))
    low, deep = -4.0 + E, 3.75
    stair_b, stair_g = (X(12.4), Y(-3.0), X(14.0), Y(-8.5)), (X(23.2), Y(-2.0), X(24.7), Y(-7.5))
    p.room("cave", X(-5), Y(-2), X(12), Y(-10), low, deep, ("cobble", (0.72, 0.66, 0.60)), bricks, bricks, lamps=[(X(-2), Y(-6)), (X(3), Y(-6)), (X(8), Y(-6))], **dark)
    p.room("bas_couloir", X(12), Y(-2), X(16), Y(-10), low, deep, ("concrete", (0.7, 0.68, 0.66)), bricks, ("concrete", (0.6, 0.58, 0.56)), lamps=[(X(15), Y(-6))], hole_up=stair_b, **dark)
    p.room("chaufferie", X(16), Y(-2), X(25), Y(-10), low, deep, ("concrete", (0.62, 0.60, 0.58)), ("concrete", (0.72, 0.70, 0.68)), ("concrete", (0.6, 0.58, 0.56)),
           lamps=[(X(19), Y(-6))], hole_up=stair_g, **dark)
    for way, f, a1, a2, holes in (("x", -10, -5.15, 25.15, ()), ("x", -2, -5.15, 25.15, ()), ("z", -5, -10, -2, ()), ("z", 25, -10, -2, ()),
                                  ("z", 12, -10, -2, (door(-9.2, 1.4, 2.4),)), ("z", 16, -10, -2, (door(-5, 1.4, 2.4),))):
        wall(way, f, a1, a2, -4.0, 3.95, holes, bricks)
    # ------------------------------------------------------------ rez-de-chaussee
    up = 3.86
    tone = dict(amb=0.24)
    oak = ("wood", (0.95, 0.90, 0.84))
    tiles = ("pavement", (0.95, 0.93, 0.90))
    cream = ("plaster", (0.95, 0.93, 0.88))
    p.room("hall", X(-5), Y(6), X(5), Y(-4), E, 7.75, ("marble", MARBLE), ("plaster", (0.90, 0.84, 0.70)), cream,
           lamps=[(X(-3.6), Y(1)), (X(3.6), Y(1)), (X(0), Y(4.3)), (X(-3.6), Y(-3)), (X(3.6), Y(-3))], amb=0.34)
    p.room("loggia", X(-5), Y(-4), X(5), Y(-10), E, up, ("marble", (0.88, 0.86, 0.80)), ("plaster", (0.90, 0.84, 0.70)), cream, **tone)
    p.room("salon", X(-16), Y(6), X(-5), Y(-2), E, up, oak, ("plaster", (0.60, 0.28, 0.24)), cream, **tone)
    p.room("salle_a_manger", X(-16), Y(-2), X(-5), Y(-10), E, up, oak, ("plaster", (0.36, 0.44, 0.36)), cream, **tone)
    p.room("cuisine", X(5), Y(-2), X(12), Y(-10), E, up, tiles, ("plaster", (0.93, 0.91, 0.85)), cream, tone=(0.96, 0.97, 1.0), amb=0.30)
    p.room("office", X(12), Y(-2), X(16), Y(-10), E, up, tiles, ("plaster", (0.80, 0.78, 0.70)), cream, hole=stair_b, **tone)
    p.room("couloir", X(5), Y(0), X(16), Y(-2), E, up, tiles, ("plaster", (0.88, 0.82, 0.70)), cream, **tone)
    p.room("bureau", X(5), Y(6), X(16), Y(0), E, up, ("wood", (0.72, 0.62, 0.54)), ("wood", (0.58, 0.44, 0.34)), cream, **tone)
    p.room("garage", X(16), Y(6), X(25), Y(-8), E, 4.1, ("concrete", (0.42, 0.41, 0.40)), ("concrete", (0.55, 0.53, 0.50)), ("concrete", (0.60, 0.58, 0.56)), tone=(0.95, 0.97, 1.0),
           hole=stair_g, amb=0.26)
    p.room("palier", X(-5), Y(-4), X(5), Y(-6), 4.4 + E, 3.35, oak, ("plaster", (0.90, 0.84, 0.70)), cream, lamps=[(X(-2.5), Y(-5)), (X(2.5), Y(-5))], amb=0.3)
    # etage : deux chambres, la salle de bains, le billard
    p.room("chambre_sofia", X(-16), Y(6), X(-5), Y(-2), 4.4 + E, 3.35, oak, ("plaster", (0.93, 0.86, 0.84)), cream, lamps=[(X(-12), Y(2)), (X(-8), Y(2))], amb=0.3)
    p.room("salle_de_bains", X(-16), Y(-2), X(-5), Y(-10), 4.4 + E, 3.35, ("marble", (0.94, 0.93, 0.91)), ("plaster", (0.82, 0.90, 0.92)), cream, lamps=[(X(-12), Y(-6)), (X(-8), Y(-6))], tone=(0.97, 0.98, 1.0), amb=0.32)
    p.room("chambre_don", X(5), Y(6), X(16), Y(-2), 4.4 + E, 3.35, oak, ("plaster", (0.62, 0.52, 0.40)), cream, lamps=[(X(8.5), Y(2)), (X(12.5), Y(2))], amb=0.28)
    p.room("billard", X(5), Y(-2), X(16), Y(-10), 4.4 + E, 3.35, ("wood", (0.72, 0.62, 0.54)), ("plaster", (0.30, 0.38, 0.32)), cream, lamps=[(X(7), Y(-4)), (X(14), Y(-8))], amb=0.26)
    # murs exterieurs
    south = [window(x) for x in (-13, -8, 8, 13)]
    north = [window(x, 1.2) for x in (-14, -7, 7.5, 10)]
    wall("x", 6, -16.15, 16.15, 0, 4.0, south + [door(0, 2.4, 3.2)])
    wall("x", -10, -16.15, 16.15, 0, 4.0, north + [door(-10.5, 2.0), door(0, 3.0, 3.0)])
    wall("z", -16, -10, 6, 0, 4.0, [window(z, 1.3) for z in (4.6, -0.4, -4, -8)])
    wall("z", 16, -10, 6, 0, 4.0, [door(-1, 1.6)])
    # cloisons
    inner = ("plaster", PLASTER)
    wall("z", -5, -10, 6, 0, 4.0, [door(-7, 1.6), door(2, 2.4, 3.2)], inner)
    wall("x", -2, -16, -5, 0, 4.0, [door(-10.5, 2.4, 3.0)], inner)
    wall("x", -4, -5, 5, 0, 4.0, [door(-3.5, 2.0, 3.4), door(3.5, 2.0, 3.4)], inner)
    wall("z", 5, -10, 6, 0, 4.0, [door(-7, 1.4), door(-1, 1.6), door(3, 1.6)], inner)
    wall("x", -2, 5, 16, 0, 4.0, [door(8.5, 1.4), door(15.0, 1.4)], inner)
    wall("x", 0, 5, 16, 0, 4.0, [door(10, 1.4)], inner)
    wall("z", 12, -10, -2, 0, 4.0, [door(-9.25, 1.4)], inner)
    # garage
    wall("x", 6, 16, 25.15, 0, 4.3, [door(19.7, 5.8, 3.2)])
    wall("x", -8, 16, 25.15, 0, 4.3)
    wall("z", 25, -8, 6, 0, 4.3, [window(z, 1.2, 1.9, 3.3) for z in (-4, 2)])
    box(16, 25.3, 4.3, 4.6, -8.15, 6.15, "concrete", (0.62, 0.59, 0.55))
    for a in ((16, 25.3, 5.85, 6.15), (25, 25.3, -8.15, 6.15), (16, 25.3, -8.15, -7.85)):
        box(a[0], a[1], 4.6, 5.3, a[2], a[3], *STONE)
    # ------------------------------------------------------------ etage : facade, galerie
    up_s = (window(0, 1.8, 0.6, 3.4),) + tuple(window(x, 1.3, 1.0, 3.4) for x in (-13, -8, 8, 13))
    up_n = tuple(window(x, 1.2, 1.0, 3.4) for x in (-14, -7, 7.5, 10))
    up_w = tuple(window(z, 1.3, 1.0, 3.4) for z in (4.6, -0.4, -4, -8))
    up_e = tuple(window(z, 1.3, 1.0, 3.4) for z in (-6, 2))
    for way, f, a1, a2, holes in (("x", 6, -16.15, 16.15, up_s), ("x", -10, -16.15, 16.15, up_n), ("z", -16, -10, 6, up_w), ("z", 16, -10, 6, up_e)):
        wall(way, f, a1, a2, 4.0, 4.0, holes)
    wall("z", -5, -6, 6, 4.0, 3.95, (door(2, 1.4, 2.9), door(-5, 1.4, 2.9)), inner)
    wall("z", 5, -6, 6, 4.0, 3.95, (door(2, 1.4, 2.9), door(-5, 1.4, 2.9)), inner)
    wall("z", -5, -10, -6, 4.0, 3.95, (), inner)
    wall("z", 5, -10, -6, 4.0, 3.95, (), inner)
    wall("x", -2, -16, -5, 4.0, 3.95, (), inner)
    wall("x", -2, 5, 16, 4.0, 3.95, (), inner)
    wall("x", -6, -5, 5, 4.4, 3.5, (), inner)
    for x1, x2, z1, z2 in ((-5, -3, -3.5, 5.85), (3, 5, -3.5, 5.85), (-5, 5, -4.0, -3.5)):  # galerie autour du vide
        box(x1, x2, 4.0, 4.4, z1, z2, "wood", (0.85, 0.80, 0.74))
    for x1, x2, z1, z2 in ((-3.1, -2.9, -3.5, 5.85), (2.9, 3.1, -3.5, 5.85), (-3, -1.6, -3.6, -3.4), (1.6, 3, -3.6, -3.4)):
        box(x1, x2, 5.3, 5.4, z1, z2, "wood", WOOD, False)
        long_x = x2 - x1 > z2 - z1
        n = max(2, int((x2 - x1 if long_x else z2 - z1) / 0.28))
        for k in range(n + 1):
            u = k / n
            cx = x1 + (x2 - x1) * u if long_x else (x1 + x2) / 2
            cz = (z1 + z2) / 2 if long_x else z1 + (z2 - z1) * u
            box(cx - 0.04, cx + 0.04, 4.4, 5.3, cz - 0.04, cz + 0.04, "wood", WOOD, False)
        p.block(X(x1), min(Y(z1), Y(z2)), X(x2), max(Y(z1), Y(z2)), 4.4 + E, 5.4 + E)
    # habillage des facades
    for x in (-13, -8, 8, 13):
        dress("s", x, 6, 2.0)
        dress("s", x, 6, 6.2)
    for x in (-14, -7, 7.5, 10):
        dress("n", x, -10, 2.0, 1.2)
    for x in (-14, -7, 7.5, 10):
        dress("n", x, -10, 6.2, 1.2)
    for x in (0, 14.2):
        dress("n", x, -10, 6.2, 1.2, blind=True)
    for z in (4.6, -0.4, -4, -8):
        dress("w", z, -16, 2.0)
        dress("w", z, -16, 6.2)
    for z in (-6, 2):
        dress("e", z, 16, 6.2)
    dress("e", -2, 16, 6.4, blind=True)
    for z in (-4, 2):
        dress("e", z, 25, 2.6, 1.2, 1.4)
    for x, z in ((-16, 6), (16, 6), (-16, -10), (16, -10)):  # chaines d'angle
        for k in range(11):
            d = 0.34 if k % 2 else 0.26
            if x == 16 and k < 6:
                continue
            sx, sz = (1 if x > 0 else -1), (1 if z > 0 else -1)
            box(x + sx * 0.26, x - sx * d, k * 0.72, k * 0.72 + 0.66, z + sz * 0.13, z + sz * 0.26, *STONE_D, False)
            box(x + sx * 0.13, x + sx * 0.26, k * 0.72, k * 0.72 + 0.66, z + sz * 0.26, z - sz * d, *STONE_D, False)
    for x1, x2, z1, z2 in ((-16.3, -1.75, 6.05, 6.28), (1.75, 16.0, 6.05, 6.28), (-16.3, -11.6, -10.28, -10.05), (-9.4, -1.6, -10.28, -10.05), (1.6, 16.3, -10.28, -10.05), (-16.28, -16.05, -10.2, 6.2)):
        box(x1, x2, 0, 0.7, z1, z2, *STONE_D, False)
    for y1, y2, d, layer, tint in ((4.0, 4.4, 0.36, *STONE_D), (7.25, 7.75, 0.24, "clay", (0.75, 0.50, 0.38)), (8.0, 8.3, 0.28, *STONE_D), (8.3, 8.72, 0.70, *STONE_D)):
        for x1, x2, z1, z2 in ((-16 - d, 16 + d, 6 - 0.1, 6 + d), (-16 - d, 16 + d, -10 - d, -10 + 0.1), (-16 - d, -16 + 0.1, -10 - d, 6 + d), (16 - 0.1, 16 + d, -10 - d, 6 + d)):
            box(x1, x2, y1, y2, z1, z2, layer, tint, False)
    # toit d'ardoise et cheminees
    p.upper(X(-16.6), Y(6.6), X(16.6), Y(-10.6), 8.72 + E, 8.72 + E, (0.8, 0.8, 0.8), roof="slates", shade=(0.36, 0.37, 0.39), eave=0.15)
    box(-6.6, 6.6, 11.9, 12.1, -2.1, -1.9, "bronze", (0.35, 0.35, 0.36), False)
    for x, z in ((-9, -6), (9, 2)):
        box(x - 0.5, x + 0.5, 8.7, 12.8, z - 0.5, z + 0.5, *STONE_D, False)
        box(x - 0.62, x + 0.62, 12.8, 13.0, z - 0.62, z + 0.62, *STONE, False)
    # entree : perron, pilastres, marquise, balcon
    box(-2.2, 2.2, -E, 0.0, 6.15, 7.7, "marble", MARBLE)
    for s in (-1, 1):
        box(s * 1.75, s * 1.28, 0, 3.4, 6.1, 6.5, *STONE_D)
        box(s * 1.85, s * 1.18, 3.4, 3.65, 6.1, 6.6, *STONE, False)
    box(-2.2, 2.2, 4.1, 4.4, 6.1, 7.3, *STONE_D)
    box(-2.3, 2.3, 3.45, 3.6, 6.1, 7.9, "bronze", IRON, False)
    for x1, x2, z1, z2 in ((-2.2, 2.2, 7.2, 7.28), (-2.2, -2.12, 6.1, 7.28), (2.12, 2.2, 6.1, 7.28)):
        box(x1, x2, 5.3, 5.4, z1, z2, "bronze", IRON, False)
    for k in range(16):
        box(-2.2 + k * 0.29, -2.14 + k * 0.29, 4.4, 5.3, 7.22, 7.28, "bronze", IRON, False)
    # ------------------------------------------------------------ escaliers
    p.stairs(X(-1.5), X(1.5), Y(2.5), Y(-3.5), E, 4.4 + E, "marble", MARBLE, inside=True)
    for s in (-1, 1):  # rampes
        for k in range(17):
            z = 2.5 - 6.0 * (k + 0.5) / 17
            y = 4.4 * (k + 1) / 17
            box(s * 1.56 - 0.05, s * 1.56 + 0.05, y, y + 0.9, z - 0.05, z + 0.05, "marble", MARBLE, False)
        a, b = p.at(X(s * 1.56), Y(2.5), 1.12 + E), p.at(X(s * 1.56), Y(-3.5), 5.35 + E)
        details.tube(p.inside, a, b, 0.075, "wood", WOOD, 6)
    p.stairs(X(12.4), X(14.0), Y(-8.5), Y(-3.0), low, E, "stone", (0.72, 0.68, 0.62), inside=True)
    p.stairs(X(23.2), X(24.7), Y(-7.5), Y(-2.0), low, E, "concrete", (0.75, 0.74, 0.72), inside=True)
    for x1, x2, z1, z2 in ((14.0, 14.1, -8.6, -3.0), (12.3, 14.1, -8.6, -8.5), (23.1, 23.2, -7.6, -2.0), (23.1, 24.8, -7.6, -7.5)):
        box(x1, x2, 0.95, 1.02, z1, z2, "bronze", IRON, False)
        long_x = x2 - x1 > z2 - z1
        n = int((x2 - x1 if long_x else z2 - z1) / 0.22)
        for k in range(n + 1):
            u = k / max(n, 1)
            cx, cz = (x1 + (x2 - x1) * u, (z1 + z2) / 2) if long_x else ((x1 + x2) / 2, z1 + (z2 - z1) * u)
            box(cx - 0.04, cx + 0.04, 0, 0.95, cz - 0.04, cz + 0.04, "bronze", IRON, False)
        p.block(X(x1), min(Y(z1), Y(z2)), X(x2), max(Y(z1), Y(z2)), E, 1.05 + E)
    furniture(p, box, column)
    life = villa_vie.Life(p, X, Y, E)
    life.ground_floor()
    life.upstairs()
    outside(p, box, column, floor)
    for name, q in {"portail": (X(0), Y(19.5), 0), "entree": (X(0), Y(4.6), E), "salon": (X(-7.2), Y(2.0), E), "cuisine": (X(8.5), Y(-3.6), E), "plateau": (X(8.25), Y(-6.3), E),
                    "salle_a_manger": (X(-10.5), Y(-3.2), E), "bureau": (X(9.2), Y(1.6), E), "couloir": (X(9.0), Y(-0.5), E), "cave": (X(1.0), Y(-4.6), low), "garage": (X(19.5), Y(-4.2), E),
                    "sortie_garage": (X(19.7), Y(11.0), 0), "jardin": (X(4.0), Y(-16.0), 0), "coffre": (X(13.4), Y(5.2), E), "palier": (X(0), Y(-5.0), 4.4 + E),
                    "plateau_ilot": (X(8.25), Y(-6.3), 0.95 + E), "table": (X(-11.5), Y(-6.0), 0.78 + E),
                    "escalier_cave": (X(13.2), Y(-2.5), E), "bas_escalier_cave": (X(13.2), Y(-9.2), low),
                    "escalier_garage": (X(23.95), Y(-1.4), E), "bas_escalier_garage": (X(23.95), Y(-8.2), low)}.items():
        p.point(name, *q)


def furniture(p, box, column):
    def lustre(x, z, y, r, n, chain=1.0):
        m = Mesh()
        for k in range(20):
            a, b = 2 * math.pi * k / 20, 2 * math.pi * (k + 1) / 20
            details.tube(m, (r * math.cos(a), r * math.sin(a), 0), (r * math.cos(b), r * math.sin(b), 0), 0.035, "bronze", BRASS, 5)
        details.tube(m, (0, 0, 0), (0, 0, chain), 0.015, "bronze", BRASS, 4)
        for k in range(4):
            a = math.pi / 2 * k
            details.tube(m, (0, 0, 0.35), (r * math.cos(a), r * math.sin(a), 0), 0.015, "bronze", BRASS, 4)
        for k in range(n):
            a = 2 * math.pi * k / n
            m.prism(circle(r * math.cos(a), r * math.sin(a), 0.05, 6), 0.03, 0.17, "glow", (1.0, 0.86, 0.62))
        p.put(m, X(x), Y(z), y + E, 0)

    # damier du hall et de la loggia
    for i in range(8):
        for j in range(13):
            if (i + j) % 2 == 0:
                continue
            x1, z1 = -4.8 + i * 1.2, -9.8 + j * 1.2
            x2, z2 = min(x1 + 1.2, 4.85), min(z1 + 1.2, 5.85)
            room = p.room_at(X((x1 + x2) / 2), Y((z1 + z2) / 2), E + 0.2)
            p.quad(p.inside, [(X(x1), Y(z2), E + 0.006), (X(x2), Y(z2), E + 0.006), (X(x2), Y(z1), E + 0.006), (X(x1), Y(z1), E + 0.006)], "marble", (0.14, 0.14, 0.15), room)
    # hall
    for x, z in ((-3.4, 4.4), (3.4, 4.4), (-2.6, -2.3), (2.6, -2.3)):
        column(x, z, 0.35, 0, 4, "marble", MARBLE)
        for y1, y2 in ((0, 0.3), (3.7, 4.0)):
            box(x - 0.45, x + 0.45, y1, y2, z - 0.45, z + 0.45, *STONE_D, False)
    box(-4.85, -4.35, 0, 0.9, -2.6, -0.8, "wood", WOOD)
    p.plant(X(-4.4), Y(5.2), E)
    p.plant(X(4.4), Y(5.2), E)
    p.sofa(X(4.4), Y(1.0), E, math.pi, 1.4, VELVET)
    lustre(0, 4.3, 6.2, 0.9, 10, 1.6)
    p.painting(X(-4.82), Y(-0.2), E + 2.0, 1.6, 1.1, 0, 41)
    p.painting(X(4.82), Y(4.6), E + 2.0, 1.4, 1.6, math.pi, 42)
    # salon
    p.rug(X(-12), Y(2.0), E, 5.0, 4.4, (0.30, 0.07, 0.08))
    p.sofa(X(-12), Y(3.8), E, math.pi / 2, 2.6, VELVET)
    p.sofa(X(-12), Y(0.2), E, -math.pi / 2, 2.6, VELVET)
    p.table(X(-12), Y(2.0), E, 1.4, 1.0, h=0.42, layer="marble", tint=MARBLE)
    box(-16, -15.4, 0, 1.4, 1.0, 3.0, "marble", MARBLE)
    box(-15.42, -15.36, 0.1, 0.95, 1.4, 2.6, "leather", (0.02, 0.02, 0.02), False)
    box(-15.9, -15.3, 1.4, 1.5, 0.9, 3.1, *STONE_D, False)
    p.painting(X(-15.8), Y(2.0), E + 2.4, 1.8, 1.2, 0, 1)
    p.sofa(X(-14.6), Y(4.8), E, 0.0, 1.0, VELVET)
    p.sofa(X(-14.6), Y(-0.9), E, 0.0, 1.0, VELVET)
    p.cabinet(X(-11), Y(5.5), E, 3.0, 0.5, 1.0, math.pi / 2, doors=4)
    p.shelf(X(-6.2), Y(-1.7), E, 1.8, 0.35, 2.6, -math.pi / 2 + math.pi, "livres", 4)
    lustre(-11, 2, 3.0, 0.6, 8, 0.9)
    p.plant(X(-5.6), Y(5.3), E)
    # salle a manger
    p.rug(X(-10.5), Y(-6), E, 7.6, 3.8, (0.26, 0.06, 0.08))
    box(-13.6, -7.4, 0.72, 0.78, -6.8, -5.2, "fabric", LINEN)
    box(-13.6, -7.4, 0.50, 0.72, -6.82, -6.80, "fabric", LINEN, False)
    box(-13.6, -7.4, 0.50, 0.72, -5.20, -5.18, "fabric", LINEN, False)
    for x in (-12.8, -8.2):
        box(x - 0.5, x + 0.5, 0, 0.5, -6.4, -5.6, "wood", WOOD, False)
    p.block(X(-13.6), Y(-5.2), X(-7.4), Y(-6.8), E, 0.78 + E)
    for k, x in enumerate((-12.75, -11.25, -9.75, -8.25)):
        for z, yaw in ((-7.25, -math.pi / 2), (-4.75, math.pi / 2)):
            p.chair(X(x), Y(z), E, yaw, VELVET)
        for z in (-6.55, -5.45):  # couverts
            m = Mesh()
            m.prism(circle(0, 0, 0.14, 12), 0, 0.015, "trim", (0.96, 0.95, 0.92))
            p.put(m, X(x), Y(z), 0.78 + E)
            m = Mesh()
            m.prism(circle(0, 0, 0.035, 7), 0, 0.16, "carglass", (0.8, 0.85, 0.9), taper=1.4)
            p.put(m, X(x + 0.22), Y(z + (0.12 if z < -6 else -0.12)), 0.78 + E)
    p.chair(X(-14.1), Y(-6), E, 0.0, VELVET)
    p.chair(X(-6.9), Y(-6), E, math.pi, VELVET)
    for x in (-12.5, -10.5, -8.5):  # chandeliers
        m = Mesh()
        m.prism(circle(0, 0, 0.08, 8), 0, 0.03, "bronze", BRASS)
        details.tube(m, (0, 0, 0.03), (0, 0, 0.24), 0.02, "bronze", BRASS)
        details.tube(m, (-0.25, 0, 0.2), (0.25, 0, 0.2), 0.014, "bronze", BRASS, 4)
        for d in (-0.25, 0, 0.25):
            m.prism(circle(d, 0, 0.02, 6), 0.2, 0.36, "fabric", LINEN)
            m.prism(circle(d, 0, 0.018, 5), 0.36, 0.41, "glow", (1.0, 0.78, 0.42), taper=0.3)
        p.put(m, X(x), Y(-6), 0.78 + E)
    for x in (-13.7, -7.4):
        p.cabinet(X(x), Y(-2.5), E, 2.1, 0.5, 1.0, -math.pi / 2 + math.pi, doors=3)
    box(-16, -15.4, 0, 1.5, -7, -5, "marble", MARBLE)
    box(-15.42, -15.36, 0.1, 0.95, -6.6, -5.4, "leather", (0.02, 0.02, 0.02), False)
    p.painting(X(-15.8), Y(-6), E + 2.5, 2.0, 1.3, 0, 2)
    p.painting(X(-13.2), Y(-2.2), E + 2.2, 1.6, 1.0, -math.pi / 2, 3)
    lustre(-10.5, -6, 2.8, 0.85, 10, 1.1)
    # loggia
    for x, z in ((-2.6, -8.8), (2.6, -8.8)):
        column(x, z, 0.35, 0, 4, "marble", MARBLE)
        for y1, y2 in ((0, 0.3), (3.7, 4.0)):
            box(x - 0.45, x + 0.45, y1, y2, z - 0.45, z + 0.45, *STONE_D, False)
    for x, z in ((-4.1, -9.2), (4.1, -9.2), (-4.5, -5.5), (4.5, -5.5)):
        p.plant(X(x), Y(z), E)
    box(-1.2, 1.2, 0, 0.5, -5.2, -4.6, *STONE_D)
    # cuisine
    p.counter(X(8.5), Y(-6.3), E, 1.2, 3.0, yaw=0.0, top="marble", body="wood")
    p.counter(X(8.1), Y(-9.6), E, 0.65, 5.6, yaw=0.0)
    box(11.0, 11.8, 0, 0.95, -4.6, -3.0, "leather", (0.06, 0.06, 0.065))  # cuisiniere
    box(11.0, 11.8, 2.0, 2.6, -4.7, -2.9, "bronze", (0.55, 0.40, 0.22), False)  # hotte
    box(11.1, 11.8, 0, 2.1, -5.9, -4.9, "chrome", (0.7, 0.7, 0.72))
    for k in (0, 3, 5):  # entre les fenetres
        box(5.6 + 0.9 * k, 6.3 + 0.9 * k, 1.5, 2.2, -9.85, -9.5, "wood", (0.80, 0.70, 0.60), False)
    # office, bureau
    p.shelf(X(15.6), Y(-7.5), E, 3.6, 0.4, 2.2, math.pi, "divers", 12)
    p.rug(X(12), Y(3.0), E, 5.0, 3.8, (0.12, 0.16, 0.12))
    box(11.0, 13.2, 0, 0.78, 2.6, 3.5, "wood", WOOD)
    box(10.9, 13.3, 0.78, 0.84, 2.5, 3.6, "leather", (0.42, 0.26, 0.18), False)
    box(11.8, 12.4, 0, 1.15, 4.1, 4.6, "leather", (0.30, 0.19, 0.14))
    for x in (11.6, 13.4):
        p.sofa(X(x), Y(1.3), E, -math.pi / 2, 0.9, (0.30, 0.18, 0.12))
    for z in (0.9, 2.9):
        p.shelf(X(15.6), Y(z + 0.4), E, 1.9, 0.4, 2.7, math.pi, "livres", int(z * 10))
    for x in (6.6, 8.6):
        p.shelf(X(x - 0.2), Y(5.6), E, 1.9, 0.35, 2.7, math.pi / 2, "livres", int(x))
    box(14.6, 15.6, 0, 1.3, 5.0, 5.7, "bronze", (0.42, 0.45, 0.48))  # coffre
    box(14.58, 14.60, 0.5, 0.8, 5.2, 5.5, "chrome", (0.7, 0.7, 0.7), False)
    column(14.0, 1.0, 0.08, 0, 0.9, "wood", WOOD, False, 8)
    m = Mesh()
    details.grid(m, [[(0.34 * math.sin(v) * math.cos(u), 0.34 * math.sin(v) * math.sin(u), -0.34 * math.cos(v)) for u in np.linspace(0, 2 * math.pi, 14, endpoint=False)] for v in np.linspace(0.05, math.pi - 0.05, 8)],
                 "clay", (0.35, 0.42, 0.45), close=True)
    p.put(m, X(14.0), Y(1.0), 1.22 + E)
    p.painting(X(10.4), Y(5.8), E + 2.0, 1.4, 1.6, math.pi / 2, 7)
    # garage
    p.add_prop("v_imperatore", X(18), Y(0.2), E, -math.pi / 2)
    p.add_prop("v_classica", X(21.4), Y(0.2), E, -math.pi / 2)
    for x, long, wide in ((18, 2.62, 1.06), (21.4, 2.12, 0.95)):  # on ne traverse pas les voitures du garage
        p.block(X(x - wide), Y(0.2 + long), X(x + wide), Y(0.2 - long), E, 1.35 + E)
    box(17.8, 21.0, 0, 0.92, -7.8, -7.1, "wood", (0.62, 0.50, 0.40))
    p.shelf(X(16.45), Y(4.2), E, 2.0, 0.5, 2.1, 0, "divers", 40)
    for x, z in ((24.3, 3.6), (24.3, 4.6), (23.5, 4.8)):
        column(x, z, 0.30, 0, 0.9, "clay", (0.35, 0.08, 0.06), True, 12)
    # cave
    y = -4.0
    for x in (-1, 3, 7):
        box(x - 0.35, x + 0.35, y, -0.2, -6.35, -5.65, "brick", (0.75, 0.62, 0.55))
    for k in range(7):
        x = -3.6 + 2.15 * k
        if x < 11:
            p.shelf(X(x), Y(-9.6), y + E, 1.9, 0.45, 2.3, -math.pi / 2, "bouteilles", 20 + k)
            p.shelf(X(x), Y(-2.4), y + E, 1.9, 0.45, 2.3, math.pi / 2, "bouteilles", 30 + k)
    for k, (x, z) in enumerate(((-4.2, -8.0), (-4.2, -7.1), (-4.2, -5.0), (-4.2, -4.1), (-3.4, -8.0), (-3.4, -4.1))):
        p.barrel(X(x), Y(z), y + E)
    box(0.4, 1.6, y, -3.15, -6.4, -5.6, "planks", (0.7, 0.58, 0.46))
    m = Mesh()
    m.prism(circle(0, 0, 0.05, 9), 0, 0.22, "clay", (0.05, 0.14, 0.07))
    m.prism(circle(0, 0, 0.018, 7), 0.22, 0.34, "clay", (0.05, 0.14, 0.07))
    p.put(m, X(1.0), Y(-6.0), -3.15 + E)
    for x1, x2, z1, z2, h in ((4.6, 5.8, -4.8, -3.6, 1.1), (9, 10.2, -8, -6.8, 1.1), (9.1, 10.1, -7.9, -6.9, 1.7)):
        box(x1, x2, y, y + h, z1, z2, "planks", (0.78, 0.64, 0.48))
    # chaufferie
    box(18.5, 20.5, y, -1.8, -9.9, -8.6, "bronze", (0.45, 0.46, 0.48))
    column(21.5, -9.2, 0.65, y, -1.6, "bronze", (0.50, 0.36, 0.26))
    for k in range(3):
        a, b = p.at(X(17), Y(-9.8 + 0.3 * k), -0.7 + E), p.at(X(22.6), Y(-9.8 + 0.3 * k), -0.7 + E)
        details.tube(p.inside, a, b, 0.06, "bronze", (0.5, 0.34, 0.22), 6)
    box(16.15, 16.35, -3.2, -1.8, -8.6, -7.4, "bronze", (0.25, 0.26, 0.27), False)


def outside(p, box, column, floor):
    r = random.Random(11)
    p.gardens += [(X(-28), Y(-10.4), X(30), Y(-28))]
    cobble, gravel = ("cobble", (0.36, 0.34, 0.32)), ("gravel", (0.46, 0.42, 0.36))
    floor(-28, 30, 6.2, 22, *cobble, up=0.05)
    floor(25.3, 30, -10, 6.2, *cobble, up=0.05)
    floor(-28, -16.2, -10, 6.2, *gravel, up=0.05)
    for q in ((-1.3, 1.3, -28, -10.3), (-28, 30, -20.2, -17.8), (-23, -21, -12, -10), (-23, -8, -14, -12), (-12, -9, -12, -10.3)):
        floor(*q, *gravel, up=0.06)
    # enceinte de pierre, chaperon et portail
    def fence(x1, x2, z1, z2):
        box(x1, x2, -E, 2.85, z1, z2, "stone", (0.84, 0.83, 0.84))
        d = 0.12
        box(x1 - d, x2 + d, 2.85, 3.05, z1 - d, z2 + d, "stone", (0.62, 0.61, 0.62), False)
        ring = [p.f(X(a), Y(b)) for a, b in ((x1, z2), (x2, z2), (x2, z1), (x1, z1))]
        p.blocks.append(ring)

    for q in ((-28.2, -3.4, 21.8, 22.2), (3.4, 30.2, 21.8, 22.2), (-28.2, 30.2, -28.2, -27.8), (-28.2, -27.8, -28, 22), (29.8, 30.2, -28, 22),
              (-27.8, -22.8, -10.2, -9.8), (-21.2, -16.2, -10.2, -9.8), (25.2, 29.8, -10.2, -9.8)):
        fence(*q)
    def lantern(x, z, y):
        m = Mesh()
        m.prism(circle(0, 0, 0.16, 6), 0, 0.34, "glow", (1.0, 0.86, 0.60), taper=1.25)
        m.prism(circle(0, 0, 0.24, 6), 0.34, 0.52, "bronze", IRON, taper=0.25)
        m.prism(circle(0, 0, 0.18, 6), -0.06, 0, "bronze", IRON)
        p.put(m, X(x), Y(z), y + E)

    for s in (-1, 1):
        x = s * 3.4
        box(x - 0.5, x + 0.5, -E, 3.6, 21.5, 22.5, "stone", (0.90, 0.89, 0.91))
        box(x - 0.62, x + 0.62, 3.6, 3.85, 21.38, 22.62, *STONE_D, False)
        lantern(x, 22, 3.9)
        # battants de grille, ouverts vers la cour
        hinge = s * 2.9
        for k in range(9):
            z = 21.5 - 0.33 * k
            box(hinge - 0.04, hinge + 0.04, 0, 2.7 + 0.25 * math.sin(k / 8 * math.pi / 2), z - 0.04, z + 0.04, "bronze", IRON, False)
        for y in (0.2, 1.5, 2.6):
            box(hinge - 0.045, hinge + 0.045, y, y + 0.1, 18.8, 21.5, "bronze", IRON, False)
        p.block(X(hinge - 0.08), Y(21.5), X(hinge + 0.08), Y(18.8), 0, 2.8)
    for z in (-10.05,):
        box(-22.7, -22.5, 0, 2.5, z - 0.2, z + 0.3, *STONE_D, False)
        box(-21.5, -21.3, 0, 2.5, z - 0.2, z + 0.3, *STONE_D, False)
    # cour
    for x, z in ((-6, 9.5), (6.5, 9.2)):
        box(x - 0.7, x + 0.7, 0, 0.9, z - 0.7, z + 0.7, *STONE_D)
        p.add_prop(f"buisson_{r.randrange(3)}", X(x), Y(z), 0.9, 0)
    for x in (-16, 16):
        column(x, 19.5, 0.07, 0, 3.4, "bronze", IRON, True, 8)
        lantern(x, 19.5, 3.4)
    for x in (-24, -20, -16.5):
        p.add_prop("cypres", X(x), Y(20.2), 0, 0)
    for x in (10.5, 14, 24, 27.5):
        p.add_prop("cypres", X(x), Y(20.2), 0, 0)
    p.add_prop("v_saetta", X(-9), Y(14.5), 0, 0.4)
    # jardin : fontaine, haies, statues, pergola
    m = Mesh()
    m.rounded = True
    m.prism(circle(0, 0, 2.6, 26), 0, 0.72, *STONE, cap=False)
    m.prism(circle(0, 0, 2.6, 26), 0.72, 0.8, *STONE_D, taper=1.02)
    p.put(m, X(0), Y(-19), E, 0, (2.2, 2.2, 0.75))
    m = Mesh()
    m.prism(circle(0, 0, 2.25, 24), 0.78, 0.82, "carglass", (0.5, 0.8, 0.9))
    m.prism(circle(0, 0, 0.3, 12), 0.8, 2.0, *STONE_D)
    m.prism(circle(0, 0, 0.35, 16), 1.9, 2.3, *STONE, taper=2.8)
    p.put(m, X(0), Y(-19), E)
    for a, b in ((-13, -3.5), (3.5, 13)):
        for c in (-26.1, -21.8, -16.1, -12.2):
            n = int((b - a) / 2.1)
            for k in range(n):
                p.add_prop("haie", X(a + (b - a) * (k + 0.5) / n), Y(c), 0, 0)
    for x, z in ((-17, -19), (17, -19), (-8.5, -11.6), (8.5, -11.6)):
        box(x - 0.5, x + 0.5, 0, 1.2, z - 0.5, z + 0.5, *STONE_D)
        m = Mesh()
        m.rounded = True
        m.prism(circle(0, 0, 0.30, 12), 0, 0.9, "marble", MARBLE, taper=0.62)
        m.prism(circle(0, 0, 0.19, 12), 0.9, 1.15, "marble", MARBLE, taper=1.25)
        m.prism(circle(0, 0, 0.24, 12), 1.15, 1.42, "marble", MARBLE, taper=0.35)
        m.prism(circle(0, 0, 0.12, 12), 1.42, 1.55, "marble", MARBLE, taper=1.2)
        m.prism(circle(0, 0, 0.145, 12), 1.55, 1.76, "marble", MARBLE, taper=0.55)
        p.put(m, X(x), Y(z), 1.2 + E)
    for k in range(9):
        x = -12 + 3 * k
        for z in (-26.6, -23.6):
            column(x, z, 0.15, 0, 2.8, *STONE, True, 10)
    for z in (-26.6, -23.6):
        box(-12.3, 12.3, 2.8, 3.05, z - 0.12, z + 0.12, "planks", (0.62, 0.50, 0.40), False)
    for k in range(17):
        x = -12 + 1.5 * k
        box(x - 0.08, x + 0.08, 3.05, 3.2, -27.1, -23.1, "planks", (0.62, 0.50, 0.40), False)
    m = Mesh()
    for k in range(13):
        details.puff(m, (-12 + 2.0 * k, r.uniform(-1.2, 1.2), 0), (1.2, 1.6, 0.22), 22, 0.36, (0.28, 0.40, 0.17), r, np.array((-12 + 2.0 * k, 0.0, -0.6)))
    p.put(m, X(0), Y(-25.1), 3.3)
    for x in (-7.5, 0, 7.5):
        p.add_prop("banc", X(x), Y(-26.1), 0, 0)
    for x, z in ((-22, -16), (-24, -24), (24, -24), (22, -14.5)):
        p.add_prop(f"arbre_{r.randrange(4)}", X(x), Y(z), 0, r.uniform(0, 6))
    for k in range(6):
        p.add_prop(f"fleurs_{k % 3}", X(-11 + 4.4 * k), Y(-14.2), 0, 0)
