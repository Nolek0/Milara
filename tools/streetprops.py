"""Objets de rue repetes, en maquette. Chaque fonction renvoie un Mesh pose en (0, 0), avant vers +x.

Dessins propres a Milara : aucune marque, aucun modele existant.
"""
import math
import random

import details
from citymesh import Mesh as Flat, bench, circle, lamp, local



class Mesh(Flat):
    rounded = True


PLAIN = "coat"  # metal peint ou plastique, teinte
DARK = (0.10, 0.10, 0.11)
GREY = (0.45, 0.45, 0.46)
F = local(0, 0, 1, 0)


def box(m, x0, x1, y0, y1, z0, z1, tint, layer=PLAIN, bottom=False):
    m.box(F, x0, x1, y0, y1, z0, z1, layer, tint, bottom=bottom)


def wheel(m, x, y, r, half):
    ring = [(x + r * math.cos(a), r + r * math.sin(a)) for a in [math.pi * k / 4 for k in range(8)]]
    for s in (-1, 1):
        pts = [(px, y + s * half, pz) for px, pz in ring]
        m.face(pts if s < 0 else pts[::-1], PLAIN, DARK)
    for (ax, az), (bx, bz) in zip(ring, ring[1:] + ring[:1]):
        m.face([(ax, y + half, az), (bx, y + half, bz), (bx, y - half, bz), (ax, y - half, az)], PLAIN, DARK)


def blob(m, x, y, z, r, h, tint, layer="foliage", n=8):
    if layer == "foliage":
        tint = tuple(min(c * 1.55 + 0.03, 1.0) for c in tint)
    rows = [(0.0, 0.75), (0.45, 1.0), (0.85, 0.62), (1.0, 0.0)]
    for (z0, r0), (z1, r1) in zip(rows, rows[1:]):
        for i in range(n):
            a, b = 2 * math.pi * i / n, 2 * math.pi * (i + 1) / n
            p = [(x + r * r0 * math.cos(a), y + r * r0 * math.sin(a), z + h * z0), (x + r * r0 * math.cos(b), y + r * r0 * math.sin(b), z + h * z0),
                 (x + r * r1 * math.cos(b), y + r * r1 * math.sin(b), z + h * z1), (x + r * r1 * math.cos(a), y + r * r1 * math.sin(a), z + h * z1)]
            na, nb = (math.cos(a), math.sin(a)), (math.cos(b), math.sin(b))
            n0, n1 = z0 * 1.6 - 0.5, z1 * 1.6 - 0.5
            nn = [(*na, n0), (*nb, n0), (*nb, n1), (*na, n1)] if r1 else [(*na, n0), (*nb, n0), (0, 0, 1)]
            m.smooth(p[:3] if r1 == 0 else p, nn, layer, tint, 0.65 + 0.35 * z1)


