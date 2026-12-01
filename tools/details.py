"""Versions de pres des objets de rue : voitures arrondies, roues a jantes, arbres a feuilles.

Le jeu les dessine a moins de 42 m ; plus loin, ce sont les modeles simples de streetprops.py.
Dessins propres a Milara : aucune marque, aucun modele existant.
"""
import math
import random

import numpy as np

from citymesh import Mesh, circle, local

DARK = (0.055, 0.055, 0.06)
TYRE = (0.075, 0.075, 0.08)
F = local(0, 0, 1, 0)


def grid(m, rows, layer, tint, close=False, sky=None, outside=True):
    """Surface lisse : des lignes de points de meme longueur. outside : tournee vers l'exterieur de sa forme."""
    p = np.array(rows, float)
    n = np.zeros_like(p)
    a, b = p.shape[:2]
    quads = [(i, j, i + 1, (j + 1) % b) for i in range(a - 1) for j in range(b if close else b - 1)]
    for i, j, i2, j2 in quads:
        d1, d2 = p[i2, j2] - p[i, j], p[i2, j] - p[i, j2]
        f = np.cross(d1, d2)
        for q in ((i, j), (i2, j), (i2, j2), (i, j2)):
            n[q] += f
    n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
    flip = outside and (n * (p - p.mean(1, keepdims=True))).sum() < 0
    if flip:
        n = -n
    for i, j, i2, j2 in quads:
        kind, color = layer(i, j) if callable(layer) else (layer, tint)
        ids = [(i, j), (i, j2), (i2, j2), (i2, j)]
        if flip:
            ids = ids[::-1]
        m.smooth([p[q] for q in ids], [n[q] for q in ids], kind, color, 1.0 if sky is None else [sky(p[q]) for q in ids])


def tube(m, a, b, r, layer, tint, sides=6, r2=None):
    a, b = np.array(a, float), np.array(b, float)
    d = b - a
    d /= np.linalg.norm(d)
    u = np.cross(d, (0, 0, 1) if abs(d[2]) < 0.9 else (1, 0, 0))
    u /= np.linalg.norm(u)
    v = np.cross(d, u)
    r2 = r if r2 is None else r2
    dirs = [u * math.cos(t) + v * math.sin(t) for t in [2 * math.pi * k / sides for k in range(sides)]]
    for k in range(sides):
        p, q = dirs[k], dirs[(k + 1) % sides]
        m.smooth([a + p * r, a + q * r, b + q * r2, b + p * r2], [p, q, q, p], layer, tint)


def wheel(m, x, y, r, width, side, rim=(0.50, 0.50, 0.52), n=16):
    """Roue pleine : pneu rond, jante a cinq branches. side : +1 ou -1, la face visible."""
    y0, y1 = y - side * width, y
    at = [(math.cos(2 * math.pi * k / n), math.sin(2 * math.pi * k / n)) for k in range(n)]
    for k in range(n):
        (c0, s0), (c1, s1) = at[k], at[(k + 1) % n]
        p = [(x + r * c0, y0, r + r * s0), (x + r * c1, y0, r + r * s1), (x + r * c1, y1, r + r * s1), (x + r * c0, y1, r + r * s0)]
        nn = [(c0, 0, s0), (c1, 0, s1), (c1, side * 0.5, s1), (c0, side * 0.5, s0)]
        if side < 0:
            p, nn = p[::-1], nn[::-1]
        p, nn = p[::-1], nn[::-1]
        m.smooth(p, nn, "coat", TYRE)
        k1 = 0.66
        p = [(x + r * c0, y1, r + r * s0), (x + r * c1, y1, r + r * s1), (x + r * k1 * c1, y1 + side * 0.015, r + r * k1 * s1),
             (x + r * k1 * c0, y1 + side * 0.015, r + r * k1 * s0)]
        nn = [(c0 * 0.5, side, s0 * 0.5), (c1 * 0.5, side, s1 * 0.5), (0, side, 0), (0, side, 0)]
        if side < 0:
            p, nn = p[::-1], nn[::-1]
        m.smooth(p[::-1], nn[::-1], "coat", TYRE)
    inner, yy = r * 0.66, y1 - side * 0.02
    for k in range(10):
        a0, a1 = 2 * math.pi * k / 10, 2 * math.pi * (k + 1) / 10
        p = [(x, yy + side * 0.02, r), (x + inner * math.cos(a0), yy, r + inner * math.sin(a0)), (x + inner * math.cos(a1), yy, r + inner * math.sin(a1))]
        m.face(p if side < 0 else p[::-1], "chrome" if k % 2 == 0 else "coat", rim if k % 2 == 0 else DARK)


SECTION = [(-0.84, 0.0), (-0.985, 0.16), (-1.0, 0.45), (-0.985, 0.72), (-0.93, 0.90), (-0.78, 0.985), (-0.4, 1.02), (0.0, 1.03),
           (0.4, 1.02), (0.78, 0.985), (0.93, 0.90), (0.985, 0.72), (1.0, 0.45), (0.985, 0.16), (0.84, 0.0)]

