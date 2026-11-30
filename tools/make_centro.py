"""Fabrique le quartier Centro en 3D a partir de data/ville.json.

Usage : blender -b --factory-startup -P tools/make_centro.py
Ecrit assets/models/centro/*.mdl (un morceau de base et un de details par secteur), centro.col, centro.gnd
et assets/levels/centro.json.
"""
import heapq
import json
import math
import pathlib
import struct
import sys

import numpy as np
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from citymesh import Mesh, Solid, bench, cathedral, circle, lamp, local, tower, tree, write_solids  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "models" / "centro"
CX, CY, HALF = -445.0, -257.0, 640.0
SECTOR = 128.0
rng = np.random.default_rng(8)
city = json.loads((ROOT / "data" / "ville.json").read_text(encoding="utf-8"))


def move(points):
    return [(p[0] - CX, p[1] - CY) for p in points]


def middle(p):
    return (sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p))


def area(p):
    return 0.5 * sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1]))


def clean(p):
    out = [q for q, r in zip(p, p[-1:] + p[:-1]) if math.dist(q, r) > 0.35]
    return out if len(out) > 2 else []


def near(p, margin=0.0):
    return max(abs(p[0]), abs(p[1])) < HALF + margin


roads = [{**r, "points": move(r["points"])} for r in city["roads"]]
roads = [r for r in roads if any(near(p, 60) for p in r["points"]) and r["level"] >= 0]
buildings = []
for b in city["buildings"]:
    outline = clean(move(b["outline"]))
    if outline and near(middle(outline)):
        buildings.append({"outline": outline if area(outline) > 0 else outline[::-1],
                          "holes": [h if area(h) < 0 else h[::-1] for h in (clean(move(q)) for q in b["holes"]) if h],
                          "height": b["height"], "landmark": b["landmark"]})

# La grande cathedrale prend la place du plus grand lieu sacre ; les autres restent des eglises simples.
main = max((b for b in buildings if b["landmark"]), key=lambda b: area(b["outline"]))
buildings.remove(main)
pts = np.array(main["outline"])
origin = pts.mean(0)
ux, uy = np.linalg.eigh(np.cov((pts - origin).T))[1][:, 1]
if ux < 0:
    ux, uy = -ux, -uy
GRAND = 1.4  # la cathedrale domine toute la ville
plain = local(origin[0], origin[1], ux, uy)


def frame(u, v):
    return plain(u * GRAND, v * GRAND)


def in_cathedral(p, margin):
    d = (p[0] - origin[0], p[1] - origin[1])
    u, v = (d[0] * ux + d[1] * uy) / GRAND, (-d[0] * uy + d[1] * ux) / GRAND
    return -93 - margin < u < 83 + margin and abs(v) < 55 + margin


buildings = [b for b in buildings if not any(in_cathedral(q, 8) for q in b["outline"])]

# --- Carte du sol : distances aux rues ---
N = 1536
CELL = 2 * HALF / N
gx = (np.arange(N) + 0.5) * CELL - HALF
gy = HALF - (np.arange(N) + 0.5) * CELL
edge = np.full((N, N), 8.0)    # distance au bord de la chaussee, negative dedans
centre = np.full((N, N), 8.0)  # distance a l'axe des rues larges
dash = np.zeros((N, N))        # position le long de l'axe, en dents de scie


def window(x0, x1, y0, y1):
    i0, i1 = int((x0 + HALF) / CELL) - 1, int((x1 + HALF) / CELL) + 2
    j0, j1 = int((HALF - y1) / CELL) - 1, int((HALF - y0) / CELL) + 2
    return max(i0, 0), min(i1, N), max(j0, 0), min(j1, N)


