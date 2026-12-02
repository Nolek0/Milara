"""Outils de geometrie pour fabriquer les morceaux de ville (.mdl) et les collisions (.col).

Repere de travail : (x, y, h) avec y vers le nord. Le jeu recoit (x, h, -y).
"""
import math
import pathlib
import struct
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from materials import LAYERS  # noqa: E402

LAYER = {name: i for i, name in enumerate(LAYERS)}
# Matieres dessinees par assets/shaders/box.frag, sans photo.
LAYER.update(shop=64, facade=65, curtain=66, ground=67, glow=68, leaves=69, water=70, earth=71, paint=72, carglass=73, chrome=74, carred=75)
SCALE = {name: spec["scale"] for name, spec in LAYERS.items()}
VERTEX = np.dtype([("p", "<f4", 3), ("n", "i1", 4), ("uv", "<f4", 2), ("c", "u1", 4)])


class Mesh:
    rounded = False  # colonnes a normales lisses

    def __init__(self):
        self.p, self.n, self.uv, self.c, self.sky, self.index = [], [], [], [], [], []

    def face(self, points, layer, tint=(1, 1, 1), uv=None, sky=1.0):
        """Polygone convexe, points dans le sens inverse des aiguilles vus de dehors."""
        pts = [np.array(q, float) for q in points]
        n = np.zeros(3)
        for a, b in zip(pts, pts[1:] + pts[:1]):
            n += np.cross(a, b)
        length = np.linalg.norm(n)
        if length < 1e-7:
            return
        n /= length
        if uv is None:
            s = SCALE.get(layer, 1.0) or 1.0
            if abs(n[2]) > 0.8:
                uv = [(q[0] / s, -q[1] / s) for q in pts]
            else:
                side = np.array([-n[1], n[0], 0.0])
                side /= np.linalg.norm(side)
                uv = [(q.dot(side) / s, -q[2] / s) for q in pts]
        skies = sky if isinstance(sky, (list, tuple)) else [sky] * len(pts)
        base = len(self.p)
        number = LAYER[layer]
        for q, t, k in zip(pts, uv, skies):
            self.p.append((q[0], q[2], -q[1]))
            self.n.append((n[0], n[2], -n[1]))
            self.uv.append(t)
            self.c.append((*tint, number))
            self.sky.append(k)
        for i in range(1, len(pts) - 1):
            self.index += [base, base + i, base + i + 1]

    def smooth(self, points, normals, layer, tint=(1, 1, 1), sky=1.0, uv=None):
        """Polygone convexe dont chaque point a sa normale."""
        before = len(self.n)
        self.face(points, layer, tint, uv, sky)
        if len(self.n) == before:
            return
        for k, n in enumerate(normals):
            n = np.array(n, float)
            n /= max(np.linalg.norm(n), 1e-9)
            self.n[before + k] = (n[0], n[2], -n[1])

    def box(self, frame, u0, u1, v0, v1, h0, h1, layer, tint=(1, 1, 1), bottom=False, sky=1.0):
        a, b, c, d = (frame(u0, v0), frame(u1, v0), frame(u1, v1), frame(u0, v1))

        def at(q, h):
            return (q[0], q[1], h)

        for p, q in ((a, b), (b, c), (c, d), (d, a)):
            self.face([at(p, h0), at(q, h0), at(q, h1), at(p, h1)], layer, tint, sky=sky)
        self.face([at(a, h1), at(b, h1), at(c, h1), at(d, h1)], layer, tint, sky=sky)
        if bottom:
            self.face([at(d, h0), at(c, h0), at(b, h0), at(a, h0)], layer, tint, sky=0.4)

    def prism(self, ring, h0, h1, layer, tint=(1, 1, 1), top=None, taper=1.0, cap=True):
        """Colonne a section quelconque (sens inverse des aiguilles), retrecie vers le haut."""
        cx = sum(q[0] for q in ring) / len(ring)
        cy = sum(q[1] for q in ring) / len(ring)
        high = [(cx + (q[0] - cx) * taper, cy + (q[1] - cy) * taper) for q in ring]
        for a, b, c, d in zip(ring, ring[1:] + ring[:1], high[1:] + high[:1], high):
            pts = [(*a, h0), (*b, h0), (cx, cy, h1)] if taper < 1e-3 else [(*a, h0), (*b, h0), (*c, h1), (*d, h1)]
            if self.rounded and len(ring) > 4:
                span = max(math.hypot(a[0] - cx, a[1] - cy), 1e-6)
                up = span * (1 - taper) / max(h1 - h0, 1e-6)
                na, nb = (a[0] - cx, a[1] - cy, up * span), (b[0] - cx, b[1] - cy, up * span)
                nm = (na[0] + nb[0], na[1] + nb[1], 2 * up * span)
                self.smooth(pts, [na, nb, nm] if taper < 1e-3 else [na, nb, nb, na], layer, tint)
            else:
                self.face(pts, layer, tint)
        if cap and taper > 1e-3:
            self.face([(*q, h1) for q in high], top or layer, tint)

    def write(self, path):
        if not self.index:
            return 0
        v = np.zeros(len(self.p), VERTEX)
        v["p"] = self.p
        v["n"][:, :3] = np.round(np.array(self.n) * 127)
        v["n"][:, 3] = np.round(np.clip(self.sky, 0, 1) * 127)
        v["uv"] = np.array(self.uv, np.float32)
        c = np.array(self.c, float)
        v["c"][:, :3] = np.clip(np.round(c[:, :3] * 255), 0, 255)
        v["c"][:, 3] = c[:, 3]
        v, inverse = np.unique(v, return_inverse=True)
        index = inverse.ravel()[np.array(self.index)].astype("<u4")
        pathlib.Path(path).parent.mkdir(parents=True, exist_ok=True)
        with open(path, "wb") as out:
            out.write(struct.pack("<4sIII6f", b"MILM", 2, len(v), len(index), *v["p"].min(0), *v["p"].max(0)))
            out.write(v.tobytes())
            out.write(index.tobytes())
        return len(index) // 3