CARS = {  # (x, demi-largeur, bas, haut) d'arriere en avant ; vitrage : bas arriere/avant, toit arriere/avant, hauteurs
    "citadine": dict(
        body=[(-1.85, 0.66, 0.44, 0.78), (-1.80, 0.75, 0.33, 0.88), (-1.55, 0.80, 0.26, 0.93), (-1.0, 0.81, 0.24, 0.94), (0.0, 0.81, 0.24, 0.93),
              (0.75, 0.81, 0.24, 0.92), (1.10, 0.80, 0.25, 0.88), (1.50, 0.77, 0.28, 0.80), (1.75, 0.70, 0.33, 0.71), (1.85, 0.60, 0.40, 0.63)],
        glass=(-1.72, 1.08, -1.28, 0.28, 0.90, 1.48), wheel=0.30, axles=(-1.18, 1.18), doors=(-0.45, 0.62)),
    "berline": dict(
        body=[(-2.30, 0.70, 0.46, 0.80), (-2.25, 0.80, 0.34, 0.90), (-1.95, 0.87, 0.27, 0.95), (-1.2, 0.89, 0.25, 0.95), (0.0, 0.89, 0.24, 0.93),
              (0.95, 0.89, 0.24, 0.91), (1.45, 0.88, 0.25, 0.86), (1.95, 0.84, 0.28, 0.78), (2.20, 0.76, 0.33, 0.70), (2.30, 0.64, 0.40, 0.62)],
        glass=(-1.62, 1.18, -1.02, 0.30, 0.91, 1.42), wheel=0.32, axles=(-1.40, 1.42), doors=(-0.45, 0.72)),
    "fourgon": dict(
        body=[(-2.45, 0.86, 0.42, 1.88), (-2.42, 0.92, 0.32, 2.05), (-2.2, 0.95, 0.28, 2.08), (-1.0, 0.95, 0.26, 2.09), (0.75, 0.95, 0.26, 2.08),
              (0.98, 0.94, 0.26, 1.95), (1.55, 0.93, 0.27, 1.20), (1.75, 0.92, 0.28, 1.12), (2.2, 0.88, 0.31, 1.00), (2.40, 0.80, 0.36, 0.88), (2.45, 0.70, 0.42, 0.78)],
        glass=None, wheel=0.34, axles=(-1.50, 1.50), doors=(0.10, 0.80)),
}


