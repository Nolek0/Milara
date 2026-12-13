"""La vie dans la Villa Ferrante : les objets du quotidien, et les pieces de l'etage.

Une maison habitee, pas une maison temoin : coussins, livres ouverts, tasses, manteaux, rideaux,
casseroles sur le feu, photos de famille, vetements sur une chaise.
Memes reperes que villa.py : x vers la droite, z vers la rue, y en hauteur au-dessus du sol de la maison.
"""
import math
import random

import numpy as np

import details
from citymesh import Mesh, circle, local

F0 = local(0, 0, 1, 0)
WOOD, DARKWOOD, BRASS = (0.46, 0.30, 0.21), (0.24, 0.15, 0.10), (0.80, 0.58, 0.22)
WHITE, CREAM, LINEN = (0.93, 0.92, 0.89), (0.88, 0.82, 0.70), (0.90, 0.87, 0.80)
CHINA = (0.95, 0.95, 0.93)
VELVET = (0.38, 0.07, 0.11)
BOOKS = [(0.35, 0.10, 0.08), (0.10, 0.20, 0.28), (0.18, 0.26, 0.14), (0.55, 0.45, 0.28), (0.12, 0.10, 0.10), (0.70, 0.66, 0.58)]
FRUIT = [(0.85, 0.62, 0.08), (0.72, 0.12, 0.08), (0.45, 0.62, 0.15), (0.90, 0.40, 0.06)]


