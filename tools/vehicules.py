"""Les vehicules de Milara : carrosserie galbee, portes qui s'ouvrent, vitres, habitacle et roues a part.

Repere : x vers l'avant, y vers la gauche, z vers le haut, le sol en z = 0, le milieu des essieux en x = 0.
Marques, formes et decorations inventees pour Milara.

Pour chaque vehicule : une version complete (vue de pres, portes separees), une version moyenne et une version de loin.
"""
import json
import math
import pathlib
import struct
import sys

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import details  # noqa: E402
from citymesh import Mesh, circle, local

F = local(0, 0, 1, 0)
BLACK, DARK, GREY = (0.03, 0.03, 0.032), (0.07, 0.07, 0.075), (0.30, 0.30, 0.31)
WHITE = (1, 1, 1)


def spline(points, x):
    """Courbe lisse qui passe par les points (x, valeur)."""
    p = np.array(points, float)
    x = np.clip(np.asarray(x, float), p[0, 0], p[-1, 0])
    n = len(p)
    d = np.diff(p[:, 1]) / np.diff(p[:, 0])
    m = np.zeros(n)
    m[0], m[-1] = d[0], d[-1]
    for k in range(1, n - 1):  # pentes sans depassement
        m[k] = 0.0 if d[k - 1] * d[k] <= 0 else 2 * d[k - 1] * d[k] / (d[k - 1] + d[k])
    i = np.clip(np.searchsorted(p[:, 0], x, side="right") - 1, 0, n - 2)
    h = p[i + 1, 0] - p[i, 0]
    t = (x - p[i, 0]) / h
    return ((2 * t ** 3 - 3 * t ** 2 + 1) * p[i, 1] + (t ** 3 - 2 * t ** 2 + t) * h * m[i]
            + (-2 * t ** 3 + 3 * t ** 2) * p[i + 1, 1] + (t ** 3 - t ** 2) * h * m[i + 1])


def normals_of(p):
    """Normales lissees d'une grille de points (a, b, 3)."""
    p = np.asarray(p, float)
    n = np.zeros_like(p)
    d1 = p[1:, 1:] - p[:-1, :-1]
    d2 = p[1:, :-1] - p[:-1, 1:]
    f = np.cross(d1, d2)
    f /= np.maximum(np.linalg.norm(f, axis=-1, keepdims=True), 1e-12)
    n[:-1, :-1] += f
    n[1:, :-1] += f
    n[1:, 1:] += f
    n[:-1, 1:] += f
    return n / np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-12)


class Car:
    """Rassemble les morceaux : parts[nom] = (opaque, vitres)."""

    def __init__(self, spec, quality):
        self.s = spec
        self.q = quality  # 0 : de pres, 1 : moyen, 2 : de loin
        self.parts = {}
        self.hinges = {}
        self.seats, self.exhausts, self.lamps = [], [], []

    def part(self, name, glass=False):
        if name not in self.parts:
            self.parts[name] = (Mesh(), Mesh())
            for m in self.parts[name]:
                m.rounded = True
        return self.parts[name][1 if glass else 0]

    def quad(self, part, pts, nrm, layer, tint=WHITE, uv=None, sky=1.0):
        glass = layer == "carglass"
        self.part(part, glass and self.q == 0).smooth(pts, nrm, layer, tint, sky, uv)

    def sheet(self, p, what, flip=False, n=None, uv=None):
        """Grille lisse. what(i, j) -> (morceau, matiere, teinte) ou None ; uv(i, j) pour un sommet."""
        p = np.asarray(p, float)
        n = normals_of(p) if n is None else n
        if flip:
            n = -n
        for i in range(p.shape[0] - 1):
            for j in range(p.shape[1] - 1):
                w = what(i, j)
                if not w:
                    continue
                ids = [(i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)]
                if flip:
                    ids = ids[::-1]
                pts = [p[k] for k in ids]
                tex = [uv(*k) for k in ids] if uv and w[1] in ("gauges", "headlamp", "tailamp", "grille", "carbon") else None
                z = np.mean([q[2] for q in pts])
                self.quad(w[0], pts, [n[k] for k in ids], w[1], w[2], tex, 0.5 + 0.5 * min(max((z - 0.15) / 0.45, 0), 1))

    def box(self, part, x0, x1, y0, y1, z0, z1, layer, tint, bottom=True):
        self.part(part).box(F, min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1), z0, z1, layer, tint, bottom=bottom)

    def tube(self, part, a, b, r, layer, tint, sides=8, r2=None):
        details.tube(self.part(part), a, b, r, layer, tint, sides, r2)

    def loft(self, part, rows, layer, tint, close=True):
        m = self.part(part)
        details.grid(m, rows, layer, tint, close=close)
        if close:
            for row, back in ((rows[0], True), (rows[-1], False)):
                c = np.mean(np.array(row, float), 0)
                o = np.mean(np.array(rows[1] if back else rows[-2], float), 0)
                for p, q in zip(row, list(row[1:]) + [row[0]]):
                    k = np.cross(np.subtract(p, c), np.subtract(q, c))
                    m.smooth([c, p, q] if np.dot(k, c - o) > 0 else [c, q, p], [c - o] * 3, layer, tint)

    def pad(self, part, x0, x1, y0, y1, z0, z1, layer, tint, r=0.05, lean=0.0):
        """Coussin : boite aux bords ronds. lean : inclinaison vers l'arriere, en metres pour toute la hauteur."""
        n = 4
        xs = (x0 + x1) / 2, (x1 - x0) / 2
        ys = (y0 + y1) / 2, (y1 - y0) / 2
        rows = []
        for k, (z, inset) in enumerate(((z0, r), (z0 + r * 0.4, r * 0.3), (z0 + r, 0), (z1 - r, 0), (z1 - r * 0.4, r * 0.3), (z1, r))):
            off = -lean * (z - z0) / max(z1 - z0, 1e-6)
            ring = []
            for c, (sx, sy) in enumerate(((1, 1), (-1, 1), (-1, -1), (1, -1))):
                for t in range(n):
                    a = math.pi / 2 * (c + t / (n - 1))
                    hx, hy = max(xs[1] - inset - r, 0.002), max(ys[1] - inset - r, 0.002)
                    ring.append((xs[0] + off + sx * hx + r * math.cos(a), ys[0] + sy * hy + r * math.sin(a), z))
            rows.append(ring)
        self.loft(part, rows, layer, tint)


ROWS = [(0.80, 0.0), (0.93, 0.015), (0.965, 0.06), (0.978, 0.10), (0.985, 0.22), (0.995, 0.38), (1.0, 0.52), (0.996, 0.64), (0.988, 0.73), (0.990, 0.785), (0.972, 0.86), (0.955, 0.93), (0.93, 1.0)]


def resample(values, count):
    v = np.array(values, float)
    t = np.linspace(0, len(v) - 1, count)
    return np.stack([np.interp(t, np.arange(len(v)), v[:, k]) for k in range(v.shape[1])], 1)