def car(kind, paint):
    m = Mesh()
    spec = CARS[kind]
    body = spec["body"]
    rows = [[(x, u * w, z0 + v * (z1 - z0)) for u, v in SECTION] for x, w, z0, z1 in body]
    low = (0.065, 0.065, 0.07)

    def skin(i, j):
        return ("coat", low) if j in (0, len(SECTION) - 2) else ("paint", paint)

    grid(m, rows, skin, paint, sky=lambda p: 0.45 + 0.55 * min(max((p[2] - 0.2) / 0.5, 0), 1))
    for row, back in ((rows[0], True), (rows[-1], False)):
        c = np.mean(row, 0)
        for p, q in zip(row, row[1:] + row[:1]):
            m.face([c, p, q] if not back else [c, q, p], "paint", paint)
    half = max(w for _, w, _, _ in body)
    # dessous
    m.face([(body[0][0], -half * 0.8, 0.3), (body[0][0], half * 0.8, 0.3), (body[-1][0], half * 0.7, 0.3), (body[-1][0], -half * 0.7, 0.3)], "coat", low, sky=0.2)
    if spec["glass"]:
        x0, x1, t0, t1, z0, z1 = spec["glass"]
        cuts = (0.0, 0.07, 0.46, 0.51, 0.90, 1.0)

        def ring(k, shrink=0.0):  # k : 0 en bas, 1 en haut
            xa, xb = x0 + (t0 - x0) * k, x1 + (t1 - x1) * k
            hw = half * (0.955 - 0.225 * k) - shrink
            xa, xb = xa + shrink * 2, xb - shrink * 2
            bulge = 0.05 * (1 - k * 0.5)
            z = z0 + (z1 - z0) * k
            right = [(xa + (xb - xa) * c, -hw, z) for c in cuts]
            left = [(xa + (xb - xa) * c, hw, z) for c in cuts[::-1]]
            return right + [(xb + bulge, 0, z + 0.01)] + left + [(xa - bulge, 0, z + 0.01)]

        levels = [ring(0.0), ring(0.06), ring(0.84), ring(0.95), ring(1.0, 0.06)]

        def pane(i, j):
            side = j if j < 5 else j - 7
            if i != 1:
                return "paint", paint
            if j in (5, 6, 12, 13):  # pare-brise et lunette
                return "carglass", (1, 1, 1)
            return ("carglass", (1, 1, 1)) if side in (1, 3) else ("coat", DARK) if side == 2 else ("paint", paint)

        grid(m, levels, pane, paint, close=True)
        top = levels[-1]
        c = np.mean(top, 0) + (0, 0, 0.025)
        for p, q in zip(top, top[1:] + top[:1]):
            m.smooth([c, p, q], [(0, 0, 1), (0, 0, 1), (0, 0, 1)], "paint", paint)
    else:  # fourgon : pare-brise et vitres de cabine
        for s in (-1, 1):
            p = [(0.22, s * 0.958, 1.28), (0.22, s * 0.955, 1.78), (0.90, s * 0.95, 1.78), (1.38, s * 0.945, 1.28)]
            m.face(p if s > 0 else p[::-1], "carglass")
        m.face([(1.56, -0.80, 1.25), (1.56, 0.80, 1.25), (1.06, 0.80, 1.90), (1.06, -0.80, 1.90)], "carglass")
        m.face([(-2.46, 0.7, 1.15), (-2.46, -0.7, 1.15), (-2.45, -0.7, 1.75), (-2.45, 0.7, 1.75)], "carglass")
        for s in (-1, 1):
            p = [(-2.1, s * 0.957, 1.0), (-2.1, s * 0.957, 1.03), (0.1, s * 0.957, 1.03), (0.1, s * 0.957, 1.0)]
            m.face(p if s > 0 else p[::-1], "coat", (0.1, 0.1, 0.1))
    r = spec["wheel"]
    for x in spec["axles"]:
        for s in (-1, 1):
            ys = s * (half + 0.004)
            arch = [(x + (r + 0.055) * math.cos(t), ys, r + (r + 0.055) * math.sin(t)) for t in [-0.25 + (math.pi + 0.5) * k / 12 for k in range(13)]]
            m.face(arch if s < 0 else arch[::-1], "coat", (0.02, 0.02, 0.02), sky=0.3)
            wheel(m, x, s * (half + 0.015), r, 0.20, s)
    front, back = body[-1], body[0]

    def slab(x0, x1, y0, y1, z0, z1, layer, tint):
        m.box(F, x0, x1, y0, y1, z0, z1, layer, tint, bottom=True)

    for s in (-1, 1):  # phares, feux, retroviseurs, poignees, portieres
        w1 = body[-2][1]
        y0, y1 = sorted((s * (w1 - 0.30), s * (w1 - 0.02)))
        z = body[-2][3] - 0.13
        slab(body[-2][0] - 0.02, body[-2][0] + 0.07, y0, y1, z - 0.06, z + 0.06, "chrome", (0.95, 0.95, 0.92))
        w0 = body[1][1]
        y0, y1 = sorted((s * (w0 - 0.22), s * (w0 + 0.005)))
        zt = min(body[1][3] - 0.10, 0.85)
        slab(body[1][0] - 0.06, body[1][0] + 0.08, y0, y1, zt - 0.09, zt + 0.08, "carred", (0.62, 0.03, 0.025))
        d = spec["doors"]
        mx = d[1] + 0.10 if kind != "fourgon" else 1.15
        y0, y1 = sorted((s * (half - 0.02), s * (half + 0.16)))
        zm = 0.96 if kind != "fourgon" else 1.30
        slab(mx, mx + 0.09, y0, y1, zm, zm + 0.12, "paint", paint)
        for x in d:
            p = [(x, s * (half + 0.003), 0.34), (x, s * (half + 0.002), 0.86), (x + 0.012, s * (half + 0.002), 0.86), (x + 0.012, s * (half + 0.003), 0.34)]
            m.face(p if s > 0 else p[::-1], "coat", (0.02, 0.02, 0.02))
            y0, y1 = sorted((s * half, s * (half + 0.025)))
            slab(x + 0.06, x + 0.20, y0, y1, 0.74, 0.765, "chrome", (0.6, 0.6, 0.6))
    for x, w, sgn in ((front[0], front[1], 1), (back[0], back[1], -1)):
        x0, x1 = sorted((x - sgn * 0.14, x + sgn * 0.022))
        slab(x0, x1, -w * 1.02, w * 1.02, 0.36, 0.46, "coat", (0.05, 0.05, 0.055))
        x0, x1 = sorted((x, x + sgn * 0.030))
        slab(x0, x1, -0.26, 0.26, 0.47 if sgn > 0 else 0.56, 0.57 if sgn > 0 else 0.67, "coat", (0.82, 0.82, 0.80))
    slab(front[0] - 0.05, front[0] + 0.02, -front[1] * 0.75, front[1] * 0.75, 0.475, 0.58, "coat", (0.03, 0.03, 0.03))
    return m