def car(kind, paint):
    """Profils de carrosserie (x, z), de l'arriere a l'avant."""
    m = Mesh()
    length, width, body, cabin = {
        "citadine": (3.7, 1.62, [(-1.85, 0.35), (-1.85, 0.85), (-1.7, 0.95), (1.0, 0.92), (1.75, 0.78), (1.85, 0.6), (1.85, 0.35)],
                     [(-1.65, 0.95), (-1.25, 1.48), (0.35, 1.48), (1.0, 0.92)]),
        "berline": (4.6, 1.78, [(-2.3, 0.38), (-2.3, 0.88), (-1.5, 0.95), (1.1, 0.93), (2.15, 0.78), (2.3, 0.6), (2.3, 0.38)],
                    [(-1.75, 0.94), (-1.1, 1.43), (0.35, 1.43), (1.15, 0.93)]),
        "fourgon": (4.9, 1.9, [(-2.45, 0.40), (-2.45, 2.0), (-2.35, 2.08), (0.9, 2.08), (1.7, 1.15), (2.4, 0.95), (2.45, 0.40)], None),
    }[kind]
    w = width / 2
    for s in (-1, 1):
        pts = [(x, s * w, z) for x, z in body]
        m.face(pts if s > 0 else pts[::-1], "paint", paint)
    for (x0, z0), (x1, z1) in zip(body, body[1:]):
        m.face([(x0, w, z0), (x0, -w, z0), (x1, -w, z1), (x1, w, z1)], "paint", paint)
    m.face([(body[0][0], -w, 0.35), (body[0][0], w, 0.35), (body[-1][0], w, 0.35), (body[-1][0], -w, 0.35)], PLAIN, DARK, sky=0.3)
    if cabin:
        t = w - 0.18
        for (x0, z0), (x1, z1) in zip(cabin, cabin[1:]):
            y0, y1 = (w - 0.03 if z0 < 1.2 else t), (w - 0.03 if z1 < 1.2 else t)
            glass = abs(z0 - z1) > 0.2
            m.face([(x0, y0, z0), (x0, -y0, z0), (x1, -y1, z1), (x1, y1, z1)], "carglass" if glass else PLAIN, (1, 1, 1) if glass else paint)
        for s in (-1, 1):
            pts = [(x, s * (w - 0.03 if z < 1.2 else t), z) for x, z in cabin]
            m.face(pts if s > 0 else pts[::-1], "carglass")
    else:
        for s in (-1, 1):
            pts = [(0.35, s * (w + 0.01), 1.25), (0.35, s * (w + 0.01), 1.85), (0.95, s * (w + 0.01), 1.85), (1.5, s * (w + 0.01), 1.25)]
            m.face(pts if s > 0 else pts[::-1], "carglass")
        m.face([(1.66, w - 0.12, 1.2), (1.66, -w + 0.12, 1.2), (0.98, -w + 0.12, 2.0), (0.98, w - 0.12, 2.0)][::-1], "carglass")
    for x in (-length * 0.31, length * 0.31):
        for s in (-1, 1):
            wheel(m, x, s * (w - 0.08), 0.31, 0.11)
    front, back = body[-1][0], body[0][0]
    for s in (-1, 1):
        box(m, front - 0.03, front + 0.02, s * w * 0.72 - 0.16, s * w * 0.72 + 0.16, 0.55, 0.68, (0.95, 0.95, 0.9))
        box(m, back - 0.02, back + 0.03, s * w * 0.78 - 0.12, s * w * 0.78 + 0.12, 0.62, 0.80, (0.55, 0.05, 0.04))
    return m


def scooter(paint):
    m = Mesh()
    wheel(m, -0.55, 0, 0.23, 0.05)
    wheel(m, 0.60, 0, 0.23, 0.05)
    box(m, -0.75, 0.0, -0.17, 0.17, 0.38, 0.72, paint)
    box(m, -0.70, 0.02, -0.15, 0.15, 0.72, 0.82, DARK)
    box(m, -0.05, 0.42, -0.16, 0.16, 0.24, 0.32, paint, bottom=True)
    m.face([(0.40, -0.2, 0.3), (0.40, 0.2, 0.3), (0.56, 0.17, 1.0), (0.56, -0.17, 1.0)], "paint", paint)
    m.face([(0.56, -0.17, 1.0), (0.56, 0.17, 1.0), (0.40, 0.2, 0.3), (0.40, -0.2, 0.3)], "paint", paint)
    box(m, 0.42, 0.50, -0.33, 0.33, 1.0, 1.05, DARK, bottom=True)
    box(m, 0.50, 0.60, -0.08, 0.08, 0.86, 1.0, (0.9, 0.9, 0.85))
    return m


def bicycle(paint):
    m = Mesh()
    for x in (-0.52, 0.52):
        wheel(m, x, 0, 0.33, 0.02)
    for x0, z0, x1, z1 in ((-0.52, 0.33, -0.1, 0.85), (-0.1, 0.85, 0.42, 0.85), (0.0, 0.35, 0.42, 0.85), (0.0, 0.35, -0.15, 0.9), (0.52, 0.33, 0.40, 1.0)):
        for y in (-0.02, 0.02):
            p = [(x0, y, z0 - 0.025), (x1, y, z1 - 0.025), (x1, y, z1 + 0.025), (x0, y, z0 + 0.025)]
            m.face(p if y < 0 else p[::-1], "paint", paint)
    box(m, -0.26, -0.04, -0.07, 0.07, 0.90, 0.95, DARK, bottom=True)
    box(m, 0.36, 0.42, -0.26, 0.26, 1.0, 1.03, DARK, bottom=True)
    return m


def rack():
    m = Mesh()
    for y in (-0.9, 0.0, 0.9):
        box(m, -0.03, 0.03, y - 0.3, y - 0.26, 0, 0.8, GREY)
        box(m, -0.03, 0.03, y + 0.26, y + 0.3, 0, 0.8, GREY)
        box(m, -0.03, 0.03, y - 0.3, y + 0.3, 0.78, 0.83, GREY, bottom=True)
    return m