def body(c):
    """Caisse jusqu'a la ceinture, capot et coffre, puis le vitrage et le toit."""
    s, q = c.s, c.q
    rear, front = -s["tail"], s["nose"]
    W = s["width"] / 2
    doors = s["doors"]            # [(nom, x arriere, x avant)], du conducteur vers l'arriere
    R = s["wheel_r"] + s.get("arch", 0.065)
    axles = s["axles"]
    flat_tail = s.get("flat_tail", False)

    # --- Colonnes : denses aux extremites, aux passages de roue et aux joints de portes ---
    gap = 0.005
    xs = list(np.linspace(rear, front, {0: 34, 1: 13, 2: 7}[q]))
    ends = {0: (0.004, 0.015, 0.035, 0.07, 0.12, 0.19, 0.28, 0.40), 1: (0.03, 0.14), 2: (0.12,)}[q]
    for e in ends:
        xs += [front - e] + ([] if flat_tail else [rear + e])
    if q < 2:
        for a in axles:
            xs += list(a + R * np.cos(np.linspace(0, math.pi, 21 if q == 0 else 9)))
    cuts = []
    if q == 0:
        for name, x0, x1 in doors:
            cuts += [x0, x1]
        for x in set(cuts):
            xs = [v for v in xs if abs(v - x) > 0.014]
            xs += [x - gap, x + gap]
    else:
        for name, x0, x1 in doors:
            xs += [x0, x1]
    lines = [s["cowl"], s["deck"]]
    for x in lines:
        xs = [v for v in xs if abs(v - x) > 0.010] + [x]
    xs = sorted(v for v in xs if rear <= v <= front)
    out = [xs[0]]
    for v in xs[1:]:
        if v - out[-1] > 0.0035:
            out.append(v)
    xs = np.array(out)
    xs[0], xs[-1] = rear, front

    plan, belt, sill = s["plan"], s["belt"], s["sill"]
    w = spline(plan, xs) * W
    zt = spline(belt, xs)
    zb = spline(sill, xs)
    if not flat_tail:  # bouts arrondis en plan et de profil
        t = np.clip((rear + s.get("round", 0.45) - xs) / s.get("round", 0.45), 0, 1)
        w *= 1 - 0.20 * t ** 3.2
        zb += 0.07 * t ** 3
        zt -= s.get("tail_drop", 0.02) * t ** 4
    t = np.clip((xs - front + s.get("round", 0.45)) / s.get("round", 0.45), 0, 1)
    w *= 1 - s.get("nose_round", 0.24) * t ** 3.0
    zb += 0.05 * t ** 3
    zt -= s.get("nose_drop", 0.05) * t ** 3

    # --- Rangs : bas de caisse -> ceinture -> milieu du capot ---
    door_low = 0.115
    table = np.array(ROWS)
    if q == 0:
        extra = resample(ROWS, 17)
        table = np.array(sorted([tuple(v) for v in extra] + [(np.interp(door_low, [r[1] for r in ROWS], [r[0] for r in ROWS]), door_low - 0.006),
                                                            (np.interp(door_low, [r[1] for r in ROWS], [r[0] for r in ROWS]), door_low + 0.006)], key=lambda v: v[1]))
    elif q == 1:
        table = np.array([ROWS[k] for k in (0, 1, 3, 5, 7, 9, 12)])
    elif q == 2:
        table = np.array([ROWS[0], ROWS[3], ROWS[6], ROWS[9], ROWS[12]])
    sides = len(table)
    heights = {0: (0.965, 0.955, 0.80, 0.60, 0.38, 0.18, 0.0), 1: (0.7, 0.35, 0.0), 2: (0.5, 0.0)}[q]  # part de la demi-largeur, du bord au milieu
    top = len(heights)
    crown = s.get("crown", 0.045)
    P = np.zeros((len(xs), sides + top, 3))
    hard = s.get("crease", 0.0)
    for j, (fy, fz) in enumerate(table):
        flare = np.zeros(len(xs))
        for a in axles:
            flare += s.get("flare", 0.035) * np.exp(-((xs - a) / (R * 1.05)) ** 4) * math.exp(-((fz - 0.45) / 0.36) ** 2)
        waist = -0.018 * s.get("waist", 1.0) * math.exp(-((fz - 0.66) / 0.10) ** 2) * np.exp(-((xs - (axles[0] + axles[-1]) / 2) / 1.1) ** 4)
        ridge = hard * math.exp(-((fz - 0.79) / 0.035) ** 2)
        P[:, j, 0] = xs
        P[:, j, 1] = w * fy + flare + waist + ridge
        P[:, j, 2] = zb + (zt - zb) * fz
    edge_y = P[:, sides - 1, 1].copy()
    for k in range(top):
        u = heights[k]
        P[:, sides + k, 0] = xs
        P[:, sides + k, 1] = edge_y * u
        bulge = s.get("bulge", 0.0) * math.exp(-((u - 0.55) / 0.2) ** 2)
        P[:, sides + k, 2] = zt + 0.012 + crown * (1 - u ** 2.2) * np.clip((front - xs) / 0.35, 0.05, 1) + bulge * np.clip((xs - s["cowl"]) / 0.5, 0, 1) * np.clip((front - xs) / 0.6, 0, 1)
    N = normals_of(P)
    cabin = lambda x: s["deck"] - 1e-6 <= x <= s["cowl"] + 1e-6

    def inside_arch(x, z):
        return any(math.hypot(x - a, z - s["wheel_r"]) < R - 1e-4 for a in axles) if q < 2 else False

    # Les sommets juste dans un passage de roue viennent se poser sur son bord.
    if q < 2:
        for i in range(P.shape[0]):
            for j in range(sides):
                x, z = P[i, j, 0], P[i, j, 2]
                for a in axles:
                    d = math.hypot(x - a, z - s["wheel_r"])
                    if d < R:
                        near = [(i2, j2) for i2 in (i - 1, i, i + 1) for j2 in (j - 1, j, j + 1) if 0 <= i2 < P.shape[0] and 0 <= j2 < sides]
                        if any(math.hypot(P[k][0] - a, P[k][2] - s["wheel_r"]) >= R for k in near) and d > 1e-3:
                            f = R / d
                            P[i, j, 0] = a + (x - a) * f
                            P[i, j, 2] = s["wheel_r"] + (z - s["wheel_r"]) * f
    nose_lamp, tail_lamp = s.get("headlamp"), s.get("taillamp")
    two = s.get("two_tone")

    def classify(side):
        def what(i, j):
            pts = [P[i, j], P[i + 1, j], P[i + 1, j + 1], P[i, j + 1]]
            x = np.mean([p_[0] for p_ in pts])
            z = np.mean([p_[2] for p_ in pts])
            y = np.mean([p_[1] for p_ in pts])
            if j >= sides - 1:  # dessus
                if cabin(x):
                    return None
                if q == 0 and j == sides and not s.get("bed"):  # joint du capot et du coffre
                    return ("caisse", "coat", BLACK)
                if x > s["cowl"]:
                    return ("caisse", s.get("hood_layer", "paint"), s.get("hood_tint", WHITE))
                if s.get("bed"):
                    return None
                return (trunk_part(x, z), "paint", WHITE)
            if inside_arch(x, z) and all(math.hypot(p_[0] - a, p_[2] - s["wheel_r"]) <= R + 1e-3 for a in axles for p_ in pts if abs(p_[0] - a) < R * 1.4):
                return None
            f0, f1 = table[j][1], table[j + 1][1]
            fz = (f0 + f1) / 2
            if nose_lamp and x > front - nose_lamp[0] and nose_lamp[1] < fz < nose_lamp[2] and q < 2:
                return ("caisse", "headlamp", WHITE)
            if tail_lamp and x < rear + tail_lamp[0] and tail_lamp[1] < fz < tail_lamp[2] and q < 2:
                return ("caisse", "tailamp", WHITE)
            if fz < 0.065:
                return ("caisse", "coat", DARK)
            paint = "paint"
            tint = WHITE
            if two and fz < two[0]:
                paint, tint = "coat", two[1]
            if fz < door_low and q < 2:
                return ("caisse", paint, tint)
            if q == 0:
                if any(abs(x - v) < gap for v in cuts) and fz > door_low - 0.006:
                    return ("caisse", "coat", BLACK)
                if abs(fz - door_low) < 0.006 and any(x0 < x < x1 for _, x0, x1 in doors):
                    return ("caisse", "coat", BLACK)
            for name, x0, x1 in doors:
                if x0 < x < x1:
                    return (name + side, paint, tint) if q == 0 else ("caisse", paint, tint)
            return ("caisse", paint, tint)
        return what

    hatch = s.get("hatch", "malle")  # malle : le coffre seul ; hayon : avec la lunette ; aucun

    def trunk_part(x, z):
        return "coffre" if q == 0 and hatch != "aucun" and x < s["deck"] - 0.02 and z > spline(belt, s["deck"]) - 0.5 else "caisse"

    def tex(i, j):  # phares et feux : une image etiree sur la zone
        x = P[i, j, 0]
        fz = table[min(j, sides - 1)][1]
        box = nose_lamp if x > 0 else tail_lamp
        if not box:
            return (0, 0)
        u = (front - x) / box[0] if x > 0 else (x - rear) / box[0]
        return (min(max(u, 0), 1), min(max(1 - (fz - box[1]) / (box[2] - box[1]), 0), 1))

    for sy, side in ((1, "g"), (-1, "d")):
        M = P * np.array([1, sy, 1])
        K = N * np.array([1, sy, 1])
        # normales vers l'exterieur
        out_n = K if np.mean(K[:, :sides, 1]) * sy > 0 else -K
        c.sheet(M, classify(side), flip=(sy < 0) ^ FLIP_BODY, n=(out_n if not ((sy < 0) ^ FLIP_BODY) else -out_n), uv=tex)

    # --- Faces avant et arriere ---
    for end, i, sgn in (("av", -1, 1), ("ar", 0, -1)):
        rowz = list(range(0, sides + top))
        cols = {0: 13, 1: 7, 2: 3}[q]
        G = np.zeros((len(rowz), cols, 3))
        bow = s.get("bow", 0.05) if not (flat_tail and sgn < 0) else 0.0
        for a, j in enumerate(rowz):
            hy = max(P[i, j, 1], 0.0)
            for b in range(cols):
                u = 1 - 2 * b / (cols - 1)
                G[a, b] = (P[i, j, 0] + sgn * bow * (1 - u * u) * min(hy / W, 1), hy * u, P[i, j, 2])
        zlo, zhi = G[:, :, 2].min(), G[:, :, 2].max()

        def what(a, b):
            z = (G[a, b, 2] + G[a + 1, b + 1, 2]) / 2
            u = abs((G[a, b, 1] + G[a + 1, b + 1, 1]) / 2) / W
            h = (z - zlo) / max(zhi - zlo, 1e-6)
            if sgn > 0:
                g = s.get("grille", (0.50, 0.80, 0.36))
                if q < 2 and g[0] < h < g[1] and u < g[2]:
                    return ("caisse", "grille", WHITE)
                g2 = s.get("grille2", (0.08, 0.28, 0.60))
                if q < 2 and g2 and g2[0] < h < g2[1] and u < g2[2]:
                    return ("caisse", "grille", WHITE)
                if nose_lamp and q < 2 and nose_lamp[1] < h < nose_lamp[2] and u > s.get("lamp_in", 0.50):
                    return ("caisse", "headlamp", WHITE)
                if q == 0 and 0.36 < h < 0.385:
                    return ("caisse", "coat", BLACK)
                return ("caisse", "coat" if h < 0.10 else "paint", DARK if h < 0.10 else WHITE)
            if tail_lamp and q < 2 and tail_lamp[1] < h < tail_lamp[2] and u > s.get("tail_in", 0.48):
                return ("caisse", "tailamp", WHITE)
            if h < 0.14 or (two and h < two[0]):
                return ("caisse", "coat", DARK if h < 0.14 else two[1])
            if q == 0 and hatch != "aucun" and h > s.get("hatch_low", 0.40) and not s.get("bed"):
                return ("coffre", "paint", WHITE)
            return ("caisse", "paint", WHITE)

        def uvcap(a, b):
            z = G[a, b, 2]
            y = abs(G[a, b, 1]) / W
            h = (z - zlo) / max(zhi - zlo, 1e-6)
            w_ = what(min(a, G.shape[0] - 2), min(b, G.shape[1] - 2))
            if w_ and w_[1] == "grille":
                return (G[a, b, 1] * 2.2, -z * 2.2)
            box = nose_lamp if sgn > 0 else tail_lamp
            if not box:
                return (0, 0)
            inner = s.get("lamp_in", 0.50) if sgn > 0 else s.get("tail_in", 0.48)
            return (min(max((1.0 - y) / max(1.0 - inner, 0.05), 0), 1), min(max(1 - (h - box[1]) / (box[2] - box[1]), 0), 1))

        NG = normals_of(G)
        if np.mean(NG[:, :, 0]) * sgn < 0:
            NG = -NG
        ids_flip = np.mean(normals_of(G)[:, :, 0]) * sgn < 0
        c.sheet(G, what, flip=ids_flip, n=(-NG if ids_flip else NG), uv=uvcap)

    # --- Passages de roue : levre et fond ---
    if q < 2:
        seg = 22 if q == 0 else 10
        for a in axles:
            for sy in (1, -1):
                t0 = math.asin(max(min((float(spline(sill, a)) + 0.02 - s["wheel_r"]) / R, 0.9), -0.95))
                ang = np.linspace(t0, math.pi - t0, seg)
                yo = float(spline(plan, a)) * W * 0.985 + s.get("flare", 0.035) * 0.85
                rim, lip, deep = [], [], []
                for t in ang:
                    x, z = a + R * math.cos(t), s["wheel_r"] + R * math.sin(t)
                    iy = int(np.argmin(np.abs(xs - x)))
                    fz = np.clip((z - zb[iy]) / max(zt[iy] - zb[iy], 1e-6), 0, 1)
                    y = float(np.interp(fz, table[:, 1], P[iy, :sides, 1]))
                    rim.append((x, sy * (y + 0.004), z))
                    lip.append((a + (R - 0.022) * math.cos(t), sy * (y - 0.004), s["wheel_r"] + (R - 0.022) * math.sin(t)))
                    deep.append((a + (R - 0.02) * math.cos(t), sy * (y - 0.42), s["wheel_r"] + (R - 0.02) * math.sin(t)))
                lipm = s.get("arch_trim")
                c.sheet(np.array([rim, lip]), lambda i, j: ("caisse", "coat" if lipm else "paint", DARK if lipm else WHITE), flip=sy > 0)
                c.sheet(np.array([lip, deep]), lambda i, j: ("caisse", "coat", BLACK), flip=sy > 0)
                mid = (a, sy * (abs(lip[0][1]) - 0.41), s["wheel_r"])
                for p_, q_ in zip(deep, deep[1:]):
                    c.part("caisse").face([mid, p_, q_] if sy < 0 else [mid, q_, p_], "coat", BLACK, sky=0.2)
    if q == 0 and hatch in ("malle", "hayon") and not s.get("bed"):  # interieur du coffre
        xd = s["deck"] + (0.45 if hatch == "hayon" else -0.02)
        zc, yc = s.get("floor", 0.24) + 0.16, W * 0.80
        xb_ = rear + 0.12
        inner = [((xb_, -yc, zc), (xb_, yc, zc), (xd, yc, zc), (xd, -yc, zc))]
        c.part("caisse").face(inner[0][::-1], "fabric", (0.10, 0.10, 0.105), sky=0.6)
        ht = float(spline(belt, xd)) - 0.06
        for sy in (-1, 1):
            p_ = [(xb_, sy * yc, zc), (xd, sy * yc, zc), (xd, sy * yc, ht), (xb_, sy * yc, ht - 0.06)]
            c.part("caisse").face(p_ if sy < 0 else p_[::-1], "fabric", (0.09, 0.09, 0.095), sky=0.5)
        if hatch == "malle":
            c.part("caisse").face([(xd, yc, zc), (xd, -yc, zc), (xd, -yc, ht), (xd, yc, ht)][::-1], "fabric", (0.08, 0.08, 0.085), sky=0.5)
        for a_, b_ in (((xb_ - 0.02, -yc, zc), (xb_ - 0.02, yc, zc)),):
            c.part("caisse").face([a_, b_, (b_[0], b_[1], zc + 0.10), (a_[0], a_[1], zc + 0.10)][::-1], "coat", DARK)
    # dessous
    c.part("caisse").face([(rear + 0.1, -W * 0.8, zb.max()), (rear + 0.1, W * 0.8, zb.max()), (front - 0.1, W * 0.8, zb.max()), (front - 0.1, -W * 0.8, zb.max())], "coat", BLACK, sky=0.15)
    c.frame = dict(xs=xs, w=edge_y, zt=zt, zb=zb, W=W, side=P[:, :sides], table=table)
    c.edge = lambda x: float(np.interp(x, xs, edge_y))
    c.belt = lambda x: float(np.interp(x, xs, zt))
    c.low = lambda x: float(np.interp(x, xs, zb))


FLIP_BODY = False


def glasshouse(c):
    """Montants, vitres, pare-brise, lunette et toit."""
    s, q = c.s, c.q
    rx, rz, rw = s["roof_x"], s["roof_z"], s["roof_w"]   # (arriere, avant), hauteur au milieu, demi-largeur
    W = c.frame["W"]
    xr0, xr1 = rx
    roofz = lambda x: rz - s.get("roof_drop", 0.05) * abs((x - (xr0 + xr1) / 2) / ((xr1 - xr0) / 2)) ** 2.4
    roofw = lambda x: rw * (1 - 0.04 * abs((x - (xr0 + xr1) / 2) / ((xr1 - xr0) / 2)) ** 2)
    rows = {0: 7, 1: 2, 2: 1}[q]
    fold = s.get("tumble", 0.035)
    open_top = s.get("open", False)

    def side_at(xb, xt, t, sy, inset=0.0):
        y = c.edge(xb) * (1 - t) + roofw(xt) * t + fold * math.sin(math.pi * t) - inset
        return (xb * (1 - t) + xt * t, sy * y, c.belt(xb) * (1 - t) + (roofz(xt) - 0.012) * t)

    # Colonnes : (x bas, x haut), de l'arriere vers l'avant, separees par des montants ou des vitres.
    cols = s["posts"]
    for sy, side in ((1, "g"), (-1, "d")):
        for k, (a, b) in enumerate(zip(cols, cols[1:])):
            kind = a[2]
            if open_top and kind != "vitre":
                continue
            n = 1 if kind == "montant" else {0: 7, 1: 2, 2: 1}[q]
            part = a[3] + side if len(a) > 3 and q == 0 else "caisse"
            trim = 0.022 if kind == "vitre" and q == 0 else 0.0
            length = max(b[0] - a[0], 1e-3)

            def pane(u0, u1, t0, t1, nu, nt, layer, tint, push=0.0):
                g = np.array([[side_at(a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, t, sy, push) for u in np.linspace(u0, u1, nu + 1)] for t in np.linspace(t0, t1, nt + 1)])
                nn = normals_of(g)
                f = np.mean(nn[:, :, 1]) * sy < 0
                c.sheet(g, lambda i, j: (part, layer, tint), flip=f)

            if kind == "montant":
                middle_post = 0 < k < len(cols) - 3 and b[2] == "vitre" and len(b) > 3
                dark = s.get("black_posts") or (middle_post and not s.get("chrome") and not s.get("truck"))
                pane(0, 1, 0, 1, n, rows, "coat" if dark else "paint", BLACK if dark else WHITE)
                if q == 0:  # dedans
                    g = np.array([[side_at(a[0] + (b[0] - a[0]) * u, a[1] + (b[1] - a[1]) * u, t, sy, 0.035) for u in (0, 1)] for t in np.linspace(0, 1, 4)])
                    c.sheet(g, lambda i, j: ("caisse", "fabric", s["cabin"][2]), flip=not (np.mean(normals_of(g)[:, :, 1]) * sy < 0))
            else:
                u = min(trim / length, 0.2)
                tv = 0.045 if trim else 0.0
                if trim:
                    for box in ((0, u, 0, 1), (1 - u, 1, 0, 1), (u, 1 - u, 0, tv), (u, 1 - u, 1 - tv * 1.4, 1)):
                        if open_top and box[3] == 1 and box[2] > 0.5:
                            continue
                        pane(box[0], box[1], box[2], box[3], 1 if box[1] - box[0] < 0.3 else n, 1 if box[3] - box[2] < 0.3 else rows, "coat", BLACK)
                        pane(box[0], box[1], box[2], box[3], 1, 1, "coat", BLACK, 0.02)
                if not open_top or a[3:] :
                    pane(u, 1 - u, tv, 1 - tv * 1.4, n, rows, "carglass", WHITE, 0.006 if q == 0 else 0)

    def screen(xb, xt, bulge_b, bulge_t, part, sgn, zb=None, yb=None):
        nu, nt = {0: (13, 8), 1: (5, 3), 2: (3, 2)}[q]
        g = np.zeros((nt, nu, 3))
        for i in range(nt):
            t = i / (nt - 1)
            for j in range(nu):
                u = 1 - 2 * j / (nu - 1)
                y0, y1 = (yb or c.edge(xb)) , roofw(xt)
                x = xb * (1 - t) + xt * t + sgn * (bulge_b * (1 - t) + bulge_t * t) * (1 - u * u)
                z0 = (zb if zb is not None else c.belt(xb)) + 0.012 + s.get("crown", 0.045) * (1 - abs(u) ** 2.2) * 0.9
                z1 = roofz(xt) + s.get("roof_crown", 0.05) * (1 - u * u) - 0.012 * abs(u)
                g[i, j] = (x, u * (y0 * (1 - t) + y1 * t + fold * 0.7 * math.sin(math.pi * t) * abs(u)), z0 * (1 - t) + z1 * t + 0.03 * math.sin(math.pi * t))
        nn = normals_of(g)
        f = np.mean(nn[:, :, 0]) * sgn < 0

        def what(i, j):
            if q == 0 and (j in (0, nu - 2) or i in (0, nt - 2)):
                return (part, "coat", BLACK)
            return (part, "carglass", WHITE)

        c.sheet(g, what, flip=f)
        if q == 0:  # cadre vu de dedans
            inner = g.copy()
            inner[:, :, 0] -= sgn * 0.015
            c.sheet(inner, lambda i, j: (part, "coat", BLACK) if (j in (0, nu - 2) or i in (0, nt - 2)) else None, flip=not f)
        return g

    front = s["posts"][-1]
    screen(front[0], xr1 if not open_top else front[1], s.get("screen_bow", 0.13), 0.07, "caisse", 1)
    if open_top:
        # arceau du pare-brise
        for sy in (1, -1):
            c.tube("caisse", side_at(front[0], front[1], 0, sy), side_at(front[0], front[1], 1, sy), 0.028, "paint", WHITE)
        c.tube("caisse", side_at(front[0], front[1], 1, 1), side_at(front[0], front[1], 1, -1), 0.026, "paint", WHITE)
        return
    back = s["posts"][0]
    rear_part = "coffre" if s.get("hatch") == "hayon" and q == 0 else "caisse"
    if not s.get("blind_rear"):
        screen(back[0], xr0, 0.05, 0.05, rear_part, -1)
    # toit
    nu, nx = {0: (11, 12), 1: (5, 5), 2: (4, 3)}[q]
    g = np.zeros((nx, nu, 3))
    for i, x in enumerate(np.linspace(xr0, xr1, nx)):
        for j in range(nu):
            u = 1 - 2 * j / (nu - 1)
            k = (x - (xr0 + xr1) / 2) / ((xr1 - xr0) / 2)
            bow = (0.07 if k > 0 else -0.05) * (1 - u * u) * abs(k) ** 3
            g[i, j] = (x + bow, u * roofw(x), roofz(x) + s.get("roof_crown", 0.05) * (1 - u * u) - 0.012 * abs(u) ** 6)
    f = np.mean(normals_of(g)[:, :, 2]) < 0
    c.sheet(g, lambda i, j: ("caisse", s.get("roof_layer", "paint"), s.get("roof_tint", WHITE)), flip=f)
    if q == 0:
        inner = g - np.array([0, 0, 0.04])
        c.sheet(inner, lambda i, j: ("caisse", "fabric", s["cabin"][2]), flip=not f)
    c.roofz, c.roofw = roofz, roofw