def scooter(paint):
    m = Mesh()
    for x in (-0.56, 0.62):
        for s in (-1, 1):
            wheel(m, x, s * 0.055, 0.235, 0.055, s, n=14)

    def loft(rows, layer, tint):
        ring = [(math.cos(t), math.sin(t)) for t in [2 * math.pi * k / 10 for k in range(10)]]
        g = [[(x + dx * sn, wy * cs, z + hz * sn) for cs, sn in ring] for x, z, wy, hz, dx in rows]
        grid(m, g, layer, tint, close=True)
        for row, flip in ((g[0], True), (g[-1], False)):
            c = np.mean(row, 0)
            for p, q in zip(row, row[1:] + row[:1]):
                m.face([c, q, p] if flip else [c, p, q], layer, tint)

    loft([(-0.88, 0.62, 0.05, 0.05, 0), (-0.80, 0.58, 0.15, 0.16, 0), (-0.45, 0.55, 0.19, 0.20, 0), (-0.10, 0.52, 0.16, 0.18, 0), (0.02, 0.45, 0.10, 0.10, 0)], "paint", paint)
    loft([(-0.82, 0.78, 0.06, 0.03, 0), (-0.70, 0.79, 0.14, 0.06, 0), (-0.25, 0.77, 0.15, 0.06, 0), (0.0, 0.76, 0.07, 0.03, 0)], "coat", (0.045, 0.04, 0.04))
    m.box(F, -0.05, 0.42, -0.15, 0.15, 0.25, 0.31, "coat", DARK, bottom=True)
    outer = [(-0.21, 0.02), (-0.15, 0.06), (0, 0.085), (0.15, 0.06), (0.21, 0.02)]  # tablier
    rows = [[(0.40 + 0.17 * k + dx, y * (1 - 0.25 * k * k), 0.27 + 0.70 * k) for y, dx in outer] for k in (0, 0.3, 0.6, 0.85, 1.0)]
    grid(m, [r[::-1] for r in rows], "paint", paint, outside=False)
    grid(m, [[(x - 0.012, y, z) for x, y, z in r] for r in rows], "coat", DARK, outside=False)
    tube(m, (0.60, 0, 0.24), (0.50, 0, 1.0), 0.035, "chrome", (0.5, 0.5, 0.5))
    tube(m, (0.46, -0.34, 1.02), (0.46, 0.34, 1.02), 0.018, "coat", DARK)
    for s in (-1, 1):
        tube(m, (0.46, s * 0.23, 1.02), (0.46, s * 0.35, 1.02), 0.028, "coat", DARK)
        tube(m, (0.47, s * 0.22, 1.03), (0.42, s * 0.30, 1.20), 0.008, "chrome", (0.4, 0.4, 0.4), 4)
        m.box(F, 0.40, 0.42, *sorted((s * 0.26, s * 0.36)), 1.18, 1.26, "coat", DARK, bottom=True)
    loft([(0.47, 0.99, 0.11, 0.07, 0), (0.58, 0.97, 0.09, 0.07, 0), (0.63, 0.96, 0.06, 0.05, 0)], "chrome", (0.9, 0.9, 0.86))
    m.box(F, -0.90, -0.86, -0.07, 0.07, 0.60, 0.67, "carred", (0.6, 0.03, 0.02), bottom=True)
    m.box(F, -0.93, -0.91, -0.09, 0.09, 0.40, 0.53, "coat", (0.8, 0.8, 0.78), bottom=True)
    return m


def bicycle(paint):
    m = Mesh()
    r, n = 0.335, 20
    for x in (-0.52, 0.52):
        ring = [(x + r * math.cos(t), 0, r + r * math.sin(t)) for t in [2 * math.pi * k / n for k in range(n)]]
        for a, b in zip(ring, ring[1:] + ring[:1]):
            tube(m, a, b, 0.017, "coat", TYRE, 4)
        for k in range(8):
            t = math.pi * k / 8
            d = (math.cos(t) * (r - 0.02), math.sin(t) * (r - 0.02))
            tube(m, (x - d[0], 0, r - d[1]), (x + d[0], 0, r + d[1]), 0.003, "chrome", (0.5, 0.5, 0.5), 3)
        tube(m, (x, -0.05, r), (x, 0.05, r), 0.025, "chrome", (0.4, 0.4, 0.4))
    seat, crank, head, low = (-0.17, 0, 0.82), (-0.08, 0, 0.33), (0.38, 0, 0.84), (0.42, 0, 0.72)
    for a, b, w in ((seat, crank, 0.018), (seat, head, 0.016), (crank, low, 0.02), (seat, (-0.52, 0.05, r), 0.010), (seat, (-0.52, -0.05, r), 0.010),
                    (crank, (-0.52, 0.05, r), 0.011), (crank, (-0.52, -0.05, r), 0.011), ((0.37, 0, 0.92), low, 0.02), (low, (0.52, 0.05, r), 0.012), (low, (0.52, -0.05, r), 0.012)):
        tube(m, a, b, w, "paint", paint)
    tube(m, seat, (-0.20, 0, 0.93), 0.014, "chrome", (0.5, 0.5, 0.5))
    tube(m, (0.37, 0, 0.92), (0.40, 0, 1.0), 0.014, "chrome", (0.5, 0.5, 0.5))
    tube(m, (0.40, -0.27, 1.0), (0.40, 0.27, 1.0), 0.013, "chrome", (0.5, 0.5, 0.5))
    for s in (-1, 1):
        tube(m, (0.40, s * 0.18, 1.0), (0.36, s * 0.28, 1.0), 0.02, "coat", DARK)
        tube(m, (-0.08, s * 0.03, 0.33), (-0.08 + s * 0.15, s * 0.07, 0.33 - s * 0.06), 0.011, "chrome", (0.4, 0.4, 0.4), 4)
    m.box(F, -0.33, -0.08, -0.07, 0.07, 0.93, 0.965, "coat", DARK, bottom=True)
    return m