for r in roads:
    if r["kind"] == "pedestrian":
        continue
    run = 0.0
    for a, b in zip(r["points"], r["points"][1:]):
        length = math.dist(a, b)
        reach = r["width"] / 2 + 9
        i0, i1, j0, j1 = window(min(a[0], b[0]) - reach, max(a[0], b[0]) + reach, min(a[1], b[1]) - reach, max(a[1], b[1]) + reach)
        if length > 0.01 and i1 > i0 and j1 > j0:
            X, Y = np.meshgrid(gx[i0:i1], gy[j0:j1])
            t = np.clip(((X - a[0]) * (b[0] - a[0]) + (Y - a[1]) * (b[1] - a[1])) / length ** 2, 0, 1)
            d = np.hypot(X - a[0] - t * (b[0] - a[0]), Y - a[1] - t * (b[1] - a[1]))
            view = edge[j0:j1, i0:i1]
            np.minimum(view, d - r["width"] / 2, out=view)
            if r["width"] >= 8:
                c, k = centre[j0:j1, i0:i1], dash[j0:j1, i0:i1]
                closer = d < c
                k[closer] = np.abs(((run + t * length) / 8.0 % 1.0) * 2 - 1)[closer]
                np.minimum(c, d, out=c)
        run += length
built = np.zeros((N, N), bool)


def mask(polygon, target):
    q = np.array(polygon)
    i0, i1, j0, j1 = window(q[:, 0].min(), q[:, 0].max(), q[:, 1].min(), q[:, 1].max())
    if i1 <= i0 or j1 <= j0:
        return
    X, Y = np.meshgrid(gx[i0:i1], gy[j0:j1])
    odd = np.zeros(X.shape, bool)
    for (x0, y0), (x1, y1) in zip(q, np.roll(q, -1, 0)):
        if y0 != y1:
            odd ^= ((y0 > Y) != (y1 > Y)) & (X < (x1 - x0) * (Y - y0) / (y1 - y0) + x0)
    target[j0:j1, i0:i1] |= odd


grass = np.zeros((N, N), bool)
for p in city["parks"]:
    mask(move(p), grass)
grass &= edge > 1.5


def spread(m, steps):
    out = m.copy()
    for _ in range(steps):
        g = out.copy()
        g[1:] |= out[:-1]
        g[:-1] |= out[1:]
        g[:, 1:] |= out[:, :-1]
        g[:, :-1] |= out[:, 1:]
        out = g
    return out


def cell(p):
    return min(max(int((HALF - p[1]) / CELL), 0), N - 1), min(max(int((p[0] + HALF) / CELL), 0), N - 1)


def on_square(p, margin):
    """La grande place, devant la cathedrale : rien de haut dessus."""
    d = (p[0] - origin[0], p[1] - origin[1])
    u, v = d[0] * ux + d[1] * uy, -d[0] * uy + d[1] * ux
    return 0 < u < 260 + margin and abs(v) < 85 + margin


# --- Gratte-ciel : un quartier d'affaires, la ou il y a de la place ---
KINDS = [("torsade", 186, 23), ("voile", 162, 27), ("obus", 148, 22), ("gradins", 172, 24), ("lame", 136, 24),
         ("sablier", 124, 22), ("torsade", 118, 18), ("lame", 108, 20), ("gradins", 98, 19), ("obus", 92, 17)]
GLASS = [(0.42, 0.56, 0.70), (0.55, 0.60, 0.62), (0.40, 0.62, 0.62), (0.70, 0.58, 0.42), (0.36, 0.46, 0.64), (0.62, 0.64, 0.68)]
towers = []
for k, (kind, height, radius) in enumerate(KINDS):
    best = None
    for _ in range(900):
        a, d = rng.uniform(0, 2 * math.pi), math.sqrt(rng.random()) * 210
        p = (240 + d * math.cos(a), 300 + d * math.sin(a) * 0.9)
        clear = edge[cell(p)]
        if in_cathedral(p, 60) or on_square(p, radius + 12) or any(math.dist(p, t[0]) < radius + t[3] + 24 for t in towers):
            continue
        room = min([math.inf] + [edge[cell((p[0] + (radius + 4) * math.cos(s), p[1] + (radius + 4) * math.sin(s)))] for s in np.linspace(0, 6.28, 12)])
        score = min(clear - radius * 0.2, room)
        if best is None or score > best[0]:
            best = (score, p)
    if best:
        towers.append((best[1], kind, height, radius, rng.uniform(0, 3), GLASS[k % len(GLASS)]))