def wheel(c_or_mesh, r, width, style, q=0, rim=(0.55, 0.55, 0.57)):
    """Roue centree en (0, 0, 0), face visible vers +y."""
    m = c_or_mesh
    if q == 2:  # de loin : un disque et sa bande
        ring = [(r * math.cos(2 * math.pi * n / 8), r * math.sin(2 * math.pi * n / 8)) for n in range(8)]
        m.face([(x, width / 2, z) for x, z in ring][::-1], "coat", DARK)
        m.face([(x * 0.62, width / 2 + 0.004, z * 0.62) for x, z in ring][::-1], "chrome", rim)
        for (xa, za), (xb, zb) in zip(ring, ring[1:] + ring[:1]):
            m.face([(xa, width / 2, za), (xb, width / 2, zb), (xb, -width / 2, zb), (xa, -width / 2, za)], "coat", DARK)
        return
    seg = {0: 28, 1: 14, 2: 10}[q]
    k = {"sport": 0.72, "course": 0.74, "camion": 0.56, "acier": 0.62}.get(style, 0.67)
    h = width / 2
    prof = [(k, -h * 0.9), (0.80, -h), (0.93, -h * 0.97), (0.985, -h * 0.78), (1.0, -h * 0.45), (1.0, h * 0.45), (0.985, h * 0.78), (0.93, h * 0.97), (0.80, h), (k, h * 0.9)]
    if q:
        prof = [prof[0], prof[2], prof[4], prof[5], prof[7], prof[9]]
    rows = [[(r * a * math.cos(t), y, r * a * math.sin(t)) for t in [2 * math.pi * n / seg for n in range(seg)]] for a, y in prof]
    P = np.array(rows)
    # normales du pneu
    N = np.zeros_like(P)
    for i, (a, y) in enumerate(prof):
        da = prof[min(i + 1, len(prof) - 1)][0] - prof[max(i - 1, 0)][0]
        dy = prof[min(i + 1, len(prof) - 1)][1] - prof[max(i - 1, 0)][1]
        for n in range(seg):
            t = 2 * math.pi * n / seg
            N[i, n] = (dy * math.cos(t), -da * r, dy * math.sin(t))
    for i in range(len(prof) - 1):
        for n in range(seg):
            o = (n + 1) % seg
            pts = [P[i, n], P[i, o], P[i + 1, o], P[i + 1, n]]
            nn = [N[i, n], N[i, o], N[i + 1, o], N[i + 1, n]]
            u0, u1 = n / seg * 10, (n + 1) / seg * 10
            v0, v1 = i / (len(prof) - 1), (i + 1) / (len(prof) - 1)
            f = np.cross(pts[1] - pts[0], pts[3] - pts[0])
            uv = [(u0, v0), (u1, v0), (u1, v1), (u0, v1)]
            if np.dot(f, nn[0]) < 0:
                pts, nn, uv = pts[::-1], nn[::-1], uv[::-1]
            m.smooth(pts, nn, "tyre" if q == 0 else "coat", WHITE if q == 0 else DARK, 1.0, uv)
    R = r * k
    face = h * (0.55 if style in ("sport", "course") else 0.70)
    if q:  # jante simple
        n2 = 10
        for a in range(n2):
            t0, t1 = 2 * math.pi * a / n2, 2 * math.pi * (a + 1) / n2
            p = [(0, h * 0.8, 0), (R * math.cos(t0), h * 0.85, R * math.sin(t0)), (R * math.cos(t1), h * 0.85, R * math.sin(t1))]
            m.face(p[::-1] if np.cross(np.subtract(p[1], p[0]), np.subtract(p[2], p[0]))[1] < 0 else p, "chrome" if a % 2 == 0 else "coat", rim if a % 2 == 0 else DARK)
        return
    # tonneau de la jante et rebord
    for (a0, y0), (a1, y1), layer in (((R, h * 0.9), (R * 0.965, h * 0.86), "chrome"), ((R * 0.965, h * 0.86), (R * 0.94, h * 0.2), "chrome"), ((R * 0.94, h * 0.2), (R * 0.94, -h * 0.85), "coat")):
        for n in range(seg):
            t0, t1 = 2 * math.pi * n / seg, 2 * math.pi * (n + 1) / seg
            p = [(a0 * math.cos(t0), y0, a0 * math.sin(t0)), (a0 * math.cos(t1), y0, a0 * math.sin(t1)), (a1 * math.cos(t1), y1, a1 * math.sin(t1)), (a1 * math.cos(t0), y1, a1 * math.sin(t0))]
            nn = [(-math.cos(t0), 0.4, -math.sin(t0)), (-math.cos(t1), 0.4, -math.sin(t1)), (-math.cos(t1), 0.4, -math.sin(t1)), (-math.cos(t0), 0.4, -math.sin(t0))]
            if np.dot(np.cross(np.subtract(p[1], p[0]), np.subtract(p[3], p[0])), nn[0]) < 0:
                p, nn = p[::-1], nn[::-1]
            m.smooth(p, nn, layer, rim if layer == "chrome" else BLACK)
    def disc(radius, y, layer, tint, inner=0.0):
        for n in range(seg):
            t0, t1 = 2 * math.pi * n / seg, 2 * math.pi * (n + 1) / seg
            p = [(inner * math.cos(t0), y, inner * math.sin(t0)), (inner * math.cos(t1), y, inner * math.sin(t1)), (radius * math.cos(t1), y, radius * math.sin(t1)), (radius * math.cos(t0), y, radius * math.sin(t0))]
            if np.cross(np.subtract(p[2], p[0]), np.subtract(p[3], p[1]))[1] < 0:
                p = p[::-1]
            m.face([p[0], p[2], p[3]] if np.allclose(p[0], p[1]) else p, layer, tint)

    disc(R * 0.94, -h * 0.1, "coat", BLACK, 0.02)
    disc(R * 0.74, h * 0.02, "chrome", (0.34, 0.34, 0.35), R * 0.30)  # disque de frein
    if style in ("acier", "camion"):  # jante pleine percee
        n2 = 10 if style == "camion" else 12
        for n in range(n2):
            t0, t1 = 2 * math.pi * n / n2, 2 * math.pi * (n + 0.62) / n2
            for a, b, ya, yb in ((R * 0.60, R * 0.95, face * 0.75, face * 0.9),):
                p = [(a * math.cos(t0), ya, a * math.sin(t0)), (a * math.cos(t1), ya, a * math.sin(t1)), (b * math.cos(t1), yb, b * math.sin(t1)), (b * math.cos(t0), yb, b * math.sin(t0))]
                if np.cross(np.subtract(p[2], p[0]), np.subtract(p[3], p[1]))[1] < 0:
                    p = p[::-1]
                m.face(p, "chrome", rim)
        disc(R * 0.62, face * 0.75, "chrome", rim, R * 0.05)
        details.tube(m, (0, face * 0.7, 0), (0, face * 1.05, 0), R * 0.22, "chrome", tuple(v * 0.8 for v in rim), 14, R * 0.18)
    else:
        n2 = {"sport": 5, "course": 10, "luxe": 14, "ville": 5, "suv": 6}.get(style, 5)
        wide = {"sport": 0.20, "course": 0.075, "luxe": 0.06, "ville": 0.30, "suv": 0.22}.get(style, 0.22)
        split = style in ("sport", "suv")
        for n in range(n2):
            t = 2 * math.pi * n / n2
            for off in ((-0.16, 0.16) if split else (0.0,)):
                a0, a1 = t + off * 0.25, t + off
                ww = wide * (0.55 if split else 1.0)
                rows = []
                for f, width_, y_ in ((0.16, ww * 0.8, face), (0.55, ww * 0.75, face * 0.90), (0.96, ww * 1.1, face * 0.82)):
                    an = a0 + (a1 - a0) * (f - 0.16) / 0.8
                    e = np.array((math.cos(an), 0, math.sin(an)))
                    p_ = np.array((-math.sin(an), 0, math.cos(an)))
                    ctr = e * R * f
                    half_ = p_ * R * width_ * 0.5
                    up = np.array((0, 1, 0))
                    rows.append([ctr - half_ + up * (y_ - 0.035), ctr - half_ * 0.75 + up * y_, ctr + half_ * 0.75 + up * y_, ctr + half_ + up * (y_ - 0.035)])
                G = np.array(rows)
                nn = normals_of(G)
                fl = np.mean(nn[:, :, 1]) < 0
                for i in range(2):
                    for j in range(3):
                        ids = [(i, j), (i, j + 1), (i + 1, j + 1), (i + 1, j)]
                        if fl:
                            ids = ids[::-1]
                        m.smooth([G[v] for v in ids], [(-nn[v] if fl else nn[v]) for v in ids], "chrome" if style != "course" else "coat", rim if style != "course" else (0.10, 0.10, 0.11))
        details.tube(m, (0, face * 0.5, 0), (0, face * 1.04, 0), R * 0.20, "chrome", rim, 14, R * 0.17)
        disc(R * 0.17, face * 1.04, "coat", DARK, 0.004)
    for n in range(5):
        t = 2 * math.pi * (n + 0.5) / 5
        x, z = R * 0.30 * math.cos(t), R * 0.30 * math.sin(t)
        details.tube(m, (x, face * 0.6, z), (x, face * 0.98, z), 0.012, "chrome", (0.4, 0.4, 0.4), 6)


def seat(c, x, y, z, w=0.50, sport=False, leather=True):
    layer = "leather" if leather else "fabric"
    main, side, _ = c.s["cabin"]
    c.pad("caisse", x - 0.25, x + 0.27, y - w / 2, y + w / 2, z, z + 0.16, layer, main, 0.06)
    for sy in (-1, 1):
        a, b = sorted((y + sy * w / 2, y + sy * (w / 2 - 0.10)))
        c.pad("caisse", x - 0.24, x + 0.26, a, b, z + 0.04, z + 0.20, layer, side, 0.045)
        a, b = sorted((y + sy * w / 2, y + sy * (w / 2 - 0.09)))
        c.pad("caisse", x - 0.36, x - 0.20, a, b, z + 0.16, z + (0.72 if sport else 0.60), layer, side, 0.045, 0.16)
    c.pad("caisse", x - 0.36, x - 0.23, y - w / 2 + 0.04, y + w / 2 - 0.04, z + 0.10, z + 0.72, layer, main, 0.055, 0.18)
    c.pad("caisse", x - 0.53, x - 0.43, y - 0.13, y + 0.13, z + (0.70 if sport else 0.75), z + 0.94, layer, side, 0.045, 0.03)
    if not sport:
        for sy in (-0.06, 0.06):
            c.tube("caisse", (x - 0.49, y + sy, z + 0.68), (x - 0.49, y + sy, z + 0.80), 0.008, "chrome", (0.5, 0.5, 0.5), 5)