def puff(m, c, radii, n_cards, size, tint, r, middle):
    """Feuillage : des cartes de feuilles autour d'un centre, eclairees comme une boule."""
    c, radii = np.array(c, float), np.array(radii, float)
    for k in range(n_cards):
        z = 1 - 2 * (k + 0.5) / n_cards
        t = k * 2.399963 + r.uniform(-0.3, 0.3)
        d = np.array([math.sqrt(1 - z * z) * math.cos(t), math.sqrt(1 - z * z) * math.sin(t), z])
        p = c + d * radii * r.uniform(0.62, 0.95)
        out = d / radii
        out /= np.linalg.norm(out)
        look = out + np.array([r.uniform(-0.7, 0.7) for _ in range(3)])
        look /= np.linalg.norm(look)
        u = np.cross(look, (0.2, 0.3, 1.0))
        u /= np.linalg.norm(u)
        v = np.cross(look, u)
        turn = r.uniform(0, 6.28)
        u, v = u * math.cos(turn) + v * math.sin(turn), v * math.cos(turn) - u * math.sin(turn)
        s = size * r.uniform(0.8, 1.25) * 0.5
        quad = [p - u * s - v * s, p + u * s - v * s, p + u * s + v * s, p - u * s + v * s]
        tone = r.uniform(0.80, 1.18)
        color = tuple(min(x * tone, 1.0) for x in tint)
        normals = []
        for q in quad:
            g = (q - middle) + np.array((0, 0, 0.4))
            normals.append(g / np.linalg.norm(g))
        sky = [0.50 + 0.50 * min(max((q[2] - c[2]) / (radii[2] * 2) + 0.5, 0), 1) for q in quad]
        uv = [(0, 1), (1, 1), (1, 0), (0, 0)]
        m.smooth(quad, normals, "leafcard", color, sky, uv)
        m.smooth(quad[::-1], normals[::-1], "leafcard", color, sky[::-1], uv[::-1])


def shape(seed):
    """Les boules d'un arbre, partagees par la version de pres et celle de loin."""
    r = random.Random(40 + seed)
    out = [((0, 0, 4.25), (1.45, 1.45, 1.25))]
    n = 4 + seed % 2
    for k in range(n):
        a = 2 * math.pi * k / n + r.uniform(-0.4, 0.4)
        d = r.uniform(0.75, 1.05)
        s = r.uniform(0.75, 1.0)
        out.append(((d * math.cos(a), d * math.sin(a), r.uniform(3.4, 4.3)), (s, s, s * 0.85)))
    out.append(((r.uniform(-0.3, 0.3), r.uniform(-0.3, 0.3), 5.35), (0.95, 0.95, 0.75)))
    tone = r.uniform(0.85, 1.15)
    return out, (0.34 * tone, 0.43 * tone, 0.19 * tone)


def trunk(m, sides):
    rows = [(0.0, 0.22), (0.25, 0.155), (1.4, 0.125), (2.6, 0.105), (3.4, 0.07)]
    grid(m, [[(x * r, y * r, z) for x, y in circle(0, 0, 1, sides)] for z, r in rows], "bark", (0.85, 0.80, 0.74), close=True)


def tree(seed):
    m = Mesh()
    r = random.Random(seed)
    balls, tint = shape(seed)
    trunk(m, 9)
    for c, radii in balls[1:-1]:
        tube(m, (0, 0, 2.3 + r.uniform(0, 0.5)), (c[0] * 0.8, c[1] * 0.8, c[2]), 0.05, "bark", (0.85, 0.80, 0.74), 5, 0.02)
    middle = np.array((0, 0, 4.0))
    for c, radii in balls:
        puff(m, c, radii, 17 if radii[0] > 1.2 else 12, 1.25, tint, r, middle)
    return m


def tree_far(seed):
    """Boules lisses et bosselees, memes volumes que de pres."""
    m = Mesh()
    r = random.Random(seed)
    balls, tint = shape(seed)
    trunk(m, 5)
    for c, radii in balls:
        rows, n = [], 6
        for i in range(4):
            b = -math.pi / 2 + math.pi * (0.05 + 0.90 * i / 3)
            row = []
            for j in range(n):
                a = 2 * math.pi * (j + 0.5 * (i % 2)) / n
                k = r.uniform(0.86, 1.06)
                row.append((c[0] + radii[0] * k * math.cos(b) * math.cos(a), c[1] + radii[1] * k * math.cos(b) * math.sin(a), c[2] + radii[2] * k * math.sin(b)))
            rows.append(row)
        grid(m, rows, "foliage", tuple(x * 0.92 for x in tint), close=True, sky=lambda p: 0.5 + 0.5 * min(max((p[2] - 3.0) / 2.8, 0), 1))
    return m