def bin_():
    m = Mesh()
    m.prism(circle(0, 0, 0.24, 8), 0, 0.85, PLAIN, (0.10, 0.22, 0.14), taper=1.12)
    m.prism(circle(0, 0, 0.29, 8), 0.85, 0.95, PLAIN, DARK)
    return m


def dumpsters():
    m = Mesh()
    for y, c in ((-0.75, (0.12, 0.30, 0.16)), (0.75, (0.14, 0.22, 0.38))):
        box(m, -0.45, 0.45, y - 0.6, y + 0.6, 0.15, 1.1, c, bottom=True)
        box(m, -0.5, 0.5, y - 0.63, y + 0.63, 1.1, 1.2, DARK)
    return m


def bollard():
    m = Mesh()
    m.prism(circle(0, 0, 0.09, 6), 0, 0.8, PLAIN, DARK)
    m.prism(circle(0, 0, 0.11, 6), 0.8, 0.95, PLAIN, (0.5, 0.5, 0.5), taper=0.5)
    return m


def planter(flowers):
    m = Mesh()
    box(m, -0.3, 0.3, -0.8, 0.8, 0, 0.5, (0.80, 0.74, 0.66), "concrete")
    for k, y in enumerate((-0.5, 0.0, 0.5)):
        blob(m, 0, y, 0.45, 0.36, 0.55 + 0.1 * (k % 2), (0.13, 0.25, 0.08))
        blob(m, 0.05, y + 0.1, 0.80, 0.16, 0.2, flowers, PLAIN, 5)
    return m


def pot():
    m = Mesh()
    m.prism(circle(0, 0, 0.26, 10), 0, 0.5, "clay", (0.72, 0.36, 0.24), taper=1.25)
    blob(m, 0, 0, 0.48, 0.5, 0.95, (0.12, 0.24, 0.09))
    return m


def bush(seed):
    r = random.Random(seed)
    m = Mesh()
    for _ in range(3):
        tone = r.uniform(0.8, 1.2)
        blob(m, r.uniform(-0.45, 0.45), r.uniform(-0.45, 0.45), -0.05, r.uniform(0.5, 0.8), r.uniform(0.7, 1.2), (0.13 * tone, 0.25 * tone, 0.08 * tone))
    return m


def hedge():
    m = Mesh()
    m.box(F, -1.6, 1.6, -0.35, 0.35, 0, 1.05, "foliage", (0.24, 0.34, 0.15))
    return m


def flowers(tint):
    m = Mesh()
    r = random.Random(4)
    for _ in range(9):
        x, y = r.uniform(-1, 1), r.uniform(-1, 1)
        blob(m, x, y, 0, 0.28, 0.30, (0.14, 0.27, 0.08), n=5)
        blob(m, x, y, 0.22, 0.17, 0.16, tint, PLAIN, 5)
    return m


def cypress():
    m = Mesh()
    m.prism(circle(0, 0, 0.14, 5), 0, 0.8, "wood", (0.5, 0.4, 0.34))
    rows = [(0.5, 0.45), (2.0, 0.8), (4.5, 0.62), (7.0, 0.0)]
    for (z0, r0), (z1, r1) in zip(rows, rows[1:]):
        for i in range(7):
            a, b = 2 * math.pi * i / 7, 2 * math.pi * (i + 1) / 7
            p = [(r0 * math.cos(a), r0 * math.sin(a), z0), (r0 * math.cos(b), r0 * math.sin(b), z0), (r1 * math.cos(b), r1 * math.sin(b), z1), (r1 * math.cos(a), r1 * math.sin(a), z1)]
            m.face(p[:3] if r1 == 0 else p, "leaves", (0.07, 0.16, 0.06))
    return m


def kiosk():
    m = Flat()
    ring = circle(0, 0, 1.6, 6)
    m.prism(ring, 0, 2.4, PLAIN, (0.08, 0.20, 0.15))
    m.prism(circle(0, 0, 2.1, 6), 2.4, 2.55, PLAIN, (0.06, 0.15, 0.11))
    m.prism(circle(0, 0, 2.0, 6), 2.55, 3.4, PLAIN, (0.08, 0.20, 0.15), taper=0.15)
    for a, b in zip(ring[:3], ring[1:4]):
        p = [(a[0] * 1.01, a[1] * 1.01, 0.9), (b[0] * 1.01, b[1] * 1.01, 0.9), (b[0] * 1.01, b[1] * 1.01, 2.1), (a[0] * 1.01, a[1] * 1.01, 2.1)]
        m.face(p, "shop", (1, 1, 1), [(0, 1), (1, 1), (1, 0), (0, 0)])
    return m