class Solid:
    """Triangles de collision."""

    def __init__(self):
        self.p, self.index = [], []

    def face(self, points):
        base = len(self.p)
        self.p += [(q[0], q[2], -q[1]) for q in points]
        for i in range(1, len(points) - 1):
            self.index += [base, base + i, base + i + 1]

    def ring(self, ring, h0, h1, cap=False):
        for a, b in zip(ring, ring[1:] + ring[:1]):
            self.face([(*a, h0), (*b, h0), (*b, h1), (*a, h1)])
        if cap:
            self.face([(*q, h1) for q in ring])


def write_solids(path, solids):
    with open(path, "wb") as out:
        out.write(struct.pack("<4sII", b"MILC", 1, len(solids)))
        for s in solids:
            p, i = np.array(s.p, "<f4"), np.array(s.index, "<u4")
            out.write(struct.pack("<II", len(p), len(i)))
            out.write(p.tobytes())
            out.write(i.tobytes())


def circle(x, y, r, n, start=0.0):
    return [(x + r * math.cos(start + 2 * math.pi * i / n), y + r * math.sin(start + 2 * math.pi * i / n)) for i in range(n)]


def local(x, y, ux, uy):
    """Repere pose au sol : u le long de (ux, uy), v a sa gauche."""
    return lambda u, v: (x + u * ux - v * uy, y + u * uy + v * ux)


# --- Cathedrale : gothique, dessin propre a Milara ---