buildings = [b for b in buildings if not any(
    math.dist(q, t[0]) < t[3] + 9 for t in towers for q in b["outline"] + [middle(b["outline"])])]
for b in buildings:
    mask(b["outline"], built)
for t in towers:
    mask(circle(*t[0], t[3] + 1, 20), built)
mask([frame(-93, -55), frame(83, -55), frame(83, 55), frame(-93, 55)], built)
keepout = spread(built, 3)

# --- Secteurs ---
base, detail = {}, {}


def sector(p):
    return (int(math.floor((p[0] + HALF) / SECTOR)), int(math.floor((p[1] + HALF) / SECTOR)))


def get(store, p):
    return store.setdefault(sector(p), Mesh())


solid, thin = Solid(), Solid()
WALLS = [(0.80, 0.56, 0.30), (0.84, 0.68, 0.44), (0.72, 0.40, 0.26), (0.86, 0.78, 0.62), (0.66, 0.54, 0.42),
         (0.78, 0.50, 0.36), (0.70, 0.66, 0.58), (0.62, 0.32, 0.24), (0.82, 0.74, 0.52)]
for b in buildings:
    m = middle(b["outline"])
    mesh, extra = get(base, m), get(detail, m)
    h = b["height"]
    tint = (0.92, 0.84, 0.72) if b["landmark"] else WALLS[int(rng.integers(len(WALLS)))]
    shade = float(rng.uniform(0.88, 1.06))
    tint = tuple(min(c * shade, 1.0) for c in tint)
    tall = h > 42
    band = 4.2 if h > 7 else 0.0
    for ring in [b["outline"]] + b["holes"]:
        run = 0.0
        for p, q in zip(ring, ring[1:] + ring[:1]):
            w = math.dist(p, q)
            # Nombre entier de travees, pour ne pas couper les fenetres aux angles.
            bays = max(1, round(w / 2.7))
            s0, s1 = run, run + bays * 2.7
            run = s1
            wall = "curtain" if tall and not b["landmark"] else "facade" if w > 1.6 else "plaster"
            levels = [(0.0, 0.48), (min(band, h) or min(4.2, h), 0.95), (h, 1.0)]
            for (h0, k0), (h1, k1) in zip(levels, levels[1:]):
                if h1 - h0 < 0.05:
                    continue
                uv = [(s0, -h0), (s1, -h0), (s1, -h1), (s0, -h1)] if wall != "plaster" else None
                mesh.face([(*p, h0), (*q, h0), (*q, h1), (*p, h1)], wall, tint, uv, [k0, k0, k1, k1])
            if h > 7 and w > 3.0 and ring is b["outline"] and not tall:  # corniche
                nx, ny = (q[1] - p[1]) / w * 0.45, -(q[0] - p[0]) / w * 0.45
                p2, q2 = (p[0] + nx, p[1] + ny), (q[0] + nx, q[1] + ny)
                c = (0.80, 0.72, 0.60)
                extra.face([(*p2, h - 0.35), (*q2, h - 0.35), (*q2, h + 0.05), (*p2, h + 0.05)], "trim", c)
                extra.face([(*p2, h + 0.05), (*q2, h + 0.05), (*q, h + 0.05), (*p, h + 0.05)], "trim", c)
                extra.face([(*p, h - 0.35), (*q, h - 0.35), (*q2, h - 0.35), (*p2, h - 0.35)], "trim", c, sky=0.5)
        solid.ring(ring, -1, h)
    loops = [b["outline"]] + b["holes"]
    flat = [q for ring in loops for q in ring]
    top, color = ("roof", (0.70, 0.60, 0.54)) if h < 24 and not b["landmark"] else ("trim", (0.42, 0.40, 0.38))
    for tri in tessellate_polygon([[Vector((q[0], q[1], 0)) for q in ring] for ring in loops]):
        t = [(*flat[i], h) for i in tri]
        if np.cross(np.subtract(t[1], t[0]), np.subtract(t[2], t[0]))[2] < 0:
            t = t[::-1]
        mesh.face(t, top, color)
        solid.face(t)
    if not b["landmark"] and area(b["outline"]) > 150 and not b["holes"]:  # cheminees et edicules
        for _ in range(int(rng.integers(1, 4))):
            p = (m[0] + rng.uniform(-3, 3), m[1] + rng.uniform(-3, 3))
            if built[cell(p)]:
                extra.box(local(*p, 1, 0), -0.7, 0.7, -0.5, 0.5, h, h + float(rng.uniform(1.2, 3.0)), "stone")