def shelter():
    """Arret de tram."""
    m = Mesh()
    box(m, -0.7, 0.7, -2.0, 2.0, 2.45, 2.55, DARK, bottom=True)
    for y in (-1.9, 1.9):
        box(m, -0.65, -0.55, y - 0.05, y + 0.05, 0, 2.45, DARK)
    box(m, -0.62, -0.58, -1.85, 1.85, 0.3, 2.2, (1, 1, 1), "carglass")
    box(m, -0.5, -0.1, -1.2, 1.2, 0.42, 0.48, (0.7, 0.5, 0.4), "wood", bottom=True)
    box(m, -0.6, 0.5, 1.95, 2.02, 0.5, 2.1, (0.85, 0.80, 0.70))
    return m


def column():
    """Colonne d'affiches."""
    m = Mesh()
    m.prism(circle(0, 0, 0.6, 12), 0, 2.7, PLAIN, (0.78, 0.70, 0.55))
    m.prism(circle(0, 0, 0.75, 12), 2.7, 2.9, PLAIN, (0.08, 0.20, 0.15))
    m.prism(circle(0, 0, 0.7, 12), 2.9, 3.5, PLAIN, (0.08, 0.20, 0.15), taper=0.1)
    for k, c in enumerate(((0.60, 0.12, 0.10), (0.12, 0.25, 0.45), (0.80, 0.55, 0.10))):
        a = 2.1 * k
        ring = [(0.61 * math.cos(a + t), 0.61 * math.sin(a + t)) for t in (0, 0.5, 1.0)]
        for p, q in zip(ring, ring[1:]):
            m.face([(*p, 0.9), (*q, 0.9), (*q, 2.3), (*p, 2.3)], PLAIN, c)
    return m


def sign(kind):
    m = Mesh()
    m.prism(circle(0, 0, 0.04, 5), 0, 2.6, PLAIN, GREY)
    if kind == 0:
        c, pts = (0.65, 0.06, 0.05), [(0.36 * math.cos(a), 2.6 + 0.36 * math.sin(a)) for a in [math.pi * k / 5 for k in range(10)]]
    elif kind == 1:
        c, pts = (0.08, 0.20, 0.50), [(-0.32, 2.3), (0.32, 2.3), (0.32, 2.94), (-0.32, 2.94)]
    else:
        c, pts = (0.75, 0.08, 0.06), [(-0.4, 2.3), (0.4, 2.3), (0, 3.0)]
    for x, k in ((0.05, 1), (-0.05, -1)):
        q = [(x, a, b) for a, b in pts]
        m.face(q if k > 0 else q[::-1], PLAIN, c if k > 0 else GREY)
    q = [(0.055, a * 0.62, 2.6 + (b - 2.6) * 0.62) for a, b in pts]
    m.face(q, PLAIN, (0.92, 0.92, 0.90))
    return m


def traffic_light():
    m = Mesh()
    m.prism(circle(0, 0, 0.07, 6), 0, 3.0, PLAIN, (0.12, 0.14, 0.13))
    box(m, -0.02, 0.22, -0.16, 0.16, 2.3, 3.2, DARK, bottom=True)
    for z, c in ((3.02, (0.7, 0.06, 0.04)), (2.75, (0.5, 0.35, 0.04)), (2.48, (0.1, 1.0, 0.3))):
        box(m, 0.22, 0.25, -0.1, 0.1, z - 0.1, z + 0.1, c, "glow" if c[1] > 0.9 else PLAIN)
    return m


def hydrant():
    m = Mesh()
    m.prism(circle(0, 0, 0.14, 6), 0, 0.65, PLAIN, (0.60, 0.07, 0.05))
    m.prism(circle(0, 0, 0.16, 6), 0.65, 0.85, PLAIN, (0.60, 0.07, 0.05), taper=0.4)
    return m


def mailbox():
    m = Mesh()
    box(m, -0.2, 0.2, -0.28, 0.28, 0.5, 1.35, (0.60, 0.07, 0.05), bottom=True)
    box(m, -0.04, 0.04, -0.04, 0.04, 0, 0.5, DARK)
    return m