def cypress():
    m = Mesh()
    r = random.Random(9)
    tube(m, (0, 0, 0), (0, 0, 1.2), 0.15, "bark", (0.8, 0.75, 0.7), 7, 0.10)
    for k in range(64):
        t = (k + 0.5) / 64
        z = 0.6 + 6.3 * t
        rad = 0.78 * math.sin(min(t * 1.6 + 0.25, 1.0) * math.pi / 2) * (1 - t) ** 0.55
        a = k * 2.399963
        p = np.array((rad * math.cos(a), rad * math.sin(a), z))
        u = np.array((-math.sin(a), math.cos(a), 0)) * 0.42
        v = np.array((math.cos(a) * -0.10, math.sin(a) * -0.10, 1.0)) * 0.62
        quad = [p - u - v, p + u - v, p + u + v, p - u + v]
        nn = [(math.cos(a), math.sin(a), 0.3)] * 4
        tone = r.uniform(0.8, 1.2)
        uv = [(0, 1), (1, 1), (1, 0), (0, 0)]
        color = (0.17 * tone, 0.29 * tone, 0.13 * tone)
        m.smooth(quad, nn, "leafcard", color, 0.6 + 0.4 * t, uv)
        m.smooth(quad[::-1], nn, "leafcard", color, 0.6 + 0.4 * t, uv[::-1])
    return m


def cypress_far():
    m = Mesh()
    r = random.Random(9)
    rows = []
    for t in (0.0, 0.12, 0.35, 0.6, 0.82, 1.0):
        rad = 0.80 * math.sin(min(t * 1.6 + 0.25, 1.0) * math.pi / 2) * max(1 - t, 0.0) ** 0.55 + 0.01
        rows.append([(rad * k * math.cos(a), rad * k * math.sin(a), 0.5 + 6.6 * t) for a, k in [(2 * math.pi * j / 8, r.uniform(0.9, 1.06)) for j in range(8)]])
    grid(m, rows, "foliage", (0.16, 0.27, 0.12), close=True)
    tube(m, (0, 0, 0), (0, 0, 0.8), 0.14, "bark", (0.8, 0.75, 0.7), 5)
    return m


def bush(seed):
    m = Mesh()
    r = random.Random(seed)
    for _ in range(3):
        s = r.uniform(0.45, 0.7)
        c = (r.uniform(-0.4, 0.4), r.uniform(-0.4, 0.4), s * 0.75)
        puff(m, c, (s, s, s * 0.85), 9, 0.75, (0.30, 0.43, 0.17), r, np.array((0, 0, 0.1)))
    return m