monument = Mesh()
block = Solid()
cathedral(monument, block, 0.0, 0.0, ux, uy)
monument.p = [(p[0] * GRAND + origin[0], p[1] * GRAND, p[2] * GRAND - origin[1]) for p in monument.p]
first = len(solid.p)
solid.p += [(p[0] * GRAND + origin[0], p[1] * GRAND, p[2] * GRAND - origin[1]) for p in block.p]
solid.index += [first + i for i in block.index]
skyline = [Mesh() for _ in towers]
for mesh, (p, kind, height, radius, turn, tint) in zip(skyline, towers):
    tower(mesh, solid, p[0], p[1], kind, height, radius, turn, tint)

# --- Autoroutes en hauteur ---
for hw in city["highways"]:
    p = move(hw["points"])
    w, top = hw["width"] / 2, hw["height"]
    since = 0.0
    for i in range(len(p) - 1):
        a, b = p[i], p[i + 1]
        if not (near(a) or near(b)) or math.dist(a, b) < 0.1:
            continue

        def normal(k):
            s, e = p[max(k - 1, 0)], p[min(k + 1, len(p) - 1)]
            d = math.dist(s, e)
            return (-(e[1] - s[1]) / d, (e[0] - s[0]) / d)

        na, nb = normal(i), normal(i + 1)
        mesh = get(base, a)

        def q(side, h, end):
            c, n = (a, na) if end == 0 else (b, nb)
            return (c[0] + n[0] * side, c[1] + n[1] * side, h)

        grey = (0.74, 0.72, 0.70)
        deck = [q(-w, top, 0), q(-w, top, 1), q(w, top, 1), q(w, top, 0)]
        mesh.face(deck, "asphalt", (0.75, 0.75, 0.78))
        solid.face(deck)
        mesh.face([q(w, top - 1.6, 0), q(w, top - 1.6, 1), q(-w, top - 1.6, 1), q(-w, top - 1.6, 0)], "trim", grey, sky=0.45)
        for s in (-1, 1):
            out, inn = s * w, s * (w - 0.35)
            f1 = [q(out, top - 1.6, 0), q(out, top - 1.6, 1), q(out, top + 1.0, 1), q(out, top + 1.0, 0)]
            f2 = [q(inn, top, 0), q(inn, top + 1.0, 0), q(inn, top + 1.0, 1), q(inn, top, 1)]
            f3 = [q(inn, top + 1.0, 0), q(out, top + 1.0, 0), q(out, top + 1.0, 1), q(inn, top + 1.0, 1)]
            for f in (f1, f2, f3):
                mesh.face(f if s < 0 else f[::-1], "trim", grey)
            solid.face(f1)
            solid.face(f2)
        line = [q(-0.1, top + 0.02, 0), q(-0.1, top + 0.02, 1), q(0.1, top + 0.02, 1), q(0.1, top + 0.02, 0)]
        mesh.face(line, "trim", (0.95, 0.93, 0.85))
        since += math.dist(a, b)
        if since > 30:
            since = 0.0
            for s in (-0.55, 0.55):
                c = (a[0] + na[0] * w * s, a[1] + na[1] * w * s)
                if edge[cell(c)] > 0.8 and not built[cell(c)]:
                    mesh.prism(circle(*c, 1.0, 10), 0, top - 1.6, "trim", grey, cap=False)
                    solid.ring(circle(*c, 1.0, 8), 0, top - 1.6)
            f = local(a[0], a[1], na[0], na[1])
            mesh.box(f, -w * 0.8, w * 0.8, -0.8, 0.8, top - 2.6, top - 1.6, "trim", grey, bottom=True)