def drinking_fountain():
    m = Mesh()
    m.prism(circle(0, 0, 0.2, 8), 0, 1.15, PLAIN, (0.07, 0.17, 0.11))
    m.prism(circle(0, 0, 0.22, 8), 1.15, 1.45, PLAIN, (0.07, 0.17, 0.11), taper=0.2)
    box(m, 0.15, 0.34, -0.04, 0.04, 0.85, 0.92, (0.5, 0.35, 0.12), bottom=True)
    m.prism(circle(0.42, 0, 0.22, 8), 0, 0.2, "stone", (0.6, 0.58, 0.55))
    return m


def stall(cloth):
    """Etal de marche."""
    m = Mesh()
    for x in (-0.95, 0.95):
        for y in (-1.4, 1.4):
            box(m, x - 0.03, x + 0.03, y - 0.03, y + 0.03, 0, 2.3, GREY)
    for s in (-1, 1):
        p = [(s * 1.25, -1.6, 2.2), (s * 1.25, 1.6, 2.2), (0, 1.6, 2.75), (0, -1.6, 2.75)]
        m.face(p if s > 0 else p[::-1], "fabric", cloth)
        p = [(a, b, c - 0.02) for a, b, c in p]
        m.face(p[::-1] if s > 0 else p, "fabric", cloth, sky=0.5)
    box(m, -0.6, 0.6, -1.4, 1.4, 0.0, 0.85, (0.9, 0.85, 0.8), "planks")
    r = random.Random(2)
    for i in range(3):
        for j in range(5):
            c = r.choice([(0.70, 0.10, 0.06), (0.85, 0.45, 0.05), (0.20, 0.45, 0.08), (0.80, 0.70, 0.10), (0.35, 0.08, 0.25)])
            box(m, -0.55 + i * 0.38, -0.22 + i * 0.38, -1.35 + j * 0.55, -0.87 + j * 0.55, 0.85, 0.98 + 0.06 * (i % 2), c)
    return m


def cafe(cloth):
    m = Mesh()
    m.prism(circle(0, 0, 0.04, 5), 0, 2.5, "metal", cap=False)
    ring = circle(0, 0, 1.6, 8)
    for a, b in zip(ring, ring[1:] + ring[:1]):
        m.face([(*a, 2.15), (*b, 2.15), (0, 0, 2.75)], "fabric", cloth)
        m.face([(*b, 2.14), (*a, 2.14), (0, 0, 2.72)], "fabric", cloth, sky=0.5)
    m.prism(circle(0, 0, 0.45, 8), 0.70, 0.75, "wood")
    for q in circle(0, 0, 0.95, 3, 0.4):
        f = local(*q, 1, 0)
        m.box(f, -0.2, 0.2, -0.2, 0.2, 0.40, 0.45, "wood", (0.7, 0.5, 0.4), bottom=True)
        m.box(f, -0.03, 0.03, -0.2, 0.2, 0.0, 0.40, "metal")
    return m


def person(shirt, trousers, skin, hair, sitting=False):
    m = Mesh()
    z = -0.38 if sitting else 0.0
    for y in (-0.1, 0.1):
        if sitting:
            box(m, 0.0, 0.45, y - 0.07, y + 0.07, 0.40, 0.55, trousers, bottom=True)
            box(m, 0.33, 0.46, y - 0.06, y + 0.06, 0.0, 0.42, trousers)
        else:
            box(m, -0.08, 0.08, y - 0.07, y + 0.07, 0.06, 0.85, trousers)
            box(m, -0.09, 0.17, y - 0.07, y + 0.07, 0.0, 0.08, DARK)
    m.prism([(-0.12, -0.2), (0.12, -0.2), (0.12, 0.2), (-0.12, 0.2)], 0.82 + z, 1.45 + z, "fabric", shirt, taper=0.92)
    for y in (-0.26, 0.26):
        box(m, -0.06, 0.06, y - 0.05, y + 0.05, 0.85 + z, 1.42 + z, shirt)
        box(m, -0.05, 0.05, y - 0.04, y + 0.04, 0.76 + z, 0.85 + z, skin, bottom=True)
    m.prism(circle(0, 0, 0.06, 6), 1.44 + z, 1.53 + z, PLAIN, skin)
    m.prism(circle(0.01, 0, 0.10, 8), 1.52 + z, 1.68 + z, PLAIN, skin, taper=1.08)
    m.prism(circle(-0.01, 0, 0.115, 8), 1.66 + z, 1.77 + z, PLAIN, hair, taper=0.6)
    box(m, -0.125, -0.06, -0.09, 0.09, 1.52 + z, 1.70 + z, hair)
    return m