def cabin(c):
    """Sieges, tableau de bord, volant, console, moquette, contre-portes."""
    s = c.s
    if c.q:
        return
    main, side, roofc = s["cabin"]
    W = c.frame["W"]
    floor = s.get("floor", 0.24)
    x0, x1 = s["deck"] + s.get("shelf", 0.0), s["cowl"]
    yi = min(c.edge(x1 - 0.3), c.edge((x0 + x1) / 2)) - 0.10
    c.box("caisse", x0, x1 + 0.25, -yi, yi, floor - 0.03, floor, "fabric", tuple(v * 0.5 for v in side))
    for sy in (-1, 1):  # bas de portes et flancs
        g = np.array([[(x, sy * (np.interp(x, c.frame["xs"], c.frame["w"]) - 0.06), z) for x in np.linspace(x0, x1 + 0.2, 8)] for z in (floor, floor + 0.10)])
        c.sheet(g, lambda i, j: ("caisse", "coat", DARK), flip=(np.mean(normals_of(g)[:, :, 1]) * sy) > 0)
    # derriere les portes : flancs arriere
    last = min(d[1] for d in s["doors"])
    if last - x0 > 0.15:
        for sy in (-1, 1):
            g = np.array([[(x, sy * (c.edge(x) - 0.05), floor + (c.belt(x) - floor) * t) for x in np.linspace(x0, last, 5)] for t in np.linspace(0, 1, 4)])
            c.sheet(g, lambda i, j: ("caisse", "fabric", side), flip=(np.mean(normals_of(g)[:, :, 1]) * sy) > 0)
    # tablier et tableau de bord
    dash = s.get("dash_x", x1 - 0.30)
    top = c.belt(x1) - 0.005
    yd = c.edge(dash) - 0.06
    prof = [(dash + 0.36, top + 0.01), (dash + 0.16, top + 0.035), (dash + 0.04, top + 0.03), (dash - 0.02, top - 0.02), (dash - 0.015, top - 0.10), (dash + 0.05, top - 0.20), (dash + 0.10, top - 0.30), (dash + 0.22, floor + 0.06), (dash + 0.40, floor)]
    g = np.array([[(x - 0.05 * (1 - (y / yd) ** 2) * (1 if z > top - 0.22 else 0), y, z) for x, z in prof] for y in np.linspace(-yd, yd, 13)])
    f = np.mean(normals_of(g)[:, :, 0]) > 0
    c.sheet(g, lambda i, j: ("caisse", "leather" if j < 4 else "coat", tuple(v * 0.75 for v in side) if j < 4 else DARK), flip=f)
    ys = s.get("driver_y", 0.36)
    # compteurs
    cx, cz = dash - 0.06, top + 0.015
    c.pad("caisse", cx - 0.02, cx + 0.18, ys - 0.20, ys + 0.20, cz - 0.03, cz + 0.075, "leather", tuple(v * 0.6 for v in side), 0.03)
    face = [(cx - 0.035, ys + 0.165, cz - 0.10), (cx - 0.035, ys - 0.165, cz - 0.10), (cx - 0.012, ys - 0.165, cz + 0.04), (cx - 0.012, ys + 0.165, cz + 0.04)]
    c.part("caisse").face(face, "gauges", WHITE, [(0, 0.5), (1, 0.5), (1, 0), (0, 0)])
    # console centrale, ecran, aerateurs
    if not s.get("bare"):
        scr = [(dash - 0.085, 0.14, top - 0.14), (dash - 0.085, -0.14, top - 0.14), (dash - 0.07, -0.14, top + 0.0), (dash - 0.07, 0.14, top + 0.0)]
        c.pad("caisse", dash - 0.07, dash + 0.02, -0.16, 0.16, top - 0.16, top + 0.015, "coat", BLACK, 0.015)
        c.part("caisse").face(scr, "gauges", WHITE, [(0, 1), (1, 1), (1, 0.5), (0, 0.5)])
        for y in (0.22, -0.22, yd - 0.12, -yd + 0.12):
            c.box("caisse", dash - 0.075, dash - 0.02, y - 0.055, y + 0.055, top - 0.085, top - 0.045, "chrome", (0.25, 0.25, 0.26))
            c.box("caisse", dash - 0.078, dash - 0.03, y - 0.05, y + 0.05, top - 0.080, top - 0.050, "coat", BLACK)
        c.pad("caisse", dash - 0.75, dash + 0.10, -0.11, 0.11, floor, floor + 0.24, "leather", tuple(v * 0.7 for v in side), 0.03)
    c.tube("caisse", (dash - 0.30, 0.0, floor + 0.20), (dash - 0.34, 0.0, floor + 0.38), 0.012, "chrome", (0.5, 0.5, 0.5))
    c.pad("caisse", dash - 0.37, dash - 0.31, -0.028, 0.028, floor + 0.36, floor + 0.43, "leather", BLACK, 0.02)
    for k, y in enumerate((ys + 0.10, ys, ys - 0.11)):
        c.box("caisse", dash + 0.16, dash + 0.19, y - 0.03, y + 0.03, floor + 0.08, floor + 0.17, "chrome", (0.35, 0.35, 0.36))
    # retroviseur interieur
    if not s.get("open") and not s.get("bare"):
        xm = s["roof_x"][1] + 0.02
        c.pad("caisse", xm, xm + 0.04, -0.11, 0.11, c.roofz(s["roof_x"][1]) - 0.10, c.roofz(s["roof_x"][1]) - 0.035, "coat", BLACK, 0.015)
    # sieges
    sx, sz = s.get("seat_x", dash - 0.72), floor + s.get("seat_h", 0.06)
    sport = s.get("sport", False)
    leather = s.get("leather", True)
    for sy in (1, -1):
        seat(c, sx, sy * ys, sz, 0.50, sport, leather)
    c.seats.append((sx, ys, sz))
    if s.get("rear_seat"):
        rx = s["rear_seat"]
        yr = yi - 0.06
        layer = "leather" if leather else "fabric"
        c.pad("caisse", rx - 0.25, rx + 0.28, -yr, yr, sz, sz + 0.17, layer, main, 0.06)
        c.pad("caisse", rx - 0.36, rx - 0.22, -yr, yr, sz + 0.12, sz + 0.68, layer, main, 0.06, 0.14)
        for y in (-yr * 0.6, 0, yr * 0.6):
            c.pad("caisse", rx - 0.52, rx - 0.43, y - 0.12, y + 0.12, sz + 0.66, sz + 0.82, layer, side, 0.04)
        if s.get("shelf", 0) == 0 and s["deck"] < rx - 0.5:
            c.box("caisse", s["deck"], rx - 0.45, -yi, yi, c.belt(s["deck"]) - 0.06, c.belt(s["deck"]) - 0.04, "fabric", side)
    elif not s.get("open"):
        c.box("caisse", x0, x0 + 0.02, -yi, yi, floor, c.belt(x0) - 0.02, "fabric", side)
    if s.get("cage"):
        for sy in (1, -1):
            c.tube("caisse", (sx - 0.50, sy * (yi - 0.04), floor), (sx - 0.46, sy * (yi - 0.18), c.roofz(sx - 0.4) - 0.06), 0.022, "coat", (0.6, 0.6, 0.6))
            c.tube("caisse", (sx - 0.46, sy * (yi - 0.18), c.roofz(sx - 0.4) - 0.06), (s["roof_x"][1] + 0.05, sy * (yi - 0.16), c.roofz(s["roof_x"][1]) - 0.06), 0.020, "coat", (0.6, 0.6, 0.6))
            c.tube("caisse", (sx - 0.50, sy * (yi - 0.04), floor + 0.1), (sx - 0.46, -sy * (yi - 0.18), c.roofz(sx - 0.4) - 0.06), 0.018, "coat", (0.6, 0.6, 0.6))
    # volant : a part, il tourne
    v = c.part("volant")
    rr = 0.185
    n = 22
    ring = []
    for k in range(n):
        t = 2 * math.pi * k / n
        ring.append([(0.022 * math.sin(a), (rr + 0.018 * math.cos(a)) * math.cos(t), (rr + 0.018 * math.cos(a)) * math.sin(t)) for a in [2 * math.pi * m / 7 for m in range(7)]])
    ring.append(ring[0])
    P = np.array(ring)
    for i in range(n):
        for j in range(7):
            o = (j + 1) % 7
            pts = [P[i, j], P[i, o], P[i + 1, o], P[i + 1, j]]
            def nrm(ii, jj):
                t = 2 * math.pi * ii / n
                a = 2 * math.pi * jj / 7
                return (math.sin(a), math.cos(a) * math.cos(t), math.cos(a) * math.sin(t))
            nn = [nrm(i, j), nrm(i, o), nrm(i + 1, o), nrm(i + 1, j)]
            if np.dot(np.cross(pts[1] - pts[0], pts[3] - pts[0]), nn[0]) < 0:
                pts, nn = pts[::-1], nn[::-1]
            v.smooth(pts, nn, "leather", (0.10, 0.10, 0.11))
    for t in (0.0, math.pi, -math.pi / 2):
        details.tube(v, (0, 0.05 * math.cos(t), 0.05 * math.sin(t)), (0, rr * math.cos(t), rr * math.sin(t)), 0.016, "coat", (0.12, 0.12, 0.13), 6)
    for k in range(14):
        t0, t1 = 2 * math.pi * k / 14, 2 * math.pi * (k + 1) / 14
        v.smooth([(-0.03, 0, 0), (-0.02, 0.07 * math.cos(t1), 0.07 * math.sin(t1)), (-0.02, 0.07 * math.cos(t0), 0.07 * math.sin(t0))], [(-1, 0, 0)] * 3, "leather", (0.12, 0.12, 0.13))
    c.wheel_at = (dash - 0.26, ys, top - 0.055)
    c.tube("caisse", (dash + 0.02, ys, top - 0.12), (dash - 0.24, ys, top - 0.06), 0.028, "coat", BLACK)
    # contre-portes
    for name, a, b in s["doors"]:
        for sy, sd in ((1, "g"), (-1, "d")):
            part = name + sd
            zlow = floor + 0.03
            g = np.array([[(x, sy * (c.edge(x) - 0.055 - 0.02 * math.sin(math.pi * t)), zlow + (c.belt(x) - 0.005 - zlow) * t) for x in np.linspace(a + 0.02, b - 0.02, 9)] for t in np.linspace(0, 1, 7)])
            fl = (np.mean(normals_of(g)[:, :, 1]) * sy) > 0
            c.sheet(g, lambda i, j: (part, "leather" if 2 <= i <= 4 else "coat", main if 2 <= i <= 4 else tuple(v * 0.55 for v in side)), flip=fl)
            xm = (a + b) / 2
            ym = sy * (c.edge(xm) - 0.10)
            zz = zlow + (c.belt(xm) - zlow) * 0.55
            c.pad(part, a + 0.18, b - 0.22, min(ym - sy * 0.05, ym + sy * 0.03), max(ym - sy * 0.05, ym + sy * 0.03), zz - 0.04, zz + 0.02, "leather", side, 0.02)
            c.box(part, b - 0.36, b - 0.22, ym - sy * 0.005, ym - sy * 0.02, zz + 0.07, zz + 0.10, "chrome", (0.5, 0.5, 0.5))
            # tranches de la porte
            for x in (a + 0.008, b - 0.008):
                strip = [(x, sy * (c.edge(x) - 0.06), zlow), (x, sy * (float(np.interp(0.5, c.frame["table"][:, 1], c.frame["side"][int(np.argmin(np.abs(c.frame["xs"] - x))), :, 1])) - 0.004), zlow),
                         (x, sy * (c.edge(x) - 0.004), c.belt(x)), (x, sy * (c.edge(x) - 0.06), c.belt(x))]
                for p_ in (strip, strip[::-1]):
                    c.part(part).face(p_, "paint", WHITE, sky=0.7)