# --- Garnir : arbres, lampadaires, bancs ---
counts = {"arbres": 0, "lampadaires": 0, "bancs": 0}
taken = set()


def free(p, road=0.9):
    c = cell(p)
    key = (int(p[0] // 4), int(p[1] // 4))
    if not near(p, -4) or keepout[c] or edge[c] < road or key in taken:
        return False
    taken.add(key)
    return True


for r in roads:
    avenue = r["kind"] in ("primary", "secondary", "tertiary")
    walk = r["kind"] == "pedestrian"
    if not avenue and not walk and r["width"] < 8:
        continue
    travelled, next_lamp, next_tree = 0.0, 6.0, 11.0
    for a, b in zip(r["points"], r["points"][1:]):
        length = math.dist(a, b)
        if length < 0.1:
            continue
        dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        for target, step, kind in ((next_lamp, 26.0, "lamp"), (next_tree, 11.0 if avenue else 17.0, "tree")):
            while target < travelled + length:
                t = target - travelled
                for s in (-1, 1):
                    if kind == "lamp" and (int(target / step) % 2 == 0) != (s > 0):
                        continue
                    off = (r["width"] / 2 + (1.3 if not walk else -0.8)) * s
                    p = (a[0] + dx * t - dy * off, a[1] + dy * t + dx * off)
                    if not free(p, 0.9):
                        continue
                    mesh = get(detail, p)
                    if kind == "lamp":
                        lamp(mesh, p[0], p[1], dy * s, -dx * s)
                        thin.ring(circle(*p, 0.16, 4), 0, 4)
                        counts["lampadaires"] += 1
                    elif avenue or rng.random() < 0.35:
                        tree(mesh, p[0], p[1], float(rng.uniform(0.85, 1.35)), rng)
                        thin.ring(circle(*p, 0.22, 4), 0, 4)
                        counts["arbres"] += 1
                        if rng.random() < 0.18:
                            e = (p[0] + dx * 2.2, p[1] + dy * 2.2)
                            if free(e, 0.9):
                                bench(get(detail, e), e[0], e[1], dx * s, dy * s)
                                counts["bancs"] += 1
                target += step
            if kind == "lamp":
                next_lamp = target
            else:
                next_tree = target
        travelled += length
park = np.argwhere(grass & ~keepout)
for j, i in park[rng.choice(len(park), min(420, len(park) // 60), replace=False)] if len(park) else []:
    p = (float(gx[i]), float(gy[j]))
    if free(p, 2.0):
        tree(get(detail, p), p[0], p[1], float(rng.uniform(1.0, 1.9)), rng)
        thin.ring(circle(*p, 0.25, 4), 0, 4)
        counts["arbres"] += 1
for u in np.arange(-80, 84, 16):  # autour de la cathedrale
    for v in (-62, 62):
        p = frame(u, v)
        if free(p):
            lamp(get(detail, p), p[0], p[1], -uy if v < 0 else uy, ux if v < 0 else -ux)
            counts["lampadaires"] += 1
for u in (92, 104, 116, 128, 140):  # la grande place
    for v in np.arange(-48, 49, 16):
        p = frame(u, v)
        if abs(v) > 20 and free(p):
            tree(get(detail, p), p[0], p[1], 1.3, rng)
            thin.ring(circle(*p, 0.25, 4), 0, 4)
            counts["arbres"] += 1

def fountain(x, y):
    m = get(base, (x, y))
    stone = (0.95, 0.90, 0.82)
    for r0, r1, h0, h1 in ((9.0, 9.0, 0.0, 0.5), (8.4, 8.4, 0.5, 0.95)):
        m.prism(circle(x, y, r0, 24), h0, h1, "stone", stone, taper=r1 / r0)
    m.prism(circle(x, y, 7.8, 24), 0.95, 0.97, "glass", (0.5, 0.8, 0.9))
    m.prism(circle(x, y, 1.5, 10), 0.9, 4.0, "trim", stone, taper=0.7)
    m.prism(circle(x, y, 1.0, 14), 3.6, 4.2, "trim", stone, taper=3.4)
    m.prism(circle(x, y, 0.8, 10), 4.2, 6.6, "trim", stone, taper=0.7)
    m.prism(circle(x, y, 0.6, 12), 6.4, 6.9, "trim", stone, taper=2.9)
    m.prism(circle(x, y, 0.55, 8), 6.9, 11.5, "trim", stone, taper=0.25)
    m.prism(circle(x, y, 0.5, 6), 11.4, 12.6, "trim", (1.0, 0.72, 0.22), taper=0.2)
    solid.ring(circle(x, y, 8.7, 16), 0, 0.95, True)
    solid.ring(circle(x, y, 1.6, 8), 0, 11)


def cafe(x, y, cloth):
    m = get(detail, (x, y))
    m.prism(circle(x, y, 0.04, 5), 0, 2.5, "metal", cap=False)
    ring = circle(x, y, 1.6, 8)
    for a, b in zip(ring, ring[1:] + ring[:1]):
        m.face([(*a, 2.15), (*b, 2.15), (x, y, 2.75)], "plaster", cloth)
        m.face([(*b, 2.14), (*a, 2.14), (x, y, 2.72)], "plaster", cloth, sky=0.5)
    m.prism(circle(x, y, 0.45, 8), 0.70, 0.75, "wood")
    for k in range(3):
        c = circle(x, y, 0.95, 3, 0.4)[k]
        f = local(*c, 1, 0)
        m.box(f, -0.2, 0.2, -0.2, 0.2, 0.40, 0.45, "wood", (0.7, 0.5, 0.4), bottom=True)
        m.box(f, -0.03, 0.03, -0.2, 0.2, 0.0, 0.40, "metal")
    thin.ring(circle(x, y, 0.5, 5), 0, 1)
    counts["terrasses"] = counts.get("terrasses", 0) + 1


fountain(*frame(112, 0))
for j, i in (walls := np.argwhere(spread(built, 6) & ~spread(built, 4) & (edge > 4.0) & ~grass))[
        rng.choice(len(walls), min(1500, len(walls)), replace=False)]:
    p = (float(gx[i]), float(gy[j]))
    if counts.get("terrasses", 0) < 190 and math.hypot(p[0] - origin[0], p[1] - origin[1]) < 360 and free(p, 3.5) \
            and not in_cathedral(p, 6):
        dye = [(0.62, 0.10, 0.08), (0.90, 0.84, 0.70), (0.12, 0.30, 0.18), (0.85, 0.55, 0.15)][int(p[0] // 30 + p[1] // 30) % 4]
        cafe(p[0], p[1], dye)

# --- Sol ---
floor = Mesh()
for i in range(-2, 2):
    for j in range(-2, 2):
        x0, y0, s = i * HALF, j * HALF, HALF
        floor.face([(x0, y0, 0), (x0 + s, y0, 0), (x0 + s, y0 + s, 0), (x0, y0 + s, 0)], "ground")

# --- Trajet de mesure : des rues qui font le tour de la cathedrale ---
graph = {}
for r in roads:
    for a, b in zip(r["points"], r["points"][1:]):
        if near(a, -60) and near(b, -60) and not in_cathedral(a, 2) and not in_cathedral(b, 2):
            ka, kb = (round(a[0], 1), round(a[1], 1)), (round(b[0], 1), round(b[1], 1))
            graph.setdefault(ka, {})[kb] = graph.setdefault(kb, {})[ka] = math.dist(a, b)
seen, group = set(), []
for k in graph:
    if k in seen:
        continue
    stack, part = [k], []
    seen.add(k)
    while stack:
        c = stack.pop()
        part.append(c)
        for o in graph[c]:
            if o not in seen:
                seen.add(o)
                stack.append(o)
    group = max(group, part, key=len)


def closest(p):
    return min(group, key=lambda k: math.dist(k, p))


def route(a, b):
    best, back, queue = {a: 0.0}, {}, [(0.0, a)]
    while queue:
        d, c = heapq.heappop(queue)
        if c == b:
            break
        for o, w in graph[c].items():
            if d + w < best.get(o, math.inf):
                best[o] = d + w
                back[o] = c
                heapq.heappush(queue, (d + w, o))
    out = [b]
    while out[-1] != a:
        out.append(back[out[-1]])
    return out[::-1]


start = frame(150, 0)
stops = [closest(p) for p in (start, (150, 160), (300, 300), (60, 330), (-250, 220), (-300, -180), (-20, -260), (260, -120), start)]
trail = []
for a, b in zip(stops, stops[1:]):
    if a != b:
        trail += route(a, b)[:-1]
path = [trail[0]]
for p in trail[1:]:
    if math.dist(p, path[-1]) > 6:
        path.append(p)

# --- Ecriture ---
OUT.mkdir(parents=True, exist_ok=True)
for old in list(OUT.glob("*.mdl")) + list(OUT.glob("*.col")) + list(OUT.glob("*.gnd")):
    old.unlink()
models, total = [], {"base": 0, "detail": 0, "monuments": 0}
for label, store, reach in (("base", base, 620), ("detail", detail, 150)):
    for (i, j), mesh in sorted(store.items()):
        name = f"{label}_{i}_{j}.mdl"
        count = mesh.write(OUT / name)
        if count:
            total[label] += count
            models.append({"file": f"centro/{name}", "position": [0, 0, 0], "range": reach})
for name, mesh in [("cathedrale", monument)] + [(f"tour_{k}", m) for k, m in enumerate(skyline)] + [("sol", floor)]:
    total["monuments"] += mesh.write(OUT / f"{name}.mdl")
    models.append({"file": f"centro/{name}.mdl", "position": [0, 0, 0], "range": 0})
write_solids(OUT / "centro.col", [solid, thin])
image = np.stack([np.clip((edge + 8) / 16, 0, 1), np.clip(centre / 8, 0, 1), dash, np.clip(grass, 0, 1)], -1)
g = image[..., 3]
for _ in range(2):  # bord d'herbe adouci
    g = (g + np.roll(g, 1, 0) + np.roll(g, -1, 0) + np.roll(g, 1, 1) + np.roll(g, -1, 1)) / 5
image[..., 3] = g
with open(OUT / "centro.gnd", "wb") as out:
    out.write(struct.pack("<4sIIf", b"MILG", 1, N, HALF))
    out.write(np.round(image * 255).astype(np.uint8).tobytes())
spawn = frame(150, 6)
facing = math.atan2(-ux, uy)  # regarde la cathedrale : (x, z) = (-ux, uy)
level = {"spawn": [round(float(spawn[0]), 2), 0.2, round(float(-spawn[1]), 2)], "spawn_yaw": round(float(facing), 3),
         "path": [[round(p[0], 1), 0, round(-p[1], 1)] for p in path], "collision": "models/centro/centro.col", "ground": "models/centro/centro.gnd",
         "boxes": [], "models": models, "crates": []}
(ROOT / "assets" / "levels" / "centro.json").write_text(json.dumps(level, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")
size = sum(f.stat().st_size for f in OUT.iterdir())
print("CENTRO", len(buildings), "batiments", len(towers), "tours", counts, total, "triangles", len(solid.index) // 3, "collisions",
      len(path), "points de trajet", size // 1024, "Ko")
