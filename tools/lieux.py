"""Les lieux du jeu : batiments ou l'on entre vraiment (villa, garage, bar, boutique...).

Chaque lieu est dessine dans son propre repere : x vers la droite, y vers le fond, la rue est du cote y negatif.
make_ville.py choisit le terrain, puis appelle build(). Lumieres des pieces calculees par sommet (pas de lampe en temps reel).
Plans et decors propres a Milara.
"""
import math
import random

import numpy as np

import details
import villa
from citymesh import Mesh, Solid, circle, local

F0 = local(0, 0, 1, 0)
WHITE, CREAM, DARK = (0.95, 0.93, 0.89), (0.90, 0.83, 0.70), (0.06, 0.06, 0.065)
WOOD, GOLD = (1.0, 0.86, 0.72), (0.80, 0.58, 0.22)
WARM, COOL = (1.0, 0.86, 0.66), (0.92, 0.97, 1.0)

# nom : (titre, largeur, profondeur, centre vise, rayon de recherche)
LOTS = {
    "villa_ferrante": ("Villa Ferrante", 62, 53, (430, 420), 760),
    "garage_marco": ("Garage de Marco", 22, 18, (560, -330), 420),
    "appartement_luca": ("Appartement de Luca", 14, 13, (330, -200), 350),
    "boutique": ("Sartoria Moda", 16, 13, (160, -260), 330),
    "bar_gatto_nero": ("Bar Gatto Nero", 16, 14, (700, -260), 420),
    "galerie": ("Galleria Carvelli", 26, 22, (-230, 180), 380),
    "commissariat": ("Commissariat", 24, 20, (-260, -260), 420),
    "fourriere": ("Fourriere", 40, 30, (-500, -600), 600),
    "entrepot_varrone": ("Entrepot Varrone", 44, 32, (1130, -640), 520),
    "villa_colline": ("Villa des collines", 38, 34, (-1250, 1600), 700),
}


def soft(m, u0, u1, v0, v1, h0, h1, layer, tint, r=0.04, bevel=None):
    """Bloc aux aretes arrondies : coins ronds et dessus chanfreine, normales lisses."""
    r = max(min(r, (u1 - u0) / 2 - 1e-3, (v1 - v0) / 2 - 1e-3), 0.002)
    ring = []
    for cu, cv, start in ((u1 - r, v0 + r, -90), (u1 - r, v1 - r, 0), (u0 + r, v1 - r, 90), (u0 + r, v0 + r, 180)):
        for k in range(4):
            t = math.radians(start + 90 * k / 3)
            ring.append((cu + r * math.cos(t), cv + r * math.sin(t)))
    b = min(r if bevel is None else bevel, (h1 - h0) * 0.45)
    old = m.rounded
    m.rounded = True
    m.prism(ring, h0, h1 - b, layer, tint, cap=False)
    s = min(u1 - u0, v1 - v0)
    m.prism(ring, h1 - b, h1, layer, tint, taper=max((s - 2 * b) / s, 0.3))
    m.rounded = old


def leg(m, a, b, h0, h1, r, layer, tint):
    """Pied tourne : fuseau, bague et petit sabot."""
    hh = h1 - h0
    details.tube(m, (a, b, h0), (a, b, h0 + hh * 0.08), r * 0.8, layer, tint, 8, r * 0.7)
    details.tube(m, (a, b, h0 + hh * 0.08), (a, b, h0 + hh * 0.70), r * 0.7, layer, tint, 8, r)
    details.tube(m, (a, b, h0 + hh * 0.70), (a, b, h0 + hh * 0.76), r * 1.25, layer, tint, 8, r * 1.25)
    details.tube(m, (a, b, h0 + hh * 0.76), (a, b, h1), r, layer, tint, 8, r * 1.1)