def extras(c):
    """Retroviseurs, poignees, plaques, echappements, essuie-glaces, aileron..."""
    s, q = c.s, c.q
    rear, front, W = -s["tail"], s["nose"], c.frame["W"]
    if q < 2 and not s.get("no_mirror"):
        name, a, b = s["doors"][0]
        for sy, sd in ((1, "g"), (-1, "d")):
            x = b - s.get("mirror_back", 0.16)
            y, z = c.edge(x), c.belt(x) + 0.03
            part = name + sd if q == 0 else "caisse"
            rows = []
            for k, (dx, r1, r2) in enumerate(((-0.05, 0.085, 0.058), (-0.02, 0.095, 0.066), (0.04, 0.085, 0.058), (0.075, 0.05, 0.035), (0.085, 0.015, 0.01))):
                rows.append([(x + dx, sy * (y + 0.115 + r1 * math.cos(t)), z + 0.055 + r2 * math.sin(t)) for t in [2 * math.pi * n / 12 for n in range(12)]])
            c.loft(part, rows, "paint", WHITE)
            ring = [(x - 0.052, sy * (y + 0.115 + 0.072 * math.cos(t)), z + 0.055 + 0.047 * math.sin(t)) for t in [2 * math.pi * n / 12 for n in range(12)]]
            m = c.part(part)
            m.face(ring if np.cross(np.subtract(ring[1], ring[0]), np.subtract(ring[4], ring[0]))[0] < 0 else ring[::-1], "chrome", (0.8, 0.85, 0.9))
            c.tube(part, (x, sy * (y - 0.02), z - 0.01), (x, sy * (y + 0.06), z + 0.03), 0.016, "coat", BLACK, 6)
    if q < 2:
        for name, a, b in s["doors"]:
            for sy, sd in ((1, "g"), (-1, "d")):
                x = a + 0.12
                i = int(np.argmin(np.abs(c.frame["xs"] - x)))
                fz = 0.80
                y = float(np.interp(fz, c.frame["table"][:, 1], c.frame["side"][i, :, 1]))
                z = c.low(x) + (c.belt(x) - c.low(x)) * fz
                c.pad(name + sd if q == 0 else "caisse", x - 0.06, x + 0.10, *sorted((sy * (y - 0.005), sy * (y + 0.028))), z - 0.014, z + 0.014, "chrome" if s.get("chrome") else "paint", (0.6, 0.6, 0.6) if s.get("chrome") else WHITE, 0.012)
    if q < 2 and not s.get("no_plate"):
        zf = s.get("plate_f", 0.40)
        zr = s.get("plate_r", 0.62)
        bow = s.get("bow", 0.05)
        c.box("caisse", front + bow - 0.02, front + bow + 0.008, -0.26, 0.26, zf, zf + 0.11, "coat", (0.82, 0.82, 0.80))
        c.box("coffre" if q == 0 and s.get("hatch", "malle") != "aucun" and not s.get("bed") and not s.get("flat_tail") and zr > s.get("hatch_z", 0.55) else "caisse", rear - bow - 0.008, rear - bow + 0.02, -0.26, 0.26, zr, zr + 0.11, "coat", (0.82, 0.82, 0.80))
    if s.get("exhaust"):
        for y in s["exhaust"]:
            z = s.get("exhaust_z", c.low(rear) - 0.02)
            xb = rear - s.get("bow", 0.05)
            if q < 2:
                c.tube("caisse", (xb + 0.28, y, z), (xb - 0.015, y, z), s.get("exhaust_r", 0.035), "chrome", (0.55, 0.55, 0.57), 12)
                c.tube("caisse", (xb + 0.28, y, z), (xb - 0.012, y, z), s.get("exhaust_r", 0.035) * 0.8, "coat", BLACK, 12)
                m = c.part("caisse")
                ring = [(xb - 0.010, y + s.get("exhaust_r", 0.035) * 0.95 * math.cos(t), z + s.get("exhaust_r", 0.035) * 0.95 * math.sin(t)) for t in [2 * math.pi * n / 10 for n in range(10)]]
                m.face(ring[::-1], "coat", (0.01, 0.01, 0.01))
            c.exhausts.append((xb - 0.03, y, z))
    if q == 0 and not s.get("no_wiper"):
        fx = s["posts"][-1][0]
        for y in (0.45, -0.10):
            c.tube("caisse", (fx + 0.16, y, c.belt(fx) + 0.05), (fx - 0.10, y - 0.42, c.belt(fx) + 0.20), 0.010, "coat", BLACK, 5)
    if s.get("wing"):
        wx, wz, wy = s["wing"]
        rows = []
        for y in np.linspace(-wy, wy, 9 if q < 2 else 3):
            rows.append([(wx - 0.18, y, wz + 0.045), (wx - 0.08, y, wz + 0.03), (wx + 0.10, y, wz), (wx + 0.14, y, wz + 0.008), (wx + 0.08, y, wz + 0.028), (wx - 0.08, y, wz + 0.052)])
        c.loft("caisse", rows, "carbon" if q == 0 else "coat", WHITE if q == 0 else DARK)
        for sy in (-1, 1):
            c.box("caisse", wx - 0.20, wx + 0.15, sy * wy, sy * (wy - 0.015), wz - 0.08, wz + 0.10, "carbon" if q == 0 else "coat", WHITE if q == 0 else DARK)
            c.box("caisse", wx - 0.04, wx + 0.06, sy * wy * 0.5, sy * (wy * 0.5 - 0.015), c.belt(max(wx, rear + 0.1)) - 0.02, wz + 0.02, "coat", BLACK)
    if s.get("lip"):  # petit becquet
        x = s["lip"]
        rows = [[(x - 0.10, y, c.belt(x) + 0.065), (x - 0.02, y, c.belt(x) + 0.075), (x + 0.10, y, c.belt(x) + 0.02), (x - 0.08, y, c.belt(x) + 0.02)] for y in np.linspace(-W * 0.8, W * 0.8, 7)]
        c.loft("caisse", rows, "paint", WHITE)
    if s.get("splitter") and q < 2:
        c.box("caisse", front - 0.5, front + 0.09, -W * 0.82, W * 0.82, 0.08, 0.10, "carbon" if q == 0 else "coat", WHITE if q == 0 else DARK)
    if s.get("rails") and q < 2:
        for sy in (-1, 1):
            c.tube("caisse", (s["roof_x"][0] + 0.15, sy * (c.roofw(0) - 0.04), s["roof_z"] + 0.05), (s["roof_x"][1] - 0.15, sy * (c.roofw(0) - 0.04), s["roof_z"] + 0.05), 0.018, "chrome", (0.5, 0.5, 0.5))
            for x in (s["roof_x"][0] + 0.2, s["roof_x"][1] - 0.2):
                c.tube("caisse", (x, sy * (c.roofw(0) - 0.04), s["roof_z"] - 0.02), (x, sy * (c.roofw(0) - 0.04), s["roof_z"] + 0.05), 0.018, "coat", BLACK, 5)
    if s.get("bar"):  # gyrophares
        x = (s["roof_x"][0] + s["roof_x"][1]) / 2 + 0.1
        z = s["roof_z"] + 0.055
        c.pad("caisse", x - 0.13, x + 0.13, -0.55, 0.55, z, z + 0.03, "coat", DARK, 0.012)
        for sy, tint in ((1, s["bar"][0]), (-1, s["bar"][1])):
            c.pad("caisse", x - 0.11, x + 0.11, *sorted((sy * 0.08, sy * 0.52)), z + 0.03, z + 0.11, "glow" if q == 0 else "carred", tint, 0.02)
    if s.get("sign"):
        x = (s["roof_x"][0] + s["roof_x"][1]) / 2
        c.pad("caisse", x - 0.08, x + 0.08, -0.22, 0.22, s["roof_z"] + 0.05, s["roof_z"] + 0.19, "glow", (1.0, 0.85, 0.45), 0.03)
    if s.get("stripes") and q < 2:  # bandes de course, posees sur la caisse
        tint = s["stripes"]
        xs = c.frame["xs"]
        for y0, y1 in ((0.10, 0.30), (-0.30, -0.10)):
            pts = [x for x in np.linspace(s["cowl"] + 0.02, front - 0.10, 12)]
            fr = lambda x, y: (x, y, c.belt(x) + 0.016 + s.get("crown", 0.045) * (1 - (abs(y) / max(c.edge(x), 0.05)) ** 2.2) * min(max((front - x) / 0.35, 0.05), 1) + 0.006)
            for a, b in zip(pts, pts[1:]):
                c.part("caisse").face([fr(a, y0), fr(b, y0), fr(b, y1), fr(a, y1)], "coat", tint)
            g = [x for x in np.linspace(s["roof_x"][0] + 0.02, s["roof_x"][1] - 0.02, 8)]
            rf = lambda x, y: (x, y, c.roofz(x) + s.get("roof_crown", 0.05) * (1 - (y / c.roofw(x)) ** 2) + 0.005)
            for a, b in zip(g, g[1:]):
                c.part("caisse").face([rf(a, y0), rf(b, y0), rf(b, y1), rf(a, y1)], "coat", tint)
    for k, (x, z) in enumerate(s.get("numbers", ())):
        for sy in (-1, 1):
            i = int(np.argmin(np.abs(c.frame["xs"] - x)))
            def at(dx, dz):
                xx, zz = x + dx, z + dz
                ii = int(np.argmin(np.abs(c.frame["xs"] - xx)))
                fz = (zz - c.low(xx)) / (c.belt(xx) - c.low(xx))
                return (xx, sy * (float(np.interp(fz, c.frame["table"][:, 1], c.frame["side"][ii, :, 1])) + 0.008), zz)
            ring = [at(0.20 * math.cos(t), 0.17 * math.sin(t)) for t in [2 * math.pi * n / 16 for n in range(16)]]
            part = "caisse"
            if q == 0:
                for name, a, b in s["doors"]:
                    if a < x < b:
                        part = name + ("g" if sy > 0 else "d")
            c.part(part).face(ring if sy < 0 else ring[::-1], "coat", (0.92, 0.92, 0.90))
            bars = s.get("digit", [(-0.03, -0.10, 0.03, 0.10)])
            for bx0, bz0, bx1, bz1 in bars:
                p = [at(bx0, bz0), at(bx1, bz0), at(bx1, bz1), at(bx0, bz1)]
                p = [(a_, b_ + sy * 0.012, c_) for a_, b_, c_ in p]
                c.part(part).face(p if sy < 0 else p[::-1], "coat", BLACK)


def base(**k):
    """Reglages d'une voiture moyenne, a remplacer un par un."""
    s = dict(width=1.80, tail=2.05, nose=2.10, axles=(-1.30, 1.30), wheel_r=0.32, wheel_w=0.22, rim="ville",
             plan=[(-2.6, 0.97), (-1.4, 0.995), (0, 1.0), (1.2, 0.99), (2.6, 0.95)],
             belt=[(-2.6, 0.92), (-1.5, 0.95), (0.0, 0.92), (0.95, 0.90), (1.6, 0.82), (2.6, 0.70)],
             sill=[(-2.6, 0.30), (-1.6, 0.24), (0, 0.21), (1.6, 0.22), (2.6, 0.26)],
             cowl=0.95, deck=-1.85, roof_x=(-1.35, 0.28), roof_z=1.46, roof_w=0.60,
             doors=[("porte_a", -0.38, 0.86), ("porte_r", -1.28, -0.38)],
             headlamp=(0.42, 0.62, 0.92), taillamp=(0.26, 0.52, 0.92), hatch="hayon", exhaust=(0.45,), rear_seat=-0.85,
             cabin=((0.16, 0.16, 0.17), (0.10, 0.10, 0.105), (0.55, 0.53, 0.50)), leather=False,
             mass=1250, power=75, top=45, grip=9.2, drive="av", cyl=4, idle=850, redline=6500, rare=1.0, price=12000)
    s.update(k)
    return s


def five(rear, d, c, b, a, cowl):
    """Cinq portes : lunette, custode, montant C, portiere arriere, montant B, portiere avant, montant A."""
    return [(*rear, "montant"), (*d[0], "vitre"), (*c[0], "montant"), (*c[1], "vitre", "porte_r"), (*b[0], "montant"), (*b[1], "vitre", "porte_a"), (*a, "montant"), (*cowl, "fin")]


def four(rear, c, b, a, cowl):
    """Quatre portieres sans custode vitree."""
    return [(*rear, "montant"), (*c, "vitre", "porte_r"), (*b[0], "montant"), (*b[1], "vitre", "porte_a"), (*a, "montant"), (*cowl, "fin")]


def two(rear, b, a, cowl, quarter=None):
    """Deux portieres ; quarter : debut (bas, haut) d'une vitre de custode."""
    out = [(*rear, "montant")]
    if quarter:
        out += [(*quarter[0], "vitre"), (*b[0], "montant")]
    return out + [(*b[1], "vitre", "porte_a"), (*a, "montant"), (*cowl, "fin")]


CARS = {}

CARS["pulce"] = base(title="Pulce", width=1.64, tail=1.72, nose=1.80, axles=(-1.16, 1.18), wheel_r=0.29, wheel_w=0.18, rim="acier",
    belt=[(-2, 0.96), (-1.2, 0.98), (0, 0.94), (0.85, 0.92), (1.35, 0.84), (1.85, 0.74)], cowl=0.92, deck=-1.60, roof_x=(-1.28, 0.30), roof_z=1.50, roof_w=0.58,
    doors=[("porte_a", -0.50, 0.80)], posts=two((-1.60, -1.28), ((-0.62, -0.60), (-0.48, -0.50)), (0.72, 0.26), (0.92, 0.36), ((-1.36, -1.14), None)),
    rear_seat=-1.00, hatch_low=0.36, mass=950, power=52, top=40, cyl=3, price=6500, rare=1.2, round=0.5, nose_round=0.30)

CARS["rondine"] = base(title="Rondine", width=1.74, tail=1.90, nose=2.02, axles=(-1.28, 1.26), wheel_r=0.31,
    belt=[(-2, 1.00), (-1.2, 0.99), (0, 0.94), (0.95, 0.91), (1.5, 0.84), (2.05, 0.72)], cowl=0.98, deck=-1.76, roof_x=(-1.42, 0.30), roof_z=1.47, roof_w=0.60,
    doors=[("porte_a", -0.32, 0.86), ("porte_r", -1.14, -0.32)],
    posts=five((-1.76, -1.42), [(-1.56, -1.32)], [(-1.20, -1.10), (-1.10, -1.02)], [(-0.40, -0.42), (-0.28, -0.32)], (0.76, 0.24), (0.98, 0.36)),
    rear_seat=-0.92, hatch_low=0.36, mass=1180, power=85, top=48, price=12500, rare=1.6)

CARS["corsara"] = base(title="Corsara", width=1.82, tail=2.35, nose=2.28, axles=(-1.36, 1.36), wheel_r=0.33, rim="suv",
    belt=[(-2.4, 0.98), (-1.6, 0.99), (0, 0.93), (1.0, 0.90), (1.7, 0.84), (2.3, 0.71)], cowl=1.02, deck=-1.62, roof_x=(-0.98, 0.26), roof_z=1.44, roof_w=0.59,
    doors=[("porte_a", -0.32, 0.88), ("porte_r", -1.22, -0.32)], posts=four((-1.62, -0.98), (-1.24, -0.92), [(-0.40, -0.40), (-0.28, -0.30)], (0.80, 0.22), (1.02, 0.34)),
    hatch="malle", hatch_low=0.42, rear_seat=-0.86, taillamp=(0.22, 0.60, 0.90), mass=1480, power=135, top=62, drive="ar", price=32000, rare=1.5, exhaust=(0.55, -0.55), leather=True,
    cabin=((0.30, 0.24, 0.18), (0.12, 0.11, 0.10), (0.60, 0.57, 0.52)))