def tram():
    """Tram de Milara : rouge sombre et creme."""
    m = Mesh()
    red, cream = (0.42, 0.07, 0.06), (0.85, 0.80, 0.66)
    for c in (-6.2, 0.0, 6.2):
        x0, x1 = c - 2.95, c + 2.95
        box(m, x0, x1, -1.15, 1.15, 0.30, 1.25, red, bottom=True)
        box(m, x0, x1, -1.15, 1.15, 1.25, 1.32, cream)
        box(m, x0, x1, -1.15, 1.15, 2.45, 2.95, cream)
        box(m, x0 + 0.05, x1 - 0.05, -1.12, 1.12, 1.32, 2.45, (1, 1, 1), "carglass")
        for k in range(5):
            x = x0 + (x1 - x0) * k / 4
            for s in (-1, 1):
                lo, hi = sorted((s * 1.10, s * 1.16))
                box(m, max(x - 0.09, x0), min(x + 0.09, x1), lo, hi, 1.32, 2.45, cream)
        box(m, x0 + 0.6, x1 - 0.6, -0.7, 0.7, 2.95, 3.15, GREY)
    for x in (-3.1, 3.1):
        box(m, x - 0.2, x + 0.2, -0.95, 0.95, 0.4, 2.8, DARK)
    for s in (-1, 1):
        box(m, 9.15, 9.19, s * 0.7 - 0.14, s * 0.7 + 0.14, 0.7, 0.9, (1.0, 0.95, 0.8), "glow")
    for y in (-0.25, 0.25):
        box(m, -0.03, 0.03, y - 0.02, y + 0.02, 3.15, 5.4, DARK)
    box(m, -0.05, 0.05, -0.6, 0.6, 5.4, 5.45, DARK, bottom=True)
    return m


def balcony(plants):
    """Contre un mur : sortie vers +x, largeur en y, dalle en z = 0."""
    m = Mesh()
    box(m, 0, 0.85, -0.95, 0.95, -0.15, 0.0, (0.85, 0.80, 0.72), "concrete", bottom=True)
    box(m, 0.80, 0.84, -0.95, 0.95, 0.95, 1.0, DARK, bottom=True)
    for k in range(11):
        y = -0.95 + 1.88 * k / 10
        box(m, 0.81, 0.83, y, y + 0.025, 0, 0.95, DARK)
    for y in (-0.95, 0.91):
        box(m, 0, 0.84, y, y + 0.04, 0.95, 1.0, DARK, bottom=True)
        box(m, 0.40, 0.42, y, y + 0.03, 0, 0.95, DARK)
    if plants:
        box(m, 0.84, 1.02, -0.85, 0.85, 0.70, 0.90, (0.72, 0.36, 0.24), "clay", bottom=True)
        for k in range(5):
            y = -0.7 + 0.35 * k
            blob(m, 0.95, y, 0.72, 0.22, 0.45, (0.13, 0.27, 0.08), n=5)
            blob(m, 1.02, y + 0.06, 0.90, 0.11, 0.14, plants, PLAIN, 4)
    return m


def awning(cloth):
    """Store de boutique, sortie vers +x ; le haut est en z = 0."""
    m = Mesh()
    stripes = 6
    for k in range(stripes):
        y0, y1 = -1.25 + 2.5 * k / stripes, -1.25 + 2.5 * (k + 1) / stripes
        c = cloth if k % 2 else (0.85, 0.81, 0.72)
        m.face([(1.25, y0, -0.65), (1.25, y1, -0.65), (0.02, y1, 0), (0.02, y0, 0)], "fabric", c)
        m.face([(0.02, y0, -0.02), (0.02, y1, -0.02), (1.25, y1, -0.67), (1.25, y0, -0.67)], "fabric", c, sky=0.5)
        m.face([(1.25, y0, -0.9), (1.25, y1, -0.9), (1.25, y1, -0.65), (1.25, y0, -0.65)], "fabric", c)
    return m


def blade(tint):
    """Enseigne en drapeau."""
    m = Mesh()
    box(m, 0, 0.95, -0.03, 0.03, 0.62, 0.66, DARK, bottom=True)
    box(m, 0.2, 0.9, -0.05, 0.05, 0, 0.6, tint, bottom=True)
    box(m, 0.3, 0.8, -0.055, 0.055, 0.2, 0.38, (0.92, 0.88, 0.78), bottom=True)
    return m