def cathedral(mesh, solid, x, y, ux, uy):
    f = local(x, y, ux, uy)
    marble, shadow, dark = (1.0, 0.92, 0.84), (0.86, 0.78, 0.71), (0.30, 0.30, 0.34)
    gold = (1.0, 0.72, 0.22)

    def box(u0, u1, v0, v1, h0, h1, tint=marble, layer="marble", sky=1.0):
        mesh.box(f, u0, u1, v0, v1, h0, h1, layer, tint, sky=sky)

    def block(u0, u1, v0, v1, h):
        solid.ring([f(u0, v0), f(u1, v0), f(u1, v1), f(u0, v1)], 0, h, True)

    def spire(u, v, w, h0, h1, body):
        """Pinacle : un fut carre, puis une fleche."""
        box(u - w, u + w, v - w, v + w, h0, h0 + body)
        box(u - w * 1.3, u + w * 1.3, v - w * 1.3, v + w * 1.3, h0 + body, h0 + body + 0.5, shadow)
        mesh.prism([f(u - w, v - w), f(u + w, v - w), f(u + w, v + w), f(u - w, v + w)], h0 + body + 0.5, h1, "marble", marble, taper=0.0)

    def slope(u0, u1, v0, h0, v1, h1, tint=shadow):
        pts = [(*f(u0, v0), h0), (*f(u1, v0), h0), (*f(u1, v1), h1), (*f(u0, v1), h1)]
        mesh.face(pts if v0 < v1 else pts[::-1], "marble", tint)

    def arch(cu, cv, w, h0, h1, axis, push, layer="glass", tint=(1, 1, 1)):
        """Baie en arc brise, posee contre un mur. axis 'u' : mur le long de u, 'v' : mur en travers."""
        outline = [(-w, h0), (w, h0), (w, h1 - w * 1.8)]
        outline += [(w * (1 - t) ** 0.6 * 1.0, h1 - w * 1.8 + w * 1.8 * t) for t in (0.3, 0.6, 0.85)]
        outline += [(0, h1)]
        outline += [(-q[0], q[1]) for q in outline[2:-1][::-1]]
        pts = [(*(f(cu + a, cv + push) if axis == "u" else f(cu + push, cv + a)), h) for a, h in outline]
        s = np.sum([np.cross(a, b) for a, b in zip(np.array(pts), np.array(pts[1:] + pts[:1]))], 0)
        out = np.array([*f(0, 1), 0]) - np.array([*f(0, 0), 0]) if axis == "u" else np.array([*f(1, 0), 0]) - np.array([*f(0, 0), 0])
        if s.dot(out) * push < 0:
            pts = pts[::-1]
        mesh.face(pts, layer, tint)

    # Parvis en marches.
    for i in range(4):
        e = 9 - i * 1.6
        box(-84 - e, 74 + e, -46 - e, 46 + e, 0, 0.16 * (i + 1), (0.80, 0.76, 0.70), "stone")
        solid.ring([f(-84 - e, -46 - e), f(74 + e, -46 - e), f(74 + e, 46 + e), f(-84 - e, 46 + e)], 0, 0.16 * (i + 1), True)
    g = 0.64
    # Cinq nefs en gradins.
    box(-60, 62, -27, 27, g, 24, sky=0.9)
    box(-60, 62, -18, 18, 24, 35)
    box(-62, 62, -9.5, 9.5, 35, 47)
    for s in (-1, 1):
        slope(-60, 62, s * 27, 24, s * 18, 27.5)
        slope(-60, 62, s * 18, 35, s * 9.5, 38.5)
        slope(-62, 62, s * 9.5, 47, 0, 54)
    # Transept.
    box(-24, 4, -43, 43, g, 40)
    for a, b, rise in ((-24, -10, 1), (4, -10, -1)):
        pts = [(*f(a, -43), 40), (*f(a, 43), 40), (*f(b, 43), 49), (*f(b, -43), 49)]
        mesh.face(pts[::-1] if rise > 0 else pts, "marble", shadow)
    for s in (-1, 1):
        tri = [(*f(-24, s * 43), 40), (*f(4, s * 43), 40), (*f(-10, s * 43), 49)]
        mesh.face(tri if s < 0 else tri[::-1], "marble", marble)
        arch(-10, s * 43, 5.2, 10, 37, "u", 0.2 * s)
        for u in (-19, -1):
            arch(u, s * 43, 2.0, 9, 30, "u", 0.2 * s)
        for u in (-24, -16.5, -3.5, 4):
            box(u - 1.2, u + 1.2, min(s * 43, s * 46.5), max(s * 43, s * 46.5), g, 38)
            spire(u, s * 44.6, 1.1, 38, 58, 5)
    # Abside a pans.
    ring = [f(-58 + 21 * math.cos(t), 21 * math.sin(t)) for t in np.linspace(math.pi / 2, math.pi * 1.5, 7)]
    ring = ring + [f(-58, -21)] if False else ring
    mesh.prism(ring, g, 38, "marble", marble)
    mesh.prism(ring, 38, 50, "marble", shadow, taper=0.12)
    solid.ring(ring, 0, 38, True)
    for i, t in enumerate(np.linspace(math.pi / 2, math.pi * 1.5, 7)):
        c, s_ = math.cos(t), math.sin(t)
        spire(-58 + 22.5 * c, 22.5 * s_, 1.2, g, 56, 38)
        if i < 6:
            a = t + math.pi / 12
            p0, p1 = (-58 + 20.6 * math.cos(a - 0.12), 20.6 * math.sin(a - 0.12)), (-58 + 20.6 * math.cos(a + 0.12), 20.6 * math.sin(a + 0.12))
            mesh.face([(*f(*p0), 8), (*f(*p1), 8), (*f(*p1), 31), (*f(*p0), 31)], "glass")
    # Contreforts, arcs-boutants et pinacles : la foret de pierre.
    for u in np.arange(-54, 60, 9.5):
        if -28 < u < 8:
            continue
        for s in (-1, 1):
            lo, hi = sorted((s * 27, s * 31))
            box(u - 0.9, u + 0.9, lo, hi, g, 26)
            spire(u, s * 29.2, 0.95, 26, 44, 4)
            lo, hi = sorted((s * 17.2, s * 19))
            box(u - 0.7, u + 0.7, lo, hi, 27, 37)
            spire(u, s * 18, 0.8, 37, 53, 3.5)
            spire(u, s * 9.6, 0.7, 47, 63, 3)
            for v0, h0, v1, h1 in ((29, 30, 18.5, 35.5), (18, 40, 9.6, 45)):  # arcs-boutants
                a, b = s * v0, s * v1
                for du, flip in ((-0.35, 1), (0.35, -1)):
                    pts = [(*f(u + du, a), h0 - 1.2), (*f(u + du, a), h0), (*f(u + du, b), h1), (*f(u + du, b), h1 - 1.6)]
                    mesh.face(pts if flip * s > 0 else pts[::-1], "marble", marble)
                top = [(*f(u - 0.35, a), h0), (*f(u + 0.35, a), h0), (*f(u + 0.35, b), h1), (*f(u - 0.35, b), h1)]
                mesh.face(top[::-1] if s > 0 else top, "marble", marble)
            if u + 9.5 < 60 and not -28 < u + 9.5 < 8:
                arch(u + 4.75, s * 27, 2.2, 7, 21, "u", 0.15 * s)
                arch(u + 4.75, s * 18, 1.6, 28.5, 34.4, "u", 0.15 * s)
                arch(u + 4.75, s * 9.5, 1.7, 39.5, 46.4, "u", 0.15 * s)
    # Facade : pignon en escalier, piliers, portails et rosace.
    for v0, v1, h in ((-31, -18.5, 33), (-18.5, -8, 45), (-8, 8, 60), (8, 18.5, 45), (18.5, 31, 33)):
        box(62, 66, v0, v1, g, h)
        steps = 4
        for i in range(steps):
            a, b = v0 + (v1 - v0) * i / (2 * steps), v1 - (v1 - v0) * i / (2 * steps)
            box(62.6, 65.4, a, b, h + i * 1.6, h + (i + 1) * 1.6, shadow if i % 2 else marble)
    # Petits pinacles au-dessus de la facade.
    for v0, v1, h in ((-29.3, -20.2, 33), (-16.8, -9.7, 45), (-6.3, 6.3, 60), (9.7, 16.8, 45), (20.2, 29.3, 33)):
        half = (v1 - v0) / 2
        for i in range(-3, 4):
            c = (v0 + v1) / 2 + half * i / 3.2
            spire(64.5, c, 0.45, h + 1.6 * max(0, 3.6 - abs(i)), h + 8 + 1.6 * max(0, 3.6 - abs(i)), 2.2)
    for v, h in ((-31, 34), (-18.5, 46), (-8, 60), (8, 60), (18.5, 46), (31, 34)):
        box(64, 69, v - 1.7, v + 1.7, g, h)
        for i in range(3):
            box(64, 69.6 - i * 0.2, v - 2.0, v + 2.0, 8 + i * (h - 12) / 3, 8.6 + i * (h - 12) / 3, shadow)
        spire(66.5, v, 1.5, h, h + 19, 6)
    for v, w, h in ((-25, 3.0, 11), (-13.2, 3.4, 13), (0, 4.6, 18), (13.2, 3.4, 13), (25, 3.0, 11)):
        arch(66, v, w + 0.9, g, h + 2.2, "v", 0.25, "marble", shadow)
        arch(66, v, w, g, h, "v", 0.45, "wood", (0.55, 0.42, 0.34))
        tri = [(*f(66.7, v - w - 1.4), h * 0.72), (*f(66.7, v + w + 1.4), h * 0.72), (*f(66.7, v), h + 6)]
        rim = [(*f(66.6, v - w - 1.4), h * 0.72), (*f(66.6, v), h + 6), (*f(66.6, v), h + 4.6), (*f(66.6, v - w - 0.2), h * 0.72)]
        mesh.face(rim[::-1], "marble", marble)
        rim = [(*f(66.6, v + w + 1.4), h * 0.72), (*f(66.6, v), h + 6), (*f(66.6, v), h + 4.6), (*f(66.6, v + w + 0.2), h * 0.72)]
        mesh.face(rim, "marble", marble)
        del tri
    rose = [(*f(66.3, 8.0 * 0.82 * math.cos(t)), 34 + 6.6 * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 28, endpoint=False)]
    mesh.face(rose, "glass")
    for i in range(12):
        t = math.pi * i / 6
        c, s_ = math.cos(t), math.sin(t)
        p = [(1.0 * c - 0.16 * s_, 1.0 * s_ + 0.16 * c), (6.5 * c - 0.16 * s_, 6.5 * s_ + 0.16 * c),
             (6.5 * c + 0.16 * s_, 6.5 * s_ - 0.16 * c), (1.0 * c + 0.16 * s_, 1.0 * s_ - 0.16 * c)]
        mesh.face([(*f(66.5, a), 34 + b) for a, b in p][::-1], "marble", marble)
    for v in (-13.2, 13.2):
        arch(66, v, 2.4, 22, 38, "v", 0.2)
    for v in (-25, 25):
        arch(66, v, 1.8, 17, 28, "v", 0.2)
    # Tour-lanterne et fleche.
    def octagon(r):
        return [f(-10 + r * math.cos(math.pi / 8 + math.pi * i / 4), r * math.sin(math.pi / 8 + math.pi * i / 4)) for i in range(8)]
    mesh.prism(octagon(13.5), 44, 64, "marble", marble)
    mesh.prism(octagon(14.4), 64, 65.2, "marble", shadow)
    for i in range(8):
        t = math.pi * i / 4
        c, s_ = math.cos(t), math.sin(t)
        e = 12.58
        a, b = (-10 + e * c + 1.8 * s_, e * s_ - 1.8 * c), (-10 + e * c - 1.8 * s_, e * s_ + 1.8 * c)
        mesh.face([(*f(*a), 49), (*f(*b), 49), (*f(*b), 61), (*f(*a), 61)], "glass")
        t += math.pi / 8
        spire(-10 + 14.2 * math.cos(t), 14.2 * math.sin(t), 1.1, 60, 84, 7)
        spire(-10 + 8.2 * math.cos(t), 8.2 * math.sin(t), 0.8, 74, 92, 5)
    mesh.prism(octagon(10.5), 65.2, 76, "marble", marble, taper=0.72)
    mesh.prism(octagon(6.0), 76, 92, "marble", marble, taper=0.7)
    mesh.prism(octagon(4.6), 92, 93, "marble", shadow)
    mesh.prism(octagon(3.6), 93, 124, "marble", marble, taper=0.06)
    mesh.prism(octagon(0.9), 123, 125, "marble", gold)
    mesh.prism(octagon(0.5), 125, 130, "marble", gold, taper=0.0)
    for c in ((-60, 70, -31.5, 31.5, 26), (-24, 4, -46.5, 46.5, 40)):
        block(*c)
    return dark