def tram():
    """Tram de Milara en trois caisses : rouge sombre et creme, faces arrondies."""
    m = Mesh()
    red, cream = (0.46, 0.07, 0.06), (0.86, 0.80, 0.66)
    side = [(-0.90, 0.0), (-1.0, 0.05), (-1.0, 0.36), (-1.0, 0.39), (-1.0, 0.80), (-0.985, 0.90), (-0.90, 0.965), (-0.5, 1.0), (0.5, 1.0), (0.90, 0.965), (0.985, 0.90),
            (1.0, 0.80), (1.0, 0.39), (1.0, 0.36), (1.0, 0.05), (0.90, 0.0)]
    for c in (-6.2, 0.0, 6.2):
        ends = (c < 0, c > 0)  # cabine arriere, cabine avant
        xs = []
        n = 10
        for k in range(n + 1):
            xs.append(c - 2.95 + 5.9 * k / n)
        rows = []
        for k, x in enumerate(xs):
            pinch = 1.0
            if ends[0] and k < 2:
                pinch = (0.62, 0.90)[k]
            if ends[1] and k > n - 2:
                pinch = (0.90, 0.62)[k - n + 1]
            rows.append([(x, u * 1.15 * pinch, 0.30 + v * 2.70 * (1 - 0.06 * (1 - pinch))) for u, v in side])

        def skin(i, j):
            if j in (3, 11):  # rang des vitres ; un montant sur deux
                return ("carglass", (1, 1, 1)) if (i % 2 == 0 or (ends[0] and i < 2) or (ends[1] and i > n - 3)) else ("paint", cream)
            return ("paint", red) if j in (0, 1, 13, 14) else ("paint", cream)

        grid(m, rows, skin, cream, sky=lambda p: 0.5 + 0.5 * min(p[2] / 1.2, 1))
        for row, sgn in ((rows[0], -1), (rows[-1], 1)):
            mid = np.mean(row, 0)
            front = (sgn < 0 and ends[0]) or (sgn > 0 and ends[1])
            for p, q in zip(row, row[1:] + row[:1]):
                m.face([mid, q, p] if sgn > 0 else [mid, p, q], "paint", red if front else (0.05, 0.05, 0.05))
            if front:
                x = row[0][0] + sgn * 0.015
                w = abs(row[2][1]) * 0.92
                q = [(x, -w, 1.40), (x, w, 1.40), (x, w * 0.95, 2.55), (x, -w * 0.95, 2.55)]
                m.face(q if sgn > 0 else q[::-1], "carglass")
                for s in (-1, 1):
                    tube(m, (x - sgn * 0.04, s * w * 0.72, 0.85), (x + sgn * 0.03, s * w * 0.72, 0.85), 0.12, "chrome", (0.9, 0.9, 0.85), 10)
                    m.face([(x + sgn * 0.031, s * w * 0.72 + 0.10 * math.cos(t) * sgn, 0.85 + 0.10 * math.sin(t)) for t in [2 * math.pi * k / 10 for k in range(10)]], "glow", (1.0, 0.95, 0.8))
        m.box(F, c - 2.3, c + 2.3, -0.7, 0.7, 2.98, 3.18, "coat", (0.45, 0.45, 0.46))
        for x in (c - 1.7, c + 1.7):
            m.box(F, x - 0.75, x + 0.75, -0.95, 0.95, 0.12, 0.34, "coat", DARK, bottom=True)
            for dx in (-0.48, 0.48):
                for s in (-1, 1):
                    wheel(m, x + dx, s * 0.80, 0.27, 0.10, s)
        for s in (-1, 1):  # portes
            for x in (c - 0.9, c + 0.9):
                for dx in (-0.36, 0.0, 0.36):
                    p = [(x + dx - 0.012, s * 1.153, 0.42), (x + dx - 0.012, s * 1.153, 2.42), (x + dx + 0.012, s * 1.153, 2.42), (x + dx + 0.012, s * 1.153, 0.42)]
                    m.face(p if s > 0 else p[::-1], "coat", DARK)
    for x in (-3.1, 3.1):  # soufflets
        for k in range(4):
            a = x - 0.18 + 0.09 * k
            m.box(F, a, a + 0.06, -0.98, 0.98, 0.45, 2.75, "coat", (0.07, 0.07, 0.075))
    for y in (-0.4, 0.4):
        tube(m, (-0.5, y, 3.18), (0.5, y * 0.8, 4.1), 0.025, "coat", DARK)
        tube(m, (0.5, y * 0.8, 4.1), (-0.1, y * 1.2, 5.4), 0.02, "coat", DARK)
    tube(m, (-0.1, -0.7, 5.42), (-0.1, 0.7, 5.42), 0.03, "coat", DARK)
    return m


def boat(hull):
    m = Mesh()
    rows = []
    for t in (0.0, 0.12, 0.35, 0.6, 0.8, 0.93, 1.0):
        x = -3.3 + 6.9 * t
        w = 0.95 * (0.86 + 0.14 * min(t * 4, 1)) * (1 - max(t - 0.45, 0) ** 2 * 3.1)
        w = max(w, 0.04)
        top = 0.72 + 0.30 * t * t
        rows.append([(x, -w, top), (x, -w * 0.96, top * 0.6), (x, -w * 0.72, 0.15), (x, 0, -0.05 + 0.25 * t ** 4), (x, w * 0.72, 0.15), (x, w * 0.96, top * 0.6), (x, w, top)])
    grid(m, rows, lambda i, j: ("paint", hull) if j in (0, 5) else ("paint", (0.80, 0.77, 0.70)), hull)
    for a, b in zip(rows, rows[1:]):  # pont en lattes
        z0, z1 = a[0][2] - 0.06, b[0][2] - 0.06
        m.face([(a[0][0], a[0][1] * 0.98, z0), (b[0][0], b[0][1] * 0.98, z1), (b[-1][0], b[-1][1] * 0.98, z1), (a[-1][0], a[-1][1] * 0.98, z0)], "planks")
        for s in (0, -1):
            tube(m, a[s], b[s], 0.04, "planks", (0.8, 0.7, 0.6), 5)
    m.face([rows[0][k] for k in range(7)][::-1], "paint", hull)
    m.box(F, -2.3, -0.5, -0.58, 0.58, 0.60, 1.25, "paint", (0.86, 0.83, 0.76))
    m.box(F, -2.25, -0.55, -0.56, 0.56, 1.25, 1.62, "carglass")
    m.box(F, -2.45, -0.35, -0.66, 0.66, 1.62, 1.70, "planks", bottom=True)
    for y in (-0.5, 0.5):
        m.box(F, -0.2, 1.3, y - 0.16, y + 0.16, 0.66, 0.98, "planks")
    return m