def cross():
    """Croix verte lumineuse de pharmacie."""
    m = Mesh()
    box(m, 0.3, 1.0, -0.06, 0.06, 0.22, 0.48, (0.1, 1.0, 0.35), "glow", bottom=True)
    box(m, 0.52, 0.78, -0.06, 0.06, 0, 0.70, (0.1, 1.0, 0.35), "glow", bottom=True)
    return m


def cooler():
    m = Mesh()
    box(m, 0, 0.35, -0.42, 0.42, 0, 0.6, (0.72, 0.72, 0.70), bottom=True)
    m.face([(0.36, 0.22 * math.cos(a) - 0.1, 0.3 + 0.22 * math.sin(a)) for a in [math.pi * k / 4 for k in range(8)]], PLAIN, DARK)
    return m


def antenna():
    m = Mesh()
    box(m, -0.02, 0.02, -0.02, 0.02, 0, 2.6, GREY)
    for z in (1.6, 2.0, 2.4):
        box(m, -0.01, 0.01, -0.6, 0.6, z, z + 0.03, GREY, bottom=True)
    return m


def chimney():
    m = Mesh()
    box(m, -0.4, 0.4, -0.55, 0.55, -0.2, 1.5, (1, 1, 1), "brick")
    box(m, -0.48, 0.48, -0.63, 0.63, 1.5, 1.65, (0.7, 0.66, 0.6), "concrete")
    return m


def dish():
    m = Mesh()
    box(m, -0.02, 0.02, -0.02, 0.02, 0, 0.7, GREY)
    ring = circle(0, 0, 0.4, 8)
    for a, b in zip(ring, ring[1:] + ring[:1]):
        m.face([(0.25 + a[0] * 0.3, a[1], 0.8 + a[0] * 0.9), (0.25 + b[0] * 0.3, b[1], 0.8 + b[0] * 0.9), (0.1, 0, 0.75)], PLAIN, (0.8, 0.8, 0.78))
        m.face([(0.25 + b[0] * 0.3, b[1], 0.8 + b[0] * 0.9), (0.25 + a[0] * 0.3, a[1], 0.8 + a[0] * 0.9), (0.1, 0, 0.75)], PLAIN, (0.8, 0.8, 0.78))
    return m


def statue():
    m = Mesh()
    stone, bronze = (0.85, 0.82, 0.76), (0.20, 0.30, 0.25)
    for k, (w, h0, h1) in enumerate(((2.2, 0, 0.3), (1.7, 0.3, 0.6), (1.1, 0.6, 2.8), (1.3, 2.8, 3.0))):
        box(m, -w, w, -w * 0.8, w * 0.8, h0, h1, stone, "marble")
    m.prism([(-0.35, -0.3), (0.35, -0.3), (0.35, 0.3), (-0.35, 0.3)], 3.0, 4.6, "bronze", bronze, taper=1.3)
    m.prism(circle(0, 0, 0.55, 6), 4.6, 5.6, "bronze", bronze, taper=0.8)
    m.prism(circle(0, 0, 0.22, 7), 5.6, 6.15, "bronze", bronze)
    box(m, 0.2, 1.1, 0.35, 0.55, 5.2, 5.4, bronze, bottom=True)
    return m


def boat(hull):
    m = Mesh()
    outline = [(-3.2, -0.8), (2.0, -0.9), (3.6, 0.0), (2.0, 0.9), (-3.2, 0.8)]
    m.prism(outline, 0, 0.75, PLAIN, hull, top="planks")
    box(m, -2.4, -0.4, -0.6, 0.6, 0.75, 1.6, (0.85, 0.82, 0.74))
    return m