CARS["imperatore"] = base(title="Imperatore", width=1.92, tail=2.62, nose=2.55, axles=(-1.55, 1.55), wheel_r=0.35, wheel_w=0.25, rim="luxe", crease=0.010,
    belt=[(-2.7, 1.00), (-1.8, 1.02), (0, 0.97), (1.1, 0.95), (1.9, 0.90), (2.6, 0.76)], cowl=1.10, deck=-1.78, roof_x=(-1.10, 0.24), roof_z=1.50, roof_w=0.63,
    doors=[("porte_a", -0.36, 0.96), ("porte_r", -1.38, -0.36)], posts=four((-1.78, -1.10), (-1.36, -1.02), [(-0.44, -0.44), (-0.30, -0.32)], (0.88, 0.18), (1.10, 0.32)),
    hatch="malle", hatch_low=0.42, rear_seat=-1.00, taillamp=(0.24, 0.62, 0.92), grille=(0.16, 0.74, 0.40), mass=2100, power=290, top=72, drive="ar", cyl=8, price=240000, rare=0.35, chrome=True,
    exhaust=(0.62, -0.62), leather=True, cabin=((0.34, 0.20, 0.13), (0.14, 0.09, 0.07), (0.62, 0.58, 0.52)), black_posts=False)

CARS["viaggio"] = base(title="Viaggio", width=1.80, tail=2.34, nose=2.22, axles=(-1.35, 1.35), wheel_r=0.32, rim="suv",
    belt=[(-2.4, 0.98), (-1.5, 0.97), (0, 0.93), (1.0, 0.90), (1.7, 0.83), (2.3, 0.71)], cowl=1.02, deck=-2.20, roof_x=(-1.96, 0.26), roof_z=1.48, roof_w=0.60, rails=True,
    doors=[("porte_a", -0.32, 0.88), ("porte_r", -1.22, -0.32)],
    posts=five((-2.20, -1.96), [(-2.04, -1.88)], [(-1.28, -1.16), (-1.18, -1.08)], [(-0.40, -0.40), (-0.28, -0.30)], (0.80, 0.22), (1.02, 0.34)),
    hatch_low=0.36, rear_seat=-0.88, mass=1520, power=110, top=55, price=26000, rare=1.0)

CARS["montagna"] = base(title="Montagna", width=1.96, tail=2.38, nose=2.36, axles=(-1.46, 1.46), wheel_r=0.39, wheel_w=0.27, rim="suv", arch=0.075, arch_trim=True, flare=0.045,
    belt=[(-2.4, 1.18), (-1.5, 1.17), (0, 1.12), (1.0, 1.10), (1.8, 1.06), (2.4, 0.92)], sill=[(-2.6, 0.46), (-1.6, 0.38), (0, 0.35), (1.6, 0.37), (2.6, 0.42)],
    cowl=1.00, deck=-2.22, roof_x=(-1.92, 0.22), roof_z=1.80, roof_w=0.66, floor=0.48, rails=True,
    doors=[("porte_a", -0.32, 0.88), ("porte_r", -1.24, -0.32)],
    posts=five((-2.22, -1.92), [(-2.06, -1.84)], [(-1.30, -1.20), (-1.20, -1.12)], [(-0.40, -0.40), (-0.28, -0.30)], (0.78, 0.18), (1.00, 0.30)),
    hatch_low=0.34, rear_seat=-0.90, grille=(0.26, 0.74, 0.44), plate_f=0.52, plate_r=0.86, mass=2250, power=210, top=58, drive="4x4", cyl=6, price=68000, rare=1.0, leather=True, exhaust=(0.60, -0.60),
    cabin=((0.14, 0.14, 0.15), (0.09, 0.09, 0.095), (0.45, 0.44, 0.42)))

CARS["ruvida"] = base(title="Ruvida", width=1.80, tail=1.78, nose=1.86, axles=(-1.14, 1.16), wheel_r=0.40, wheel_w=0.27, rim="acier", arch=0.09, arch_trim=True, flare=0.06, round=0.22, nose_round=0.14, crown=0.02,
    plan=[(-2, 0.96), (0, 1.0), (1.2, 0.98), (2, 0.95)], belt=[(-2, 1.16), (0, 1.16), (0.8, 1.16), (1.4, 1.12), (1.9, 1.06)], sill=[(-2, 0.52), (-1, 0.46), (1, 0.46), (2, 0.52)],
    cowl=0.72, deck=-1.70, roof_x=(-1.58, 0.40), roof_z=1.82, roof_w=0.70, roof_drop=0.02, tumble=0.015, screen_bow=0.05, floor=0.56,
    doors=[("porte_a", -0.42, 0.62)], posts=two((-1.70, -1.60), ((-0.56, -0.56), (-0.40, -0.42)), (0.58, 0.36), (0.72, 0.46), ((-1.52, -1.48), None)),
    rear_seat=-0.95, hatch_low=0.30, headlamp=(0.12, 0.62, 0.90), taillamp=(0.14, 0.60, 0.86), lamp_in=0.62, grille=(0.48, 0.86, 0.52), plate_f=0.56, plate_r=0.80, mass=1650, power=115, top=44, drive="4x4", price=21000, rare=0.7)

CARS["saetta"] = base(title="Saetta", width=1.88, tail=2.12, nose=2.28, axles=(-1.30, 1.34), wheel_r=0.34, wheel_w=0.27, rim="sport", flare=0.05, sport=True, bulge=0.02, crease=0.008,
    belt=[(-2.2, 0.94), (-1.4, 0.95), (0, 0.87), (0.9, 0.84), (1.6, 0.78), (2.3, 0.62)], sill=[(-2.6, 0.26), (0, 0.17), (2.6, 0.20)], cowl=0.86, deck=-1.66, roof_x=(-0.86, 0.06), roof_z=1.28, roof_w=0.56,
    doors=[("porte_a", -0.50, 0.78)], posts=two((-1.66, -0.86), ((-0.72, -0.66), (-0.52, -0.56)), (0.64, 0.0), (0.86, 0.12), ((-1.10, -0.82), None)),
    hatch="malle", hatch_low=0.45, rear_seat=None, headlamp=(0.48, 0.66, 0.94), taillamp=(0.22, 0.64, 0.90), lip=-1.95, floor=0.18, seat_h=0.03, plate_f=0.30, plate_r=0.50,
    mass=1420, power=260, top=78, grip=11.0, drive="ar", cyl=6, redline=7600, price=85000, rare=0.5, leather=True, exhaust=(0.50, 0.38, -0.38, -0.50), cabin=((0.40, 0.06, 0.05), (0.08, 0.08, 0.085), (0.12, 0.12, 0.12)))

CARS["brezza"] = base(title="Brezza", width=1.78, tail=2.00, nose=2.12, axles=(-1.22, 1.26), wheel_r=0.32, wheel_w=0.24, rim="sport", sport=True, open=True,
    belt=[(-2.1, 0.88), (-1.4, 0.92), (0, 0.85), (0.9, 0.84), (1.5, 0.78), (2.2, 0.62)], sill=[(-2.6, 0.27), (0, 0.18), (2.6, 0.21)], cowl=0.74, deck=-0.95, roof_x=(-0.9, 0.18), roof_z=1.24, roof_w=0.60,
    doors=[("porte_a", -0.46, 0.66)], posts=[(-0.60, -0.55, "montant"), (-0.46, -0.46, "montant"), (0.60, 0.20, "montant"), (0.74, 0.30, "fin")],
    hatch="malle", hatch_low=0.42, rear_seat=None, taillamp=(0.22, 0.58, 0.88), floor=0.20, seat_h=0.03, plate_f=0.30, plate_r=0.46, mass=1280, power=150, top=62, grip=10.2, drive="ar", redline=7200, price=62000, rare=0.5,
    leather=True, exhaust=(0.45, -0.45), cabin=((0.42, 0.27, 0.15), (0.16, 0.11, 0.08), (0.3, 0.3, 0.3)))

CARS["mulo"] = base(title="Mulo", width=1.92, tail=2.62, nose=2.45, axles=(-1.62, 1.50), wheel_r=0.39, wheel_w=0.27, rim="acier", arch=0.085, arch_trim=True, bed=True, flat_tail=True,
    belt=[(-2.7, 1.12), (-0.5, 1.12), (0.6, 1.10), (1.2, 1.08), (1.9, 1.04), (2.5, 0.92)], sill=[(-2.7, 0.50), (0, 0.42), (2.6, 0.46)], cowl=1.02, deck=-0.62, roof_x=(-0.56, 0.36), roof_z=1.78, roof_w=0.66, floor=0.54, screen_bow=0.10,
    doors=[("porte_a", -0.40, 0.90)], posts=two((-0.62, -0.58), ((-0.48, -0.50), (-0.42, -0.46)), (0.82, 0.32), (1.02, 0.44)),
    hatch="aucun", rear_seat=None, headlamp=(0.30, 0.60, 0.88), taillamp=(0.14, 0.45, 0.90), grille=(0.30, 0.80, 0.46), plate_f=0.56, plate_r=0.55, mass=1900, power=130, top=46, drive="4x4", price=24000, rare=0.7, tail_in=0.82)

CARS["carico"] = base(title="Carico", width=2.00, tail=2.75, nose=2.35, axles=(-1.70, 1.60), wheel_r=0.36, wheel_w=0.24, rim="acier", flat_tail=True, waist=0.3, crown=0.02,
    belt=[(-2.8, 1.32), (0.4, 1.32), (1.2, 1.30), (1.7, 1.18), (2.4, 0.92)], sill=[(-2.8, 0.36), (0, 0.30), (2.6, 0.34)], cowl=1.45, deck=-2.75, roof_x=(-2.75, 0.62), roof_z=2.30, roof_w=0.86, roof_drop=0.015, tumble=0.02, floor=0.46,
    doors=[("porte_a", 0.24, 1.30), ("porte_r", -1.10, 0.14)],
    posts=[(-2.75, -2.75, "montant"), (0.14, 0.14, "montant"), (0.28, 0.26, "vitre", "porte_a"), (1.20, 0.54, "montant"), (1.45, 0.70, "fin")],
    hatch="fourgon", blind_rear=True, rear_seat=None, headlamp=(0.30, 0.40, 0.70), taillamp=(0.10, 0.40, 0.95), tail_in=0.86, grille=(0.22, 0.56, 0.46), plate_f=0.46, plate_r=0.60, seat_x=0.55, dash_x=1.10, mass=2300, power=100, top=44, price=28000, rare=0.9, hatch_low=2.0)

CARS["famiglia"] = base(title="Famiglia", width=1.86, tail=2.20, nose=2.18, axles=(-1.38, 1.38), wheel_r=0.33, rim="suv",
    belt=[(-2.3, 1.06), (-1.4, 1.06), (0, 1.02), (1.1, 1.00), (1.7, 0.90), (2.2, 0.74)], cowl=1.24, deck=-2.08, roof_x=(-1.82, 0.36), roof_z=1.68, roof_w=0.64, floor=0.34,
    doors=[("porte_a", -0.26, 1.00), ("porte_r", -1.24, -0.26)],
    posts=five((-2.08, -1.82), [(-1.92, -1.74)], [(-1.28, -1.18), (-1.18, -1.10)], [(-0.36, -0.36), (-0.24, -0.26)], (0.92, 0.28), (1.24, 0.44)),
    hatch_low=0.34, rear_seat=-0.95, mass=1650, power=105, top=50, price=22000, rare=0.9)

CARS["fulmine"] = base(title="Fulmine", width=1.98, tail=2.10, nose=2.36, axles=(-1.26, 1.38), wheel_r=0.345, wheel_w=0.31, rim="sport", flare=0.065, sport=True, bulge=-0.01, crease=0.014, round=0.6,
    belt=[(-2.2, 0.92), (-1.3, 0.96), (0, 0.82), (0.9, 0.78), (1.6, 0.70), (2.4, 0.50)], sill=[(-2.6, 0.24), (0, 0.13), (2.6, 0.15)], cowl=0.98, deck=-1.30, roof_x=(-0.42, 0.10), roof_z=1.14, roof_w=0.50, roof_crown=0.04, crown=0.035,
    doors=[("porte_a", -0.36, 0.84)], posts=two((-1.30, -0.42), ((-0.50, -0.36), (-0.38, -0.28)), (0.70, 0.04), (0.98, 0.16)), wing=(-1.98, 1.06, 0.80),
    hatch="malle", hatch_low=0.55, rear_seat=None, headlamp=(0.62, 0.64, 0.92), taillamp=(0.20, 0.66, 0.90), grille=(0.06, 0.40, 0.30), grille2=(0.06, 0.40, 0.95), floor=0.14, seat_h=0.0, seat_x=-0.02, plate_f=0.22, plate_r=0.42, splitter=True,
    mass=1380, power=520, top=96, grip=13.0, drive="ar", cyl=10, redline=8600, price=980000, rare=0.12, leather=True, exhaust=(0.16, -0.16), exhaust_z=0.60, exhaust_r=0.055, cabin=((0.10, 0.10, 0.11), (0.45, 0.24, 0.02), (0.10, 0.10, 0.10)), scissor=True)

CARS["fulmine_gt"] = {**CARS["fulmine"], "title": "Fulmine GT", "wing": (-2.02, 1.30, 0.88), "stripes": (0.92, 0.92, 0.90), "numbers": [(0.22, 0.48)], "digit": [(-0.08, -0.10, -0.03, 0.10), (0.03, -0.10, 0.08, 0.10), (0.03, 0.06, 0.12, 0.10)],
    "rim": "course", "cage": True, "bare": True, "leather": False, "rare": 0.05, "price": 1600000, "power": 600, "grip": 14.5, "top": 92, "scissor": False, "race": True,
    "cabin": ((0.45, 0.05, 0.04), (0.09, 0.09, 0.09), (0.12, 0.12, 0.12)), "hood_layer": "carbon"}