def sphere(m, c, r, layer, tint, n=8):
    rows = [[(c[0] + r * math.sin(v) * math.cos(u), c[1] + r * math.sin(v) * math.sin(u), c[2] - r * math.cos(v)) for u in np.linspace(0, 2 * math.pi, n, endpoint=False)]
            for v in np.linspace(0.12, math.pi - 0.12, max(3, n // 2 + 1))]
    details.grid(m, rows, layer, tint, close=True)


class Life:
    def __init__(self, p, X, Y, E):
        self.p, self.X, self.Y, self.E = p, X, Y, E
        self.r = random.Random(1987)

    # ------------------------------------------------------------ outils
    def put(self, m, x, z, y=0.0, yaw=0.0, box=None):
        self.p.put(m, self.X(x), self.Y(z), y + self.E, yaw, box)

    def block(self, x1, x2, z1, z2, y1, y2, layer, tint, solid=False):
        x1, x2 = sorted((x1, x2))
        z1, z2 = sorted((z1, z2))
        self.p.simple(self.X((x1 + x2) / 2), self.Y((z1 + z2) / 2), y1 + self.E, x2 - x1, z2 - z1, y2 - y1, layer, tint, solid=solid)

    def cup(self, x, z, y, saucer=True, tint=CHINA):
        m = Mesh()
        if saucer:
            m.prism(circle(0, 0, 0.075, 10), 0, 0.012, "trim", tint)
        m.prism(circle(0, 0, 0.04, 9), 0.012, 0.08, "trim", tint, taper=1.15)
        m.prism(circle(0, 0, 0.036, 8), 0.07, 0.072, "leather", (0.12, 0.06, 0.03))
        m.box(F0, 0.04, 0.065, -0.006, 0.006, 0.03, 0.065, "trim", tint)
        self.put(m, x, z, y, self.r.uniform(0, 6.28))

    def glass(self, x, z, y, wine=None):
        m = Mesh()
        m.prism(circle(0, 0, 0.035, 8), 0, 0.006, "carglass", (0.8, 0.85, 0.9))
        details.tube(m, (0, 0, 0.006), (0, 0, 0.09), 0.006, "carglass", (0.8, 0.85, 0.9), 4)
        m.prism(circle(0, 0, 0.038, 8), 0.09, 0.19, "carglass", (0.8, 0.85, 0.9), taper=1.2)
        if wine:
            m.prism(circle(0, 0, 0.036, 8), 0.092, 0.13, "clay", wine, taper=1.1)
        self.put(m, x, z, y)

    def bottle(self, x, z, y, tint=(0.05, 0.16, 0.07), label=CREAM, h=0.30):
        m = Mesh()
        m.prism(circle(0, 0, 0.038, 9), 0, h * 0.62, "carglass", tint)
        m.prism(circle(0, 0, 0.0385, 9), h * 0.22, h * 0.42, "fabric", label)
        m.prism(circle(0, 0, 0.038, 9), h * 0.62, h * 0.72, "carglass", tint, taper=0.4)
        m.prism(circle(0, 0, 0.015, 6), h * 0.72, h, "carglass", tint)
        m.prism(circle(0, 0, 0.017, 6), h * 0.93, h, "bronze", (0.5, 0.1, 0.08))
        self.put(m, x, z, y, self.r.uniform(0, 6.28))

    def plate(self, x, z, y, r=0.13, tint=CHINA, food=None):
        m = Mesh()
        m.prism(circle(0, 0, r, 14), 0, 0.012, "trim", tint, taper=1.08)
        if food:
            m.prism(circle(0.01, 0, r * 0.55, 9), 0.012, 0.03, "fabric", food, taper=0.8)
        self.put(m, x, z, y)

    def books(self, x, z, y, n=4, yaw=0.0, lying=True, w=0.22):
        m = Mesh()
        h = 0.0
        for k in range(n):
            t = self.r.uniform(0.025, 0.05)
            a = self.r.uniform(-0.03, 0.03)
            m.box(F0, -w / 2 + a, w / 2 + a, -0.15 + a, 0.15 + a, h, h + t, "fabric", self.r.choice(BOOKS), bottom=True)
            m.box(F0, -w / 2 + a + 0.01, w / 2 + a - 0.005, -0.145 + a, 0.145 + a, h + 0.004, h + t - 0.004, "trim", (0.92, 0.89, 0.80))
            h += t
        self.put(m, x, z, y, yaw)

    def open_book(self, x, z, y, yaw=0.0):
        m = Mesh()
        for s in (-1, 1):
            a, b = sorted((0.0, s * 0.16))
            m.box(F0, -0.11, 0.11, a, b, 0, 0.012, "fabric", (0.30, 0.10, 0.08), bottom=True)
            m.box(F0, -0.10, 0.10, a + (0.005 if s > 0 else 0), b - (0.005 if s < 0 else 0), 0.012, 0.024 + 0.006 * abs(s), "trim", (0.95, 0.93, 0.86))
        self.put(m, x, z, y, yaw)

    def papers(self, x, z, y, n=5, yaw=0.0):
        m = Mesh()
        for k in range(n):
            a = self.r.uniform(-0.06, 0.06)
            t = self.r.uniform(-0.3, 0.3)
            c, s = math.cos(t), math.sin(t)
            pts = [(-0.105, -0.15), (0.105, -0.15), (0.105, 0.15), (-0.105, 0.15)]
            pts = [(px * c - py * s + a, px * s + py * c + a * 0.5) for px, py in pts]
            m.face([(*q, 0.002 + 0.0015 * k) for q in pts], "trim", (0.96, 0.95, 0.92))
        self.put(m, x, z, y, yaw)

    def newspaper(self, x, z, y, yaw=0.0):
        m = Mesh()
        m.box(F0, -0.19, 0.19, -0.14, 0.14, 0, 0.008, "trim", (0.86, 0.85, 0.80), bottom=True)
        for k in range(5):
            m.box(F0, -0.17 + 0.07 * k, -0.12 + 0.07 * k, -0.12, 0.05, 0.008, 0.009, "leather", (0.32, 0.32, 0.32))
        m.box(F0, -0.17, 0.17, 0.07, 0.12, 0.008, 0.009, "leather", (0.10, 0.10, 0.10))
        self.put(m, x, z, y, yaw)

    def vase(self, x, z, y, flowers=(0.82, 0.12, 0.16), h=0.32, tint=(0.20, 0.30, 0.42)):
        m = Mesh()
        m.rounded = True
        m.prism(circle(0, 0, 0.075, 12), 0, h * 0.55, "trim", tint, taper=1.2)
        m.prism(circle(0, 0, 0.09, 12), h * 0.55, h, "trim", tint, taper=0.55)
        r = random.Random(int(x * 13 + z * 7))
        for k in range(9):
            t = 2 * math.pi * k / 9
            top = (0.06 * math.cos(t) * r.uniform(0.4, 1.4), 0.06 * math.sin(t) * r.uniform(0.4, 1.4), h + r.uniform(0.18, 0.32))
            details.tube(m, (0, 0, h - 0.02), top, 0.004, "clay", (0.20, 0.38, 0.14), 3)
            sphere(m, top, 0.035, "fabric", flowers if k % 3 else (0.95, 0.92, 0.85), 6)
        details.puff(m, (0, 0, h + 0.12), (0.12, 0.12, 0.08), 6, 0.10, (0.24, 0.40, 0.16), r, np.array((0, 0, h)))
        self.put(m, x, z, y)

    def fruit(self, x, z, y, n=7):
        m = Mesh()
        m.prism(circle(0, 0, 0.09, 12), 0, 0.03, "trim", (0.80, 0.72, 0.55), taper=1.9)
        for k in range(n):
            t = 2 * math.pi * k / max(n - 1, 1)
            c = (0.0, 0.0, 0.11) if k == n - 1 else (0.085 * math.cos(t), 0.085 * math.sin(t), 0.065)
            sphere(m, c, 0.042, "clay", self.r.choice(FRUIT), 7)
        self.put(m, x, z, y)

    def bread(self, x, z, y, yaw=0.0):
        m = Mesh()
        m.box(F0, -0.24, 0.24, -0.13, 0.13, 0, 0.025, "planks", (0.80, 0.62, 0.42), bottom=True)
        rows = [[(0.18 * math.cos(u) * (0.25 + 0.75 * math.sin(v)), 0.07 * math.sin(u) * math.sin(v) - 0.03, 0.025 + 0.07 * math.sin(v) * max(math.sin(u), 0.15))
                 for u in np.linspace(0, math.pi, 7)] for v in np.linspace(0.1, math.pi - 0.1, 6)]
        details.grid(m, rows, "fabric", (0.70, 0.45, 0.20))
        m.box(F0, 0.05, 0.20, 0.05, 0.075, 0.025, 0.035, "chrome", (0.75, 0.75, 0.76))
        m.box(F0, -0.03, 0.05, 0.055, 0.07, 0.025, 0.04, "wood", (0.15, 0.10, 0.08))
        self.put(m, x, z, y, yaw)

    def pot(self, x, z, y, r=0.12, h=0.14, lid=True, tint=(0.62, 0.62, 0.64)):
        m = Mesh()
        m.prism(circle(0, 0, r, 12), 0, h, "chrome", tint)
        if lid:
            m.prism(circle(0, 0, r + 0.005, 12), h, h + 0.02, "chrome", tint, taper=0.3)
            sphere(m, (0, 0, h + 0.04), 0.015, "leather", (0.08, 0.08, 0.08), 5)
        for s in (-1, 1):
            m.box(F0, s * r, s * (r + 0.04), -0.015, 0.015, h - 0.03, h - 0.015, "leather", (0.08, 0.08, 0.08))
        self.put(m, x, z, y)

    def pan(self, x, z, y, yaw=0.0, hang=False):
        m = Mesh()
        if hang:
            m.prism(circle(0, 0, 0.13, 12), -0.02, 0.0, "bronze", (0.72, 0.42, 0.26))
            m.box(F0, -0.01, 0.01, -0.012, 0.012, 0.0, 0.32, "bronze", (0.72, 0.42, 0.26))
        else:
            m.prism(circle(0, 0, 0.13, 12), 0, 0.05, "leather", (0.10, 0.10, 0.11), taper=1.1)
            m.box(F0, 0.13, 0.34, -0.015, 0.015, 0.04, 0.055, "wood", DARKWOOD)
        self.put(m, x, z, y, yaw)

    def moka(self, x, z, y):
        m = Mesh()
        ring = [(0.05 * math.cos(math.pi / 4 * k + 0.39), 0.05 * math.sin(math.pi / 4 * k + 0.39)) for k in range(8)]
        m.prism(ring, 0, 0.09, "chrome", (0.70, 0.70, 0.72), taper=0.75)
        m.prism([(a * 0.75, b * 0.75) for a, b in ring], 0.09, 0.11, "chrome", (0.70, 0.70, 0.72))
        m.prism([(a * 0.75, b * 0.75) for a, b in ring], 0.11, 0.20, "chrome", (0.70, 0.70, 0.72), taper=1.3)
        m.box(F0, -0.09, -0.05, -0.01, 0.01, 0.10, 0.18, "leather", (0.06, 0.06, 0.06))
        self.put(m, x, z, y, 0.4)

    def lamp(self, x, z, y, h=0.5, shade=(0.95, 0.82, 0.58), base=BRASS, floor=False):
        m = Mesh()
        r = 0.22 if floor else 0.14
        m.prism(circle(0, 0, 0.09 if not floor else 0.16, 10), 0, 0.03, "bronze", base)
        details.tube(m, (0, 0, 0.03), (0, 0, h), 0.012 if floor else 0.018, "bronze", base, 6)
        m.prism(circle(0, 0, r, 12), h - 0.04, h + r * 1.1, "glow", shade, taper=0.62)
        self.put(m, x, z, y, 0, (0.15, 0.15, h) if floor else None)

    def frame(self, x, z, y, yaw, w=0.16, h=0.21, seed=1):
        """Photo de famille posee, tournee vers yaw (direction de la piece)."""
        r = random.Random(seed)
        m = Mesh()
        m.box(F0, -0.012, 0.012, -w / 2, w / 2, 0, h, "bronze", BRASS, bottom=True)
        m.box(F0, 0.012, 0.014, -w / 2 + 0.02, w / 2 - 0.02, 0.02, h - 0.02, "fabric", r.choice([(0.55, 0.50, 0.42), (0.40, 0.38, 0.36), (0.62, 0.55, 0.44)]))
        m.box(F0, 0.014, 0.016, -0.03, 0.03, h * 0.4, h * 0.75, "fabric", (0.20, 0.17, 0.15))
        m.box(F0, -0.08, -0.01, -0.01, 0.01, 0, h * 0.7, "bronze", BRASS)
        self.put(m, x, z, y, yaw)

    def cushion(self, x, z, y, yaw, tint, s=0.42):
        m = Mesh()
        m.box(F0, -0.06, 0.06, -s / 2, s / 2, 0, s * 0.9, "fabric", tint, bottom=True)
        self.put(m, x, z, y, yaw)

    def throw(self, x, z, y, yaw, w=1.0, tint=(0.75, 0.62, 0.42)):
        m = Mesh()
        m.box(F0, -0.25, 0.25, -w / 2, w / 2, 0, 0.03, "fabric", tint, bottom=True)
        m.box(F0, 0.25, 0.28, -w / 2, w / 2, -0.35, 0.03, "fabric", tint, bottom=True)
        self.put(m, x, z, y, yaw)

    def curtains(self, way, f, a, w, side, y0=0.0, y1=3.7, tint=(0.55, 0.12, 0.14), sheer=True):
        """Rideaux d'une fenetre : way 'x' (mur le long de x en z=f) ou 'z' ; side : +1 ou -1 vers l'interieur."""
        for s in (-1, 1):
            c1, c2 = sorted((a + s * (w / 2 - 0.05), a + s * (w / 2 + 0.42)))
            d1, d2 = f + side * 0.16, f + side * 0.24
            for k in range(4):  # plis
                u1, u2 = c1 + (c2 - c1) * k / 4, c1 + (c2 - c1) * (k + 1) / 4
                dd = 0.035 if k % 2 else 0.0
                if way == "x":
                    self.block(u1, u2, d1 + side * dd, d2 + side * dd, y0 + 0.02, y1, "fabric", tint)
                else:
                    self.block(d1 + side * dd, d2 + side * dd, u1, u2, y0 + 0.02, y1, "fabric", tint)
        if sheer:  # voilage clair entre les deux
            if way == "x":
                self.block(a - w / 2 + 0.05, a + w / 2 - 0.05, f + side * 0.12, f + side * 0.13, y0 + 0.9, y1, "fabric", (0.96, 0.95, 0.90))
            else:
                self.block(f + side * 0.12, f + side * 0.13, a - w / 2 + 0.05, a + w / 2 - 0.05, y0 + 0.9, y1, "fabric", (0.96, 0.95, 0.90))
        if way == "x":
            self.block(a - w / 2 - 0.55, a + w / 2 + 0.55, f + side * 0.18, f + side * 0.22, y1, y1 + 0.04, "bronze", BRASS)
        else:
            self.block(f + side * 0.18, f + side * 0.22, a - w / 2 - 0.55, a + w / 2 + 0.55, y1, y1 + 0.04, "bronze", BRASS)

    def clothes(self, x, z, y, yaw, colors):
        m = Mesh()
        h = 0.0
        for k, c in enumerate(colors):
            a, b = self.r.uniform(-0.05, 0.05), self.r.uniform(-0.05, 0.05)
            m.box(F0, -0.20 + a, 0.20 + a, -0.16 + b, 0.16 + b, h, h + 0.035, "fabric", c, bottom=True)
            h += 0.035
        self.put(m, x, z, y, yaw)

    def coat_hanger(self, x, z, y, yaw, coat):
        """Manteau pendu (sur un portemanteau ou au mur)."""
        m = Mesh()
        m.box(F0, -0.08, 0.08, -0.24, 0.24, -1.0, -0.05, "fabric", coat, bottom=True)
        m.box(F0, -0.09, 0.09, -0.18, 0.18, -0.12, 0.0, "fabric", tuple(c * 0.85 for c in coat), bottom=True)
        m.box(F0, -0.03, 0.03, -0.02, 0.02, 0.0, 0.06, "bronze", BRASS)
        self.put(m, x, z, y, yaw)

    def shoes(self, x, z, y, yaw, tint=(0.10, 0.06, 0.04)):
        m = Mesh()
        for s in (-0.07, 0.07):
            m.box(F0, -0.14, 0.13, s - 0.045, s + 0.045, 0, 0.05, "leather", tint, bottom=True)
            m.box(F0, -0.14, -0.04, s - 0.045, s + 0.045, 0.05, 0.10, "leather", tint)
        self.put(m, x, z, y, yaw)

    def clock(self, x, z, y, yaw):
        m = Mesh()
        m.rounded = True
        m.box(F0, 0, 0.04, -0.17, 0.17, -0.17, 0.17, "bronze", BRASS, bottom=True)
        m.box(F0, 0.04, 0.045, -0.15, 0.15, -0.15, 0.15, "trim", (0.95, 0.94, 0.90), bottom=True)
        m.box(F0, 0.045, 0.05, -0.006, 0.006, 0.0, 0.11, "leather", (0.05, 0.05, 0.05))
        m.box(F0, 0.045, 0.05, 0.0, 0.08, -0.006, 0.006, "leather", (0.05, 0.05, 0.05))
        self.put(m, x, z, y, yaw)

    def mirror(self, x, z, y, yaw, w=0.8, h=1.1):
        m = Mesh()
        m.box(F0, 0, 0.05, -w / 2 - 0.07, w / 2 + 0.07, -h / 2 - 0.07, h / 2 + 0.07, "bronze", BRASS, bottom=True)
        m.box(F0, 0.05, 0.055, -w / 2, w / 2, -h / 2, h / 2, "chrome", (0.80, 0.82, 0.85), bottom=True)
        self.put(m, x, z, y, yaw)

    def tv(self, x, z, y, yaw, w=1.2):
        m = Mesh()
        m.box(F0, -0.03, 0.03, -w / 2, w / 2, 0.08, 0.08 + w * 0.58, "leather", (0.03, 0.03, 0.035), bottom=True)
        m.box(F0, 0.03, 0.032, -w / 2 + 0.02, w / 2 - 0.02, 0.10, 0.06 + w * 0.58, "carglass", (0.02, 0.025, 0.03), bottom=True)
        m.box(F0, -0.12, 0.12, -0.18, 0.18, 0, 0.02, "leather", (0.03, 0.03, 0.035), bottom=True)
        m.box(F0, -0.02, 0.02, -0.04, 0.04, 0.02, 0.10, "leather", (0.03, 0.03, 0.035))
        self.put(m, x, z, y, yaw)

    def ashtray(self, x, z, y, cigar=True):
        m = Mesh()
        m.prism(circle(0, 0, 0.07, 10), 0, 0.03, "carglass", (0.55, 0.40, 0.20))
        if cigar:
            details.tube(m, (-0.02, 0, 0.032), (0.12, 0.02, 0.036), 0.009, "leather", (0.35, 0.20, 0.10), 6)
        self.put(m, x, z, y, self.r.uniform(0, 6.28))

    def towel(self, x, z, y, yaw, tint=(0.92, 0.90, 0.85), w=0.5):
        m = Mesh()
        m.box(F0, -0.03, 0.03, -w / 2, w / 2, -0.6, 0.0, "fabric", tint, bottom=True)
        m.box(F0, -0.035, 0.035, -w / 2, w / 2, -0.55, -0.50, "fabric", tuple(c * 0.8 for c in tint), bottom=True)
        self.put(m, x, z, y, yaw)

    def nightstand(self, x, z, yaw, y=0.0, lamp=True, extra=None):
        m = Mesh()
        m.box(F0, -0.22, 0.22, -0.25, 0.25, 0.08, 0.60, "wood", WOOD, bottom=True)
        for a in (-0.18, 0.18):
            for b in (-0.21, 0.21):
                m.box(F0, a - 0.02, a + 0.02, b - 0.02, b + 0.02, 0, 0.08, "wood", DARKWOOD)
        m.box(F0, 0.22, 0.235, -0.22, 0.22, 0.38, 0.56, "wood", (0.40, 0.26, 0.18))
        m.box(F0, 0.235, 0.25, -0.04, 0.04, 0.45, 0.48, "bronze", BRASS)
        self.put(m, x, z, y, yaw, (0.22, 0.25, 0.6))
        if lamp:
            self.lamp(x, z, y + 0.60, 0.36)
        if extra == "livres":
            self.books(x + 0.05, z + 0.08, y + 0.60, 2, yaw + 0.3)
        elif extra == "verre":
            self.glass(x - 0.08, z - 0.12, y + 0.60)

    def bathtub(self, x1, x2, z1, z2, y=0.0):
        self.block(x1, x2, z1, z2, y, y + 0.58, "trim", (0.95, 0.95, 0.94), True)
        self.block(x1 + 0.08, x2 - 0.08, z1 + 0.08, z2 - 0.08, y + 0.58, y + 0.585, "carglass", (0.55, 0.70, 0.75))
        self.block(x1 - 0.02, x2 + 0.02, z1 - 0.02, z2 + 0.02, y + 0.58, y + 0.60, "trim", (0.98, 0.98, 0.97))

    def toilet(self, x, z, yaw, y=0.0):
        m = Mesh()
        m.rounded = True
        m.prism(circle(0.05, 0, 0.17, 12), 0, 0.40, "trim", WHITE, taper=1.15)
        m.prism(circle(0.05, 0, 0.20, 12), 0.40, 0.44, "trim", WHITE)
        m.box(F0, -0.28, -0.12, -0.20, 0.20, 0.40, 0.85, "trim", WHITE, bottom=True)
        self.put(m, x, z, y, yaw, (0.25, 0.2, 0.45))

    def basin(self, x, z, yaw, y=0.0, w=1.4):
        m = Mesh()
        m.box(F0, -0.28, 0.28, -w / 2, w / 2, 0.0, 0.82, "wood", (0.32, 0.22, 0.16), bottom=True)
        m.box(F0, -0.30, 0.30, -w / 2 - 0.02, w / 2 + 0.02, 0.82, 0.87, "marble", (0.92, 0.90, 0.86), bottom=True)
        for s in ((-w / 4, w / 4) if w > 1.2 else (0.0,)):
            m.prism(circle(0.02, s, 0.17, 12), 0.87, 0.89, "trim", WHITE)
            details.tube(m, (-0.22, s, 0.87), (-0.22, s, 1.07), 0.014, "chrome", (0.75, 0.75, 0.77), 6)
            details.tube(m, (-0.22, s, 1.07), (-0.08, s, 1.05), 0.012, "chrome", (0.75, 0.75, 0.77), 6)
        self.put(m, x, z, y, yaw, (0.3, w / 2, 0.87))

    def billiard(self, x, z, y=0.0):
        m = Mesh()
        L, W = 2.7, 1.5
        m.box(F0, -L / 2, L / 2, -W / 2, W / 2, 0.62, 0.78, "wood", DARKWOOD, bottom=True)
        m.box(F0, -L / 2 + 0.12, L / 2 - 0.12, -W / 2 + 0.12, W / 2 - 0.12, 0.78, 0.785, "fabric", (0.08, 0.36, 0.18))
        for a, b, c, d in ((-L / 2, L / 2, -W / 2, -W / 2 + 0.12), (-L / 2, L / 2, W / 2 - 0.12, W / 2), (-L / 2, -L / 2 + 0.12, -W / 2, W / 2), (L / 2 - 0.12, L / 2, -W / 2, W / 2)):
            m.box(F0, a, b, c, d, 0.78, 0.84, "wood", (0.36, 0.20, 0.12))
        for a in (-L / 2 + 0.2, 0, L / 2 - 0.2):
            for b in (-W / 2 + 0.2, W / 2 - 0.2):
                if a == 0:
                    continue
                m.prism(circle(a, b, 0.10, 8), 0, 0.62, "wood", DARKWOOD, taper=1.4)
        balls = [(0.9, 0.85, 0.2), (0.1, 0.2, 0.6), (0.7, 0.1, 0.1), (0.4, 0.1, 0.5), (0.9, 0.45, 0.1), (0.1, 0.4, 0.2), (0.5, 0.15, 0.08), (0.05, 0.05, 0.05)]
        r = random.Random(8)
        for k, c in enumerate(balls):
            sphere(m, (0.45 + 0.06 * (k % 4) + r.uniform(-0.02, 0.02), -0.12 + 0.07 * (k // 2) * (1 if k % 2 else -1) * 0.5, 0.815), 0.028, "clay", c, 6)
        sphere(m, (-0.7, 0.05, 0.815), 0.028, "clay", (0.96, 0.95, 0.92), 6)
        details.tube(m, (-1.0, 0.30, 0.86), (0.2, 0.62, 0.86), 0.011, "wood", (0.80, 0.62, 0.40), 5, 0.006)
        self.put(m, x, z, y, 0, (L / 2, W / 2, 0.84))

    def sideboard_top(self, x, z, y, seed, yaw=math.pi / 2):
        """Ce qu'on laisse sur un buffet : photos, un vase. yaw : vers la piece."""
        r = random.Random(seed)
        c, s = math.cos(yaw), math.sin(yaw)
        along = (s, c)  # le long du meuble, en x et z du dossier
        self.frame(x - 0.5 * along[0], z - 0.5 * along[1], y, r.uniform(-0.3, 0.3) + yaw, seed=seed)
        self.frame(x - 0.25 * along[0], z - 0.25 * along[1], y, r.uniform(-0.3, 0.3) + yaw, 0.12, 0.16, seed + 1)
        self.vase(x + 0.35 * along[0], z + 0.35 * along[1], y, r.choice([(0.82, 0.12, 0.16), (0.95, 0.80, 0.20), (0.95, 0.95, 0.92)]))

    def piano(self, x, z, yaw):
        """Piano a queue : caisse laquee, couvercle ouvert, cadre dore, clavier touche par touche, pupitre, banquette."""
        from lieux import soft
        m = Mesh()
        black = (0.055, 0.050, 0.050)
        out = [(0.0, -0.74), (0.55, -0.74), (1.0, -0.60), (1.45, -0.40), (1.80, -0.12), (1.92, 0.15), (1.85, 0.45), (1.55, 0.70), (1.2, 0.74), (0.0, 0.74)]
        m.rounded = False
        m.prism(out, 0.64, 0.97, "wood", black)  # caisse
        inner = [(0.12 + (px - 0.12) * 0.94, py * 0.92) for px, py in out]
        m.prism(inner, 0.97, 0.975, "bronze", (0.80, 0.60, 0.25))  # cadre dore
        for k in range(14):  # cordes
            yy = -0.60 + 1.2 * k / 13
            m.box(F0, 0.2, 1.75 - 0.55 * abs(yy) - 0.2 * (yy < 0), yy - 0.004, yy + 0.004, 0.975, 0.98, "chrome", (0.75, 0.72, 0.65))
        lift = math.radians(32)
        def lid(px, py, h):
            d = 0.74 - py
            return (px, 0.74 - d * math.cos(lift), 0.975 + h + d * math.sin(lift))
        top = [lid(px, py, 0.025) for px, py in out]
        bot = [lid(px, py, 0.0) for px, py in out]
        m.face(top, "wood", black)
        m.face(bot[::-1], "wood", (0.08, 0.07, 0.07))
        for i in range(len(out)):
            j = (i + 1) % len(out)
            m.face([bot[i], bot[j], top[j], top[i]], "wood", black)
        a = lid(1.2, -0.62, 0.0)
        details.tube(m, (1.2, -0.62, 0.975), a, 0.01, "wood", black, 5)  # bequille
        m.box(F0, -0.30, 0.0, -0.76, 0.76, 0.60, 0.70, "wood", black, bottom=True)  # sommier du clavier
        for s in (-1, 1):
            m.box(F0, -0.30, 0.02, s * 0.76 - (0.06 if s > 0 else 0), s * 0.76 + (0.06 if s < 0 else 0), 0.60, 0.80, "wood", black, bottom=True)
        m.box(F0, -0.16, 0.0, -0.70, 0.70, 0.70, 0.725, "trim", (0.96, 0.94, 0.88), bottom=True)  # touches blanches
        for k in range(52):
            yy = -0.70 + 1.40 * k / 52
            m.box(F0, -0.16, 0.0, yy - 0.0015, yy + 0.0015, 0.7255, 0.726, "leather", (0.25, 0.25, 0.25))
        for k in range(52):
            if k % 7 in (2, 6) or k == 51:
                continue
            yy = -0.70 + 1.40 * (k + 1) / 52
            m.box(F0, -0.09, 0.0, yy - 0.0055, yy + 0.0055, 0.725, 0.745, "leather", (0.03, 0.03, 0.03))
        m.box(F0, -0.02, 0.02, -0.72, 0.72, 0.725, 0.78, "wood", black)  # lambris derriere les touches
        m.face([(0.04, -0.33, 0.98), (0.04, 0.33, 0.98), (0.12, 0.33, 1.26), (0.12, -0.33, 1.26)], "wood", black)  # pupitre
        m.face([(0.035, -0.20, 1.0), (0.035, 0.20, 1.0), (0.112, 0.20, 1.23), (0.112, -0.20, 1.23)], "trim", (0.95, 0.93, 0.86))  # partition
        for lx, ly in ((0.18, -0.62), (0.18, 0.62), (1.62, 0.40)):  # pieds tournes, roulettes
            details.tube(m, (lx, ly, 0.05), (lx, ly, 0.20), 0.050, "wood", black, 10, 0.040)
            details.tube(m, (lx, ly, 0.20), (lx, ly, 0.52), 0.040, "wood", black, 10, 0.055)
            details.tube(m, (lx, ly, 0.52), (lx, ly, 0.64), 0.070, "wood", black, 10, 0.070)
            m.prism(circle(lx, ly, 0.045, 10), 0.0, 0.05, "bronze", (0.80, 0.60, 0.25))
        m.box(F0, 0.15, 0.22, -0.10, 0.10, 0.10, 0.60, "wood", black, bottom=True)  # lyre
        for s in (-0.05, 0.0, 0.05):
            m.box(F0, 0.04, 0.16, s - 0.012, s + 0.012, 0.08, 0.10, "bronze", (0.80, 0.60, 0.25), bottom=True)
        self.put(m, x, z, 0, yaw, (0.95, 0.76, 1.0))
        # banquette
        m = Mesh()
        soft(m, -0.18, 0.18, -0.42, 0.42, 0.44, 0.52, "leather", (0.08, 0.06, 0.05), 0.04, 0.03)
        soft(m, -0.17, 0.17, -0.40, 0.40, 0.40, 0.44, "wood", black, 0.02, 0.01)
        for a in (-0.14, 0.14):
            for b in (-0.37, 0.37):
                details.tube(m, (a, b, 0), (a, b, 0.40), 0.02, "wood", black, 8, 0.026)
        self.put(m, x, z - 0.62, 0, yaw, (0.18, 0.42, 0.52))

    # ------------------------------------------------------------ rez-de-chaussee
    def ground_floor(self):
        r = self.r
        # hall : entree d'une maison ou l'on vit
        self.p.rug(self.X(0), self.Y(5.3), self.E, 1.9, 1.1, (0.20, 0.16, 0.12))
        for k, (x, z, yaw) in enumerate(((-0.55, 5.6, 0.2), (0.6, 5.5, -0.3), (-0.2, 5.0, 1.4))):
            self.shoes(x, z, 0.015, yaw, [(0.10, 0.06, 0.04), (0.35, 0.05, 0.06), (0.05, 0.05, 0.05)][k])
        # portemanteau
        details_m = Mesh()
        details.tube(details_m, (0, 0, 0), (0, 0, 1.85), 0.025, "wood", DARKWOOD, 8)
        details_m.prism(circle(0, 0, 0.22, 10), 0, 0.03, "wood", DARKWOOD)
        for k in range(4):
            t = math.pi / 2 * k
            details.tube(details_m, (0, 0, 1.7), (0.2 * math.cos(t), 0.2 * math.sin(t), 1.82), 0.012, "bronze", BRASS, 4)
        self.put(details_m, -2.3, 5.5, 0, 0, (0.2, 0.2, 1.85))
        self.coat_hanger(-2.15, 5.5, 1.78, 0.0, (0.12, 0.12, 0.14))
        self.coat_hanger(-2.3, 5.35, 1.78, math.pi / 2, (0.40, 0.30, 0.22))
        m = Mesh()  # porte-parapluies
        m.prism(circle(0, 0, 0.13, 12), 0, 0.55, "bronze", (0.35, 0.30, 0.22))
        details.tube(m, (0.03, 0.02, 0.3), (0.06, 0.05, 0.95), 0.015, "leather", (0.05, 0.05, 0.06), 5)
        sphere(m, (0.06, 0.05, 0.97), 0.025, "wood", DARKWOOD, 5)
        details.tube(m, (-0.04, 0.0, 0.3), (-0.07, -0.03, 0.9), 0.015, "leather", (0.30, 0.05, 0.06), 5)
        self.put(m, -2.9, 5.6, 0)
        # console : cles, courrier, fleurs, miroir
        self.vase(-4.6, -2.2, 0.9, (0.95, 0.95, 0.90), 0.36, (0.80, 0.78, 0.74))
        m = Mesh()
        m.prism(circle(0, 0, 0.11, 12), 0, 0.035, "bronze", BRASS, taper=1.4)
        m.box(F0, -0.04, 0.05, -0.02, 0.02, 0.035, 0.045, "chrome", (0.7, 0.7, 0.7))
        m.box(F0, -0.06, 0.0, 0.03, 0.05, 0.035, 0.042, "leather", (0.05, 0.05, 0.05))
        self.put(m, -4.6, -1.5, 0.9)
        self.papers(-4.6, -1.05, 0.9, 3)
        self.mirror(-4.93, -1.7, 2.0, 0.0, 1.0, 1.2)
        self.clock(-4.93, 1.6, 2.7, 0.0)
        # salon : on vient de s'y asseoir
        for x, z, yaw, c in ((-12.6, 4.05, math.pi / 2 + 0.2, (0.85, 0.70, 0.30)), (-11.4, 4.05, math.pi / 2 - 0.15, (0.20, 0.30, 0.22)),
                             (-12.9, -0.05, -math.pi / 2 - 0.2, (0.85, 0.70, 0.30)), (-11.1, -0.05, -math.pi / 2 + 0.1, (0.90, 0.88, 0.80))):
            self.cushion(x, z, 0.42, yaw, c)
        self.throw(-12.2, 4.05, 0.84, math.pi / 2, 1.0, (0.62, 0.52, 0.38))
        top = 0.42
        self.cup(-12.3, 2.2, top)
        self.cup(-11.6, 1.85, top)
        self.newspaper(-12.0, 1.7, top, 0.4)
        self.books(-11.5, 2.3, top, 3, 0.2)
        self.ashtray(-12.5, 1.75, top)
        self.vase(-11.9, 2.35, top, (0.95, 0.80, 0.20), 0.26, (0.85, 0.85, 0.82))
        self.tv(-11.0, 5.55, 1.0, math.pi / 2, 1.3)
        self.frame(-12.1, 5.6, 1.0, math.pi / 2, seed=3)
        self.frame(-9.9, 5.55, 1.0, math.pi / 2 - 0.3, 0.12, 0.16, 4)
        self.lamp(-14.6, 3.7, 0, 1.6, floor=True)
        self.lamp(-14.6, 0.1, 0, 1.6, floor=True)
        self.open_book(-14.55, 4.75, 0.40, 0.6)
        self.books(-6.3, -1.6, 2.65, 2, 0.0)
        self.piano(-8.2, 3.45, -math.pi / 2)
        for z in (4.6, -0.4):
            self.curtains("z", -16, z, 1.3, 1, 0.0, 3.6)
        for x in (-13, -8):
            self.curtains("x", 6, x, 1.3, -1, 0.0, 3.6)
        # salle a manger : corbeille de fruits, vin ouvert
        self.fruit(-10.5, -6.0, 0.78)
        self.bottle(-9.4, -6.15, 0.78, (0.05, 0.16, 0.07))
        self.bread(-9.0, -5.8, 0.78, 0.2)
        for x in (-13.7, -7.4):
            self.sideboard_top(x, -2.45, 1.0, int(-x * 10))
        self.bottle(-13.2, -2.5, 1.0, (0.45, 0.25, 0.05), h=0.26)
        self.glass(-13.0, -2.55, 1.0)
        for x in (-14, -7):
            self.curtains("x", -10, x, 1.2, 1, 0.0, 3.6, (0.20, 0.30, 0.22))
        for z in (-4, -8):
            self.curtains("z", -16, z, 1.3, 1, 0.0, 3.6, (0.20, 0.30, 0.22))
        self.clock(-5.07, -4.0, 2.6, math.pi)
        # cuisine : le diner est en route
        top = 0.95
        self.pot(11.2, -3.4, top, 0.13, 0.16)
        self.pot(11.55, -4.15, top, 0.10, 0.12, False, (0.70, 0.45, 0.30))
        self.pan(11.25, -4.3, top, math.pi / 2)
        self.moka(11.6, -3.25, top)
        self.block(10.95, 11.0, -4.6, -3.0, 0.7, 0.95, "fabric", (0.85, 0.80, 0.70))  # torchon
        self.bread(7.6, -9.55, top, 0.1)
        self.fruit(10.6, -9.6, top)
        for k, (x, c) in enumerate(((6.0, (0.70, 0.55, 0.10)), (6.2, (0.45, 0.30, 0.10)), (6.4, (0.75, 0.70, 0.55)))):
            self.bottle(x, -9.7, top, c, (0.92, 0.88, 0.75), 0.28 - 0.03 * k)
        m = Mesh()  # evier
        m.box(F0, -0.4, 0.4, -0.25, 0.25, -0.005, 0.0, "chrome", (0.70, 0.70, 0.72))
        details.tube(m, (0, 0.2, 0), (0, 0.2, 0.32), 0.016, "chrome", (0.75, 0.75, 0.77), 6)
        details.tube(m, (0, 0.2, 0.32), (0, 0.02, 0.28), 0.014, "chrome", (0.75, 0.75, 0.77), 6)
        self.put(m, 9.0, -9.55, top + 0.001)
        for k in range(4):  # egouttoir
            self.plate(8.25 + 0.03 * k, -9.55, top + 0.04 + 0.02 * k, 0.12)
        for k, x in enumerate((7.2, 7.7, 8.2, 8.7, 9.2)):  # casseroles pendues au-dessus de l'ilot
            self.pan(x - 0.2, -6.3, 2.6, 0.0, hang=True)
        self.block(6.9, 10.1, -6.32, -6.28, 2.92, 2.95, "bronze", BRASS)
        for x in (6.9, 10.1):
            self.block(x - 0.01, x + 0.01, -6.31, -6.29, 2.95, 3.86, "bronze", BRASS)
        self.vase(9.6, -6.5, 0.95, (0.95, 0.80, 0.20), 0.24, (0.90, 0.90, 0.88))
        self.open_book(9.3, -6.0, 0.95, 0.1)
        self.fruit(7.4, -6.0, 0.95, 5)
        self.clock(11.93, -7.0, 2.4, math.pi)
        # petite table de cuisine, cafe du matin
        self.p.table(self.X(6.3), self.Y(-3.4), self.E, 1.0, 0.8, 0.0, layer="wood", tint=(0.85, 0.78, 0.66))
        self.p.chair(self.X(5.7), self.Y(-3.4), self.E, 0.0)
        self.p.chair(self.X(6.9), self.Y(-3.4), self.E, math.pi)
        self.cup(6.1, -3.3, 0.75)
        self.newspaper(6.45, -3.5, 0.75, 1.3)
        m = Mesh()  # poubelle
        m.prism(circle(0, 0, 0.16, 12), 0, 0.5, "chrome", (0.72, 0.72, 0.74))
        self.put(m, 11.6, -5.4 - 0.9, 0, 0, (0.16, 0.16, 0.5))
        # buanderie
        m = Mesh()
        m.box(F0, -0.3, 0.3, -0.3, 0.3, 0.0, 0.85, "leather", (0.93, 0.93, 0.92), bottom=True)
        m.box(F0, 0.30, 0.31, -0.17, 0.17, 0.25, 0.59, "carglass", (0.15, 0.18, 0.20))
        self.put(m, 15.6, -4.4, 0, math.pi, (0.3, 0.3, 0.85))
        m = Mesh()
        m.prism(circle(0, 0, 0.22, 10), 0, 0.32, "planks", (0.80, 0.70, 0.52), taper=1.15)
        for k, c in enumerate(((0.92, 0.90, 0.85), (0.20, 0.30, 0.50), (0.85, 0.30, 0.25))):
            m.box(F0, -0.15 + 0.08 * k, 0.05 + 0.08 * k, -0.12, 0.12, 0.25 + 0.03 * k, 0.36 + 0.03 * k, "fabric", c)
        self.put(m, 15.4, -5.2, 0, 0.3)
        # couloir : un long tapis
        self.p.rug(self.X(10.5), self.Y(-1.0), self.E, 9.5, 1.0, (0.30, 0.10, 0.10))
        # bureau du Don
        top = 0.84
        self.papers(11.6, 3.0, top, 6, 0.2)
        self.open_book(12.5, 3.1, top, -0.2)
        self.ashtray(11.2, 2.8, top)
        m = Mesh()  # lampe de banquier
        m.box(F0, -0.08, 0.08, -0.12, 0.12, 0, 0.02, "bronze", BRASS)
        details.tube(m, (0, 0, 0.02), (0, 0, 0.32), 0.01, "bronze", BRASS, 6)
        m.box(F0, -0.09, 0.09, -0.18, 0.18, 0.32, 0.40, "glow", (0.10, 0.45, 0.25))
        self.put(m, 12.9, 2.75, top, math.pi / 2)
        m = Mesh()  # telephone a cadran
        m.box(F0, -0.10, 0.10, -0.08, 0.08, 0, 0.07, "leather", (0.04, 0.04, 0.04), bottom=True)
        m.box(F0, -0.11, 0.11, -0.03, 0.03, 0.08, 0.11, "leather", (0.04, 0.04, 0.04), bottom=True)
        m.prism(circle(0.0, 0.0, 0.045, 10), 0.07, 0.075, "chrome", (0.7, 0.7, 0.7))
        self.put(m, 11.25, 3.35, top, 0.3)
        m = Mesh()  # desserte : whisky
        m.box(F0, -0.3, 0.3, -0.45, 0.45, 0.70, 0.73, "bronze", BRASS, bottom=True)
        m.box(F0, -0.3, 0.3, -0.45, 0.45, 0.25, 0.27, "bronze", BRASS, bottom=True)
        for a in (-0.28, 0.28):
            for b in (-0.43, 0.43):
                details.tube(m, (a, b, 0), (a, b, 0.73), 0.012, "bronze", BRASS, 5)
        self.put(m, 6.2, 1.0, 0, 0, (0.3, 0.45, 0.73))
        self.bottle(6.1, 0.8, 0.73, (0.45, 0.25, 0.05), (0.85, 0.80, 0.60), 0.24)
        self.bottle(6.25, 1.15, 0.73, (0.60, 0.40, 0.10), (0.20, 0.20, 0.20), 0.26)
        self.glass(6.3, 0.75, 0.73, (0.55, 0.30, 0.05))
        self.glass(6.05, 1.25, 0.73)
        for x in (8, 13):
            self.curtains("x", 6, x, 1.3, -1, 0.0, 3.6, (0.25, 0.20, 0.14))
        # loggia : on y prend le cafe
        self.p.table(self.X(0), self.Y(-7.6), self.E, 0.9, 0.9, 0.0, layer="metal", tint=(0.12, 0.13, 0.12))
        self.p.chair(self.X(-0.75), self.Y(-7.6), self.E, 0.0, (0.15, 0.16, 0.15))
        self.p.chair(self.X(0.75), self.Y(-7.6), self.E, math.pi, (0.15, 0.16, 0.15))
        self.cup(-0.2, -7.5, 0.75)
        self.cup(0.25, -7.75, 0.75)
        self.ashtray(0.1, -7.35, 0.75, False)
        # garage : on y bricole
        self.block(17.8, 21.0, -7.98, -7.95, 1.1, 2.1, "planks", (0.70, 0.58, 0.44))
        for k in range(9):
            x = 18.0 + 0.33 * k
            h = r.uniform(0.18, 0.32)
            self.block(x, x + r.uniform(0.03, 0.08), -7.95, -7.90, 1.75 - h, 1.75, "leather", r.choice([(0.6, 0.6, 0.62), (0.55, 0.10, 0.08), (0.10, 0.10, 0.10)]))
        m = Mesh()  # caisse a outils
        m.box(F0, -0.25, 0.25, -0.13, 0.13, 0, 0.22, "leather", (0.65, 0.08, 0.06), bottom=True)
        m.box(F0, -0.1, 0.1, -0.015, 0.015, 0.22, 0.27, "leather", (0.1, 0.1, 0.1))
        self.put(m, 18.6, -7.45, 0.92)
        self.cup(19.6, -7.4, 0.92, False, (0.90, 0.88, 0.80))
        for k in range(3):  # pneus
            m = Mesh()
            m.prism(circle(0, 0, 0.33, 14), 0.0, 0.22, "tyre", (0.07, 0.07, 0.08))
            m.prism(circle(0, 0, 0.18, 10), 0.221, 0.222, "chrome", (0.5, 0.5, 0.52))
            self.put(m, 24.4, -6.9, 0.22 * k, k * 0.4, (0.33, 0.33, 0.22) if k == 0 else None)
        m = Mesh()  # jerrican
        m.box(F0, -0.12, 0.12, -0.2, 0.2, 0, 0.45, "leather", (0.10, 0.30, 0.12), bottom=True)
        m.box(F0, -0.03, 0.03, -0.12, 0.05, 0.45, 0.5, "leather", (0.10, 0.10, 0.10))
        self.put(m, 22.2, -7.55, 0, 0.1)
        self.block(17.0, 18.6, -5.0, -3.6, 0.0, 0.004, "leather", (0.05, 0.05, 0.05))  # tache d'huile

    # ------------------------------------------------------------ etage
    def upstairs(self):
        y = 4.4
        r = self.r
        # chambre de Sofia (ouest, cote rue)
        self.p.rug(self.X(-12.5), self.Y(2.0), y + self.E, 3.2, 2.6, (0.75, 0.62, 0.60))
        self.p.bed(self.X(-14.85), self.Y(2.0), y + self.E, 0.0, 1.6, (0.85, 0.74, 0.72))
        for z in (0.95, 3.05):
            self.nightstand(-15.65, z, 0.0, y, True, "livres" if z > 2 else "verre")
        self.cushion(-15.5, 1.6, y + 0.58, 0.0, (0.95, 0.90, 0.88), 0.45)
        self.clothes(-13.6, 2.4, y + 0.585, 0.5, [(0.12, 0.12, 0.14), (0.85, 0.20, 0.30)])
        self.p.cabinet(self.X(-10.5), self.Y(5.7), y + self.E, 2.0, 0.6, 2.2, math.pi / 2, doors=3, tint=(0.95, 0.93, 0.88), layer="trim")
        self.p.table(self.X(-8.5), self.Y(-1.7), y + self.E, 1.2, 0.45, 0.0, layer="trim", tint=(0.95, 0.93, 0.88))
        self.mirror(-8.5, -1.9, y + 1.45, -math.pi / 2, 0.7, 0.8)
        for k in range(5):
            self.bottle(-8.9 + 0.12 * k, -1.65, y + 0.75, r.choice([(0.85, 0.55, 0.65), (0.70, 0.80, 0.90), (0.95, 0.85, 0.40)]), (0.95, 0.95, 0.95), 0.10 + 0.04 * r.random())
        self.p.chair(self.X(-8.5), self.Y(-1.15), y + self.E, math.pi / 2, (0.95, 0.93, 0.88))
        self.coat_hanger(-6.6, 5.85, y + 2.0, -math.pi / 2, (0.80, 0.10, 0.15))
        self.shoes(-9.4, 5.1, y, 0.8, (0.70, 0.08, 0.10))
        self.shoes(-7.0, 1.8, y, 2.0, (0.05, 0.05, 0.05))
        self.lamp(-6.2, 5.3, y, 1.5, floor=True, shade=(0.98, 0.90, 0.80))
        self.p.plant(self.X(-6.0), self.Y(-1.4), y + self.E)
        self.p.painting(self.X(-15.85), self.Y(2.0), y + self.E + 2.0, 1.2, 0.8, 0, 51)
        for x in (-13, -8):
            self.curtains("x", 6, x, 1.3, -1, y, y + 3.2, (0.90, 0.78, 0.76))
        for z in (4.6, -0.4):
            self.curtains("z", -16, z, 1.3, 1, y, y + 3.2, (0.90, 0.78, 0.76))
        # salle de bains (ouest, cote jardin)
        self.bathtub(-15.2, -13.1, -9.9, -9.05, y)
        self.towel(-12.9, -9.88, y + 1.3, -math.pi / 2, (0.95, 0.93, 0.88), 0.6)
        self.basin(-11.0, -2.35, math.pi / 2, y, 1.6)
        self.mirror(-11.0, -2.08, y + 1.75, math.pi / 2, 1.4, 0.9)
        self.toilet(-7.0, -2.4, math.pi / 2, y)
        self.block(-16.0, -14.6, -3.4, -2.0, y, y + 0.02, "marble", (0.85, 0.85, 0.84))  # douche
        self.block(-14.62, -14.6, -3.4, -2.0, y, y + 2.1, "carglass", (0.75, 0.82, 0.85))
        details_m = Mesh()
        details.tube(details_m, (0, 0, 0), (0, 0, 2.05), 0.015, "chrome", (0.75, 0.75, 0.77), 6)
        details.tube(details_m, (0, 0, 2.05), (0.3, 0, 2.05), 0.012, "chrome", (0.75, 0.75, 0.77), 6)
        details_m.prism(circle(0.3, 0, 0.1, 10), 1.98, 2.02, "chrome", (0.75, 0.75, 0.77))
        self.put(details_m, -15.9, -2.7, y)
        for k, c in enumerate(((0.92, 0.90, 0.85), (0.55, 0.70, 0.78), (0.92, 0.90, 0.85))):
            self.towel(-9.6 + 0.55 * k, -2.08, y + 1.35, -math.pi / 2, c)
        self.p.rug(self.X(-11.0), self.Y(-3.2), y + self.E, 1.4, 0.7, (0.55, 0.70, 0.78))
        self.p.plant(self.X(-15.4), self.Y(-6.0), y + self.E)
        self.p.cabinet(self.X(-15.7), self.Y(-7.5), y + self.E, 1.0, 0.45, 1.9, 0.0, doors=2, tint=(0.95, 0.94, 0.92), layer="trim")
        for x in (-14, -7):
            self.curtains("x", -10, x, 1.2, 1, y, y + 3.2, (0.95, 0.95, 0.92), False)
        # chambre du Don (est, cote rue)
        self.p.rug(self.X(10.5), self.Y(1.6), y + self.E, 3.6, 3.0, (0.30, 0.07, 0.08))
        self.p.bed(self.X(10.5), self.Y(-0.9), y + self.E, -math.pi / 2, 2.0, (0.35, 0.07, 0.09))
        for x in (9.1, 11.9):
            self.nightstand(x, -1.75, -math.pi / 2, y, True, "livres" if x > 10 else "verre")
        self.p.painting(self.X(10.5), self.Y(-1.85), y + self.E + 2.2, 1.6, 1.0, -math.pi / 2, 61)
        self.p.cabinet(self.X(5.35), self.Y(4.6), y + self.E, 2.2, 0.6, 2.3, 0.0, doors=3, tint=(0.40, 0.26, 0.18))
        self.p.cabinet(self.X(15.7), self.Y(4.4), y + self.E, 1.6, 0.5, 1.0, math.pi, doors=4, tint=(0.40, 0.26, 0.18))
        self.sideboard_top(15.7, 4.4, y + 1.0, 71, math.pi)
        self.p.sofa(self.X(13.6), self.Y(5.3), y + self.E, math.pi / 2, 1.0, (0.30, 0.18, 0.12))
        self.lamp(14.5, 5.5, y, 1.55, floor=True)
        self.newspaper(13.6, 5.2, y + 0.38, 0.3)
        m = Mesh()  # valet : costume du lendemain
        details.tube(m, (0, 0, 0), (0, 0, 1.1), 0.02, "wood", DARKWOOD, 6)
        m.prism(circle(0, 0, 0.18, 8), 0, 0.03, "wood", DARKWOOD)
        m.box(F0, -0.06, 0.06, -0.24, 0.24, 0.5, 1.12, "fabric", (0.10, 0.10, 0.12), bottom=True)
        self.put(m, 7.2, 4.9, y, 0.3)
        self.shoes(8.9, 1.1, y, -1.2, (0.20, 0.08, 0.05))
        self.shoes(12.2, 0.9, y, -1.8, (0.05, 0.05, 0.05))
        for x in (8, 13):
            self.curtains("x", 6, x, 1.3, -1, y, y + 3.2, (0.35, 0.07, 0.09))
        self.curtains("z", 16, 2, 1.3, -1, y, y + 3.2, (0.35, 0.07, 0.09))
        # salle de billard (est, cote jardin)
        self.billiard(10.5, -6.0, y)
        for x in (9.6, 11.4):
            self.lamp(x, -6.0, y + 2.25, 0.0, shade=(0.20, 0.45, 0.25), base=BRASS)
        for x in (9.6, 11.4):
            self.block(x - 0.005, x + 0.005, -6.005, -5.995, y + 2.25, y + 3.35, "bronze", BRASS)
        m = Mesh()  # porte-queues
        m.box(F0, -0.03, 0.03, -0.5, 0.5, 0.0, 0.1, "wood", DARKWOOD, bottom=True)
        m.box(F0, -0.03, 0.03, -0.5, 0.5, 1.1, 1.2, "wood", DARKWOOD, bottom=True)
        for k in range(6):
            details.tube(m, (0.05, -0.4 + 0.16 * k, 0.05), (0.05, -0.4 + 0.16 * k, 1.5), 0.012, "wood", (0.80, 0.62, 0.40), 5)
        self.put(m, 15.85, -6.0, y + 0.3, math.pi)
        self.p.sofa(self.X(6.2), self.Y(-6.5), y + self.E, 0.0, 1.0, (0.20, 0.14, 0.10))
        self.p.sofa(self.X(6.2), self.Y(-8.9), y + self.E, 0.0, 1.0, (0.20, 0.14, 0.10))
        self.p.table(self.X(6.2), self.Y(-7.7), y + self.E, 0.6, 0.6, 0.0, 0.55, "wood", DARKWOOD)
        self.ashtray(6.2, -7.7, y + 0.55)
        self.glass(6.1, -7.5, y + 0.55, (0.55, 0.30, 0.05))
        self.p.cabinet(self.X(10.5), self.Y(-9.7), y + self.E, 2.4, 0.5, 1.0, -math.pi / 2, doors=4, tint=DARKWOOD)
        for k in range(4):
            self.bottle(9.7 + 0.5 * k, -9.7, y + 1.0, r.choice([(0.45, 0.25, 0.05), (0.60, 0.40, 0.10), (0.05, 0.16, 0.07)]), CREAM, 0.26)
        self.p.painting(self.X(10.5), self.Y(-2.15), y + self.E + 2.0, 1.8, 1.1, math.pi / 2, 62)
        for x in (7.5, 10):
            self.curtains("x", -10, x, 1.2, 1, y, y + 3.2, (0.20, 0.30, 0.22))
        self.curtains("z", 16, -6, 1.3, -1, y, y + 3.2, (0.20, 0.30, 0.22))
        # palier et galerie
        self.p.plant(self.X(-2.2), self.Y(-5.6), y + self.E)
        self.p.plant(self.X(2.2), self.Y(-5.6), y + self.E)
        m = Mesh()  # banquette
        m.box(F0, -0.2, 0.2, -0.6, 0.6, 0.3, 0.45, "fabric", VELVET, bottom=True)
        for b in (-0.55, 0.55):
            m.box(F0, -0.18, 0.18, b - 0.04, b + 0.04, 0, 0.3, "wood", DARKWOOD)
        self.put(m, -4.6, 4.2, y, 0.0, (0.2, 0.6, 0.45))
        self.p.painting(self.X(-4.85), self.Y(0.5), y + self.E + 1.8, 1.2, 0.9, 0, 52)
        self.p.painting(self.X(4.85), self.Y(0.5), y + self.E + 1.8, 1.2, 0.9, math.pi, 53)