def build():
    """nom -> (Mesh, distance d'affichage)."""
    out = {}
    r = random.Random(3)


    for k in range(4):
        out[f"arbre_{k}"] = (details.tree_far(k), 170)
    out["cypres"] = (details.cypress_far(), 170)
    out["lampe"] = (Mesh(), 150)
    lamp(out["lampe"][0], 0, 0, 1, 0)
    out["banc"] = (Mesh(), 80)
    bench(out["banc"][0], 0, 0, 1, 0)
    for k, c in enumerate(((0.62, 0.10, 0.08), (0.90, 0.84, 0.70), (0.12, 0.30, 0.18), (0.85, 0.55, 0.15))):
        out[f"terrasse_{k}"] = (cafe(c), 110)
        out[f"etal_{k}"] = (stall(c), 110)
    for k, c in enumerate(((0.45, 0.10, 0.08), (0.10, 0.22, 0.14), (0.12, 0.18, 0.36))):
        out[f"store_{k}"] = (awning(c), 110)
        out[f"enseigne_{k}"] = (blade(c), 70)
    for k, c in enumerate(((0.45, 0.13, 0.10), (0.10, 0.20, 0.32), (0.50, 0.34, 0.10), (0.16, 0.26, 0.19))):
        out[f"conteneur_{k}"] = (Mesh(), 320)
        box(out[f"conteneur_{k}"][0], -3.0, 3.0, -1.2, 1.2, 0, 2.6, tuple(min(x * 1.25, 1) for x in c), "corrugated")
    paints = [(0.75, 0.75, 0.74), (0.08, 0.08, 0.09), (0.42, 0.06, 0.05), (0.08, 0.15, 0.32), (0.35, 0.36, 0.37), (0.55, 0.50, 0.38)]
    for kind, choice in (("citadine", (0, 2, 3, 5)), ("berline", (1, 3, 4, 0)), ("fourgon", (0, 4))):
        for c in choice:
            out[f"{kind}_{c}"] = (car(kind, paints[c]), 140)
    for k, c in enumerate(((0.55, 0.08, 0.06), (0.10, 0.28, 0.30), (0.80, 0.78, 0.70), (0.10, 0.10, 0.11))):
        out[f"scooter_{k}"] = (scooter(c), 80)
    for k, c in enumerate(((0.10, 0.25, 0.20), (0.50, 0.10, 0.08), (0.12, 0.12, 0.13))):
        out[f"velo_{k}"] = (bicycle(c), 60)
    out["arceau"] = (rack(), 50)
    out["poubelle"] = (bin_(), 60)
    out["bacs"] = (dumpsters(), 80)
    out["borne"] = (bollard(), 60)
    for k, c in enumerate(((0.70, 0.10, 0.18), (0.85, 0.75, 0.15), (0.70, 0.40, 0.70))):
        out[f"jardiniere_{k}"] = (planter(c), 80)
        out[f"fleurs_{k}"] = (flowers(c), 70)
        out[f"balcon_{k}"] = (balcony(c), 120)
    out["balcon_nu"] = (balcony(None), 120)
    out["pot"] = (pot(), 80)
    for k in range(3):
        out[f"buisson_{k}"] = (bush(k), 110)
    out["haie"] = (hedge(), 120)
    out["kiosque"] = (kiosk(), 140)
    out["arret"] = (shelter(), 120)
    out["colonne"] = (column(), 120)
    for k in range(3):
        out[f"panneau_{k}"] = (sign(k), 80)
    out["feu"] = (traffic_light(), 110)
    out["borne_eau"] = (hydrant(), 50)
    out["boite"] = (mailbox(), 60)
    out["fontaine"] = (drinking_fountain(), 70)
    skins = [(0.80, 0.58, 0.44), (0.62, 0.42, 0.30), (0.36, 0.23, 0.16)]
    looks = [((0.60, 0.12, 0.10), (0.10, 0.12, 0.20)), ((0.85, 0.82, 0.76), (0.20, 0.18, 0.16)), ((0.12, 0.25, 0.40), (0.35, 0.30, 0.24)),
             ((0.10, 0.10, 0.11), (0.10, 0.10, 0.11)), ((0.70, 0.50, 0.14), (0.14, 0.18, 0.30)), ((0.22, 0.36, 0.22), (0.40, 0.36, 0.30)),
             ((0.50, 0.30, 0.46), (0.12, 0.12, 0.14)), ((0.46, 0.36, 0.28), (0.24, 0.20, 0.18))]
    for k, (shirt, trousers) in enumerate(looks):
        hair = [(0.05, 0.04, 0.03), (0.22, 0.12, 0.06), (0.45, 0.32, 0.14)][k % 3]
        out[f"passant_{k}"] = (person(shirt, trousers, skins[k % 3], hair), 90)
        out[f"assis_{k}"] = (person(shirt, trousers, skins[(k + 1) % 3], hair, True), 60)
    out["tram"] = (tram(), 220)
    out["croix"] = (cross(), 110)
    out["clim"] = (cooler(), 70)
    out["antenne"] = (antenna(), 110)
    out["cheminee"] = (chimney(), 150)
    out["parabole"] = (dish(), 80)
    out["statue"] = (statue(), 200)
    for k, c in enumerate(((0.30, 0.10, 0.08), (0.10, 0.18, 0.28))):
        out[f"bateau_{k}"] = (boat(c), 160)
    return out