CARS["rondine_r"] = {**CARS["rondine"], "title": "Rondine R", "stripes": (0.95, 0.80, 0.10), "numbers": [(0.26, 0.60)], "digit": [(-0.10, -0.10, -0.04, 0.10), (0.02, -0.10, 0.10, -0.06), (0.02, 0.06, 0.10, 0.10), (0.06, -0.10, 0.10, 0.10)],
    "wing": (-1.72, 1.56, 0.62), "rim": "course", "wheel_w": 0.26, "flare": 0.07, "cage": True, "bare": True, "sport": True, "rare": 0.08, "price": 320000, "power": 290, "grip": 12.5, "top": 66, "drive": "4x4", "mass": 1220, "redline": 7800, "race": True,
    "two_tone": (0.30, (0.92, 0.92, 0.90)), "exhaust_r": 0.05, "splitter": True}

CARS["vento"] = base(title="Vento LM", width=2.02, tail=2.45, nose=2.45, axles=(-1.45, 1.45), wheel_r=0.35, wheel_w=0.33, rim="course", flare=0.09, sport=True, round=0.9, nose_round=0.30, bulge=-0.02, waist=3.0,
    belt=[(-2.5, 0.78), (-1.5, 0.90), (-0.4, 0.80), (0.6, 0.72), (1.5, 0.74), (2.0, 0.58), (2.5, 0.40)], sill=[(-2.6, 0.18), (0, 0.10), (2.6, 0.11)], cowl=0.92, deck=-1.05, roof_x=(-0.45, 0.16), roof_z=1.08, roof_w=0.40, roof_crown=0.05,
    doors=[("porte_a", -0.40, 0.76)], posts=two((-1.05, -0.45), ((-0.52, -0.40), (-0.42, -0.34)), (0.62, 0.10), (0.92, 0.22)), wing=(-2.35, 1.10, 0.90),
    hatch="malle", hatch_low=0.60, rear_seat=None, headlamp=(0.55, 0.58, 0.86), taillamp=(0.16, 0.60, 0.80), grille=(0.05, 0.32, 0.80), floor=0.12, seat_h=0.0, seat_x=-0.04, driver_y=0.30, no_plate=True, splitter=True, bare=True,
    stripes=(0.95, 0.35, 0.05), numbers=[(0.18, 0.46)], digit=[(-0.03, -0.11, 0.03, 0.11)], mass=980, power=640, top=98, grip=16.0, drive="ar", cyl=8, redline=9200, price=2400000, rare=0.03, race=True, exhaust=(0.3, -0.3), exhaust_z=0.30, exhaust_r=0.05,
    cabin=((0.12, 0.12, 0.13), (0.10, 0.10, 0.10), (0.10, 0.10, 0.10)), hood_layer="paint")

CARS["classica"] = base(title="Classica", width=1.66, tail=2.10, nose=2.02, axles=(-1.22, 1.24), wheel_r=0.31, wheel_w=0.17, rim="acier", round=0.30, nose_round=0.14, tail_drop=0.0, nose_drop=0.02, crown=0.03, waist=0.2,
    belt=[(-2.2, 0.90), (-1.3, 0.93), (0, 0.92), (0.8, 0.91), (1.5, 0.88), (2.1, 0.82)], cowl=0.78, deck=-1.40, roof_x=(-0.96, 0.32), roof_z=1.42, roof_w=0.60, screen_bow=0.06,
    doors=[("porte_a", -0.30, 0.68), ("porte_r", -1.06, -0.30)], posts=four((-1.40, -0.96), (-1.10, -0.90), [(-0.36, -0.36), (-0.26, -0.28)], (0.64, 0.28), (0.78, 0.38)),
    hatch="malle", hatch_low=0.45, rear_seat=-0.76, headlamp=(0.08, 0.56, 0.90), lamp_in=0.58, taillamp=(0.10, 0.50, 0.84), tail_in=0.70, grille=(0.42, 0.84, 0.50), chrome=True, mass=980, power=48, top=38, price=9000, rare=0.5,
    cabin=((0.40, 0.30, 0.20), (0.20, 0.15, 0.10), (0.65, 0.60, 0.52)), leather=True)

CARS["taxi"] = {**CARS["corsara"], "title": "Taxi", "sign": True, "rare": 0.8, "color": (0.92, 0.92, 0.90), "price": 0, "two_tone": None}
CARS["polizia"] = {**CARS["corsara"], "title": "Polizia", "bar": ((0.10, 0.25, 1.0), (0.10, 0.25, 1.0)), "rare": 0.0, "two_tone": (0.42, (0.90, 0.90, 0.92)), "color": (0.06, 0.12, 0.30), "price": 0, "power": 190, "top": 66}
CARS["ambulanza"] = {**CARS["carico"], "title": "Ambulanza", "bar": ((0.10, 0.25, 1.0), (0.10, 0.25, 1.0)), "rare": 0.08, "two_tone": (0.30, (0.90, 0.30, 0.08)), "color": (0.94, 0.94, 0.92), "price": 0}

TRUCKS = {
    "titano": dict(title="Titano", kind="caisse", box=(5.0, 2.45, 2.55), rare=0.35, mass=7200, power=180, price=70000),
    "gigante": dict(title="Gigante", kind="benne", box=(4.4, 2.45, 1.15), rare=0.25, mass=8800, power=210, price=85000),
    "cisterna": dict(title="Cisterna", kind="citerne", box=(5.2, 2.30, 1.9), rare=0.18, mass=9200, power=210, price=95000),
    "colosso": dict(title="Colosso", kind="plateau", box=(5.6, 2.45, 0.5), rare=0.22, mass=7000, power=190, price=72000),
}


def truck(name, t, q):
    """Camion a cabine avancee : deux portieres et une ouverture arriere."""
    L, Wb, Hb = t["box"]
    cab = base(title=t["title"], width=2.40, tail=1.00, nose=1.15, axles=(0.10,), wheel_r=0.50, wheel_w=0.30, rim="camion", arch=0.07, arch_trim=True, flare=0.02, flat_tail=True, round=0.28, nose_round=0.10, nose_drop=0.0, waist=0.0, crown=0.01,
        plan=[(-1.1, 1.0), (0.6, 1.0), (1.3, 0.97)], belt=[(-1.1, 1.78), (0.8, 1.78), (1.2, 1.76)], sill=[(-1.1, 0.55), (0.6, 0.46), (1.2, 0.42)], cowl=1.08, deck=-0.98, roof_x=(-0.96, 0.82), roof_z=2.92, roof_w=1.06, roof_drop=0.03, tumble=0.02, screen_bow=0.08, floor=1.02,
        doors=[("porte_a", -0.46, 0.92)], posts=[(-0.98, -0.96, "montant"), (-0.50, -0.50, "montant"), (-0.40, -0.42, "vitre", "porte_a"), (0.86, 0.70, "montant"), (1.08, 0.90, "fin")],
        hatch="aucun", blind_rear=True, rear_seat=None, headlamp=(0.10, 0.06, 0.24), lamp_in=0.62, taillamp=None, grille=(0.30, 0.80, 0.74), grille2=(0.06, 0.22, 0.56), plate_f=0.62, plate_r=0.6, seat_x=-0.16, seat_h=0.25, dash_x=0.80, driver_y=0.62, mirror_back=0.10, no_plate=q == 2, leather=False,
        mass=t["mass"], power=t["power"], top=33, grip=6.5, drive="ar", cyl=6, idle=600, redline=2800, price=t["price"], rare=t["rare"], truck=True, exhaust=None)
    c = Car(cab, q)
    body(c)
    glasshouse(c)
    cabin(c)
    extras(c)
    # paroi arriere de la cabine
    m = c.part("caisse")
    m.face([(-1.0, 1.12, 0.6), (-1.0, -1.12, 0.6), (-1.0, -1.12, 1.80), (-1.0, 1.12, 1.80)], "paint")
    m.face([(-0.985, 1.12, 1.78), (-0.985, -1.12, 1.78), (-0.965, -1.05, 2.90), (-0.965, 1.05, 2.90)], "paint")
    shift = L / 2 - 0.35  # recentre sur la longueur
    x0, x1 = -1.15 - L, -1.15
    for y in (-0.42, 0.42):
        c.box("caisse", x0 - 0.1, 0.9, y - 0.06, y + 0.06, 0.62, 0.86, "coat", DARK)
    axles = [0.10, x0 + L * 0.20] + ([x0 + L * 0.20 + 1.15] if t["kind"] in ("benne", "citerne") else [])
    zf = 1.02
    c.box("caisse", x0 + 0.2, x0 + L * 0.20 + 1.9, -0.1, 0.1, 0.45, 0.60, "coat", BLACK)
    for sy in (-1, 1):  # reservoirs, garde-boue
        c.loft("caisse", [[(x, sy * 0.95 + 0.26 * math.cos(a), 0.72 + 0.26 * math.sin(a)) for a in [2 * math.pi * n / 14 for n in range(14)]] for x in (-2.35, -2.33, -1.45, -1.43)], "chrome", (0.5, 0.5, 0.52))
        for a in axles[1:]:
            pts = [(a + 0.62 * math.cos(v), 0.50 + 0.62 * math.sin(v)) for v in np.linspace(0.15, math.pi - 0.15, 9)]
            for (xa, za), (xb, zb) in zip(pts, pts[1:]):
                p = [(xa, sy * 0.62, za), (xb, sy * 0.62, zb), (xb, sy * 1.2, zb), (xa, sy * 1.2, za)]
                for v in (p, p[::-1]):
                    m.face(v, "coat", BLACK)
        c.box("caisse", x0 - 0.12, x0 - 0.06, sy * 0.72, sy * 1.14, 0.62, 0.78, "tailamp" if q == 0 else "carred", WHITE if q == 0 else (0.6, 0.03, 0.02))
    c.box("caisse", x0 - 0.10, x0 + 0.02, -1.15, 1.15, 0.48, 0.60, "coat", (0.6, 0.6, 0.6))
    c.box("caisse", x0 - 0.115, x0 - 0.10, -0.26, 0.26, 0.64, 0.75, "coat", (0.82, 0.82, 0.80))
    h = Wb / 2
    if t["kind"] == "caisse":
        c.box("caisse", x0, x1, -h, h, zf, zf + 0.10, "coat", GREY)
        for y0, y1 in ((-h, -h + 0.05), (h - 0.05, h)):
            c.box("caisse", x0, x1, y0, y1, zf + 0.10, zf + Hb, "corrugated", (0.95, 0.94, 0.92))
        c.box("caisse", x1 - 0.05, x1, -h, h, zf + 0.10, zf + Hb, "coat", (0.9, 0.9, 0.9))
        c.box("caisse", x0, x1, -h, h, zf + Hb, zf + Hb + 0.05, "coat", (0.9, 0.9, 0.9))
        for y in (-h - 0.01, h - 0.02):
            for z in (zf + 0.02, zf + Hb - 0.04):
                c.box("caisse", x0, x1, y, y + 0.03, z, z + 0.08, "chrome", (0.5, 0.5, 0.5))
        door = "coffre" if q == 0 else "caisse"
        c.box(door, x0 - 0.04, x0, -h + 0.03, h - 0.03, zf + 0.08, zf + Hb - 0.02, "rollshutter", (0.85, 0.85, 0.84))
        c.hinges["coffre"] = dict(at=(x0, 0, zf + Hb - 0.03), axis="y", angle=1.75)
    elif t["kind"] == "benne":
        for y0, y1 in ((-h, -h + 0.07), (h - 0.07, h)):
            c.box("caisse", x0, x1, y0, y1, zf, zf + Hb, "paint", (0.9, 0.9, 0.9))
        c.box("caisse", x1 - 0.07, x1, -h, h, zf, zf + Hb + 0.35, "paint", (0.9, 0.9, 0.9))
        c.box("caisse", x0, x1, -h, h, zf, zf + 0.08, "bronze", (0.45, 0.42, 0.38))
        for k in range(6):
            x = x0 + 0.3 + (L - 0.6) * k / 5
            for sy in (-1, 1):
                c.box("caisse", x - 0.05, x + 0.05, sy * h, sy * (h + 0.06), zf, zf + Hb, "paint", (0.8, 0.8, 0.8))
        if q < 2:
            g = np.array([[(x, y, zf + 0.35 + 0.45 * math.exp(-((x - (x0 + x1) / 2) / 1.4) ** 2 - (y / 0.8) ** 2)) for y in np.linspace(-h + 0.07, h - 0.07, 7)] for x in np.linspace(x0 + 0.06, x1 - 0.07, 9)])
            c.sheet(g, lambda i, j: ("caisse", "gravel", (0.75, 0.65, 0.5)), flip=np.mean(normals_of(g)[:, :, 2]) < 0)
        c.box("coffre" if q == 0 else "caisse", x0 - 0.06, x0, -h, h, zf + 0.04, zf + Hb, "paint", (0.85, 0.85, 0.85))
        c.hinges["coffre"] = dict(at=(x0, 0, zf + Hb), axis="y", angle=1.1)
    elif t["kind"] == "citerne":
        rows = []
        for x, k in ((x0, 0.55), (x0 + 0.10, 0.85), (x0 + 0.35, 1.0), (x1 - 0.35, 1.0), (x1 - 0.10, 0.85), (x1, 0.55)):
            rows.append([(x, h * 0.95 * k * math.cos(a), zf + Hb * 0.5 + Hb * 0.5 * k * math.sin(a)) for a in [2 * math.pi * n / (22 if q < 2 else 10) for n in range(22 if q < 2 else 10)]])
        c.loft("caisse", rows, "chrome", (0.75, 0.76, 0.78))
        for k in range(4):
            x = x0 + 0.5 + (L - 1.0) * k / 3
            c.loft("caisse", [[(x + dx, h * 0.96 * math.cos(a), zf + Hb * 0.5 + Hb * 0.505 * math.sin(a)) for a in [2 * math.pi * n / 18 for n in range(18)]] for dx in (-0.03, 0.03)], "paint", WHITE)
        c.box("caisse", x0 + 0.4, x1 - 0.4, -0.3, 0.3, zf + Hb - 0.02, zf + Hb + 0.10, "coat", GREY)
        c.box("coffre" if q == 0 else "caisse", x0 - 0.10, x0 - 0.02, -0.45, 0.45, zf + 0.15, zf + 0.85, "paint", WHITE)
        c.hinges["coffre"] = dict(at=(x0 - 0.02, 0.45, zf + 0.5), axis="z", angle=1.6)
    else:
        c.box("caisse", x0, x1, -h, h, zf, zf + 0.12, "planks", (0.85, 0.75, 0.65))
        for y0, y1 in ((-h, -h + 0.05), (h - 0.05, h)):
            c.box("caisse", x0, x1, y0, y1, zf + 0.12, zf + Hb, "planks", (0.9, 0.8, 0.7))
        c.box("caisse", x1 - 0.08, x1, -h, h, zf + 0.1, zf + 1.5, "coat", GREY)
        for k, (x, w_, hh) in enumerate(((x0 + 1.0, 1.4, 1.1), (x0 + 2.7, 1.6, 0.9), (x0 + 4.2, 1.2, 1.3))):
            c.box("caisse", x - w_ / 2, x + w_ / 2, -0.9, 0.9, zf + 0.12, zf + 0.12 + hh, "planks", (0.8, 0.68, 0.55))
        c.box("coffre" if q == 0 else "caisse", x0 - 0.05, x0, -h, h, zf + 0.08, zf + Hb, "planks", (0.9, 0.8, 0.7))
        c.hinges["coffre"] = dict(at=(x0, 0, zf + 0.10), axis="y", angle=-2.6)
    if q < 2:  # pot d'echappement vertical
        c.tube("caisse", (-1.08, -1.02, 0.7), (-1.08, -1.02, 2.95), 0.07, "chrome", (0.55, 0.55, 0.56), 12)
    c.exhausts.append((-1.08, -1.02, 2.98))
    c.s = {**cab, "wheels": [(a, sy * (0.98 if k == 0 else 0.90), cab["wheel_r"], k > 0) for k, a in enumerate(axles) for sy in (1, -1)], "tail": -x0 + 0.12, "length_mid": shift}
    c.shift = shift
    hinges(c)
    return c