# --- Gratte-ciel ---

def tower(mesh, solid, x, y, kind, height, radius, turn, tint):
    """Tour de verre : la section change avec la hauteur."""
    n = 28
    levels = max(8, int(height / 9))

    def section(t):
        twist, size, power, sx, sy = turn, 1.0, 2.0, 1.0, 1.0
        if kind == "torsade":
            twist += t * 1.7
            power, size = 4.5, 1.0 - 0.16 * t
        elif kind == "voile":
            power, sy = 2.4, 0.62
            size = math.sin(0.55 + t * 1.75) ** 0.8
            sx = 1.0 - 0.25 * t
        elif kind == "obus":
            power, size = 2.0, math.sqrt(max(1 - (max(t - 0.12, 0) / 0.89) ** 3.2, 0.0)) * (0.86 + 0.14 * math.sin(math.pi * min(t / 0.5, 1) / 2))
        elif kind == "gradins":
            power, size = 8.0, 1.0 - 0.17 * math.floor(t * 4.999)
        elif kind == "lame":
            power, sx, sy, size = 5.0, 1.25, 0.5, 1.0 - 0.45 * max(t - 0.55, 0)
        elif kind == "sablier":
            power, size = 2.6, 0.72 + 0.30 * (2 * t - 0.9) ** 2
        ring = []
        for i in range(n):
            a = 2 * math.pi * i / n
            c, s = math.cos(a), math.sin(a)
            r = (abs(c) ** power + abs(s) ** power) ** (-1 / power) * radius * size
            px, py = r * c * sx, r * s * sy
            ring.append((x + px * math.cos(twist) - py * math.sin(twist), y + px * math.sin(twist) + py * math.cos(twist)))
        return ring

    rings = [(section(k / levels), 5.0 + (height - 5.0) * k / levels) for k in range(levels + 1)]
    base = [(x + (q[0] - x) * 0.93, y + (q[1] - y) * 0.93) for q in rings[0][0]]
    step = 2 * math.pi * radius / n
    for (low, h0), (high, h1) in zip(rings, rings[1:]):
        if kind == "gradins" and math.dist(low[0], high[0]) > 0.5:
            mesh.face([(*q, h1) for q in low], "trim", (0.5, 0.52, 0.5))
            low_top = low
            for i in range(n):
                j = (i + 1) % n
                mesh.face([(*low_top[i], h0), (*low_top[j], h0), (*low_top[j], h1), (*low_top[i], h1)], "curtain", tint,
                          [(i * step, -h0), ((i + 1) * step, -h0), ((i + 1) * step, -h1), (i * step, -h1)])
            continue
        for i in range(n):
            j = (i + 1) % n
            mesh.face([(*low[i], h0), (*low[j], h0), (*high[j], h1), (*high[i], h1)], "curtain", tint,
                      [(i * step, -h0), ((i + 1) * step, -h0), ((i + 1) * step, -h1), (i * step, -h1)])
    mesh.face([(*q, rings[-1][1]) for q in rings[-1][0]], "metal")
    mesh.face([(*q, 5.0) for q in rings[0][0]][::-1], "trim", (0.5, 0.5, 0.5), sky=0.5)
    for i in range(n):  # hall d'entree en retrait
        j = (i + 1) % n
        w = math.dist(base[i], base[j])
        mesh.face([(*base[i], 0), (*base[j], 0), (*base[j], 5.0), (*base[i], 5.0)], "shop", (1, 1, 1),
                  [(0, 1), (1, 1), (1, 0), (0, 0)], sky=0.6)
        del w
    solid.ring(base, 0, height)
    if kind in ("torsade", "lame", "gradins"):
        mesh.prism(circle(x, y, 1.1, 6), height, height + 26, "metal", (2.0, 2.0, 2.0) and (1, 1, 1), taper=0.12)