def person(shirt, trousers, skin, hair, seat=0.45):
    """Quelqu'un d'assis, formes rondes."""
    m = Mesh()

    def loft(rows, layer, tint, n=8):
        g = [[(x + rx * math.cos(t), ry * math.sin(t), z) for t in [2 * math.pi * k / n for k in range(n)]] for x, z, rx, ry in rows]
        grid(m, g, layer, tint, close=True)
        c = np.mean(g[-1], 0)
        for p, q in zip(g[-1], g[-1][1:] + g[-1][:1]):
            m.smooth([c, p, q], [(0, 0, 1)] * 3, layer, tint)

    loft([(0.02, seat - 0.02, 0.15, 0.17), (0.0, seat + 0.12, 0.14, 0.17), (-0.02, seat + 0.35, 0.12, 0.18), (-0.02, seat + 0.50, 0.11, 0.20), (0.0, seat + 0.58, 0.07, 0.11)], "fabric", shirt, 10)
    loft([(0.01, seat + 0.55, 0.05, 0.055), (0.02, seat + 0.64, 0.05, 0.05), (0.03, seat + 0.67, 0.085, 0.07), (0.03, seat + 0.76, 0.10, 0.08), (0.01, seat + 0.86, 0.08, 0.07)], "coat", skin, 10)
    loft([(-0.02, seat + 0.71, 0.085, 0.083), (-0.02, seat + 0.80, 0.10, 0.09), (0.0, seat + 0.87, 0.095, 0.085), (0.0, seat + 0.91, 0.05, 0.05)], "coat", hair, 10)
    for s in (-1, 1):
        tube(m, (0.0, s * 0.10, seat + 0.05), (0.44, s * 0.12, seat + 0.06), 0.085, "fabric", trousers, 8, 0.065)
        tube(m, (0.43, s * 0.12, seat + 0.08), (0.42, s * 0.12, 0.06), 0.065, "fabric", trousers, 8, 0.045)
        m.box(F, 0.36, 0.58, s * 0.12 - 0.045, s * 0.12 + 0.045, 0.0, 0.08, "coat", DARK)
        tube(m, (-0.02, s * 0.21, seat + 0.50), (0.06, s * 0.25, seat + 0.24), 0.055, "fabric", shirt, 7, 0.045)
        tube(m, (0.06, s * 0.25, seat + 0.26), (0.30, s * 0.14, seat + 0.22), 0.043, "fabric", shirt, 7, 0.032)
        tube(m, (0.29, s * 0.145, seat + 0.22), (0.38, s * 0.12, seat + 0.23), 0.032, "coat", skin, 6, 0.024)
    return m


def build():
    """nom -> Mesh de pres, seulement pour les objets qui en ont une."""
    out = {}
    paints = [(0.75, 0.75, 0.74), (0.08, 0.08, 0.09), (0.42, 0.06, 0.05), (0.08, 0.15, 0.32), (0.35, 0.36, 0.37), (0.55, 0.50, 0.38)]
    for kind, choice in (("citadine", (0, 2, 3, 5)), ("berline", (1, 3, 4, 0)), ("fourgon", (0, 4))):
        for c in choice:
            out[f"{kind}_{c}"] = car(kind, paints[c])
    for k, c in enumerate(((0.55, 0.08, 0.06), (0.10, 0.28, 0.30), (0.80, 0.78, 0.70), (0.10, 0.10, 0.11))):
        out[f"scooter_{k}"] = scooter(c)
    for k, c in enumerate(((0.10, 0.25, 0.20), (0.50, 0.10, 0.08), (0.12, 0.12, 0.13))):
        out[f"velo_{k}"] = bicycle(c)
    skins = [(0.80, 0.58, 0.44), (0.62, 0.42, 0.30), (0.36, 0.23, 0.16)]
    looks = [((0.60, 0.12, 0.10), (0.10, 0.12, 0.20)), ((0.85, 0.82, 0.76), (0.20, 0.18, 0.16)), ((0.12, 0.25, 0.40), (0.35, 0.30, 0.24)),
             ((0.10, 0.10, 0.11), (0.10, 0.10, 0.11)), ((0.70, 0.50, 0.14), (0.14, 0.18, 0.30)), ((0.22, 0.36, 0.22), (0.40, 0.36, 0.30)),
             ((0.50, 0.30, 0.46), (0.12, 0.12, 0.14)), ((0.46, 0.36, 0.28), (0.24, 0.20, 0.18))]
    for k, (shirt, trousers) in enumerate(looks):
        out[f"assis_{k}"] = person(shirt, trousers, skins[(k + 1) % 3], [(0.05, 0.04, 0.03), (0.22, 0.12, 0.06), (0.45, 0.32, 0.14)][k % 3])
    out["tram"] = tram()
    for k, c in enumerate(((0.30, 0.10, 0.08), (0.10, 0.18, 0.28))):
        out[f"bateau_{k}"] = boat(c)
    for k in range(4):
        out[f"arbre_{k}"] = tree(k)
    out["cypres"] = cypress()
    for k in range(3):
        out[f"buisson_{k}"] = bush(k)
    return out