def make(name, q):
    if name in TRUCKS:
        return truck(name, TRUCKS[name], q)
    s = CARS[name]
    c = Car(s, q)
    c.shift = 0.0
    body(c)
    glasshouse(c)
    cabin(c)
    extras(c)
    if s.get("bed"):  # benne du pick-up
        x0, x1 = -s["tail"], s["deck"] - 0.06
        h = c.edge((x0 + x1) / 2)
        z0 = 0.72
        for sy in (-1, 1):
            g = np.array([[(x, sy * (c.edge(x) - 0.07), z) for x in (x0 + 0.02, x1)] for z in (z0, c.belt(x0))])
            c.sheet(g, lambda i, j: ("caisse", "coat", DARK), flip=(np.mean(normals_of(g)[:, :, 1]) * sy) > 0)
            c.box("caisse", x0, x1, sy * (h + 0.005), sy * (h - 0.08), c.belt(x0) - 0.015, c.belt(x0) + 0.015, "coat", DARK)
        c.box("caisse", x0, x1, -h + 0.07, h - 0.07, z0 - 0.02, z0, "coat", DARK)
        c.box("caisse", x1, x1 + 0.05, -h, h, z0, c.belt(x1), "paint", WHITE)
        m = c.part("caisse")
        m.face([(s["deck"] + 0.0, c.edge(s["deck"]), c.belt(s["deck"])), (s["deck"], -c.edge(s["deck"]), c.belt(s["deck"])), (s["roof_x"][0], -s["roof_w"], s["roof_z"] - 0.06), (s["roof_x"][0], s["roof_w"], s["roof_z"] - 0.06)], "coat", DARK)
        c.box("coffre" if q == 0 else "caisse", x0 - 0.05, x0 + 0.03, -h + 0.03, h - 0.03, z0 - 0.02, c.belt(x0), "paint", WHITE)
        c.hinges["coffre"] = dict(at=(x0, 0, z0), axis="y", angle=-1.5)
    if s.get("hatch") == "fourgon":  # portes arriere du fourgon
        x = -s["tail"]
        z0, z1 = 0.52, s["roof_z"] - 0.10
        w_ = min(c.edge(x), s["roof_w"]) - 0.02
        m = c.part("caisse")
        for sy in (1, -1):
            part = "coffre" if q == 0 and sy > 0 else "coffre_d" if q == 0 else "caisse"
            c.box(part, x - 0.045, x - 0.005, sy * 0.01, sy * w_, z0, z1, "paint", WHITE)
            c.box(part, x - 0.052, x - 0.045, sy * 0.14, sy * (w_ - 0.14), 1.38, z1 - 0.10, "carglass" if q else "coat", BLACK)
        m.face([(x, w_ + 0.1, 1.30), (x, -w_ - 0.1, 1.30), (x, -w_, z1 + 0.06), (x, w_, z1 + 0.06)], "coat", DARK)
        c.hinges["coffre"] = dict(at=(x, w_, 1.2), axis="z", angle=1.75)
        c.hinges["coffre_d"] = dict(at=(x, -w_, 1.2), axis="z", angle=-1.75)
    hinges(c)
    c.s = {**s, "wheels": [(a, sy * (s["width"] / 2 - s["wheel_w"] / 2 - 0.005 + s.get("flare", 0.035) * 0.5), s["wheel_r"], False) for a in s["axles"] for sy in (1, -1)]}
    return c


def hinges(c):
    s = c.s
    for k, (name, a, b) in enumerate(s["doors"]):
        for sy, sd in ((1, "g"), (-1, "d")):
            if s.get("hatch") == "fourgon" and name == "porte_r":
                c.hinges[name + sd] = dict(at=(b, 0, 0), axis="x", slide=(-1.15, sy * 0.10))
            elif s.get("scissor"):
                c.hinges[name + sd] = dict(at=(b, sy * (c.edge(b) - 0.05), c.belt(b) - 0.1), axis="y", angle=1.0)
            else:
                c.hinges[name + sd] = dict(at=(b, sy * (c.edge(b) - 0.03), 0.6), axis="z", angle=-sy * 1.12)
    if "coffre" in c.parts and "coffre" not in c.hinges:
        if s.get("hatch") == "hayon":
            c.hinges["coffre"] = dict(at=(s["roof_x"][0] + 0.02, 0, s["roof_z"] - 0.02), axis="y", angle=1.25)
        else:
            c.hinges["coffre"] = dict(at=(s["deck"] - 0.02, 0, c.belt(s["deck"])), axis="y", angle=1.1)


def merge(target, mesh, shift=0.0, turn=False):
    base_ = len(target.p)
    for p, n, uv, col, sky in zip(mesh.p, mesh.n, mesh.uv, mesh.c, mesh.sky):
        target.p.append((p[0] + shift, p[1], p[2]))
        target.n.append(n)
        target.uv.append(uv)
        target.c.append(col)
        target.sky.append(sky)
    target.index += [base_ + i for i in mesh.index]


def wheel_at(target, x, y, r, width, style, q, rim, dual=False):
    for k in range(2 if dual else 1):
        m = Mesh()
        wheel(m, r, width, style, q, rim)
        sy = 1 if y > 0 else -1
        yy = y - sy * k * (width + 0.03)
        base_ = len(target.p)
        for p, n, uv, col, sky in zip(m.p, m.n, m.uv, m.c, m.sky):
            # la face visible regarde vers l'exterieur ; demi-tour pour le cote droit
            px, ph, mz = p
            lx, ly = px, -mz
            nx, nh, mnz = n
            mx, my = nx, -mnz
            if sy < 0:
                lx, ly, mx, my = -lx, -ly, -mx, -my
            target.p.append((x + lx, r + ph, -(yy + ly)))
            target.n.append((mx, nh, -my))
            target.uv.append(uv)
            target.c.append(col)
            target.sky.append(sky)
        target.index += [base_ + i for i in m.index]


NAMES = list(CARS) + list(TRUCKS)
RIMS = {"sport": (0.30, 0.30, 0.32), "luxe": (0.68, 0.68, 0.70), "ville": (0.55, 0.55, 0.57), "suv": (0.42, 0.42, 0.44), "acier": (0.50, 0.50, 0.50), "camion": (0.60, 0.60, 0.60), "course": (0.12, 0.12, 0.13)}


def rim_tint(s):
    return RIMS.get(s["rim"], (0.55, 0.55, 0.57))


def static(name, q):
    """Version d'un seul bloc (garee), roues comprises."""
    c = make(name, q)
    m = Mesh()
    for solid, glass in c.parts.values():
        merge(m, solid, c.shift)
        merge(m, glass, c.shift)
    for x, y, r, dual in c.s["wheels"]:
        wheel_at(m, x + c.shift, y, r, c.s["wheel_w"], c.s["rim"], q, rim_tint(c.s), dual and q < 2)
    return m, c


def rolling(name, q):
    """Version sans roues, et une roue."""
    c = make(name, q)
    m = Mesh()
    for solid, glass in c.parts.values():
        merge(m, solid, c.shift)
        merge(m, glass, c.shift)
    w = Mesh()
    wheel(w, c.s["wheel_r"], c.s["wheel_w"], c.s["rim"], q, rim_tint(c.s))
    return m, w


def blob(mesh):
    """Contenu d'un .mdl en memoire."""
    import io
    import pathlib
    import tempfile
    if not mesh.index:
        return b""
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "x.mdl"
        mesh.write(f)
        return f.read_bytes()


def write_hero(name, path):
    """Fichier .veh : morceaux separes (opaque et vitres), roue, volant ; et la fiche du vehicule."""
    c = make(name, 0)
    s = c.s
    items = []
    whole, panes = Mesh(), Mesh()
    for part, (solid, glass) in c.parts.items():
        if part == "volant":
            items.append(("volant", solid, Mesh()))
            continue
        a, b = Mesh(), Mesh()
        merge(a, solid, c.shift)
        merge(b, glass, c.shift)
        items.append((part, a, b))
        merge(whole, a)
        merge(panes, b)
    items.append(("complet", whole, panes))
    w = Mesh()
    wheel(w, s["wheel_r"], s["wheel_w"], s["rim"], 0, rim_tint(s))
    items.append(("roue", w, Mesh()))
    w1 = Mesh()
    wheel(w1, s["wheel_r"], s["wheel_w"], s["rim"], 1, rim_tint(s))
    items.append(("roue1", w1, Mesh()))
    body1 = rolling(name, 1)[0]
    items.append(("corps1", body1, Mesh()))
    with open(path, "wb") as out:
        out.write(struct.pack("<4sII", b"MILV", 1, len(items)))
        for part, solid, glass in items:
            n = part.encode()
            a, b = blob(solid), blob(glass)
            out.write(struct.pack("<I", len(n)) + n + struct.pack("<II", len(a), len(b)) + a + b)
    all_p = np.array(whole.p)
    low, high = all_p.min(0), all_p.max(0)

    def game(q):  # repere du modele dans le jeu : (x, hauteur, -y)
        return [round(float(q[0]) + c.shift, 3), round(float(q[2]), 3), round(float(-q[1]), 3)]

    doors = {}
    for part, h in c.hinges.items():
        if part in c.parts:
            d = {"at": game(h["at"]), "axis": h["axis"]}
            if "slide" in h:
                d["slide"] = [h["slide"][0], -h["slide"][1]]
            else:
                d["angle"] = round(h["angle"], 3)
            doors[part] = d
    seat_ = c.seats[0] if c.seats else (0, 0.36, 0.3)
    spec = {"id": name, "title": s["title"], "doors": doors, "count": len([d for d in doors if d != "coffre_d"]),
            "wheels": [{"at": [round(x + c.shift, 3), round(r, 3), round(-y, 3)], "front": x == max(v[0] for v in s["wheels"]), "dual": bool(dual)} for x, y, r, dual in s["wheels"]],
            "wheel_r": s["wheel_r"], "wheel_w": s["wheel_w"], "seat": game(seat_), "volant": game(c.wheel_at), "exhaust": [game(e) for e in c.exhausts],
            "low": [round(float(v), 3) for v in low], "high": [round(float(v), 3) for v in high],
            "mass": s["mass"], "power": s["power"], "top": s["top"], "grip": s["grip"], "drive": s["drive"], "cyl": s["cyl"], "idle": s["idle"], "redline": s["redline"],
            "price": s["price"], "rare": s["rare"], "race": bool(s.get("race")), "truck": bool(s.get("truck")), "open": bool(s.get("open")), "color": list(s["color"]) if s.get("color") else None}
    tris = {part: len(solid.index) // 3 + len(glass.index) // 3 for part, solid, glass in items}
    return spec, tris


if __name__ == "__main__":
    import pathlib
    import sys
    out = pathlib.Path(sys.argv[sys.argv.index("--") + 1] if "--" in sys.argv else "assets/models/vehicules")
    out.mkdir(parents=True, exist_ok=True)
    only = sys.argv[sys.argv.index("--") + 2:] if "--" in sys.argv else []
    specs = []
    for name in only or NAMES:
        spec, tris = write_hero(name, out / f"{name}.veh")
        specs.append(spec)
        print("VEHICULE", name, spec["count"], "portes", tris["complet"], "triangles, roue", tris["roue"], "moyen", tris["corps1"], flush=True)
    (out / "vehicules.json").write_text(json.dumps({"vehicles": specs}, indent=1) + "\n", encoding="utf-8")