# --- Garniture ---

def tree(mesh, x, y, size, rng):
    tone = 0.75 + 0.35 * rng.random()
    tint = (0.20 * tone, 0.34 * tone, 0.10 * tone)
    mesh.prism(circle(x, y, 0.16 * size, 5), 0, 2.6 * size, "wood", (0.55, 0.45, 0.38), taper=0.7, cap=False)
    for k in range(3):
        a = 2.1 * k + rng.random()
        off = 0.55 * size if k else 0.0
        cx, cy, ch = x + off * math.cos(a), y + off * math.sin(a), (3.6 + 0.5 * k) * size
        r = (1.35 - 0.18 * k) * size
        rows = [(-1.0, 0.0), (-0.55, 0.85), (0.15, 1.0), (0.75, 0.66), (1.0, 0.0)]
        for (z0, r0), (z1, r1) in zip(rows, rows[1:]):
            for i in range(7):
                a0, a1 = 2 * math.pi * i / 7, 2 * math.pi * (i + 1) / 7
                p = [(cx + r * r0 * math.cos(a0), cy + r * r0 * math.sin(a0), ch + r * z0), (cx + r * r0 * math.cos(a1), cy + r * r0 * math.sin(a1), ch + r * z0),
                     (cx + r * r1 * math.cos(a1), cy + r * r1 * math.sin(a1), ch + r * z1), (cx + r * r1 * math.cos(a0), cy + r * r1 * math.sin(a0), ch + r * z1)]
                if r0 == 0:
                    p = p[1:]
                    p = [p[0], p[1], p[2]]
                elif r1 == 0:
                    p = p[:3]
                mesh.face(p, "leaves", tint, sky=0.65 + 0.35 * (z0 + 1) / 2)