class Place:
    def __init__(self, name, f, base):
        self.name, self.f, self.base = name, f, base
        self.shell, self.inside, self.solid = Mesh(), Mesh(), Solid()
        self.rooms, self.points, self.blocks, self.props, self.gardens = [], {}, [], [], []
        self.cellars = []  # sous-sols : le terrain y est creuse

    # --- outils ---
    def at(self, x, y, z):
        q = self.f(x, y)
        return (q[0], q[1], self.base + z)

    def light(self, p, room):
        """Lumiere d'une piece en un point : lampes, plus le jour qui entre."""
        if room is None:
            return 1.0
        total = room["amb"]
        for lx, ly, lz, power in room["lamps"]:
            d2 = (p[0] - lx) ** 2 + (p[1] - ly) ** 2 + (p[2] - lz) ** 2
            total += power / (1.0 + d2 * 0.16)
        return min(total, 1.0) * self.corner(p, room)

    @staticmethod
    def corner(p, room):
        """Ombre douce dans les angles (mur-sol, mur-plafond, coins) : la piece prend du volume."""
        x0, y0, x1, y1 = room["rect"]
        d = sorted((max(min(p[0] - x0, x1 - p[0]), 0.0), max(min(p[1] - y0, y1 - p[1]), 0.0),
                    max(min(p[2] - room["z"], room["z"] + room["h"] - p[2]), 0.0)))

        def near(v):
            t = min(v / 0.75, 1.0)
            return 1.0 - t * t * (3 - 2 * t)

        return (1.0 - 0.42 * near(d[1])) * (1.0 - 0.22 * near(d[2]))

    def room_at(self, x, y, z):
        for r in self.rooms:
            x0, y0, x1, y1 = r["rect"]
            if x0 - 0.02 <= x <= x1 + 0.02 and y0 - 0.02 <= y <= y1 + 0.02 and r["z"] - 0.05 <= z <= r["z"] + r["h"] + 0.05:
                return r
        return None

    def quad(self, mesh, pts, layer, tint, room=None, step=1.3):
        """Rectangle (4 points) coupe en petits carres pour porter la lumiere."""
        p = [np.array(q, float) for q in pts]
        us = vs = [0.0, 1.0]
        if room is not None:  # carres reguliers, plus une bande fine le long des bords pour l'ombre des angles
            def steps(length):
                n = max(1, int(math.ceil(length / step)))
                e = min(0.32 / max(length, 1e-6), 0.3)
                return sorted({0.0, 1.0, e, 1.0 - e, *[i / n for i in range(1, n)]})
            us, vs = steps(np.linalg.norm(p[1] - p[0])), steps(np.linalg.norm(p[3] - p[0]))
        tone = room["tone"] if room else (1, 1, 1)
        color = tuple(a * b for a, b in zip(tint, tone))

        def lerp(u, v):
            return (p[0] * (1 - u) + p[1] * u) * (1 - v) + (p[3] * (1 - u) + p[2] * u) * v

        for u0, u1 in zip(us, us[1:]):
            for v0, v1 in zip(vs, vs[1:]):
                c = [lerp(u0, v0), lerp(u1, v0), lerp(u1, v1), lerp(u0, v1)]
                mesh.face([self.at(*q) for q in c], layer, color, sky=[self.light(q, room) for q in c])

    def block(self, x0, y0, x1, y1, z0, z1, feet=True):
        """Mur invisible pour Luca (et pour les passants)."""
        ring = [self.f(x0, y0), self.f(x1, y0), self.f(x1, y1), self.f(x0, y1)]
        self.solid.ring(ring, self.base + z0, self.base + z1, True)
        self.solid.face([(*q, self.base + z0) for q in ring[::-1]])

    def floor_solid(self, x0, y0, x1, y1, z):
        self.solid.face([self.at(x0, y0, z), self.at(x1, y0, z), self.at(x1, y1, z), self.at(x0, y1, z)])

    # --- pieces ---
    def room(self, name, x0, y0, x1, y1, z=0.1, h=3.2, floor=("wood", (1, 1, 1)), wall=("plaster", CREAM), ceil=("plaster", WHITE),
             lamps=None, amb=0.22, tone=WARM, hole=None, hole_up=None, solid_floor=True):
        r = dict(name=name, rect=(x0, y0, x1, y1), z=z, h=h, floor=floor, wall=wall, ceil=ceil, lamps=[], amb=amb, tone=tone)
        if lamps is None:
            nx, ny = max(1, round((x1 - x0) / 5)), max(1, round((y1 - y0) / 5))
            lamps = [(x0 + (x1 - x0) * (i + 0.5) / nx, y0 + (y1 - y0) * (j + 0.5) / ny) for i in range(nx) for j in range(ny)]
        r["lamps"] = [(lx, ly, z + h - 0.6, 1.15) for lx, ly in lamps]
        self.rooms.append(r)
        for a, b, c, d in self.cut(x0, y0, x1, y1, hole):
            self.quad(self.inside, [(a, b, z), (c, b, z), (c, d, z), (a, d, z)], floor[0], floor[1], r)
            if solid_floor:
                self.floor_solid(a, b, c, d, z)
        for a, b, c, d in self.cut(x0, y0, x1, y1, hole_up):
            self.quad(self.inside, [(a, b, z + h), (a, d, z + h), (c, d, z + h), (c, b, z + h)], ceil[0], ceil[1], r)
            self.solid.face([self.at(a, b, z + h), self.at(a, d, z + h), self.at(c, d, z + h), self.at(c, b, z + h)])
        for lx, ly in lamps:
            self.lamp(lx, ly, z + h)
        return r

    @staticmethod
    def cut(x0, y0, x1, y1, hole):
        if not hole:
            return [(x0, y0, x1, y1)]
        a, b, c, d = hole
        return [q for q in ((x0, y0, x1, b), (x0, d, x1, y1), (x0, b, a, d), (c, b, x1, d)) if q[2] - q[0] > 0.01 and q[3] - q[1] > 0.01]

    def lamp(self, x, y, top):
        m = Mesh()
        details.tube(m, (0, 0, -0.45), (0, 0, 0), 0.012, "coat", DARK, 4)
        m.prism(circle(0, 0, 0.20, 10), -0.62, -0.45, "glow", (1.0, 0.88, 0.66), taper=0.6)
        self.put(m, x, y, top)

    def wall(self, x0, y0, x1, y1, z, h, openings=(), t=0.2, ext=("plaster", CREAM), solid=True):
        """Mur droit. openings : (debut, fin, bas, haut, 'porte' ou 'fenetre'), en metres le long du mur."""
        length = math.hypot(x1 - x0, y1 - y0)
        dx, dy = (x1 - x0) / length, (y1 - y0) / length
        nx, ny = -dy, dx  # a gauche

        def q(s, side, k):
            return (x0 + dx * s + nx * side * t / 2, y0 + dy * s + ny * side * t / 2, z + k)

        cuts = sorted({0.0, length, *[v for o in openings for v in o[:2]]})
        rows = sorted({0.0, h, *[v for o in openings for v in o[2:4]]})
        rows = [v for v in rows if 0 <= v <= h]
        for s0, s1 in zip(cuts, cuts[1:]):
            for k0, k1 in zip(rows, rows[1:]):
                ms, mk = (s0 + s1) / 2, (k0 + k1) / 2
                if any(o[0] < ms < o[1] and o[2] < mk < o[3] for o in openings):
                    continue
                for side in (1, -1):
                    c = q(ms, side, mk)
                    room = self.room_at(c[0] + nx * side * 0.25, c[1] + ny * side * 0.25, c[2])
                    layer, tint = room["wall"] if room else ext
                    pts = [q(s0, side, k0), q(s1, side, k0), q(s1, side, k1), q(s0, side, k1)]
                    self.quad(self.inside if room else self.shell, pts[::-1] if side > 0 else pts, layer, tint, room)
                    if room and k0 < 0.01:  # plinthe : 15 cm, avec son epaisseur
                        o = 0.022
                        e = [(a[0] + nx * side * o, a[1] + ny * side * o, b) for a, b in ((pts[0], z), (pts[1], z), (pts[1], z + 0.15), (pts[0], z + 0.15))]
                        self.quad(self.inside, e[::-1] if side > 0 else e, "wood", (0.5, 0.42, 0.36), room)
                        top = [(a[0], a[1], z + 0.15) for a in (pts[0], pts[1])]
                        top = [top[0], top[1], (top[1][0] + nx * side * o, top[1][1] + ny * side * o, z + 0.15), (top[0][0] + nx * side * o, top[0][1] + ny * side * o, z + 0.15)]
                        self.quad(self.inside, top, "wood", (0.58, 0.49, 0.42), room)
                        self.quad(self.inside, top[::-1], "wood", (0.58, 0.49, 0.42), room)
                    roof = room["z"] + room["h"] if room else None
                    if room and abs(k1 - h) < 0.01 and abs(z + h - roof) < 0.35:  # corniche sous le plafond
                        self.cornice(q, s0, s1, side, nx, ny, roof, room)
        for s0, s1, k0, k1, kind in openings:
            m = self.shell
            trim = ("wood", (0.75, 0.62, 0.52)) if kind == "porte" else ("trim", (0.80, 0.76, 0.68))
            # Tableaux : l'epaisseur du mur, dans l'enduit de la piece (on voit que le mur est plein).
            mid = (s0 + s1) / 2
            rooms = [self.room_at(*(lambda c: (c[0] + nx * sd * 0.25, c[1] + ny * sd * 0.25, c[2]))(q(mid, sd, (k0 + k1) / 2))) for sd in (1, -1)]
            reveal = next((r["wall"] for r in rooms if r), ext)
            reveal = (reveal[0], tuple(c * 0.92 for c in reveal[1]))
            for s in (s0, s1):  # poses des deux cotes : visibles d'ou qu'on regarde
                pts = [q(s, 1.15, k0), q(s, -1.15, k0), q(s, -1.15, k1), q(s, 1.15, k1)]
                self.quad(m, pts, *reveal)
                self.quad(m, pts[::-1], *reveal)
            lintel = [q(s0, 1.15, k1), q(s0, -1.15, k1), q(s1, -1.15, k1), q(s1, 1.15, k1)]
            self.quad(m, lintel, *reveal)
            self.quad(m, lintel[::-1], *reveal)
            if k0 > 0.05:
                self.quad(m, [q(s0, -1.15, k0), q(s0, 1.15, k0), q(s1, 1.15, k0), q(s1, -1.15, k0)], *trim)
            if kind == "porte" and k0 < 0.05:  # seuil en pierre
                sill = [q(s0, -1.15, 0.012), q(s1, -1.15, 0.012), q(s1, 1.15, 0.012), q(s0, 1.15, 0.012)]
                self.quad(m, sill, "marble", (0.80, 0.78, 0.74))
                self.quad(m, sill[::-1], "marble", (0.80, 0.78, 0.74))
            for side in (1, -1):  # encadrement
                for a, b, c, d in ((s0 - 0.09, s0, k0, k1 + 0.09), (s1, s1 + 0.09, k0, k1 + 0.09), (s0, s1, k1, k1 + 0.09)):
                    pts = [q(a, side * 1.15, c), q(b, side * 1.15, c), q(b, side * 1.15, d), q(a, side * 1.15, d)]
                    self.quad(m, pts[::-1] if side > 0 else pts, *trim)
            if kind == "fenetre":  # petits bois
                for k in (0.33, 0.67):
                    s = s0 + (s1 - s0) * k
                    self.bar(q(s, 0, k0), q(s, 0, k1))
                self.bar(q(s0, 0, (k0 + k1) / 2), q(s1, 0, (k0 + k1) / 2))
        if solid:
            doors = sorted((o[0], o[1], o[3]) for o in openings if o[4] == "porte")
            pos = 0.0
            for a, b, top in doors + [(length, length, h)]:
                if a > pos + 0.01:
                    ring = [q(pos, -1, 0), q(a, -1, 0), q(a, 1, 0), q(pos, 1, 0)]
                    ring = [self.f(v[0], v[1]) for v in ring]
                    self.solid.ring(ring, self.base + z - 0.2, self.base + z + h, True)
                    self.blocks.append(ring)
                if b > a + 0.01 and top < h - 0.05:
                    ring = [self.f(v[0], v[1]) for v in (q(a, -1, 0), q(b, -1, 0), q(b, 1, 0), q(a, 1, 0))]
                    self.solid.ring(ring, self.base + z + top, self.base + z + h, True)
                    self.solid.face([(*v, self.base + z + top) for v in ring[::-1]])
                pos = b

    def cornice(self, q, s0, s1, side, nx, ny, roof, room):
        """Moulure en gorge, du mur au plafond (deux pans, pose des deux cotes)."""
        def at(s, out, zz):
            c = q(s, side, 0.0)
            return (c[0] + nx * side * out, c[1] + ny * side * out, zz)
        tint = tuple(min(1.0, c * 1.06) for c in room["ceil"][1]) if "ceil" in room else WHITE
        for (o0, z0), (o1, z1) in (((-0.01, roof - 0.19), (0.07, roof - 0.07)), ((0.07, roof - 0.07), (0.20, roof - 0.005))):
            pts = [at(s0, o0, z0), at(s1, o0, z0), at(s1, o1, z1), at(s0, o1, z1)]
            self.quad(self.inside, pts, "trim", tint, room)
            self.quad(self.inside, pts[::-1], "trim", tint, room)
        e = [at(s0, -0.01, roof - 0.205), at(s1, -0.01, roof - 0.205), at(s1, 0.012, roof - 0.205), at(s0, 0.012, roof - 0.205)]
        self.quad(self.inside, e, "trim", tint, room)
        self.quad(self.inside, e[::-1], "trim", tint, room)

    def bar(self, a, b):
        a, b = self.at(*a), self.at(*b)
        details.tube(self.shell, a, b, 0.025, "coat", (0.80, 0.76, 0.68), 4)

    def stairs(self, x0, x1, y_low, y_high, z_low, z_high, layer="marble", tint=(0.85, 0.82, 0.76), inside=False):
        """Escalier droit le long de y, large de x0 a x1."""
        n = max(2, round(abs(z_high - z_low) / 0.17))
        m = self.inside if inside else self.shell
        for k in range(n):
            a, b = y_low + (y_high - y_low) * k / n, y_low + (y_high - y_low) * (k + 1) / n
            z0, z1 = z_low + (z_high - z_low) * k / n, z_low + (z_high - z_low) * (k + 1) / n
            lo, hi = min(a, b), max(a, b)
            room = self.room_at((x0 + x1) / 2, (lo + hi) / 2, z1 + 0.5) if inside else None
            self.quad(m, [(x0, lo, z1), (x1, lo, z1), (x1, hi, z1), (x0, hi, z1)], layer, tint, room, 9)
            s = 1 if y_high > y_low else -1
            riser = [(x0, a, z0), (x1, a, z0), (x1, a, z1), (x0, a, z1)]
            self.quad(m, riser if s > 0 else riser[::-1], layer, tuple(c * 0.85 for c in tint), room, 9)
            for x, sg in ((x0, -1), (x1, 1)):
                side = [(x, lo, z_low), (x, hi, z_low), (x, hi, z1), (x, lo, z1)]
                self.quad(m, side if sg > 0 else side[::-1], layer, tint, room, 9)
        ramp = [(x0, y_low, z_low), (x1, y_low, z_low), (x1, y_high, z_high), (x0, y_high, z_high)]
        ramp = ramp if y_high > y_low else ramp[::-1]
        self.solid.face([self.at(*v) for v in ramp])
        for x in (x0, x1):
            tri = [self.at(x, y_low, z_low), self.at(x, y_high, z_low), self.at(x, y_high, z_high)]
            self.solid.face(tri)
            self.solid.face(tri[::-1])

    # --- meubles ---
    def put(self, m, x, y, z, yaw=0.0, box=None):
        """Pose un objet (Mesh en repere local) avec la lumiere de la piece. box : (demi-x, demi-y, hauteur) pour bloquer Luca."""
        room = self.room_at(x, y, z + 0.1) or self.room_at(x, y, z - 0.3)
        c, s = math.cos(yaw), math.sin(yaw)
        target = self.inside if room else self.shell
        base = len(target.p)
        tone = room["tone"] if room else (1, 1, 1)
        for (px, ph, mz), (nx, nh, mnz), uv, col, sky in zip(m.p, m.n, m.uv, m.c, m.sky):
            lx, ly = px, -mz
            wx, wy, wz = x + lx * c - ly * s, y + lx * s + ly * c, z + ph
            q = self.at(wx, wy, wz)
            o = self.f(0, 0)
            e = self.f(nx * c - (-mnz) * s, nx * s + (-mnz) * c)
            target.p.append((q[0], q[2], -q[1]))
            target.n.append((e[0] - o[0], nh, -(e[1] - o[1])))
            target.uv.append(uv)
            target.c.append((*[a * b for a, b in zip(col[:3], tone)], col[3]))
            target.sky.append(sky * self.light((wx, wy, wz), room))
        target.index += [base + i for i in m.index]
        if box:
            hx, hy, h = box
            ring = [self.f(x + a * c - b * s, y + a * s + b * c) for a, b in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy))]
            self.solid.ring(ring, self.base + z - 0.1, self.base + z + h, True)

    def table(self, x, y, z, w=1.6, d=0.9, yaw=0.0, h=0.75, layer="wood", tint=WOOD):
        m = Mesh()
        soft(m, -w / 2, w / 2, -d / 2, d / 2, h - 0.045, h, layer, tint, 0.03, 0.015)
        dark = tuple(c * 0.85 for c in tint)
        for a, b, c, e in ((-w / 2 + 0.06, w / 2 - 0.06, -d / 2 + 0.06, -d / 2 + 0.085), (-w / 2 + 0.06, w / 2 - 0.06, d / 2 - 0.085, d / 2 - 0.06),
                           (-w / 2 + 0.06, -w / 2 + 0.085, -d / 2 + 0.06, d / 2 - 0.06), (w / 2 - 0.085, w / 2 - 0.06, -d / 2 + 0.06, d / 2 - 0.06)):
            m.box(F0, a, b, c, e, h - 0.15, h - 0.045, layer, dark, bottom=True)  # ceinture
        for a in (-w / 2 + 0.08, w / 2 - 0.08):
            for b in (-d / 2 + 0.08, d / 2 - 0.08):
                leg(m, a, b, 0, h - 0.045, 0.034, layer, dark)
        self.put(m, x, y, z, yaw, (w / 2, d / 2, h))

    def chair(self, x, y, z, yaw=0.0, tint=WOOD):
        m = Mesh()
        wood = (0.55, 0.36, 0.24)
        soft(m, -0.22, 0.22, -0.22, 0.22, 0.40, 0.44, "wood", wood, 0.03, 0.01)
        soft(m, -0.20, 0.21, -0.20, 0.20, 0.44, 0.50, "fabric", tint, 0.05, 0.03)  # coussin
        for a in (-0.19, 0.19):
            for b in (-0.19, 0.19):
                leg(m, a, b, 0, 0.40, 0.020, "wood", wood)
        for b in (-0.19, 0.19):  # montants du dossier
            details.tube(m, (-0.19, b, 0.44), (-0.23, b, 1.0), 0.019, "wood", wood, 6)
        details.tube(m, (-0.23, -0.21, 0.97), (-0.23, 0.21, 0.97), 0.025, "wood", wood, 6)
        soft(m, -0.235, -0.205, -0.15, 0.15, 0.60, 0.92, "fabric", tint, 0.04, 0.02)
        self.put(m, x, y, z, yaw, (0.2, 0.2, 0.5))

    def sofa(self, x, y, z, yaw=0.0, w=2.1, tint=(0.35, 0.10, 0.09)):
        m = Mesh()
        light = tuple(min(c * 1.15, 1) for c in tint)
        soft(m, -0.44, 0.44, -w / 2 + 0.02, w / 2 - 0.02, 0.10, 0.30, "fabric", tint, 0.05, 0.03)  # socle
        soft(m, -0.50, -0.24, -w / 2 + 0.05, w / 2 - 0.05, 0.10, 0.88, "fabric", tint, 0.10, 0.09)  # dossier
        for s in (-1, 1):  # accoudoirs roules
            a, b = sorted((s * w / 2, s * (w / 2 - 0.22)))
            soft(m, -0.47, 0.46, a, b, 0.10, 0.64, "fabric", tint, 0.10, 0.10)
        n = 1 if w < 1.3 else 2 if w < 2.4 else 3
        span = (w - 0.44) / n
        for k in range(n):  # coussins d'assise et de dos
            a = -w / 2 + 0.22 + span * k
            soft(m, -0.26, 0.45, a + 0.01, a + span - 0.01, 0.30, 0.47, "fabric", light, 0.07, 0.06)
            soft(m, -0.30, -0.12, a + 0.02, a + span - 0.02, 0.47, 0.82, "fabric", light, 0.08, 0.07)
        for a in (-0.38, 0.38):  # pieds tournes
            for b in (-w / 2 + 0.08, w / 2 - 0.08):
                leg(m, a, b, 0, 0.10, 0.03, "wood", (0.30, 0.19, 0.12))
        self.put(m, x, y, z, yaw, (0.48, w / 2, 0.6))

    def bed(self, x, y, z, yaw=0.0, w=1.6, tint=(0.20, 0.25, 0.35)):
        m = Mesh()
        dark = (0.40, 0.26, 0.18)
        soft(m, -1.0, 1.02, -w / 2, w / 2, 0.12, 0.34, "wood", WOOD, 0.03, 0.02)  # cadre
        soft(m, -1.10, -1.0, -w / 2 - 0.07, w / 2 + 0.07, 0.0, 1.15, "wood", WOOD, 0.03, 0.03)  # tete de lit
        for k in range(3):  # panneaux moulures
            a = -w / 2 + 0.06 + (w - 0.12) * k / 3
            m.box(F0, -1.0, -0.985, a + 0.03, a + (w - 0.12) / 3 - 0.03, 0.50, 1.02, "wood", dark)
        for s in (-1, 1):  # colonnes et pommeaux
            details.tube(m, (-1.05, s * (w / 2 + 0.04), 0), (-1.05, s * (w / 2 + 0.04), 1.20), 0.05, "wood", dark, 8)
            details.tube(m, (-1.05, s * (w / 2 + 0.04), 1.20), (-1.05, s * (w / 2 + 0.04), 1.27), 0.06, "wood", dark, 8, 0.02)
            details.tube(m, (1.0, s * (w / 2 - 0.02), 0), (1.0, s * (w / 2 - 0.02), 0.45), 0.04, "wood", dark, 8)
        soft(m, -0.98, 0.98, -w / 2 + 0.03, w / 2 - 0.03, 0.34, 0.54, "fabric", (0.88, 0.86, 0.83), 0.06, 0.05)  # matelas
        soft(m, -0.40, 1.03, -w / 2 - 0.02, w / 2 + 0.02, 0.30, 0.60, "fabric", tint, 0.06, 0.06)  # couette
        soft(m, -0.52, -0.38, -w / 2 - 0.02, w / 2 + 0.02, 0.50, 0.62, "fabric", tuple(min(c * 1.2, 1) for c in tint), 0.05, 0.05)  # repli
        for s in (-1, 1):
            soft(m, -0.95, -0.55, s * w / 4 - 0.31, s * w / 4 + 0.31, 0.54, 0.69, "fabric", (0.94, 0.92, 0.89), 0.07, 0.07)
        self.put(m, x, y, z, yaw, (1.05, w / 2, 0.55))

    def cabinet(self, x, y, z, w=1.2, d=0.5, h=2.0, yaw=0.0, layer="wood", tint=WOOD, doors=2):
        m = Mesh()
        dark = tuple(c * 0.80 for c in tint)
        soft(m, -d / 2 + 0.03, d / 2 - 0.03, -w / 2 + 0.03, w / 2 - 0.03, 0.0, 0.09, layer, dark, 0.01, 0.005)  # plinthe
        m.box(F0, -d / 2, d / 2, -w / 2, w / 2, 0.09, h - 0.07, layer, tint)
        soft(m, -d / 2 - 0.025, d / 2 + 0.035, -w / 2 - 0.035, w / 2 + 0.035, h - 0.07, h - 0.03, layer, dark, 0.015, 0.01)  # corniche
        soft(m, -d / 2 - 0.005, d / 2 + 0.015, -w / 2 - 0.015, w / 2 + 0.015, h - 0.03, h, layer, tint, 0.01, 0.01)
        for k in range(doors):
            a = -w / 2 + w * k / doors
            b = a + w / doors
            m.box(F0, d / 2, d / 2 + 0.018, a + 0.015, b - 0.015, 0.12, h - 0.10, layer, tuple(c * 0.94 for c in tint))  # porte
            m.box(F0, d / 2 + 0.018, d / 2 + 0.030, a + 0.07, b - 0.07, 0.22, h - 0.20, layer, dark)  # panneau en relief
            m.box(F0, d / 2 + 0.030, d / 2 + 0.036, a + 0.10, b - 0.10, 0.26, h - 0.24, layer, tuple(c * 1.06 for c in tint))
            k_side = b - 0.06 if k % 2 == 0 else a + 0.06
            m.prism(circle(d / 2 + 0.05, k_side, 0.016, 8), h * 0.48, h * 0.48 + 0.03, "bronze", (0.80, 0.58, 0.22))
        self.put(m, x, y, z, yaw, (d / 2, w / 2, h))

    def shelf(self, x, y, z, w=1.8, d=0.35, h=2.1, yaw=0.0, what="livres", seed=1):
        r = random.Random(seed)
        m = Mesh()
        m.box(F0, -d / 2, -d / 2 + 0.03, -w / 2, w / 2, 0, h, "wood", WOOD)
        for b in (-w / 2, w / 2 - 0.04):
            m.box(F0, -d / 2, d / 2, b, b + 0.04, 0, h, "wood", WOOD)
        rows = int(h / 0.42)
        for k in range(rows + 1):
            zz = min(k * h / rows, h - 0.03)
            m.box(F0, -d / 2, d / 2, -w / 2, w / 2, zz, zz + 0.03, "wood", WOOD, bottom=True)
            if k == rows:
                break
            b = -w / 2 + 0.06
            while b < w / 2 - 0.1:
                if what == "livres":
                    t, hh = r.uniform(0.03, 0.07), r.uniform(0.22, 0.33)
                    c = r.choice([(0.35, 0.10, 0.08), (0.10, 0.20, 0.28), (0.18, 0.26, 0.14), (0.55, 0.45, 0.28), (0.12, 0.10, 0.10)])
                    m.box(F0, -d / 2 + 0.05, d / 2 - 0.06, b, b + t, zz + 0.03, zz + 0.03 + hh, "fabric", c)
                    b += t + 0.004
                elif what == "bouteilles":
                    c = r.choice([(0.05, 0.16, 0.06), (0.30, 0.14, 0.04), (0.55, 0.50, 0.40), (0.12, 0.03, 0.05)])
                    m.prism(circle(0, b + 0.05, 0.04, 7), zz + 0.03, zz + 0.24, "carglass" if r.random() < 0.2 else "paint", c)
                    m.prism(circle(0, b + 0.05, 0.015, 6), zz + 0.24, zz + 0.34, "paint", c)
                    b += 0.115
                else:
                    t = r.uniform(0.18, 0.40)
                    m.box(F0, -d / 2 + 0.05, d / 2 - 0.03, b, b + t, zz + 0.03, zz + 0.03 + r.uniform(0.12, 0.30), "planks" if r.random() < 0.5 else "coat",
                          r.choice([(0.7, 0.6, 0.5), (0.35, 0.10, 0.08), (0.15, 0.22, 0.30), (0.45, 0.45, 0.46)]))
                    b += t + 0.05
        self.put(m, x, y, z, yaw, (d / 2, w / 2, h))

    def counter(self, x, y, z, w=3.0, d=0.65, h=0.95, yaw=0.0, top="marble", body="wood", tint=WOOD):
        m = Mesh()
        m.box(F0, -d / 2, d / 2, -w / 2, w / 2, 0, h - 0.05, body, tint)
        m.box(F0, -d / 2 - 0.04, d / 2 + 0.04, -w / 2 - 0.03, w / 2 + 0.03, h - 0.05, h, top, (0.85, 0.82, 0.78), bottom=True)
        self.put(m, x, y, z, yaw, (d / 2, w / 2, h))

    def simple(self, x, y, z, sx, sy, h, layer, tint, yaw=0.0, z0=0.0, solid=True):
        m = Mesh()
        m.box(F0, -sx / 2, sx / 2, -sy / 2, sy / 2, z0, z0 + h, layer, tint, bottom=True)
        self.put(m, x, y, z, yaw, (sx / 2, sy / 2, z0 + h) if solid else None)

    def rug(self, x, y, z, w, d, tint, yaw=0.0):
        m = Mesh()
        m.box(F0, -w / 2, w / 2, -d / 2, d / 2, 0.0, 0.015, "fabric", tint)
        m.box(F0, -w / 2 + 0.15, w / 2 - 0.15, -d / 2 + 0.15, d / 2 - 0.15, 0.015, 0.018, "fabric", tuple(min(c * 1.5, 1) for c in tint))
        self.put(m, x, y, z, yaw)

    def painting(self, x, y, z, w, h, yaw, seed):
        """Tableau abstrait, dos au mur ; yaw : direction vers la piece."""
        r = random.Random(seed)
        m = Mesh()
        m.box(F0, 0, 0.05, -w / 2 - 0.06, w / 2 + 0.06, -h / 2 - 0.06, h / 2 + 0.06, "bronze", GOLD, bottom=True)
        pal = [(0.55, 0.16, 0.12), (0.12, 0.22, 0.36), (0.78, 0.62, 0.30), (0.18, 0.30, 0.22), (0.80, 0.74, 0.64), (0.10, 0.09, 0.10)]
        m.box(F0, 0.05, 0.055, -w / 2, w / 2, -h / 2, h / 2, "fabric", r.choice(pal), bottom=True)
        for k in range(6):
            a, b = r.uniform(-w / 2, w / 4), r.uniform(-h / 2, h / 4)
            m.box(F0, 0.055, 0.057 + 0.0006 * k, a, min(a + r.uniform(0.1, w / 2), w / 2), b, min(b + r.uniform(0.1, h / 2), h / 2), "fabric", r.choice(pal), bottom=True)
        self.put(m, x, y, z, yaw)

    def plant(self, x, y, z):
        m = Mesh()
        m.prism(circle(0, 0, 0.2, 10), 0, 0.4, "clay", (0.72, 0.36, 0.24), taper=1.25)
        details.puff(m, (0, 0, 0.95), (0.4, 0.4, 0.55), 14, 0.6, (0.30, 0.43, 0.18), random.Random(3), np.array((0, 0, 0.4)))
        self.put(m, x, y, z, 0, (0.2, 0.2, 0.8))

    def barrel(self, x, y, z):
        m = Mesh()
        rows = [[(r * math.cos(t), r * math.sin(t), h) for t in [2 * math.pi * k / 12 for k in range(12)]] for h, r in ((0, 0.26), (0.25, 0.32), (0.5, 0.34), (0.75, 0.32), (1.0, 0.26))]
        details.grid(m, rows, "planks", (0.8, 0.65, 0.5), close=True)
        m.face([tuple(q) for q in rows[-1]], "planks", (0.7, 0.55, 0.42))
        for h in (0.18, 0.82):
            m.prism(circle(0, 0, 0.318, 12), h - 0.03, h + 0.03, "bronze", (0.3, 0.3, 0.3), cap=False)
        self.put(m, x, y, z, 0, (0.3, 0.3, 1.0))

    def rack(self, x, y, z, yaw=0.0, seed=1):
        """Portant a vetements."""
        r = random.Random(seed)
        m = Mesh()
        for b in (-0.8, 0.8):
            details.tube(m, (0, b, 0), (0, b, 1.6), 0.02, "chrome", (0.6, 0.6, 0.6))
            m.box(F0, -0.25, 0.25, b - 0.02, b + 0.02, 0, 0.04, "chrome", (0.6, 0.6, 0.6))
        details.tube(m, (0, -0.8, 1.6), (0, 0.8, 1.6), 0.018, "chrome", (0.6, 0.6, 0.6))
        b = -0.7
        while b < 0.7:
            c = r.choice([(0.12, 0.13, 0.17), (0.45, 0.40, 0.33), (0.40, 0.10, 0.10), (0.15, 0.22, 0.35), (0.80, 0.78, 0.74), (0.18, 0.26, 0.18)])
            m.box(F0, -0.24, 0.24, b, b + 0.05, 0.55 + r.uniform(0, 0.25), 1.52, "fabric", c, bottom=True)
            b += 0.085
        self.put(m, x, y, z, yaw, (0.25, 0.82, 1.6))

    def car_lift(self, x, y, z, yaw=0.0):
        m = Mesh()
        for b in (-1.35, 1.35):
            m.box(F0, -0.2, 0.2, b - 0.14, b + 0.14, 0, 3.0, "paint", (0.55, 0.30, 0.05))
            s = -1 if b > 0 else 1
            for a in (-0.9, 0.9):
                details.tube(m, (0, b, 0.75), (a, b + s * 0.75, 0.75), 0.05, "coat", DARK, 6)
        m.box(F0, -0.15, 0.15, -1.35, 1.35, 3.0, 3.15, "paint", (0.55, 0.30, 0.05), bottom=True)
        self.put(m, x, y, z, yaw, None)
        c, s = math.cos(yaw), math.sin(yaw)
        for b in (-1.35, 1.35):
            self.block(x - b * s - 0.2, y + b * c - 0.2, x - b * s + 0.2, y + b * c + 0.2, z, z + 3)

    def add_prop(self, name, x, y, z, yaw):
        """Objet deja fabrique pour la ville (voiture garee, par exemple)."""
        self.props.append((name, x, y, z, yaw))

    def point(self, name, x, y, z):
        self.points[name] = (x, y, z)

    def upper(self, x0, y0, x1, y1, z0, z1, tint, roof="roof", eave=0.5, hip=True, shade=(0.72, 0.62, 0.55)):
        """Etages pleins au-dessus, facon facade, puis le toit."""
        ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        if z1 > z0 + 0.2:
            run = 0.0
            for a, b in zip(ring, ring[1:] + ring[:1]):
                w = math.dist(a, b)
                bays = max(1, round(w / 2.7))
                s0, s1 = run, run + bays * 2.7
                run = s1
                lo, hi = -4.2, -4.2 - (z1 - z0)
                self.shell.face([self.at(*a, z0), self.at(*b, z0), self.at(*b, z1), self.at(*a, z1)], "facade", tint, [(s0, lo), (s1, lo), (s1, hi), (s0, hi)])
        if hip:
            big = [(x0 - eave, y0 - eave), (x1 + eave, y0 - eave), (x1 + eave, y1 + eave), (x0 - eave, y1 + eave)]
            k = min(x1 - x0, y1 - y0) / 2
            if x1 - x0 >= y1 - y0:
                ridge = [((x0 + k, (y0 + y1) / 2)), ((x1 - k, (y0 + y1) / 2))]
                faces = [[big[0], big[1], ridge[1], ridge[0]], [big[1], big[2], ridge[1]], [big[2], big[3], ridge[0], ridge[1]], [big[3], big[0], ridge[0]]]
            else:
                ridge = [((x0 + x1) / 2, y0 + k), ((x0 + x1) / 2, y1 - k)]
                faces = [[big[0], big[1], ridge[0]], [big[1], big[2], ridge[1], ridge[0]], [big[2], big[3], ridge[1]], [big[3], big[0], ridge[0], ridge[1]]]
            for f in faces:
                self.shell.face([self.at(*q, z1 if q in big else z1 + k * 0.42) for q in f], roof, shade)
            self.shell.face([self.at(*q, z1 + 0.03) for q in big[::-1]], "trim", (0.8, 0.75, 0.68), sky=0.5)
        else:
            self.shell.face([self.at(*q, z1) for q in ring], "concrete", (0.62, 0.59, 0.55))
            for a, b in zip(ring, ring[1:] + ring[:1]):
                self.shell.face([self.at(*a, z1), self.at(*b, z1), self.at(*b, z1 + 0.5), self.at(*a, z1 + 0.5)], "concrete", (0.7, 0.67, 0.62))
                self.shell.face([self.at(*b, z1), self.at(*a, z1), self.at(*a, z1 + 0.5), self.at(*b, z1 + 0.5)], "concrete", (0.7, 0.67, 0.62))
        self.block(x0, y0, x1, y1, z0 + 0.05, z1 + 0.4)

    def plinth(self, x0, y0, x1, y1, z, tint=("concrete", (0.75, 0.71, 0.65)), top=True):
        """Socle du batiment : cache le terrain en pente."""
        ring = [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
        for a, b in zip(ring, ring[1:] + ring[:1]):
            self.shell.face([self.at(*a, -6), self.at(*b, -6), self.at(*b, z), self.at(*a, z)], *tint)
        if top:
            self.quad(self.shell, [(x0, y0, z), (x1, y0, z), (x1, y1, z), (x0, y1, z)], *tint)
        self.solid.ring([self.f(*q) for q in ring], self.base - 6, self.base + z, True)

    def fence(self, x0, y0, x1, y1, h=1.6, gap=None):
        """Grille en fer sur muret ; gap : (debut, fin) du portail, le long de la grille."""
        length = math.hypot(x1 - x0, y1 - y0)
        dx, dy = (x1 - x0) / length, (y1 - y0) / length
        for a, b in ([(0, length)] if not gap else [(0, gap[0]), (gap[1], length)]):
            if b - a < 0.3:
                continue
            m = Mesh()
            f = local(0, 0, 1, 0)
            m.box(f, a, b, -0.15, 0.15, 0, 0.5, "stone", (0.8, 0.75, 0.68))
            m.box(f, a, b, -0.03, 0.03, h - 0.06, h, "metal", bottom=True)
            n = int((b - a) / 0.28)
            for k in range(n + 1):
                s = a + (b - a) * k / max(n, 1)
                m.box(f, s - 0.012, s + 0.012, -0.012, 0.012, 0.5, h + 0.12, "metal")
            for s in (a, b):
                m.box(f, s - 0.2, s + 0.2, -0.2, 0.2, 0, h + 0.3, "stone", (0.82, 0.77, 0.70))
            self.put(m, x0, y0, 0, math.atan2(dy, dx))
            ring = [self.f(x0 + dx * s - dy * o, y0 + dy * s + dx * o) for s, o in ((a, -0.15), (b, -0.15), (b, 0.15), (a, 0.15))]
            self.solid.ring(ring, self.base - 1, self.base + h, True)
            self.blocks.append(ring)

    def footprint(self, x0, y0, x1, y1):
        """Les passants n'entrent pas ici."""
        self.blocks.append([self.f(x0, y0), self.f(x1, y0), self.f(x1, y1), self.f(x0, y1)])


def outer(p, x0, y0, x1, y1, z, h, doors, ext, windows=True, t=0.25, skip=()):
    """Les quatre murs exterieurs. doors : {cote: [(debut, fin, haut)]}, cotes 's' (rue), 'e', 'n', 'w'."""
    sides = {"s": (x0, y0, x1, y0), "e": (x1, y0, x1, y1), "n": (x1, y1, x0, y1), "w": (x0, y1, x0, y0)}
    for name, (a, b, c, d) in sides.items():
        if name in skip:
            continue
        length = math.hypot(c - a, d - b)
        holes = [(s0, s1, 0.0, top, "porte") for s0, s1, top in doors.get(name, [])]
        if windows:
            n = int(length / 3.0)
            for k in range(n):
                s = length * (k + 0.5) / n
                if all(s + 1.0 < o[0] or s - 1.0 > o[1] for o in holes if o[4] == "porte"):
                    holes.append((s - 0.55, s + 0.55, 0.95, min(h - 0.6, 2.45), "fenetre"))
        p.wall(a, b, c, d, z, h, holes, t, ext)


def villa_ferrante(p):
    villa.villa(p)  # plan de Yrn, dans tools/villa.py


def garage_marco(p):
    ext = ("brick", (0.9, 0.8, 0.75))
    p.plinth(-9.2, -6.2, 9.2, 8.2, 0.08)
    grey = ("concrete", (0.72, 0.70, 0.67))
    p.room("atelier", -9, -6, 5, 8, 0.1, 4.8, grey, ("oldplaster", (0.80, 0.78, 0.72)), ("concrete", (0.6, 0.6, 0.6)), tone=COOL)
    p.room("bureau", 5, -6, 9, 1, 0.1, 4.8, ("pavement", (1, 1, 1)), ("plaster", (0.75, 0.72, 0.55)))
    p.room("planque", 5, 1, 9, 8, 0.1, 4.8, ("planks", (0.9, 0.85, 0.8)), ("brick", (0.8, 0.7, 0.65)))
    outer(p, -9, -6, 9, 8, 0.1, 4.8, {"s": [(2.0, 7.0, 3.6), (9.6, 10.9, 2.3)]}, ext)
    p.wall(5, -6, 5, 8, 0.1, 4.8, [(3, 4.2, 0, 2.2, "porte"), (9.5, 10.7, 0, 2.2, "porte")])
    p.wall(5, 1, 9, 1, 0.1, 4.8, [])
    p.upper(-9.2, -6.2, 9.2, 8.2, 4.9, 4.9, (0.8, 0.7, 0.6), hip=False)
    p.car_lift(-5.0, 3.2, 0.1, math.pi / 2)
    p.add_prop("v_pulce", -5.0, 3.2, 0.85, math.pi / 2)
    p.add_prop("v_saetta", -1.0, 2.8, 0.1, math.pi / 2)
    p.counter(-3, 7.5, 0.1, 6, 0.7, yaw=-math.pi / 2, top="planks", body="metal", tint=(0.4, 0.4, 0.4))
    p.shelf(-8.7, 4, 0.1, 2.6, 0.45, 2.2, 0, "divers", 50)
    p.shelf(-8.7, 0.8, 0.1, 2.6, 0.45, 2.2, 0, "divers", 51)
    for k in range(4):
        m = Mesh()
        details.wheel(m, 0, 0.12, 0.3, 0.22, 1)
        p.put(m, 3.6, 5.2 + 0.28 * k, 0.1, math.pi / 2)
    p.barrel(-8.4, 7.3, 0.1)
    p.barrel(-7.6, 7.4, 0.1)
    p.simple(-8.4, -3, 0.1, 0.7, 1.4, 1.0, "paint", (0.45, 0.06, 0.05))
    p.simple(3.8, -1.5, 0.1, 0.7, 1.2, 1.0, "paint", (0.10, 0.20, 0.40))
    p.table(7.2, -3, 0.1, 1.6, 0.8)
    p.chair(7.2, -2, 0.1, -math.pi / 2)
    p.cabinet(8.7, -5, 0.1, 0.9, 0.45, 1.4, math.pi, "coat", (0.42, 0.44, 0.46))
    p.bed(7.9, 6.6, 0.1, math.pi, 1.1)
    p.sofa(8.4, 3, 0.1, math.pi, 1.7, (0.22, 0.24, 0.18))
    p.table(7.0, 3, 0.1, 0.9, 0.6, h=0.42)
    p.painting(5.2, 4.6, 2.0, 1.2, 0.8, 0, 52)
    for name, q in {"entree": (-4.5, -8, 0), "atelier": (-2.6, -2.2, 0.1), "marco": (1.4, 0.5, 0.1), "bureau": (6.2, -1, 0.1), "planque": (6.2, 4.8, 0.1), "lit": (6.4, 6.6, 0.1)}.items():
        p.point(name, *q)


def appartement_luca(p):
    p.plinth(-6.2, -5.2, 6.2, 5.2, 0.08)
    p.room("sejour", -6, -5, 2, 5, 0.1, 3.1, ("wood", (0.95, 0.9, 0.85)), ("plaster", (0.70, 0.74, 0.72)))
    p.room("chambre", 2, -0.5, 6, 5, 0.1, 3.1, ("wood", (0.85, 0.8, 0.75)), ("plaster", (0.55, 0.60, 0.68)))
    p.room("bain", 2, -5, 6, -0.5, 0.1, 3.1, ("pavement", (1, 1, 1)), ("marble", (0.9, 0.9, 0.9)), tone=COOL)
    outer(p, -6, -5, 6, 5, 0.1, 3.1, {"s": [(1.4, 2.6, 2.4)]}, ("stone", (0.92, 0.86, 0.78)))
    p.wall(2, -5, 2, 5, 0.1, 3.1, [(1.6, 2.6, 0, 2.2, "porte"), (6.5, 7.6, 0, 2.2, "porte")])
    p.wall(2, -0.5, 6, -0.5, 0.1, 3.1, [])
    p.upper(-6.2, -5.2, 6.2, 5.2, 3.2, 14.0, (0.92, 0.72, 0.50))
    p.sofa(-5.2, 1.2, 0.1, 0, 2.0, (0.16, 0.22, 0.26))
    p.rug(-3.4, 1.2, 0.1, 2.6, 2.4, (0.25, 0.22, 0.18))
    p.table(-3.4, 1.2, 0.1, 1.1, 0.7, math.pi / 2, 0.42)
    p.simple(1.6, 1.2, 0.1, 0.4, 1.6, 0.5, "wood", WOOD)
    p.simple(1.72, 1.2, 0.1, 0.06, 1.3, 0.75, "carglass", (1, 1, 1), z0=0.55, solid=False)
    p.counter(-3.2, 4.6, 0.1, 4.2, 0.6, yaw=-math.pi / 2)
    p.cabinet(-5.5, 4.4, 0.1, 0.75, 0.7, 1.9, 0, "chrome", (0.7, 0.7, 0.72), 1)
    p.table(-0.2, 3.2, 0.1, 1.1, 0.8)
    p.chair(-0.2, 2.5, 0.1, math.pi / 2)
    p.chair(-0.2, 3.9, 0.1, -math.pi / 2)
    p.bed(4.6, 3.6, 0.1, math.pi, 1.5)
    p.cabinet(2.5, 0.6, 0.1, 1.4, 0.55, 2.1, 0)
    p.simple(5.4, -4.2, 0.1, 0.8, 1.6, 0.55, "coat", (0.9, 0.9, 0.9))
    p.counter(5.6, -1.4, 0.1, 1.2, 0.5, 0.85, math.pi)
    p.shelf(-5.7, -2.6, 0.1, 1.6, 0.35, 2.0, 0, "livres", 60)
    p.plant(1.4, -4.3, 0.1)
    p.painting(-3.4, 4.85, 2.2, 1.4, 0.8, -math.pi / 2, 61)
    for name, q in {"entree": (-4, -6.6, 0), "sejour": (-2.2, -1.5, 0.1), "lit": (3.2, 3.2, 0.1), "armoire": (3.4, 0.6, 0.1)}.items():
        p.point(name, *q)


def boutique(p):
    p.plinth(-7.2, -5.2, 7.2, 5.2, 0.08)
    p.room("magasin", -7, -5, 7, 3.4, 0.1, 3.6, ("wood", (1, 0.95, 0.9)), ("plaster", (0.93, 0.90, 0.85)), amb=0.35)
    p.room("cabines", -7, 3.4, 7, 5, 0.1, 3.6, ("fabric", (0.35, 0.08, 0.08)), ("plaster", (0.80, 0.74, 0.66)))
    outer(p, -7, -5, 7, 5, 0.1, 3.6, {"s": [(6.1, 7.9, 2.5)]}, ("marble", (0.80, 0.77, 0.72)), windows=False)
    p.wall(-7, 3.4, 7, 3.4, 0.1, 3.6, [(2.0, 3.2, 0, 2.2, "porte"), (10.8, 12.0, 0, 2.2, "porte")])
    p.upper(-7.2, -5.2, 7.2, 5.2, 3.7, 13.9, (0.86, 0.62, 0.45))
    for k in range(4):
        p.rack(-4.6 + 2.6 * k + (1.4 if k > 1 else 0), 0.8, 0.1, 0, 70 + k)
        p.rack(-4.6 + 2.6 * k + (1.4 if k > 1 else 0), -2.2, 0.1, 0, 80 + k)
    p.counter(0, 2.6, 0.1, 2.6, 0.7, 1.0, -math.pi / 2)
    for x in (-6.7, 6.7):
        p.shelf(x, 0.5, 0.1, 2.4, 0.4, 2.2, 0 if x < 0 else math.pi, "divers", 90)
        p.simple(x, -3.2, 0.1, 0.08, 1.2, 2.1, "chrome", (0.85, 0.87, 0.9))
    for name, q in {"entree": (0, -6.4, 0), "magasin": (0, -1.0, 0.1), "comptoir": (0, 1.5, 0.1), "cabine": (-4.4, 4.2, 0.1)}.items():
        p.point(name, *q)


def bar_gatto_nero(p):
    p.plinth(-7.2, -6.2, 7.2, 6.2, 0.08)
    p.room("salle", -7, -6, 7, 2, 0.1, 3.4, ("planks", (0.85, 0.78, 0.7)), ("wood", (0.55, 0.40, 0.32)), amb=0.10)
    p.room("arriere", -7, 2, 7, 6, 0.1, 3.4, ("planks", (0.7, 0.65, 0.6)), ("plaster", (0.22, 0.34, 0.26)), amb=0.12)
    outer(p, -7, -6, 7, 6, 0.1, 3.4, {"s": [(6.3, 7.7, 2.4)]}, ("stone", (0.6, 0.55, 0.5)))
    p.wall(-7, 2, 7, 2, 0.1, 3.4, [(11.5, 12.7, 0, 2.2, "porte")])
    p.upper(-7.2, -6.2, 7.2, 6.2, 3.5, 10.3, (0.60, 0.30, 0.24))
    p.counter(-5.0, -1.5, 0.1, 5.5, 0.7, 1.1, 0, "marble", "wood", (0.45, 0.30, 0.22))
    for k in range(3):
        p.shelf(-6.75, -3.4 + 1.9 * k, 0.1, 1.8, 0.35, 2.4, 0, "bouteilles", 100 + k)
    for k in range(5):
        m = Mesh()
        m.prism(circle(0, 0, 0.18, 10), 0.72, 0.78, "fabric", (0.35, 0.06, 0.06))
        details.tube(m, (0, 0, 0), (0, 0, 0.72), 0.03, "chrome", (0.5, 0.5, 0.5))
        p.put(m, -4.1, -3.8 + 1.1 * k, 0.1, 0, (0.15, 0.15, 0.78))
    for x, y in ((0.5, -3.8), (3.6, -3.8), (0.5, -0.6), (3.6, -0.6)):
        p.table(x, y, 0.1, 0.9, 0.9)
        p.chair(x - 0.75, y, 0.1, 0)
        p.chair(x + 0.75, y, 0.1, math.pi)
    p.sofa(6.4, -3.2, 0.1, math.pi, 2.6, (0.28, 0.05, 0.06))
    p.table(0, 4, 0.1, 2.0, 1.3, layer="fabric", tint=(0.08, 0.26, 0.14))
    for a in range(6):
        t = a * math.pi / 3
        p.chair(1.5 * math.cos(t), 4 + 1.1 * math.sin(t), 0.1, t + math.pi)
    p.cabinet(-6.4, 4, 0.1, 1.0, 0.5, 1.3, 0)
    p.painting(3, 1.85, 1.9, 1.6, 1.0, -math.pi / 2, 110)
    for name, q in {"entree": (0, -7.4, 0), "comptoir": (-3.4, -1.0, 0.1), "salle": (2.0, -2.2, 0.1), "arriere": (4.6, 3.2, 0.1)}.items():
        p.point(name, *q)


def galerie(p):
    p.plinth(-12.2, -9.2, 12.2, 9.2, 0.08)
    white = ("plaster", (0.96, 0.95, 0.92))
    p.room("galerie", -12, -9, 5, 4, 0.1, 5.0, ("marble", (0.95, 0.92, 0.88)), white, amb=0.35)
    p.room("reception", 5, -9, 12, 0, 0.1, 5.0, ("marble", (0.95, 0.92, 0.88)), ("plaster", (0.30, 0.32, 0.36)))
    p.room("couloir", -12, 4, 12, 6, 0.1, 5.0, ("wood", (0.8, 0.75, 0.7)), white)
    p.room("bureau", -12, 6, 12, 9, 0.1, 5.0, ("wood", (0.7, 0.62, 0.55)), ("wood", (0.50, 0.38, 0.32)))
    p.room("reserve", 5, 0, 12, 4, 0.1, 5.0, ("concrete", (0.7, 0.7, 0.7)), ("concrete", (0.8, 0.8, 0.8)))
    outer(p, -12, -9, 12, 9, 0.1, 5.0, {"s": [(19.4, 22.0, 3.0)]}, ("marble", (0.88, 0.85, 0.80)))
    p.wall(5, -9, 5, 4, 0.1, 5.0, [(3, 6, 0, 3.0, "porte")])
    p.wall(5, 0, 12, 0, 0.1, 5.0, [])
    p.wall(-12, 4, 12, 4, 0.1, 5.0, [(2.0, 3.4, 0, 2.4, "porte"), (19.5, 20.7, 0, 2.4, "porte")])
    p.wall(-12, 6, 12, 6, 0.1, 5.0, [(14, 15.2, 0, 2.4, "porte")])
    p.upper(-12.2, -9.2, 12.2, 9.2, 5.1, 11.9, (0.94, 0.88, 0.78), hip=False)
    for k in range(5):
        p.painting(-11.85, -7.4 + 2.4 * k, 2.1, 1.5, 1.3, 0, 120 + k)
        p.painting(-9.6 + 2.9 * k, 3.85, 2.1, 1.8, 1.4, -math.pi / 2, 130 + k)
    p.wall(-5.5, -6, -5.5, 0, 0.1, 3.2, [], 0.3)
    for k in range(2):
        p.painting(-5.35, -4.6 + 3 * k, 1.9, 1.8, 1.4, 0, 140 + k)
        p.painting(-5.65, -4.6 + 3 * k, 1.9, 1.8, 1.4, math.pi, 145 + k)
    for x, y in ((0.5, -5.5), (0.5, -0.5), (-9, -1)):
        p.simple(x, y, 0.1, 0.7, 0.7, 1.0, "marble", (0.95, 0.93, 0.9))
        m = Mesh()
        details.grid(m, [[(r * math.cos(t), r * math.sin(t), h) for t in [2 * math.pi * k / 10 for k in range(10)]] for h, r in ((0, 0.16), (0.2, 0.28), (0.5, 0.10), (0.75, 0.22), (0.95, 0.05))],
                     "bronze", (0.5, 0.42, 0.25), close=True)
        p.put(m, x, y, 1.1)
    p.counter(10.5, -4.5, 0.1, 3, 0.8, 1.05, math.pi)
    p.table(-6.4, 8.1, 0.1, 2.2, 0.9)
    p.chair(-6.4, 8.7, 0.1, -math.pi / 2)
    p.chair(-4.9, 8.2, 0.1, math.pi)
    for k in range(4):
        p.shelf(-2.8 + 2.2 * k, 8.7, 0.1, 2.0, 0.4, 2.8, -math.pi / 2, "livres", 150 + k)
    p.simple(-11.5, 7.6, 0.1, 0.7, 0.8, 1.2, "bronze", (0.28, 0.30, 0.33))
    p.painting(-11.85, 7.6, 2.4, 1.2, 1.0, 0, 160)
    for k in range(3):
        p.simple(7 + 1.7 * k, 2.6, 0.1, 1.2, 1.2, 1.2, "planks", (0.85, 0.75, 0.65))
    for name, q in {"entree": (8.7, -10.6, 0), "reception": (8.0, -4.5, 0.1), "galerie": (-1.5, -2.5, 0.1), "couloir": (0, 5, 0.1), "bureau": (-2.5, 7.2, 0.1), "coffre": (-10.6, 7.6, 0.1)}.items():
        p.point(name, *q)


def commissariat(p):
    p.plinth(-11.2, -8.2, 11.2, 8.2, 0.08)
    blue = ("plaster", (0.62, 0.68, 0.72))
    p.room("accueil", -11, -8, 11, -2, 0.1, 3.6, ("pavement", (1, 1, 1)), blue, tone=COOL, amb=0.3)
    p.room("bureaux", -11, -2, 4, 8, 0.1, 3.6, ("wood", (0.85, 0.82, 0.8)), blue, tone=COOL, amb=0.3)
    p.room("cellule", 4, -2, 11, 3, 0.1, 3.6, ("concrete", (0.65, 0.65, 0.65)), ("concrete", (0.75, 0.75, 0.75)), tone=COOL, amb=0.12)
    p.room("bureau_sarti", 4, 3, 11, 8, 0.1, 3.6, ("wood", (0.8, 0.75, 0.7)), ("plaster", (0.75, 0.70, 0.58)))
    outer(p, -11, -8, 11, 8, 0.1, 3.6, {"s": [(10, 12, 2.6)]}, ("stone", (0.85, 0.83, 0.80)))
    p.wall(-11, -2, 11, -2, 0.1, 3.6, [(6, 7.4, 0, 2.4, "porte"), (18, 19.2, 0, 2.2, "porte")])
    p.wall(4, -2, 4, 8, 0.1, 3.6, [(7, 8.2, 0, 2.2, "porte")])
    p.wall(4, 3, 11, 3, 0.1, 3.6, [])
    p.upper(-11.2, -8.2, 11.2, 8.2, 3.7, 10.5, (0.80, 0.80, 0.78), hip=False)
    p.counter(0, -3.4, 0.1, 6, 0.7, 1.1, -math.pi / 2)
    for x in (-8, -5, -2):
        for y in (1.2, 5):
            p.table(x, y, 0.1, 1.4, 0.8)
            p.chair(x, y - 0.8, 0.1, math.pi / 2)
            p.simple(x, y + 0.15, 0.1, 0.5, 0.06, 0.35, "coat", (0.05, 0.05, 0.05), z0=0.78, solid=False)
    for k in range(3):
        p.cabinet(-10.6, 0.5 + 2.2 * k, 0.1, 1.6, 0.5, 1.5, 0, "coat", (0.42, 0.44, 0.46))
    p.bed(9.8, 1.8, 0.1, math.pi, 0.9, (0.3, 0.3, 0.3))
    p.table(8, 5.6, 0.1, 1.8, 0.9, math.pi / 2)
    p.chair(9.0, 5.6, 0.1, math.pi)
    p.chair(6.9, 5.6, 0.1, 0)
    p.shelf(10.7, 7, 0.1, 1.6, 0.35, 2.1, math.pi, "livres", 170)
    for name, q in {"entree": (0, -9.6, 0), "accueil": (0, -5.5, 0.1), "bureaux": (-3.5, 3, 0.1), "sarti": (6.0, 5.0, 0.1), "cellule": (7, 0, 0.1)}.items():
        p.point(name, *q)


def fourriere(p):
    p.fence(-19.5, -14.5, 19.5, -14.5, 2.4, (16, 23))
    p.fence(19.5, -14.5, 19.5, 14.5, 2.4)
    p.fence(19.5, 14.5, -19.5, 14.5, 2.4)
    p.fence(-19.5, 14.5, -19.5, -14.5, 2.4)
    p.plinth(-18.2, -13.4, -10.8, -7.8, 0.08)
    p.room("guerite", -18, -13.2, -11, -8, 0.1, 2.7, ("pavement", (1, 1, 1)), ("plaster", (0.7, 0.72, 0.65)), tone=COOL)
    outer(p, -18, -13.2, -11, -8, 0.1, 2.7, {"e": [(3, 4.2, 2.2)]}, ("concrete", (0.8, 0.78, 0.74)))
    p.upper(-18.2, -13.4, -10.8, -7.8, 2.8, 2.8, (0.7, 0.7, 0.7), hip=False)
    p.table(-16, -11, 0.1, 1.4, 0.8)
    p.chair(-16, -12, 0.1, math.pi / 2)
    p.cabinet(-17.6, -9.4, 0.1, 1.2, 0.5, 1.6, 0, "coat", (0.42, 0.44, 0.46))
    names = ["v_rondine", "v_corsara", "v_carico", "v_pulce", "v_viaggio", "v_montagna", "v_taxi", "v_famiglia", "v_mulo", "v_classica"]
    for k in range(9):
        p.add_prop(names[k % 10], -16 + 4.0 * k, 10.5, 0, math.pi / 2)
        if k > 1:
            p.add_prop(names[(k * 3 + 1) % 10], -16 + 4.0 * k, 1.0, 0, -math.pi / 2)
    for name, q in {"entree": (0, -16.5, 0), "cour": (0, -8, 0), "guerite": (-13, -10, 0.1), "voiture_du_don": (12.0, 4.6, 0)}.items():
        p.point(name, *q)


def entrepot_varrone(p):
    p.plinth(-20.2, -14.2, 20.2, 14.2, 0.08)
    p.room("hangar", -20, -14, 12, 14, 0.1, 7.5, ("concrete", (0.65, 0.63, 0.6)), ("corrugated", (0.50, 0.55, 0.58)), ("corrugated", (0.4, 0.4, 0.42)), tone=COOL, amb=0.14)
    p.room("bureaux", 12, -14, 20, 2, 0.1, 3.2, ("pavement", (0.9, 0.9, 0.9)), ("plaster", (0.65, 0.66, 0.60)))
    p.room("chambre_froide", 12, 2, 20, 14, 0.1, 4.0, ("concrete", (0.75, 0.78, 0.8)), ("coat", (0.80, 0.84, 0.88)), tone=COOL)
    outer(p, -20, -14, 20, 14, 0.1, 7.5, {"s": [(6, 11, 4.2), (18, 23, 4.2), (35, 36.3, 2.3)], "e": []}, ("corrugated", (0.45, 0.22, 0.18)), windows=False)
    p.wall(12, -14, 12, 14, 0.1, 7.5, [(6, 7.4, 0, 2.4, "porte"), (20, 22.4, 0, 3.0, "porte")])
    p.wall(12, 2, 20, 2, 0.1, 7.5, [])
    p.upper(-20.3, -14.3, 20.3, 14.3, 7.6, 7.6, (0.5, 0.5, 0.5), hip=False)
    r = random.Random(9)
    for x in (-17, -12.5, 0.5, 5):
        for y in (-2, 2.2, 6.4, 10.6):
            for k in range(r.randint(1, 3)):
                p.simple(x + r.uniform(-0.15, 0.15), y, 0.1, 1.6, 1.6, 1.2, "planks", (0.85, 0.75, 0.65), z0=1.25 * k, solid=k == 0)
    for k in range(2):
        p.add_prop(f"conteneur_{k}", -5.5, 4 + 7 * k, 0.1, math.pi / 2)
        p.block(-6.8, 1 + 7 * k, -4.2, 7 + 7 * k, 0.1, 2.7)
    p.add_prop("v_titano", -11.5, -8.5, 0.1, math.pi / 2)
    p.table(16, -9, 0.1, 1.8, 0.9)
    p.chair(16, -10, 0.1, math.pi / 2)
    p.shelf(19.6, -6, 0.1, 2.2, 0.4, 2.2, math.pi, "divers", 180)
    p.cabinet(19.6, -1, 0.1, 1.6, 0.5, 1.8, math.pi, "coat", (0.42, 0.44, 0.46))
    p.chair(16, 8, 0.1, 0)
    for name, q in {"entree": (-11.5, -16, 0), "hangar": (-8.5, -5, 0.1), "caisses": (2.8, 4.5, 0.1), "bureaux": (15, -6, 0.1), "interrogatoire": (17.5, 8, 0.1), "porte_arriere": (15.6, -16, 0)}.items():
        p.point(name, *q)


def villa_colline(p):
    ext = ("oldplaster", (0.95, 0.90, 0.80))
    p.gardens += [(-18, -16, 18, 16)]
    p.plinth(-18.5, -16.5, 18.5, 16.5, 0.0, ("stone", (0.85, 0.8, 0.72)))
    p.room("salon", -12, -5, 3, 5, 0.1, 3.4, ("marble", (0.92, 0.88, 0.82)), ("plaster", (0.92, 0.88, 0.80)), amb=0.3)
    p.room("cuisine", 3, -5, 12, 1, 0.1, 3.4, ("pavement", (1, 1, 1)), ("plaster", (0.85, 0.80, 0.62)))
    p.room("chambre", 3, 1, 12, 9, 0.1, 3.4, ("wood", (0.9, 0.85, 0.8)), ("plaster", (0.60, 0.66, 0.62)))
    p.room("bureau", -12, 5, 3, 9, 0.1, 3.4, ("wood", (0.75, 0.68, 0.6)), ("wood", (0.55, 0.42, 0.34)))
    outer(p, -12, -5, 12, 9, 0.1, 3.4, {"s": [(6.4, 8.8, 2.6)], "n": [(16, 17.4, 2.4)]}, ext)
    p.wall(3, -5, 3, 9, 0.1, 3.4, [(2, 3.4, 0, 2.4, "porte"), (7, 8.2, 0, 2.4, "porte")])
    p.wall(3, 1, 12, 1, 0.1, 3.4, [])
    p.wall(-12, 5, 3, 5, 0.1, 3.4, [(9, 10.4, 0, 2.4, "porte")])
    p.upper(-12.2, -5.2, 12.2, 9.2, 3.5, 3.5, (0.9, 0.85, 0.75), eave=0.8)
    p.sofa(-10.8, 0, 0.1, 0, 2.6, (0.75, 0.70, 0.62))
    p.sofa(-7.8, 3.2, 0.1, -math.pi / 2, 2.4, (0.75, 0.70, 0.62))
    p.table(-7.8, 0, 0.1, 1.5, 1.0, h=0.42, layer="marble", tint=(0.9, 0.88, 0.84))
    p.rug(-7.8, 0.3, 0.1, 4.5, 3.5, (0.22, 0.26, 0.28))
    p.simple(2.6, -2, 0.1, 0.5, 2.0, 0.55, "wood", WOOD)
    p.painting(-5, 4.85, 2.1, 2.0, 1.2, -math.pi / 2, 190)
    p.counter(11.5, -2.5, 0.1, 4.2, 0.65, yaw=math.pi)
    p.table(6.6, -2, 0.1, 1.8, 1.0)
    for s in (-1, 1):
        p.chair(6.6, -2 + s * 0.9, 0.1, -s * math.pi / 2)
    p.bed(10.6, 5.5, 0.1, math.pi, 1.8, (0.35, 0.12, 0.12))
    p.cabinet(6, 8.6, 0.1, 2.2, 0.55, 2.2, -math.pi / 2)
    p.table(-8, 7.4, 0.1, 2.0, 1.0)
    p.chair(-8, 8.4, 0.1, -math.pi / 2)
    for k in range(3):
        p.shelf(-11.7 + 0.0 * k, 5.9 + 1.0 * k, 0.1, 0.95, 0.4, 2.6, 0, "livres", 200 + k)
    p.plant(-11.3, -4.2, 0.1)
    for s in (-1, 1):
        for k in range(4):
            p.add_prop("cypres", s * 17, -13 + 8 * k, 0, 0)
        p.add_prop("banc", s * 6, -10, 0, math.pi)
        p.add_prop("fleurs_1", s * 9, -12, 0, 0)
    p.simple(0, 12.8, 0, 9, 4, 0.12, "marble", (0.9, 0.88, 0.84))
    p.simple(0, 12.8, 0, 8, 3, 0.04, "carglass", (0.4, 0.8, 0.9), z0=0.12, solid=False)
    for name, q in {"entree": (-4.4, -12, 0), "salon": (-4.5, -1.5, 0.1), "bureau": (-4.5, 6.6, 0.1), "chambre": (5.5, 4.5, 0.1), "terrasse": (-5, 12, 0)}.items():
        p.point(name, *q)


def build(name, f, base):
    p = Place(name, f, base)
    globals()[name](p)
    return p