def lamp(mesh, x, y, dx, dy):
    """Lampadaire double, bras tourne vers (dx, dy)."""
    f = local(x, y, dx, dy)
    iron = (0.16, 0.19, 0.17)  # fonte vert sombre, texture de bronze
    mesh.prism(circle(x, y, 0.16, 8), 0, 0.9, "bronze", iron, taper=0.6, cap=False)
    mesh.prism(circle(x, y, 0.08, 8), 0.9, 6.2, "bronze", iron, taper=0.7, cap=False)
    mesh.box(f, -0.1, 1.5, -0.05, 0.05, 6.1, 6.2, "bronze", iron, bottom=True)
    mesh.box(f, 0.95, 1.65, -0.17, 0.17, 6.1, 6.24, "bronze", iron, bottom=True)  # chapeau de la lanterne
    mesh.box(f, 1.0, 1.6, -0.14, 0.14, 5.98, 6.1, "glow", (1.0, 0.85, 0.60), bottom=True)


def bench(mesh, x, y, dx, dy):
    f = local(x, y, dx, dy)
    for k in range(3):
        mesh.box(f, -0.9, 0.9, -0.22 + 0.15 * k, -0.10 + 0.15 * k, 0.42, 0.46, "planks", bottom=True)
    for k in range(2):
        mesh.box(f, -0.9, 0.9, 0.22, 0.25, 0.56 + 0.20 * k, 0.70 + 0.20 * k, "planks", bottom=True)
    for u in (-0.75, 0.68):
        mesh.box(f, u, u + 0.07, -0.2, 0.24, 0, 0.40, "metal")
