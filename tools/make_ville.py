"""Fabrique toute la ville en maquette 3D a partir de data/ville.json.

Usage : blender -b --factory-startup -P tools/make_ville.py
Ecrit assets/models/ville/ (hors de GitHub : se refabrique) et assets/levels/ville.json.
Repere de travail : metres, centre du monde sur la cathedrale, y vers le nord.
"""
import heapq
import json
import math
import pathlib
import shutil
import struct
import sys
import time

import numpy as np
from mathutils import Vector
from mathutils.geometry import tessellate_polygon

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
import details  # noqa: E402
import lieux  # noqa: E402
import streetprops  # noqa: E402
import vehicules  # noqa: E402
from citymesh import Mesh, Solid, cathedral, circle, local, tower, write_solids  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "models" / "ville"
CX, CY = -445.0, -257.0  # la cathedrale dans le plan d'origine
X0, Y0, SPAN = -3840.0, -4224.0, 9216  # carte carree, 1 m par case
SECTOR, TILE = 128, 512
WATER = -2.2
rng = np.random.default_rng(8)
city = json.loads((ROOT / "data" / "ville.json").read_text(encoding="utf-8"))
K = city["echelle"]  # agrandissement du plan (tools/agrandir.py)
clock = time.time()


def step(text):
    print(f"[{time.time() - clock:6.1f} s] {text}", flush=True)


def move(points):
    return [(p[0], p[1]) for p in points]  # deja centre et a l'echelle


def middle(p):
    return (sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p))


def area(p):
    return 0.5 * sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1]))


def clean(p):
    out = [q for q, r in zip(p, p[-1:] + p[:-1]) if math.dist(q, r) > 0.35]
    return out if len(out) > 2 else []


# --- Forme du monde (memes formules que make_city.py, en coordonnees d'origine) ---
SEA = math.radians(-24)


def coast(x, y):
    x, y = x / K + CX, y / K + CY
    along = -x * math.sin(SEA) + y * math.cos(SEA)
    out = x * math.cos(SEA) + y * math.sin(SEA)
    line = 1620 + 130 * np.sin(along / 310 + 0.4) + 70 * np.sin(along / 137 + 2.0) + 35 * np.sin(along / 61)
    return (out - (line - 330 * np.exp(-((along + 520) / 260) ** 2))) * K


def limit(x, y):
    """Distance a la limite de la ville, negative dedans."""
    x, y = x / K + CX, y / K + CY
    t = np.arctan2(y, x)
    d = np.arctan2(np.sin(t - 2.45), np.cos(t - 2.45))
    r = 2130 + 170 * np.sin(2 * t + 1.1) + 110 * np.sin(3 * t + 0.3) + 60 * np.sin(7 * t) + 820 * np.exp(-(d / 0.55) ** 2)
    return (np.hypot(x, y) - r) * K


def altitude(x, y):
    x, y = x / K + CX, y / K + CY
    h = 0.0
    for cx, cy, r, top in ((-1980, 1680, 520, 120), (-2280, 1150, 430, 85), (-1480, 2180, 420, 70), (-1650, 1250, 330, 35)):
        h = h + top * np.exp(-(((x - cx) ** 2 + (y - cy) ** 2) / (r * r)))
    return np.maximum(h - 0.6, 0.0)  # la ville reste parfaitement plate


roads = [{**r, "points": move(r["points"])} for r in city["roads"] if r["level"] >= 0]
buildings = []
for b in city["buildings"]:
    outline = clean(move(b["outline"]))
    if outline:
        buildings.append({"outline": outline if area(outline) > 0 else outline[::-1],
                          "holes": [h if area(h) < 0 else h[::-1] for h in (clean(move(q)) for q in b["holes"]) if h],
                          "height": b["height"], "landmark": b["landmark"]})
main = max((b for b in buildings if b["landmark"] and math.hypot(*middle(b["outline"])) < 300), key=lambda b: area(b["outline"]))
buildings.remove(main)
pts = np.array(main["outline"])
origin = pts.mean(0)
ux, uy = np.linalg.eigh(np.cov((pts - origin).T))[1][:, 1]
if ux < 0:
    ux, uy = -ux, -uy
GRAND = 1.7
plain = local(origin[0], origin[1], ux, uy)


def frame(u, v):
    return plain(u * GRAND, v * GRAND)


def church_uv(p):
    d = (p[0] - origin[0], p[1] - origin[1])
    return (d[0] * ux + d[1] * uy) / GRAND, (-d[0] * uy + d[1] * ux) / GRAND


def in_cathedral(p, margin):
    u, v = church_uv(p)
    return -93 - margin < u < 83 + margin and abs(v) < 55 + margin


def on_square(p, margin):
    u, v = church_uv(p)
    return 0 < u * GRAND < 260 + margin and abs(v * GRAND) < 85 + margin


buildings = [b for b in buildings if not any(in_cathedral(q, 8) for q in b["outline"])]

# --- Cartes : distance aux rues, a l'eau, batiments, herbe ---
edge = np.full((SPAN, SPAN), 8.0, np.float32)
centre = np.full((SPAN, SPAN), 8.0, np.float32)
dash = np.zeros((SPAN, SPAN), np.float32)
foot = np.full((SPAN, SPAN), 8.0, np.float32)
gx = (X0 + np.arange(SPAN) + 0.5).astype(np.float32)
gy = (Y0 + SPAN - np.arange(SPAN) - 0.5).astype(np.float32)


def window(x0, x1, y0, y1):
    return (max(int(x0 - X0) - 1, 0), min(int(x1 - X0) + 2, SPAN),
            max(int(Y0 + SPAN - y1) - 1, 0), min(int(Y0 + SPAN - y0) + 2, SPAN))


def cell(p):
    return (min(max(int(Y0 + SPAN - p[1]), 0), SPAN - 1), min(max(int(p[0] - X0), 0), SPAN - 1))


def stamp(points, half, target, reach=9.0, lines=False):
    run = 0.0
    for a, b in zip(points, points[1:]):
        length = math.dist(a, b)
        if length < 0.01:
            continue
        m = half + reach
        i0, i1, j0, j1 = window(min(a[0], b[0]) - m, max(a[0], b[0]) + m, min(a[1], b[1]) - m, max(a[1], b[1]) + m)
        if i1 > i0 and j1 > j0:
            X, Y = gx[i0:i1][None, :], gy[j0:j1][:, None]
            t = np.clip(((X - a[0]) * (b[0] - a[0]) + (Y - a[1]) * (b[1] - a[1])) / length ** 2, 0, 1)
            d = np.hypot(X - a[0] - t * (b[0] - a[0]), Y - a[1] - t * (b[1] - a[1]))
            view = target[j0:j1, i0:i1]
            np.minimum(view, d - half, out=view)
            if lines:
                c, k = centre[j0:j1, i0:i1], dash[j0:j1, i0:i1]
                near = d < c
                k[near] = np.abs(((run + t * length) / 8.0 % 1.0) * 2 - 1)[near]
                np.minimum(c, d, out=c)
        run += length


for r in roads:
    if r["kind"] == "pedestrian":
        stamp(r["points"], r["width"] / 2, foot)
    else:
        stamp(r["points"], r["width"] / 2, edge, lines=r["width"] >= 8)
step("rues")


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


# Eau : negatif dans l'eau. Les quais et l'ile remblaient la mer.
water = np.empty((SPAN, SPAN), np.float32)
land_fill = np.zeros((SPAN, SPAN), bool)
for q in [move(p) for p in city["quays"]] + [move(city["island"])]:
    mask(q, land_fill)
for k in range(0, SPAN, 512):
    X, Y = gx[None, :], gy[k:k + 512][:, None]
    water[k:k + 512] = np.clip(-coast(X, Y), -8, 8)
fill_edge = np.full((SPAN, SPAN), 8.0, np.float32)  # distance au bord des quais
for q in [move(p) for p in city["quays"]] + [move(city["island"])]:
    stamp(q + [q[0]], 0.0, fill_edge, 8.0)
water = np.maximum(water, np.where(land_fill, fill_edge, -fill_edge))
for c in city["canals"]:
    p = move(c)
    near = np.full((SPAN, SPAN), 8.0, np.float32) if False else None
    del near
canal = np.full((SPAN, SPAN), 8.0, np.float32)
for c in city["canals"]:
    stamp(move(c), 8.0 * K, canal)
water = np.minimum(water, canal)
# L'eau qu'on voit : pas sous les rues, qui deviennent des ponts.
shown = np.maximum(water, 0.3 - np.minimum(edge, foot))
step("eau")

built = np.zeros((SPAN, SPAN), bool)
yards = np.zeros((SPAN, SPAN), bool)  # cours interieures
grass = np.zeros((SPAN, SPAN), bool)
for p in city["parks"]:
    mask(move(p), grass)
for k in range(0, SPAN, 512):
    X, Y = gx[None, :], gy[k:k + 512][:, None]
    grass[k:k + 512] |= (limit(X, Y) > 0) & (coast(X, Y) < -14)
grass &= ~land_fill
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


# --- Autoroutes : profil en hauteur ---
def along(points):
    out = [0.0]
    for a, b in zip(points, points[1:]):
        out.append(out[-1] + math.dist(a, b))
    return np.array(out)


highways = []
for hw in city["highways"]:
    p = move(hw["points"])
    s = along(p)
    h = np.full(len(p), hw["height"], float)
    if hw["name"] == "ponte del porto":
        h = 9 + (32 - 9) * np.clip(s / 420, 0, 1) ** 2 * (3 - 2 * np.clip(s / 420, 0, 1))
        k = np.clip((s[-1] - s) / 520, 0, 1)
        h = np.minimum(h, 1.2 + (32 - 1.2) * k * k * (3 - 2 * k))
    highways.append({**hw, "points": p, "along": s, "h": h})
for i, hw in enumerate(highways):  # les bouts libres redescendent au sol
    if hw["name"] in ("ponte del porto", "anello esterno") or math.dist(hw["points"][0], hw["points"][-1]) < 1:
        continue
    for end in (0, -1):
        tip = hw["points"][end]
        if min(min(math.dist(tip, q) for q in o["points"]) for o in highways if o is not hw) > 40:
            k = np.clip(np.abs(hw["along"] - hw["along"][end]) / 260, 0, 1)
            hw["h"] = np.minimum(hw["h"], 1.2 + (hw["height"] - 1.2) * k * k * (3 - 2 * k))
for i, a in enumerate(highways):  # deux autoroutes au meme niveau : la seconde passe au-dessus
    for b in highways[:i]:
        B = np.array(b["points"])
        done = []
        for k, p in enumerate(a["points"]):
            j = int(np.argmin(np.hypot(B[:, 0] - p[0], B[:, 1] - p[1])))
            if math.dist(p, b["points"][j]) < 18 and abs(a["h"][k] - b["h"][j]) < 7 and all(abs(a["along"][k] - q) > 200 for q in done) \
                    and 60 < a["along"][k] < a["along"][-1] - 60:
                done.append(a["along"][k])
        for q in done:
            a["h"] = a["h"] + 8.5 * np.exp(-((a["along"] - q) / 110) ** 2)


def deck_height(p):
    best = (1e9, 0.0)
    for hw in highways:
        P = np.array(hw["points"])
        d = np.hypot(P[:, 0] - p[0], P[:, 1] - p[1])
        j = int(np.argmin(d))
        if d[j] < best[0]:
            best = (d[j], hw["h"][j])
    return best


decks = [(hw["points"], hw["h"], hw["width"]) for hw in highways]
for r in city["ramps"]:
    p = move(r["points"])
    d0, h0 = deck_height(p[0])
    d1, h1 = deck_height(p[-1])
    if r["to"] == 0.0 or d1 > 25:
        h1 = 0.05
    if d0 > 25:
        h0 = 0.05
    k = along(p) / max(along(p)[-1], 1)
    decks.append((p, h0 + (h1 - h0) * k * k * (3 - 2 * k), 7.0))

# --- Gratte-ciel ---
KINDS = [("torsade", 186, 23), ("voile", 162, 27), ("obus", 148, 22), ("gradins", 172, 24), ("lame", 136, 24),
         ("sablier", 124, 22), ("torsade", 118, 18), ("lame", 108, 20), ("gradins", 98, 19), ("obus", 92, 17)]
GLASS = [(0.42, 0.56, 0.70), (0.55, 0.60, 0.62), (0.40, 0.62, 0.62), (0.70, 0.58, 0.42), (0.36, 0.46, 0.64), (0.62, 0.64, 0.68)]
lanes = np.full((SPAN, SPAN), 8.0, np.float32)
for p, _, w in decks:
    stamp(p, w / 2, lanes)
towers = []


def cluster(cx, cy, reach, kinds):
    for kind, height, radius in kinds:
        best = None
        for _ in range(900):
            a, d = rng.uniform(0, 2 * math.pi), math.sqrt(rng.random()) * reach
            p = (cx + d * math.cos(a), cy + d * math.sin(a) * 0.9)
            if in_cathedral(p, 60) or on_square(p, radius + 12) or any(math.dist(p, t[0]) < radius + t[3] + 24 for t in towers):
                continue
            ring = [cell((p[0] + (radius + 4) * math.cos(s), p[1] + (radius + 4) * math.sin(s))) for s in np.linspace(0, 6.28, 12)]
            if min(water[c] for c in ring) < 2 or min(lanes[c] for c in ring) < 4:
                continue
            score = min(min(edge[c] for c in ring), edge[cell(p)] - radius * 0.2)
            if best is None or score > best[0]:
                best = (score, p)
        if best:
            towers.append((best[1], kind, height, radius, rng.uniform(0, 3), GLASS[len(towers) % len(GLASS)]))


cluster(240 * K, 300 * K, 210 * K, KINDS)
cluster(1500 * K, 420 * K, 190 * K, [("voile", 128, 22), ("torsade", 140, 20), ("lame", 112, 20), ("obus", 96, 17)])  # front de mer
cluster(-600 * K, -900 * K, 170 * K, [("gradins", 116, 20), ("sablier", 104, 19), ("lame", 92, 18)])
buildings = [b for b in buildings if not any(
    math.dist(q, t[0]) < t[3] + 9 for t in towers for q in b["outline"] + [middle(b["outline"])])]
buildings = [b for b in buildings if min(water[cell(q)] for q in b["outline"]) > 0.5 or land_fill[cell(middle(b["outline"]))]]
# --- Terrains des lieux du jeu : le long d'une rue, les immeubles genants disparaissent ---
lots, lot_mask = {}, np.zeros((SPAN, SPAN), bool)
early = np.zeros((SPAN, SPAN), bool)
for b in buildings:
    mask(b["outline"], early)
for name, (title, wide, deep, goal, reach) in lieux.LOTS.items():
    best = None
    goal, reach = (goal[0] * K, goal[1] * K), reach * K
    for r in roads:
        if r["kind"] not in ("residential", "tertiary", "unclassified", "secondary", "living_street") or r["level"] != 0:
            continue
        for a, b in zip(r["points"], r["points"][1:]):
            length = math.dist(a, b)
            m = middle([a, b])
            if length < 14 or math.dist(m, goal) > reach:
                continue
            dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
            for s in (-1, 1):
                for t in np.arange(min(8, length / 2), length - min(8, length / 2) + 1, 9.0):
                    # la rue est du cote y negatif du lieu : son axe y part de la rue
                    vx, vy = -dy * s, dx * s
                    ox, oy = vy, -vx
                    gap = r["width"] / 2 + 3.4
                    c = (a[0] + dx * t + vx * (gap + deep / 2), a[1] + dy * t + vy * (gap + deep / 2))
                    rect = [(c[0] + ox * p_ * wide / 2 + vx * q_ * deep / 2, c[1] + oy * p_ * wide / 2 + vy * q_ * deep / 2)
                            for p_ in np.linspace(-1, 1, 9) for q_ in np.linspace(-1, 1, 9)]
                    cells = [cell(q) for q in rect]
                    if any(edge[k] < 1.2 or foot[k] < 0.8 or water[k] < 2.5 or lanes[k] < 3 or lot_mask[k] for k in cells):
                        continue
                    if any(in_cathedral(q, 10) or on_square(q, 6) for q in rect[::10]) or any(math.dist(c, q[0]) < q[3] + max(wide, deep) * 0.75 + 4 for q in towers):
                        continue
                    heights = [float(altitude(*q)) for q in rect[::4]]
                    slope = max(heights) - min(heights)
                    if slope > (5.0 if name == "villa_colline" else 0.3) or (name == "villa_colline" and min(heights) < 14):
                        continue
                    score = math.dist(c, goal) + 1.2 * sum(bool(early[k]) for k in cells) + 30 * slope + (0 if edge[cell(c)] > 5 else 40)
                    if best is None or score < best[0]:
                        best = (score, c, (ox, oy), max(heights))
    if best is None:
        step(f"LIEU {name} : aucun terrain")
        continue
    _, c, (ox, oy), top = best
    f_ = local(c[0], c[1], ox, oy)
    area_ = [f_(-wide / 2 - 1, -deep / 2 - 1), f_(wide / 2 + 1, -deep / 2 - 1), f_(wide / 2 + 1, deep / 2 + 1), f_(-wide / 2 - 1, deep / 2 + 1)]
    mask(area_, lot_mask)
    lots[name] = (f_, top, title, wide, deep, c, (ox, oy))
    inside_ = lambda q: abs((q[0] - c[0]) * ox + (q[1] - c[1]) * oy) < wide / 2 + 1.5 and abs((q[0] - c[0]) * -oy + (q[1] - c[1]) * ox) < deep / 2 + 1.5
    before = len(buildings)
    kept = []
    for b in buildings:
        ring_ = [(p_[0] + (q_[0] - p_[0]) * k / 6, p_[1] + (q_[1] - p_[1]) * k / 6) for p_, q_ in zip(b["outline"], b["outline"][1:] + b["outline"][:1]) for k in range(6)]
        alone = np.zeros(1)
        if any(inside_(q) for q in ring_):
            continue
        # le terrain tout entier dans un grand immeuble
        odd = False
        for (x0, y0), (x1, y1) in zip(b["outline"], b["outline"][1:] + b["outline"][:1]):
            if (y0 > c[1]) != (y1 > c[1]) and c[0] < (x1 - x0) * (c[1] - y0) / (y1 - y0) + x0:
                odd = not odd
        if odd:
            continue
        kept.append(b)
    buildings = kept
    step(f"LIEU {name} en {c[0]:.0f} {c[1]:.0f}, altitude {top:.1f}, {before - len(buildings)} immeubles retires")
for b in buildings:
    mask(b["outline"], built)
    for h in b["holes"]:
        mask(h, yards)
for t in towers:
    mask(circle(*t[0], t[3] + 1, 20), built)
mask([frame(-93, -55), frame(83, -55), frame(83, 55), frame(-93, 55)], built)
built &= ~yards
# Un trottoir devant chaque facade, meme quand la rue passe trop pres d'un immeuble.
wall = np.full((SPAN, SPAN), 8.0, np.float32)
axis = np.full((SPAN, SPAN), 8.0, np.float32)
for b in buildings:
    stamp(b["outline"] + [b["outline"][0]], 0.0, wall, 4.0)
for r in roads:
    if r["kind"] != "pedestrian":
        stamp(r["points"], 0.0, axis, 6.0)
edge = np.maximum(edge, np.minimum(1.9 - wall, axis - 2.7))
del wall, axis
keepout = spread(built, 2) | lot_mask


def noise(size, seed):
    """Bruit doux sur toute la carte, de 0 a 1."""
    n = SPAN // size + 2
    g = np.random.default_rng(seed).random((n, n), np.float32)
    t = (np.arange(SPAN) % size / size).astype(np.float32)
    t = t * t * (3 - 2 * t)
    k = np.arange(SPAN) // size
    rows = g[k][:, :] * (1 - t)[:, None] + g[k + 1][:, :] * t[:, None]
    return rows[:, k] * (1 - t)[None] + rows[:, k + 1] * t[None]


# Les terrains nus deviennent des jardins, et les cours aussi.
bare = ~spread(built, 3) & (edge > 6.0) & (foot > 2.5) & (shown > 4) & ~land_fill & (lanes > 3)
bare &= noise(56, 5) > 0.36
for k in range(0, SPAN, 512):
    bare[k:k + 512] &= limit(gx[None, :], gy[k:k + 512][:, None]) < 0
square_mask = np.zeros((SPAN, SPAN), bool)
mask([plain(0, -97), plain(272, -97), plain(272, 97), plain(0, 97)], square_mask)
mask([frame(-106, -68), frame(96, -68), frame(96, 68), frame(-106, 68)], square_mask)
bare &= ~square_mask
grass |= bare | (yards & ~spread(built, 1))
grass &= ~lot_mask
step(f"{len(buildings)} batiments, {len(towers)} tours")

# --- Immeubles ---
base, detail, solids, thins = {}, {}, {}, {}


def get(store, p, kind=Mesh):
    return store.setdefault((int((p[0] - X0) // SECTOR), int((p[1] - Y0) // SECTOR)), kind())


WALLS = [(0.80, 0.56, 0.30), (0.84, 0.68, 0.44), (0.72, 0.40, 0.26), (0.86, 0.78, 0.62), (0.66, 0.54, 0.42),
         (0.78, 0.50, 0.36), (0.70, 0.66, 0.58), (0.62, 0.32, 0.24), (0.82, 0.74, 0.52)]
FACADE = []  # (objet, point, angle, hauteur absolue)
deco = np.random.default_rng(12)


def contains(poly, p):
    odd = False
    for (x0, y0), (x1, y1) in zip(poly, poly[1:] + poly[:1]):
        if (y0 > p[1]) != (y1 > p[1]) and p[0] < (x1 - x0) * (p[1] - y0) / (y1 - y0) + x0:
            odd = not odd
    return odd


for b in buildings:
    m = middle(b["outline"])
    mesh, extra, solid = get(base, m), get(detail, m), get(solids, m, Solid)
    feet = [float(altitude(*q)) for q in b["outline"]]
    ground, high = min(feet), max(feet)
    h = b["height"] + high
    tint = (0.92, 0.84, 0.72) if b["landmark"] else WALLS[int(rng.integers(len(WALLS)))]
    shade = float(rng.uniform(0.88, 1.06))
    tint = tuple(min(c * shade, 1.0) for c in tint)
    tall = b["height"] > 42
    quay = land_fill[cell(m)]
    style, shops = deco.random(), deco.random() < 0.62
    storeys = int((b["height"] - 4.6) / 3.4)
    for ring in [b["outline"]] + b["holes"]:
        run = 0.0
        for p, q in zip(ring, ring[1:] + ring[:1]):
            w = math.dist(p, q)
            bays = max(1, round(w / 2.7))
            s0, s1 = run, run + bays * 2.7
            run = s1
            wall = "plaster" if quay else "curtain" if tall and not b["landmark"] else "facade" if w > 1.6 else "plaster"
            if wall == "facade" and ring is b["outline"] and w > 2.6 and not b["landmark"]:
                out = ((q[1] - p[1]) / w, -(q[0] - p[0]) / w)
                centre_ = ((p[0] + q[0]) / 2 + out[0] * 2.5, (p[1] + q[1]) / 2 + out[1] * 2.5)
                if not built[cell(centre_)]:
                    turn = math.atan2(out[1], out[0])
                    for k in range(bays):
                        t = (k + 0.5) / bays
                        c = (p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t)
                        dice = deco.random()
                        if shops and b["height"] > 7:
                            if dice < 0.24:
                                FACADE.append((f"store_{int(style * 30) % 3}", c, turn, high + 3.62))
                            elif dice < 0.30:
                                FACADE.append((f"enseigne_{int(dice * 1000) % 3}", c, turn, high + 3.25))
                            elif dice < 0.303:
                                FACADE.append(("croix", c, turn, high + 3.3))
                        if style < 0.42 and storeys > 0 and bays > 1:
                            for fl in range(storeys):
                                if (k + fl * (style < 0.2)) % 2 == 0 and deco.random() < 0.5:
                                    FACADE.append((f"balcon_{int(deco.integers(3))}" if deco.random() < 0.55 else "balcon_nu", c, turn, high + 4.2 + 3.4 * fl + 0.72))
                        elif storeys > 0 and deco.random() < 0.07:
                            FACADE.append(("clim", c, turn, high + 4.2 + 3.4 * int(deco.integers(storeys)) + 0.05))
            # uv comptees depuis le haut du terrain, pour que la boutique soit au niveau de la rue
            rows = [(ground, 0.48), (min(high + 4.2, h), 0.95), (h, 1.0)]
            for (h0, k0), (h1, k1) in zip(rows, rows[1:]):
                if h1 - h0 < 0.05:
                    continue
                uv = [(s0, high - h0), (s1, high - h0), (s1, high - h1), (s0, high - h1)] if wall in ("facade", "curtain") else None
                color = (0.75, 0.42, 0.34) if quay else tint
                mesh.face([(*p, h0), (*q, h0), (*q, h1), (*p, h1)], wall, color, uv, [k0, k0, k1, k1])
            if b["height"] > 9 and w > 5.0 and ring is b["outline"] and not tall and not quay:
                nx, ny = (q[1] - p[1]) / w * 0.45, -(q[0] - p[0]) / w * 0.45
                p2, q2 = (p[0] + nx, p[1] + ny), (q[0] + nx, q[1] + ny)
                c = (0.80, 0.72, 0.60)
                extra.face([(*p2, h - 0.35), (*q2, h - 0.35), (*q2, h + 0.05), (*p2, h + 0.05)], "trim", c)
                extra.face([(*p2, h + 0.05), (*q2, h + 0.05), (*q, h + 0.05), (*p, h + 0.05)], "trim", c)
        solid.ring(ring, ground - 1, h)
    if area(b["outline"]) > 70 and not quay and not b["landmark"] and b["height"] < 42:  # vie sur les toits
        xs, ys = [v[0] for v in b["outline"]], [v[1] for v in b["outline"]]
        garden = style > 0.90
        for _ in range(12 if garden else int(deco.integers(1, 5))):
            c = (deco.uniform(min(xs), max(xs)), deco.uniform(min(ys), max(ys)))
            if contains(b["outline"], c) and not any(contains(v, c) for v in b["holes"]):
                dice = deco.random()
                name = (f"buisson_{int(dice * 100) % 3}" if dice < 0.45 else "pot" if dice < 0.75 else f"jardiniere_{int(dice * 100) % 3}") if garden \
                    else "cheminee" if dice < 0.5 else "antenne" if dice < 0.82 else "parabole"
                FACADE.append((name, c, dice * 6.28, h))
    loops = [b["outline"]] + b["holes"]
    flat = [q for ring in loops for q in ring]
    top, color = ("concrete", (0.62, 0.59, 0.55))
    if b["height"] < 24 and not b["landmark"] and not quay:
        top, color = ("slates", (0.50, 0.48, 0.47)) if style > 0.72 else ("roof", (0.70, 0.60, 0.54))
    for tri in tessellate_polygon([[Vector((q[0], q[1], 0)) for q in ring] for ring in loops]):
        t = [(*flat[i], h) for i in tri]
        if np.cross(np.subtract(t[1], t[0]), np.subtract(t[2], t[0]))[2] < 0:
            t = t[::-1]
        mesh.face(t, top, color)
        solid.face(t)
step("immeubles")

# --- Les lieux du jeu ---
places = {name: lieux.build(name, lot[0], lot[1]) for name, lot in lots.items()}
for name, place in places.items():
    wide, deep = lots[name][3], lots[name][4]
    for x0, y0, x1, y1 in place.gardens:
        mask([place.f(x0, y0), place.f(x1, y0), place.f(x1, y1), place.f(x0, y1)], grass)
    for k in range(0, len(place.solid.index), 3):
        tri = [place.solid.p[i] for i in place.solid.index[k:k + 3]]
        tri = [(q[0], -q[2], q[1]) for q in tri]
        get(solids, middle(tri), Solid).face(tri)
step("lieux " + ", ".join(places))

monument, block = Mesh(), Solid()
cathedral(monument, block, 0.0, 0.0, ux, uy)
monument.p = [(p[0] * GRAND + origin[0], p[1] * GRAND, p[2] * GRAND - origin[1]) for p in monument.p]
for i in range(0, len(block.index), 3):  # dans les secteurs, comme le reste
    tri = [block.p[k] for k in block.index[i:i + 3]]
    tri = [(p[0] * GRAND + origin[0], -(p[2] * GRAND - origin[1]), p[1] * GRAND) for p in tri]
    get(solids, middle(tri), Solid).face(tri)
skyline = []
for p, kind, height, radius, turn, tint in towers:
    skyline.append(Mesh())
    tower(skyline[-1], get(solids, p, Solid), p[0], p[1], kind, height, radius, turn, tint)

# --- Autoroutes et bretelles ---
for p, height, width in decks:
    w, since = width / 2, 0.0
    for i in range(len(p) - 1):
        a, b = p[i], p[i + 1]
        if math.dist(a, b) < 0.1:
            continue

        def normal(k):
            s, e = p[max(k - 1, 0)], p[min(k + 1, len(p) - 1)]
            d = math.dist(s, e) or 1.0
            return (-(e[1] - s[1]) / d, (e[0] - s[0]) / d)

        na, nb = normal(i), normal(i + 1)
        ha = height[i] + float(altitude(*a))
        hb = height[i + 1] + float(altitude(*b))
        mesh, solid = get(base, a), get(solids, a, Solid)
        low = min(height[i], height[i + 1])

        def q(side, dh, end):
            c, n, h = (a, na, ha) if end == 0 else (b, nb, hb)
            return (c[0] + n[0] * side, c[1] + n[1] * side, h + dh)

        grey = (0.74, 0.72, 0.70)
        deck = [q(-w, 0, 0), q(-w, 0, 1), q(w, 0, 1), q(w, 0, 0)]
        mesh.face(deck, "asphalt", (0.75, 0.75, 0.78))
        solid.face(deck)
        thick = -1.6 if low > 2.5 else -height[i] - 0.5
        if low > 2.5:
            mesh.face([q(w, thick, 0), q(w, thick, 1), q(-w, thick, 1), q(-w, thick, 0)], "concrete", grey, sky=0.45)
        rail = low > 1.5 or width > 10
        for s in (-1, 1):
            out, inn = s * w, s * (w - 0.3)
            top = 0.95 if rail else 0.0
            f1 = [q(out, thick, 0), q(out, thick, 1), q(out, top, 1), q(out, top, 0)]
            faces = [f1]
            if rail and (width > 10 or i > 1 and i < len(p) - 3):
                faces += [[q(inn, 0, 0), q(inn, top, 0), q(inn, top, 1), q(inn, 0, 1)],
                          [q(inn, top, 0), q(out, top, 0), q(out, top, 1), q(inn, top, 1)]]
            for f in faces:
                mesh.face(f if s < 0 else f[::-1], "concrete", grey)
                solid.face(f)
        if width > 10:
            mesh.face([q(-0.1, 0.02, 0), q(-0.1, 0.02, 1), q(0.1, 0.02, 1), q(0.1, 0.02, 0)], "trim", (0.95, 0.93, 0.85))
        since += math.dist(a, b)
        if since > 30 and low > 4:
            since = 0.0
            for s in ((-0.55, 0.55) if width > 10 else (0.0,)):
                c = (a[0] + na[0] * w * s, a[1] + na[1] * w * s)
                if edge[cell(c)] > 0.8 and not built[cell(c)]:
                    foot_h = WATER - 1 if shown[cell(c)] < 0 else float(altitude(*c)) - 1
                    mesh.prism(circle(*c, 1.0 if width > 10 else 0.6, 8), foot_h, ha - 1.6, "concrete", grey, cap=False)
                    solid.ring(circle(*c, 1.0 if width > 10 else 0.6, 6), foot_h, ha - 1.6)
        if low < 3:  # remblai : les cotes sont pleins
            solid.face([q(-w, thick, 0), q(-w, thick, 1), q(-w, 0, 1), q(-w, 0, 0)])
step("autoroutes")

# --- Quais, rives et parapets : contour de l'eau visible (marches de 4 m) ---
G = 4
field = shown[G // 2::G, G // 2::G]
walls = 0
for j in range(field.shape[0] - 1):
    row = field[j:j + 2]
    for i in np.nonzero((row.min(0)[:-1] < 0) | (row.min(0)[1:] < 0))[0] if row.min() < 0 else ():
        v = (field[j, i], field[j, i + 1], field[j + 1, i + 1], field[j + 1, i])
        if min(v) >= 0 or max(v) < 0:
            continue
        x, y = X0 + G // 2 + 0.5 + i * G, Y0 + SPAN - (G // 2 + 0.5) - j * G
        corner = ((x, y), (x + G, y), (x + G, y - G), (x, y - G))
        cut = []
        for k in range(4):
            a, b = v[k], v[(k + 1) % 4]
            if (a < 0) != (b < 0):
                t = float(a / (a - b))
                p, q = corner[k], corner[(k + 1) % 4]
                cut.append((p[0] + (q[0] - p[0]) * t, p[1] + (q[1] - p[1]) * t))
        for a, b in zip(cut[::2], cut[1::2]):
            if math.dist(a, b) < 0.05:
                continue
            # face tournee vers l'eau
            m = ((a[0] + b[0]) / 2, (a[1] + b[1]) / 2)
            n = (b[1] - a[1], -(b[0] - a[0]))
            d = math.hypot(*n)
            if shown[cell((m[0] + n[0] / d * 2.5, m[1] + n[1] / d * 2.5))] > shown[cell((m[0] - n[0] / d * 2.5, m[1] - n[1] / d * 2.5))]:
                a, b, n = b, a, (-n[0], -n[1])
            mesh = get(base, m)
            stone = (0.80, 0.76, 0.70)
            back = (-n[0] / d * 0.3, -n[1] / d * 0.3)
            a2, b2 = (a[0] + back[0], a[1] + back[1]), (b[0] + back[0], b[1] + back[1])
            mesh.face([(*a, WATER - 1), (*b, WATER - 1), (*b, 0.8), (*a, 0.8)], "stone", stone, sky=[0.5, 0.5, 1, 1])
            mesh.face([(*b2, 0), (*a2, 0), (*a2, 0.8), (*b2, 0.8)], "stone", stone)
            mesh.face([(*a, 0.8), (*b, 0.8), (*b2, 0.8), (*a2, 0.8)], "stone", stone)
            solid = get(solids, m, Solid)
            solid.face([(*b2, -0.5), (*a2, -0.5), (*a2, 1.1), (*b2, 1.1)])
            solid.face([(*a, -0.5), (*b, -0.5), (*b, 1.1), (*a, 1.1)])
            walls += 1
for c in city["canals"]:
    p = move(c)
    for a, b in zip(p, p[1:]):
        d = math.dist(a, b)
        if d < 0.1 or coast(*a) > 60:
            continue
        e = ((b[0] - a[0]) / d * 6, (b[1] - a[1]) / d * 6)  # les bandes se recouvrent dans les virages
        n = (-(b[1] - a[1]) / d * 10, (b[0] - a[0]) / d * 10)
        get(base, a).face([(a[0] - e[0] - n[0], a[1] - e[1] - n[1], WATER), (b[0] + e[0] - n[0], b[1] + e[1] - n[1], WATER),
                           (b[0] + e[0] + n[0], b[1] + e[1] + n[1], WATER), (a[0] - e[0] + n[0], a[1] - e[1] + n[1], WATER)], "water")
step(f"{walls} morceaux de quai")

# --- Passages pietons : regles de ville ---
#  1. un passage relie deux trottoirs, droit, jamais dans le carrefour ;
#  2. un seul par branche, a la premiere place correcte apres le carrefour ;
#  3. surtout la ou il y a du trafic : avenues, et rues qui y debouchent ;
#  4. jamais deux qui se touchent, et de l'espace entre deux passages d'une meme avenue ;
#  5. avec une berne centrale : un passage par chaussee, alignes, et un chemin dalle sur la berne.
life = np.random.default_rng(31)
RANK = {"primary": 4, "secondary": 3, "tertiary": 2}


def rank(kind):
    return RANK.get(kind, 1)


def key_of(p):
    return (round(p[0], 1), round(p[1], 1))


nodes = {}
for r in roads:
    if r["kind"] in ("pedestrian", "service"):
        continue
    for a, b in zip(r["points"], r["points"][1:]):
        if math.dist(a, b) < 0.1:
            continue
        for p, q in ((a, b), (b, a)):
            nodes.setdefault(key_of(p), {})[key_of(q)] = (r["width"], r["kind"])
joints = [p for p, links in nodes.items() if len(links) >= 3]
# Les noeuds proches forment un seul carrefour.
parent = {p: p for p in joints}


def root(p):
    while parent[p] != p:
        parent[p] = parent[parent[p]]
        p = parent[p]
    return p


buckets = {}
for p in joints:
    buckets.setdefault((int(p[0] // 16), int(p[1] // 16)), []).append(p)
for p in joints:
    bx, by = int(p[0] // 16), int(p[1] // 16)
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for q in buckets.get((bx + i, by + j), ()):
                if q != p and math.dist(p, q) < 15:
                    parent[root(p)] = root(q)
clusters = {}
for p in joints:
    clusters.setdefault(root(p), []).append(p)
owner = {p: root(p) for p in joints}
for p in joints:  # pas de ligne d'axe au milieu d'un carrefour
    reach = max(w for w, _ in nodes[p].values()) / 2 + 7
    i0, i1, j0, j1 = window(p[0] - reach, p[0] + reach, p[1] - reach, p[1] + reach)
    if i1 > i0 and j1 > j0:
        X, Y = gx[i0:i1][None, :], gy[j0:j1][:, None]
        centre[j0:j1, i0:i1][np.hypot(X - p[0], Y - p[1]) < reach] = 8.0

crossings, cross_bins = [], {}
HALF_Z = 1.6  # demi-longueur des bandes


def corners(c, u, width, margin):
    v = (-u[1], u[0])
    a, b = HALF_Z + margin, width / 2 + margin
    return [(c[0] + u[0] * x + v[0] * y, c[1] + u[1] * x + v[1] * y) for x, y in ((-a, -b), (a, -b), (a, b), (-a, b))]


def overlap(one, two):
    """Deux rectangles orientes se touchent-ils ? (axes separateurs)"""
    for poly in (one, two):
        for a, b in zip(poly, poly[1:] + poly[:1]):
            n = (b[1] - a[1], a[0] - b[0])
            p = [n[0] * q[0] + n[1] * q[1] for q in one]
            q = [n[0] * k[0] + n[1] * k[1] for k in two]
            if max(p) < min(q) or max(q) < min(p):
                return False
    return True


def close_crossings(c):
    bx, by = int(c[0] // 50), int(c[1] // 50)
    for i in (-2, -1, 0, 1, 2):
        for j in (-2, -1, 0, 1, 2):
            yield from cross_bins.get((bx + i, by + j), ())


def fits(c, u, width):
    """Une chaussee nette sous le passage, un trottoir a chaque bout."""
    v = (-u[1], u[0])
    for x in (-1.9, 0.0, 1.9):
        for s in (-1, 1):
            for y in (width / 2 + 0.9, width / 2 + 1.5):
                q = cell((c[0] + u[0] * x + v[0] * y * s, c[1] + u[1] * x + v[1] * y * s))
                if edge[q] < 0.25 or built[q] or shown[q] < 1.0:
                    return False
        for y in (-0.40, -0.2, 0.0, 0.2, 0.40):
            q = cell((c[0] + u[0] * x + v[0] * y * width, c[1] + u[1] * x + v[1] * y * width))
            if edge[q] > -0.15 or lanes[q] < 0.5:
                return False
    return True


def add_crossing(c, u, width, kind, cluster, light, group=None):
    rect = corners(c, u, width, 1.2)
    for o in close_crossings(c):
        if overlap(rect, corners(o["c"], o["u"], o["width"], 1.2)):
            return None
        same = abs(u[0] * o["u"][0] + u[1] * o["u"][1]) > 0.8
        if same and group is None and o["cluster"] != cluster and math.dist(c, o["c"]) < 38:
            return None
    item = {"c": c, "u": u, "width": width, "kind": kind, "cluster": cluster, "light": light, "group": group}
    crossings.append(item)
    cross_bins.setdefault((int(c[0] // 50), int(c[1] // 50)), []).append(item)
    return item


segments = {}
for r in roads:
    if r["kind"] in ("pedestrian", "service") or r["level"] != 0:
        continue
    for a, b in zip(r["points"], r["points"][1:]):
        n = max(1, int(math.dist(a, b) / 12))
        for k in range(n + 1):
            p = (a[0] + (b[0] - a[0]) * k / n, a[1] + (b[1] - a[1]) * k / n)
            segments.setdefault((int(p[0] // 24), int(p[1] // 24)), {})[(a, b)] = (r["width"], r["kind"])


def carriageway(p, u):
    """La chaussee parallele a u la plus proche de p."""
    best = None
    bx, by = int(p[0] // 24), int(p[1] // 24)
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for (a, b), (w, kind) in segments.get((bx + i, by + j), {}).items():
                d = math.dist(a, b)
                if d < 0.5:
                    continue
                t = ((b[0] - a[0]) / d, (b[1] - a[1]) / d)
                if abs(t[0] * u[0] + t[1] * u[1]) < 0.94:
                    continue
                along_ = min(max((p[0] - a[0]) * t[0] + (p[1] - a[1]) * t[1], 0), d)
                off = math.dist(p, (a[0] + t[0] * along_, a[1] + t[1] * along_))
                if off < w / 2 + 0.5 and (best is None or off < best[0]):
                    best = (off, w, kind, (a[0] + t[0] * along_, a[1] + t[1] * along_))
    return best


medians = []


def second_half(item):
    """Berne centrale : continue le passage, aligne, sur la chaussee d'a cote."""
    for s in (-1, 1):
        c, u, width = item["c"], item["u"], item["width"]
        v = (-u[1] * s, u[0] * s)
        start, reach = width / 2 + 0.6, None
        for k in range(1, 30):
            y = start + 0.5 * k
            if edge[cell((c[0] + v[0] * y, c[1] + v[1] * y))] < -0.4:
                reach = y
                break
            if built[cell((c[0] + v[0] * y, c[1] + v[1] * y))]:
                break
        if reach is None or reach - start < 0.9:
            continue
        found = carriageway((c[0] + v[0] * (reach + 2.0), c[1] + v[1] * (reach + 2.0)), u)
        if not found:
            continue
        _, w, kind, on = found
        y = (on[0] - c[0]) * v[0] + (on[1] - c[1]) * v[1]  # meme ligne de traversee
        other = (c[0] + v[0] * y, c[1] + v[1] * y)
        if y - w / 2 - width / 2 > 14 or not fits(other, u, w):
            continue
        item["group"] = item["group"] or len(crossings) + 1
        made = add_crossing(other, u, w, kind, item["cluster"], item["light"], item["group"])
        if made:
            medians.append([(c[0] + v[0] * a + u[0] * b, c[1] + v[1] * a + u[1] * b)
                            for a, b in ((width / 2, -2.0), (y - w / 2, -2.0), (y - w / 2, 2.0), (width / 2, 2.0))])


def arms_of(group):
    inside_ = set(group)
    for p in group:
        for q, (w, kind) in nodes[p].items():
            if q in inside_:
                continue
            line, seen_ = [p, q], {p, q}
            total_ = math.dist(p, q)
            while total_ < 32 and line[-1] not in owner:
                onward = [k for k in nodes[line[-1]] if k not in seen_]
                if len(onward) != 1:
                    break
                total_ += math.dist(line[-1], onward[0])
                line.append(onward[0])
                seen_.add(onward[0])
            yield line, total_, w, kind


def on_line(line, t):
    for a, b in zip(line, line[1:]):
        d = math.dist(a, b)
        if t <= d:
            return (a[0] + (b[0] - a[0]) * t / d, a[1] + (b[1] - a[1]) * t / d), ((b[0] - a[0]) / d, (b[1] - a[1]) / d)
        t -= d
    return None


def place_arm(line, total_, w, kind, cluster, light):
    for t in np.arange(3.0, min(22.0, total_ - 2.0), 0.5):
        spot = on_line(line, float(t))
        if spot and fits(spot[0], spot[1], w):
            made = add_crossing(spot[0], spot[1], w, kind, cluster, light)
            if made and rank(kind) >= 2:
                second_half(made)
            return made
    return None


order = sorted(clusters.items(), key=lambda kv: -max(rank(k) for p in kv[1] for _, k in nodes[p].values()))
for cluster, group in order:
    arms = [a for a in arms_of(group) if a[1] > 9 and a[2] >= 6]
    if len(arms) < 3:
        continue
    top = max(rank(a[3]) for a in arms)
    big = [a for a in arms if rank(a[3]) == top]
    small = [a for a in arms if rank(a[3]) < top]
    light = top >= 3 and len(big) >= 2
    if top == 1:  # deux petites rues : parfois un seul passage
        if len(arms) >= 4 and life.random() < 0.35:
            for a in sorted(arms, key=lambda v: -v[2]):
                if place_arm(*a, cluster, False):
                    break
        continue
    if len(big) >= 3:  # grand carrefour : toutes les branches principales
        for a in big:
            place_arm(*a, cluster, light)
    else:  # petite rue qui debouche sur une avenue : un seul passage en travers de l'avenue
        for a in sorted(big, key=lambda v: -v[1]):
            if place_arm(*a, cluster, light and top >= 4):
                break
    for a in small:  # et un pour longer l'avenue sans descendre du trottoir n'importe ou
        if rank(a[3]) >= 2 or a[2] >= 7:
            place_arm(*a, cluster, False)
# Longues avenues sans carrefour : un passage de temps en temps.
middle_count = 0
for r in roads:
    if rank(r["kind"]) < 2 or r["level"] != 0 or r["kind"].endswith("_link"):
        continue
    for a, b in zip(r["points"], r["points"][1:]):
        d = math.dist(a, b)
        for k in range(int(d // 12)):
            t = (k + 0.5) * 12
            u = ((b[0] - a[0]) / d, (b[1] - a[1]) / d)
            c = (a[0] + u[0] * t, a[1] + u[1] * t)
            if any(math.dist(c, o["c"]) < 85 for o in close_crossings(c)) or not fits(c, u, r["width"]):
                continue
            made = add_crossing(c, u, r["width"], r["kind"], ("milieu", middle_count), rank(r["kind"]) >= 4)
            if made:
                middle_count += 1
                second_half(made)

# Place nette : rien sur les trottoirs d'arrivee ni sur la berne, pas de voiture garee a cote.
landing = np.zeros((SPAN, SPAN), bool)
no_parking = spread(lot_mask, 7)
for o in crossings:
    c, u, w = o["c"], o["u"], o["width"]
    v = (-u[1], u[0])
    for s in (-1, 1):
        mask([(c[0] + u[0] * x + v[0] * y * s, c[1] + u[1] * x + v[1] * y * s)
              for x, y in ((-2.4, w / 2 - 0.5), (2.4, w / 2 - 0.5), (2.4, w / 2 + 3.0), (-2.4, w / 2 + 3.0))], landing)
    mask([(c[0] + u[0] * x + v[0] * y, c[1] + u[1] * x + v[1] * y) for x, y in ((-8, -w / 2 - 1), (8, -w / 2 - 1), (8, w / 2 + 1), (-8, w / 2 + 1))], no_parking)
for m in medians:
    mask(m, landing)
grass &= ~landing  # le chemin sur la berne est dalle
# Dessin : bandes de la largeur exacte de la rue, et ligne d'arret.
for o in crossings:
    c, u, w = o["c"], o["u"], o["width"]
    v = (-u[1], u[0])
    mesh = get(detail, c)

    def stripe(x0, x1, y0, y1):
        q = [(c[0] + u[0] * x + v[0] * y, c[1] + u[1] * x + v[1] * y) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]
        mesh.face([(*p, float(altitude(*p)) + 0.03) for p in q], "trim", (0.72, 0.70, 0.66))

    n = max(3, int((w - 0.6) / 1.0))
    pitch = (w - 0.5) / n
    for k in range(n):
        y = -w / 2 + 0.25 + k * pitch
        stripe(-HALF_Z, HALF_Z, y, y + pitch * 0.5)
    if rank(o["kind"]) >= 2:  # ligne d'arret, du cote d'ou viennent les voitures (circulation a droite)
        if o["group"]:
            stripe(HALF_Z + 1.2, HALF_Z + 1.55, -w / 2 + 0.4, w / 2 - 0.4)
        else:
            stripe(HALF_Z + 1.2, HALF_Z + 1.55, 0.2, w / 2 - 0.4)
            stripe(-HALF_Z - 1.55, -HALF_Z - 1.2, -w / 2 + 0.4, -0.2)
bad = sum(overlap(corners(a["c"], a["u"], a["width"], 0.3), corners(b["c"], b["u"], b["width"], 0.3))
          for a in crossings for b in close_crossings(a["c"]) if b is not a)
assert bad == 0, f"{bad} passages se chevauchent"
assert all(fits(o["c"], o["u"], o["width"]) for o in crossings), "un passage ne relie pas deux trottoirs"
step(f"{len(crossings)} passages pietons, dont {middle_count} en milieu d'avenue et {len(medians)} bernes centrales ; {len(clusters)} carrefours ; aucun chevauchement")

served = {}
for o in crossings:
    served.setdefault(o["cluster"], []).append(o)
for level_ in (4, 3, 2, 1):
    group_ = [c for c, g in clusters.items() if max(rank(k) for p in g for _, k in nodes[p].values()) == level_]
    print("  rang", level_, ":", len(group_), "carrefours,", sum(c in served for c in group_), "avec passage", flush=True)


def plan(path, cx, cy, size=220, zoom=4):
    """Vue du dessus de controle."""
    import zlib
    n = size * zoom
    xs = cx + (np.arange(n) / n - 0.5) * size
    ys = cy + (0.5 - np.arange(n) / n) * size
    jj = np.clip((Y0 + SPAN - ys).astype(int), 0, SPAN - 1)
    ii = np.clip((xs - X0).astype(int), 0, SPAN - 1)
    e = edge[np.ix_(jj, ii)]
    img = np.full((n, n, 3), (205, 192, 170), np.uint8)
    img[grass[np.ix_(jj, ii)]] = (120, 160, 90)
    img[e < 0] = (88, 88, 94)
    img[shown[np.ix_(jj, ii)] < 0] = (90, 140, 180)
    img[built[np.ix_(jj, ii)]] = (170, 110, 80)
    X, Y = np.meshgrid(xs, ys)
    for m in medians:
        q = np.array(m)
        if abs(q[0, 0] - cx) < size and abs(q[0, 1] - cy) < size:
            c = q.mean(0)
            img[(np.hypot(X - c[0], Y - c[1]) < 1.6)] = (240, 160, 60)
    for o in crossings:
        c, u, w = o["c"], o["u"], o["width"]
        if abs(c[0] - cx) > size or abs(c[1] - cy) > size:
            continue
        a = (X - c[0]) * u[0] + (Y - c[1]) * u[1]
        b = -(X - c[0]) * u[1] + (Y - c[1]) * u[0]
        img[(np.abs(a) < HALF_Z) & (np.abs(b) < w / 2) & ((b % 1.0) < 0.5)] = (255, 255, 255)
    raw = np.concatenate([np.zeros((n, 1), np.uint8), img.reshape(n, -1)], 1).tobytes()

    def chunk(k, v):
        return struct.pack(">I", len(v)) + k + v + struct.pack(">I", zlib.crc32(k + v))
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", n, n, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


(ROOT / "build").mkdir(exist_ok=True)
plan(ROOT / "build" / "passages_1.png", -168, -352)
if medians:
    best_ = max(medians, key=lambda m: sum(math.dist(m[0], n[0]) < 90 for n in medians))
    print("  berne", best_[0], flush=True)
    plan(ROOT / "build" / "passages_2.png", *best_[0])
wide = [o for o in crossings if o["kind"] == "primary"]
plan(ROOT / "build" / "passages_3.png", *(wide or crossings)[0]["c"])

# --- Objets repetes ---
PROPS = streetprops.build()
placed = {name: [] for name in PROPS}
taken = set()
walkway = np.zeros((SPAN, SPAN), bool)  # l'axe des rues reste degage : Luca et les passants y marchent
for r in roads:
    if r["level"] == 0:
        for a, b in zip(r["points"], r["points"][1:]):
            n = math.dist(a, b)
            if n > 0.1:
                vx, vy = -(b[1] - a[1]) / n * 1.7, (b[0] - a[0]) / n * 1.7
                mask([(a[0] + vx, a[1] + vy), (b[0] + vx, b[1] + vy), (b[0] - vx, b[1] - vy), (a[0] - vx, a[1] - vy)], walkway)


def put(name, p, yaw=0.0, scale=1.0, height=0.0, trunk=0.0):
    z = float(altitude(*p)) + height
    placed[name].append((p[0], z, -p[1], yaw, scale))
    if trunk:
        get(thins, p, Solid).ring(circle(*p, trunk, 4), z - 0.5, z + 4)


def put_at(name, p, yaw, z):
    placed[name].append((p[0], z, -p[1], yaw, 1.0))


for item in FACADE:
    put_at(*item)
for name, place in places.items():
    _, _, _, _, _, _, (ox, oy) = lots[name]
    for prop, x, y, z, yaw in place.props:
        q = place.at(x, y, z)
        placed[prop].append((q[0], q[2], -q[1], yaw + math.atan2(oy, ox), 1.0))


def free(p, road=0.9):
    c = cell(p)
    key = (int(p[0] // 4), int(p[1] // 4))
    if keepout[c] or landing[c] or edge[c] < road or shown[c] < 1.5 or key in taken or lanes[c] < 2 or walkway[c]:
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
        for kind in ("lamp", "tree"):
            target = next_lamp if kind == "lamp" else next_tree
            gap = 28.0 if kind == "lamp" else 9.0 if avenue else 13.0
            while target < travelled + length:
                t = target - travelled
                for s in (-1, 1):
                    if kind == "lamp" and (int(target / gap) % 2 == 0) != (s > 0):
                        continue
                    off = (r["width"] / 2 + (1.8 if not walk else -0.8)) * s
                    p = (a[0] + dx * t - dy * off, a[1] + dy * t + dx * off)
                    if not free(p):
                        continue
                    if kind == "lamp":
                        put("lampe", p, math.atan2(-dx * s, dy * s), trunk=0.16)
                    elif avenue or rng.random() < 0.42:
                        put(f"arbre_{int(rng.integers(4))}", p, rng.uniform(0, 6.28), rng.uniform(0.85, 1.35), trunk=0.22)
                        if rng.random() < 0.15:
                            e = (p[0] + dx * 2.2, p[1] + dy * 2.2)
                            if free(e):
                                put("banc", e, math.atan2(dy * s, dx * s))
                target += gap
            if kind == "lamp":
                next_lamp = target
            else:
                next_tree = target
        travelled += length
inside = np.zeros((SPAN, SPAN), bool)
for k in range(0, SPAN, 512):
    inside[k:k + 512] = limit(gx[None, :], gy[k:k + 512][:, None]) < 420
wood = np.argwhere(grass[::3, ::3] & inside[::3, ::3] & ~keepout[::3, ::3] & (shown[::3, ::3] > 3)) * 3
for j, i in wood[rng.choice(len(wood), min(16000, len(wood)), replace=False)]:
    p = (float(gx[i]), float(gy[j]))
    if free(p, 2.0):
        name = "cypres" if rng.random() < 0.16 else f"arbre_{int(rng.integers(4))}"
        put(name, p, rng.uniform(0, 6.28), rng.uniform(0.8, 1.7), trunk=0.25)
for u in np.arange(-80, 84, 16):
    for v in (-62, 62):
        if free(frame(u, v)):
            put("lampe", frame(u, v), math.atan2(ux if v < 0 else -ux, -uy if v < 0 else uy), trunk=0.16)
for u in (92, 104, 116, 128, 140):
    for v in np.arange(-48, 49, 16):
        if abs(v) > 20 and free(frame(u, v)):
            put(f"arbre_{int(rng.integers(4))}", frame(u, v), 0, 1.3, trunk=0.25)
for q in city["quays"]:  # conteneurs du port
    poly = move(q)
    m = middle(poly)
    if abs(area(poly)) < 20000:
        continue
    d = (poly[3][0] - poly[0][0], poly[3][1] - poly[0][1])
    n = math.hypot(*d)
    d = (d[0] / n, d[1] / n)
    for u in np.arange(-n / 2, n / 2, 7.0):
        for v in (-30, -26, 26, 30):
            p = (m[0] + d[0] * u - d[1] * v, m[1] + d[1] * u + d[0] * v)
            c = cell(p)
            if land_fill[c] and not keepout[c] and fill_edge[c] > 5 and lanes[c] > 3 and rng.random() < 0.75:
                yaw = math.atan2(d[1], d[0])
                for level in range(int(rng.integers(1, 4))):
                    put(f"conteneur_{int(rng.integers(4))}", p, yaw, height=2.6 * level)
                get(solids, p, Solid).ring([local(*p, *d)(a, b) for a, b in ((-3, -1.2), (3, -1.2), (3, 1.2), (-3, 1.2))], 0, 2.6 * (level + 1), True)
cafes = 0
border = np.argwhere(spread(built, 6) & ~spread(built, 4) & (edge > 4.0) & ~grass & (shown > 3))
for j, i in border[rng.choice(len(border), min(30000, len(border)), replace=False)]:
    p = (float(gx[i]), float(gy[j]))
    far = math.hypot(p[0] - origin[0], p[1] - origin[1])
    if cafes < 2400 and (far < 520 or canal[j, i] < 8 or rng.random() < 0.22) and not in_cathedral(p, 6) and free(p, 3.5):
        turn = rng.uniform(0, 6.28)
        put(f"terrasse_{int(p[0] // 30 + p[1] // 30) % 4}", p, turn, trunk=0.4)
        for seat in circle(p[0], p[1], 0.95, 3, 0.4 + turn):
            if rng.random() < 0.6:
                put(f"assis_{int(rng.integers(8))}", seat, math.atan2(p[1] - seat[1], p[0] - seat[0]))
        cafes += 1

# --- Vie de rue : voitures garees, passages, mobilier, gens ---
for o in crossings:
    c, u, w = o["c"], o["u"], o["width"]
    v = (-u[1], u[0])
    for s in (-1, 1):  # deux bornes de chaque cote, hors du chemin
        for x in (-2.7, 2.7):
            e = (c[0] + u[0] * x + v[0] * (w / 2 + 0.55) * s, c[1] + u[1] * x + v[1] * (w / 2 + 0.55) * s)
            if edge[cell(e)] > 0.1 and not built[cell(e)]:
                put("borne", e)
    if o["light"]:
        for s in (-1, 1):
            e = (c[0] + u[0] * 2.9 * s + v[0] * (w / 2 + 0.9) * s, c[1] + u[1] * 2.9 * s + v[1] * (w / 2 + 0.9) * s)
            if edge[cell(e)] > 0.1 and not built[cell(e)]:
                put("feu", e, math.atan2(u[1] * s, u[0] * s))

PARKED = [(n, v.get("rare", 1.0), n in vehicules.TRUCKS) for n, v in list(vehicules.CARS.items()) + list(vehicules.TRUCKS.items()) if v.get("rare", 1.0) > 0]
PARKED_W = np.array([p_[1] * (0.12 if p_[2] else 1.0) for p_ in PARKED])
PARKED_W /= PARKED_W.sum()
CAR_SIZE = {n: ((v["tail"] + v["nose"]) / 2, v["width"] / 2) for n, v in vehicules.CARS.items()}
CAR_SIZE.update({n: (v["box"][0] / 2 + 1.3, 1.25) for n, v in vehicules.TRUCKS.items()})
count = 0
CAR_BOX = {v["id"]: (v["low"], v["high"]) for v in json.load(open(ROOT / "assets" / "models" / "vehicules" / "vehicules.json", encoding="utf-8"))["vehicles"]}
standing = {}


def touches(name, p, turn):
    """Vrai si la place est prise par une autre voiture garee ; sinon, la reserve."""
    low, high = CAR_BOX[name]
    ux, uy = math.cos(turn), math.sin(turn)
    mid = (low[0] + high[0]) / 2
    me = (p[0] + ux * mid, p[1] + uy * mid, ux, uy, (high[0] - low[0]) / 2 + 0.25, (high[2] - low[2]) / 2 + 0.15)
    key = (int(me[0] // 16), int(me[1] // 16))
    for i in (-1, 0, 1):
        for j in (-1, 0, 1):
            for o in standing.get((key[0] + i, key[1] + j), ()):
                for ax, ay in ((ux, uy), (-uy, ux), (o[2], o[3]), (-o[3], o[2])):
                    reach = sum(c[4] * abs(c[2] * ax + c[3] * ay) + c[5] * abs(-c[3] * ax + c[2] * ay) for c in (me, o))
                    if abs((o[0] - me[0]) * ax + (o[1] - me[1]) * ay) > reach:
                        break
                else:
                    return True
    standing.setdefault(key, []).append(me)
    return False


for r in roads:
    if r["kind"] not in ("residential", "unclassified", "tertiary", "secondary") or r["width"] < 8 or r["level"] != 0:
        continue
    fill = 0.50 + 0.42 * life.random()
    pos = life.uniform(2, 6)
    travelled = 0.0
    for a, b in zip(r["points"], r["points"][1:]):
        length = math.dist(a, b)
        if length < 0.1:
            continue
        dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        while pos < travelled + length:
            t = pos - travelled
            pos += 5.7
            for s in (-1, 1):
                roomy = r["width"] >= 11  # assez large : garee sur la chaussee
                off = (r["width"] / 2 - (1.2 if roomy else 0.3)) * s  # sinon, deux roues sur le trottoir, a l'italienne : l'IA garde sa voie
                p = (a[0] + dx * t - dy * off, a[1] + dy * t + dx * off)
                if life.random() > fill or not (-1.95 < edge[cell(p)] < -0.55 if roomy else -1.0 < edge[cell(p)] < 0.2) or no_parking[cell(p)] or lanes[cell(p)] < 1 or any(
                        math.dist(p, q) < 11 for i in (-1, 0, 1) for j in (-1, 0, 1)
                        for q in buckets.get((int(p[0] // 16) + i, int(p[1] // 16) + j), ())):
                    continue
                name, _, lorry = PARKED[int(life.choice(len(PARKED), p=PARKED_W))]
                if lorry:
                    if r["width"] < 10 or s < 0:
                        continue
                    pos += 5.5
                turn = math.atan2(dy, dx) + (math.pi if s > 0 else 0)
                if touches(name, p, turn):
                    continue
                put(f"v_{name}", p, turn)  # la collision est faite par le jeu : la voiture peut partir
                count += 1
        travelled += length
step(f"{count} voitures garees")

AVENUE = [("poubelle", 10), ("panneau", 9), ("jardiniere", 12), ("scooters", 10), ("velos", 9), ("banc", 8), ("boite", 3), ("borne_eau", 3),
          ("colonne", 3), ("kiosque", 2), ("fontaine", 2), ("bacs", 4), ("pot", 10)]
STREET = [("poubelle", 9), ("panneau", 8), ("jardiniere", 8), ("scooters", 16), ("velos", 12), ("bacs", 9), ("pot", 14), ("borne_eau", 3), ("boite", 2), ("bornes", 8)]
WALK = [("jardiniere", 18), ("pot", 14), ("banc", 14), ("velos", 10), ("poubelle", 8), ("fontaine", 3), ("colonne", 3), ("kiosque", 3), ("bornes", 6), ("scooters", 5)]
people = 0
for r in roads:
    if r["kind"] == "service" or r["level"] != 0:
        continue
    walk, avenue = r["kind"] == "pedestrian", r["kind"] in ("primary", "secondary", "tertiary")
    table = WALK if walk else AVENUE if avenue else STREET
    weights = np.array([w for _, w in table], float)
    weights /= weights.sum()
    pos, travelled = 3.0, 0.0
    for a, b in zip(r["points"], r["points"][1:]):
        length = math.dist(a, b)
        if length < 0.1:
            continue
        dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        while pos < travelled + length:
            t = pos - travelled
            pos += 5.6
            for s in (-1, 1):
                off = (r["width"] / 2 + (2.0 if not walk else -0.9)) * s  # les passants marchent a 1,1 m du bord
                p = (a[0] + dx * t - dy * off, a[1] + dy * t + dx * off)
                c = cell(p)
                toward = math.atan2(-dx * s, dy * s)  # vers la chaussee
                central = math.hypot(*p) < 900
                if life.random() < (0.30 if central else 0.16) and people < 9000:
                    more = r["width"] / 2 + life.uniform(1.0, 2.4) if not walk else life.uniform(0, r["width"] / 2)
                    e = (a[0] + dx * t - dy * more * s, a[1] + dy * t + dx * more * s)
                    if not built[cell(e)] and (walk or edge[cell(e)] > 0.5) and shown[cell(e)] > 1.5:
                        for k in range(2 if life.random() < 0.45 else 1):
                            turn = life.uniform(0, 6.28)
                            put(f"passant_{int(life.integers(8))}", (e[0] + 0.75 * k, e[1] + 0.2 * k), math.pi if k else 0.0 if life.random() < 0.5 else turn)
                            people += 1
                if life.random() > 0.60 or not free(p, 0.35):
                    continue
                name = table[int(life.choice(len(table), p=weights))][0]
                if name == "scooters":
                    for k in range(int(life.integers(2, 6))):
                        e = (p[0] + dx * 0.85 * k, p[1] + dy * 0.85 * k)
                        if edge[cell(e)] > 0.2 and not built[cell(e)]:
                            put(f"scooter_{int(life.integers(4))}", e, toward + life.uniform(-0.15, 0.15))
                elif name == "velos":
                    put("arceau", p, toward)
                    for k in (-0.9, 0.0, 0.9):
                        if life.random() < 0.75:
                            put(f"velo_{int(life.integers(3))}", (p[0] + dx * k, p[1] + dy * k), toward + life.uniform(-0.1, 0.1))
                elif name == "bornes":
                    for k in range(4):
                        e = (p[0] + dx * 1.4 * k, p[1] + dy * 1.4 * k)
                        if edge[cell(e)] > 0.1 and not built[cell(e)]:
                            put("borne", e)
                elif name in ("jardiniere", "panneau"):
                    put(f"{name}_{int(life.integers(3))}", p, toward, trunk=0.3 if name == "jardiniere" else 0)
                elif name == "banc":
                    put("banc", p, toward + math.pi / 2)
                else:
                    put(name, p, toward, trunk={"kiosque": 1.5, "colonne": 0.6, "bacs": 0.6}.get(name, 0))
        travelled += length

# Jardins : buissons, haies, fleurs, bancs.
inner = grass & inside & ~keepout & (shown > 2) & (edge > 1.5)
rim = inner & ~(np.roll(inner, 2, 0) & np.roll(inner, -2, 0) & np.roll(inner, 2, 1) & np.roll(inner, -2, 1))
near_town = np.zeros((SPAN, SPAN), bool)
for k in range(0, SPAN, 512):
    near_town[k:k + 512] = limit(gx[None, :], gy[k:k + 512][:, None]) < 0
for spots, amount, choice in ((rim & near_town, 20000, "bord"), (inner & near_town, 16000, "milieu")):
    where = np.argwhere(spots)
    for j, i in where[life.choice(len(where), min(amount, len(where)), replace=False)]:
        p, dice = (float(gx[i]), float(gy[j])), life.random()
        if not free(p, 1.5):
            continue
        if choice == "bord":
            vertical = bool(inner[j, max(i - 3, 0)] != inner[j, min(i + 3, SPAN - 1)])
            name = "haie" if dice < 0.45 else f"buisson_{int(dice * 100) % 3}" if dice < 0.9 else "banc"
            put(name, p, math.pi / 2 if vertical else 0.0, 1.0 if name == "banc" else life.uniform(0.8, 1.3))
        else:
            put(f"buisson_{int(dice * 100) % 3}" if dice < 0.6 else f"fleurs_{int(dice * 100) % 3}", p, dice * 6.28, life.uniform(0.8, 1.6))

# Places vides : petits ilots (arbre, jardinieres, bancs), tous les 11 m, en laissant des passages.
plaza = ~grass & ~spread(built, 6) & (edge > 4.5) & (shown > 4) & ~land_fill & (lanes > 4) & ~square_mask & near_town & ~keepout & ~spread(walkway, 4)
islands = 0
for j in range(20, SPAN - 20, 11):
    for i in range(20, SPAN - 20, 11):
        jj, ii = j + int(life.integers(-2, 3)), i + int(life.integers(-2, 3))
        p = (float(gx[ii]), float(gy[jj]))
        if not plaza[jj, ii] or in_cathedral(p, 8) or life.random() > 0.72 or not free(p, 4.0):
            continue
        dice, turn = life.random(), int(life.integers(4)) * math.pi / 2
        c_, s_ = math.cos(turn), math.sin(turn)
        around = lambda a, b: (p[0] + a * c_ - b * s_, p[1] + a * s_ + b * c_)
        if dice < 0.42:
            put(f"arbre_{int(life.integers(4))}", p, turn, life.uniform(0.9, 1.25), trunk=0.22)
            for b in (-1.5, 1.5):
                if life.random() < 0.7:
                    put("banc", around(0, b), turn + (math.pi / 2 if b < 0 else -math.pi / 2))
        elif dice < 0.64:
            for a in (-1.6, 0, 1.6):
                put(f"jardiniere_{int(life.integers(3))}", around(a, 0), turn, trunk=0.3)
        elif dice < 0.76:
            put(f"etal_{int(life.integers(4))}", p, turn, trunk=0.8)
        elif dice < 0.86:
            put(f"terrasse_{int(life.integers(4))}", p, turn, trunk=0.4)
        elif dice < 0.92:
            put("kiosque" if life.random() < 0.4 else "colonne", p, turn, trunk=0.8)
        else:
            put("banc", around(-0.9, 0), turn)
            put("lampe", around(0.9, 0), turn, trunk=0.16)
            put("poubelle", around(1.7, 0), turn)
        islands += 1
step(f"{islands} ilots de place")

# La grande place : marche, passants, jardinieres, statues.
for u in np.arange(70, 250, 8.0):
    for v in (-70, -62):
        p = plain(u, v)
        if free(p, 1.0):
            put(f"etal_{int(life.integers(4))}", p, math.atan2(uy, ux), trunk=0.8)
for u in np.arange(128, 256, 16.0):  # deux allees plantees, bancs et lampadaires entre les arbres
    for v in (-40, 40):
        p, q = plain(u, v), plain(u + 8, v)
        yaw = math.atan2(uy, ux)
        if free(p, 1.0):
            put(f"arbre_{int(life.integers(4))}", p, life.uniform(0, 6.28), 1.1, trunk=0.22)
        if free(q, 1.0):
            put("banc" if int(u) % 32 else "lampe", q, yaw + (math.pi / 2 if v < 0 else -math.pi / 2))
        e = plain(u + 4, v * 1.25)
        if life.random() < 0.6 and free(e, 1.0):
            put(f"jardiniere_{int(life.integers(3))}", e, yaw, trunk=0.3)
for _ in range(16):
    p = plain(life.uniform(130, 250), life.choice([-1, 1]) * life.uniform(46, 58))
    if free(p, 1.0):
        put(f"terrasse_{int(life.integers(4))}", p, life.uniform(0, 6.28), trunk=0.4)
for _ in range(420):
    p = plain(life.uniform(125, 255), life.uniform(-80, 80))
    if not built[cell(p)] and math.dist(p, frame(112, 0)) > 11 and edge[cell(p)] > 1:
        put(f"passant_{int(life.integers(8))}", p, life.uniform(0, 6.28))
open_ground = np.argwhere(~grass & ~spread(built, 8) & (edge > 10) & (shown > 10) & ~land_fill & (lanes > 8) & ~square_mask & near_town)
for j, i in open_ground[life.choice(len(open_ground), min(260, len(open_ground)), replace=False)] if len(open_ground) else ():
    p = (float(gx[i]), float(gy[j]))
    if free(p, 8) and len(placed["statue"]) < 26 and all(math.dist(p, (q[0], -q[2])) > 70 for q in placed["statue"]):
        put("statue", p, life.uniform(0, 6.28), trunk=2.0)

# Trams : rails, fils, poteaux et rames.
for line in city["rails"]:
    if line["kind"] != "tram":
        continue
    p = move(line["points"])
    run, next_tram, next_pole = 0.0, life.uniform(20, 420), 8.0
    for a, b in zip(p, p[1:]):
        length = math.dist(a, b)
        if length < 0.1 or limit(*a) > 0 or coast(*a) > -5:
            continue
        dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        mesh = get(detail, a)
        za, zb = float(altitude(*a)), float(altitude(*b))
        for o in (-0.72, 0.72):
            l0, l1 = o - 0.06, o + 0.06
            mesh.face([(a[0] - dy * l1, a[1] + dx * l1, za + 0.035), (a[0] - dy * l0, a[1] + dx * l0, za + 0.035),
                       (b[0] - dy * l0, b[1] + dx * l0, zb + 0.035), (b[0] - dy * l1, b[1] + dx * l1, zb + 0.035)], "trim", (0.22, 0.22, 0.23))
        for k in (1, -1):
            w = 0.03 * k
            mesh.face([(a[0] - dy * w, a[1] + dx * w, za + 5.45), (b[0] - dy * w, b[1] + dx * w, zb + 5.45), (b[0] + dy * w, b[1] - dx * w, zb + 5.5), (a[0] + dy * w, a[1] - dx * w, za + 5.5)], "trim", (0.06, 0.06, 0.06))
        while next_tram < run + length:
            t = next_tram - run
            e = (a[0] + dx * t, a[1] + dy * t)
            if length > 24 and lanes[cell(e)] > 4:
                put("tram", e, math.atan2(dy, dx))
                f_ = local(*e, dx, dy)
                get(solids, e, Solid).ring([f_(-9.2, -1.2), f_(9.2, -1.2), f_(9.2, 1.2), f_(-9.2, 1.2)], float(altitude(*e)), float(altitude(*e)) + 3.2, True)
                q = f_(0, -4.2)
                if not built[cell(q)] and edge[cell(q)] > 0.6:
                    put("arret", q, math.atan2(dx, -dy), trunk=0.6)
                next_tram += 520
            else:
                next_tram += 20
        run += length
for c in city["canals"]:
    p = move(c)
    for a, b in zip(p, p[1:]):
        length = math.dist(a, b)
        if length < 2 or coast(*a) > 0:
            continue
        dx, dy = (b[0] - a[0]) / length, (b[1] - a[1]) / length
        if life.random() < 0.22:
            s = -5.2 if life.random() < 0.5 else 5.2
            e = (a[0] - dy * s, a[1] + dx * s)
            if shown[cell(e)] < -1.5:
                put_at(f"bateau_{int(life.integers(2))}", e, math.atan2(dy, dx), WATER - 0.15)
step("vie de rue")
m, (fx, fy) = get(base, frame(112, 0)), frame(112, 0)
stone = (0.95, 0.90, 0.82)
m.prism(circle(fx, fy, 9.0, 24), 0.0, 0.5, "stone", stone)
m.prism(circle(fx, fy, 8.4, 24), 0.5, 0.95, "stone", stone)
m.prism(circle(fx, fy, 7.8, 24), 0.95, 0.97, "glass", (0.5, 0.8, 0.9))
for r, h0, h1, k in ((1.5, 0.9, 4.0, 0.7), (1.0, 3.6, 4.2, 3.4), (0.8, 4.2, 6.6, 0.7), (0.6, 6.4, 6.9, 2.9), (0.55, 6.9, 11.5, 0.25)):
    m.prism(circle(fx, fy, r, 12), h0, h1, "marble", stone, taper=k)
m.prism(circle(fx, fy, 0.5, 6), 11.4, 12.6, "trim", (1.0, 0.72, 0.22), taper=0.2)
get(solids, (fx, fy), Solid).ring(circle(fx, fy, 8.7, 16), 0, 0.95, True)
step("objets " + str({k: len(v) for k, v in placed.items()}))

# --- Sol : une plaque et une carte par carre de 512 m ---
if OUT.exists():
    shutil.rmtree(OUT)
OUT.mkdir(parents=True)
models, collisions = [], []


def record(name, mesh, reach, ground=""):
    if not mesh.index:
        return 0
    count = mesh.write(OUT / f"{name}.mdl")
    p = np.array(mesh.p)
    item = {"file": f"ville/{name}.mdl", "range": reach, "low": [round(float(v), 2) for v in p.min(0)], "high": [round(float(v), 2) for v in p.max(0)]}
    if ground:
        item["ground"] = ground
    models.append(item)
    return count


image = np.empty((SPAN, SPAN, 4), np.uint8)
image[..., 0] = np.round(np.clip((edge + 8) / 16, 0, 1) * 255)
image[..., 1] = np.round(np.clip(centre / 8, 0, 1) * 255)
image[..., 2] = np.round(dash * 255)
soft = grass.astype(np.float32)
soft = (soft + np.roll(soft, 1, 0) + np.roll(soft, -1, 0) + np.roll(soft, 1, 1) + np.roll(soft, -1, 1)) / 5
# Les sous-sols : un trou dans le terrain, cache par la maison.
pits = []
for name, place in places.items():
    f_, _, _, _, _, centre_, (ux_, uy_) = lots[name]
    for x0_, y0_, x1_, y1_ in getattr(place, "cellars", []):
        pits.append((centre_, ux_, uy_, x0_, min(y0_, y1_), x1_, max(y0_, y1_)))
        i0, i1, j0, j1 = window(centre_[0] - 60, centre_[0] + 60, centre_[1] - 60, centre_[1] + 60)
        U = (gx[i0:i1][None, :] - centre_[0]) * ux_ + (gy[j0:j1][:, None] - centre_[1]) * uy_
        V = -(gx[i0:i1][None, :] - centre_[0]) * uy_ + (gy[j0:j1][:, None] - centre_[1]) * ux_
        x0_, y0_, x1_, y1_ = pits[-1][3:]
        inner_ = np.minimum(np.minimum(U - x0_, x1_ - U), np.minimum(V - y0_, y1_ - V))
        shown[j0:j1, i0:i1] = np.minimum(shown[j0:j1, i0:i1], -inner_)


def dug(x, y, margin=0.0):
    for c_, ux_, uy_, x0_, y0_, x1_, y1_ in pits:
        u, v = (x - c_[0]) * ux_ + (y - c_[1]) * uy_, -(x - c_[0]) * uy_ + (y - c_[1]) * ux_
        if x0_ - margin < u < x1_ + margin and y0_ - margin < v < y1_ + margin:
            return True
    return False


# a : 0 eau, 0,5 pave, 1 herbe
image[..., 3] = np.round(np.clip(np.where(shown < 1.0, 0.25 + 0.25 * np.clip(shown, -1, 1), 0.5 + 0.5 * soft), 0, 1) * 255)
tiles = SPAN // TILE
for i in range(tiles):
    for j in range(tiles):
        x0, y0 = X0 + i * TILE, Y0 + j * TILE
        r1, c0 = SPAN - j * TILE, i * TILE
        if not (inside[r1 - TILE:r1, c0:c0 + TILE] & (shown[r1 - TILE:r1, c0:c0 + TILE] > -8)).any():
            continue
        ys = np.clip(np.arange(r1 - TILE - 1, r1 + 1), 0, SPAN - 1)
        xs = np.clip(np.arange(c0 - 1, c0 + TILE + 1), 0, SPAN - 1)
        part = image[np.ix_(ys, xs)]  # un pixel de marge de chaque cote
        name = f"sol_{i}_{j}"
        with open(OUT / f"{name}.gnd", "wb") as out:
            out.write(struct.pack("<4sIIffff", b"MILG", 2, TILE + 2, x0 - 1, -(y0 + TILE) - 1, TILE + 2.0, 0.0))
            out.write(part.tobytes())
        mesh = Mesh()
        hilly = float(altitude(np.linspace(x0, x0 + TILE, 9)[None], np.linspace(y0, y0 + TILE, 9)[:, None]).max()) > 0
        n = 32 if hilly else 1
        s = TILE / n
        floor = None
        for a in range(n):
            for b in range(n):
                q = [(x0 + a * s, y0 + b * s), (x0 + (a + 1) * s, y0 + b * s), (x0 + (a + 1) * s, y0 + (b + 1) * s), (x0 + a * s, y0 + (b + 1) * s)]
                z = [(*k, float(altitude(*k))) for k in q]
                mesh.face(z[:3], "ground")
                mesh.face([z[0], z[2], z[3]], "ground")
                if hilly:
                    get(solids, (q[0][0] + 1, q[0][1] + 1), Solid).face(z[:3])
                    get(solids, (q[0][0] + 1, q[0][1] + 1), Solid).face([z[0], z[2], z[3]])
        if not hilly:
            for a in range(4):
                for b in range(4):
                    k = (x0 + a * SECTOR, y0 + b * SECTOR)
                    if not any(k[0] - 45 < c_[0] < k[0] + SECTOR + 45 and k[1] - 45 < c_[1] < k[1] + SECTOR + 45 for c_, *_ in pits):
                        get(solids, (k[0] + 1, k[1] + 1), Solid).face([(*k, 0), (k[0] + SECTOR, k[1], 0), (k[0] + SECTOR, k[1] + SECTOR, 0), (k[0], k[1] + SECTOR, 0)])
                        continue
                    h_ = 0.5  # autour d'un sous-sol : le terrain par bandes, sauf le trou
                    for row in range(int(SECTOR / h_)):
                        yb = k[1] + row * h_
                        start_ = None
                        for col in range(int(SECTOR / h_) + 1):
                            xb = k[0] + col * h_
                            solid_ = col < int(SECTOR / h_) and not dug(xb + h_ / 2, yb + h_ / 2, -0.05)
                            if solid_ and start_ is None:
                                start_ = xb
                            elif not solid_ and start_ is not None:
                                get(solids, (k[0] + 1, k[1] + 1), Solid).face([(start_, yb, 0), (xb, yb, 0), (xb, yb + h_, 0), (start_, yb + h_, 0)])
                                start_ = None
        record(name, mesh, 900, f"ville/{name}.gnd")
step("sol")

total = {}
for label, store, reach in (("base", base, 900), ("detail", detail, 160)):
    for (i, j), mesh in sorted(store.items()):
        total[label] = total.get(label, 0) + record(f"{label}_{i}_{j}", mesh, reach)
for name, place in places.items():
    total[name] = record(f"lieu_{name}", place.shell, 480) + record(f"dedans_{name}", place.inside, 60)
info = []
for name, place in places.items():
    f_, base_, title, wide, deep, c, (ox, oy) = lots[name]
    world = lambda x, y, z: [round(float(f_(x, y)[0]), 2), round(base_ + z, 2), round(float(-f_(x, y)[1]), 2)]
    info.append({"name": name, "title": title, "center": world(0, 0, 0), "yaw": round(math.atan2(oy, ox), 4), "half": [wide / 2, deep / 2],
                 "points": {k: world(*q) for k, q in place.points.items()},
                 "rooms": [{"name": r["name"], "center": world((r["rect"][0] + r["rect"][2]) / 2, (r["rect"][1] + r["rect"][3]) / 2, r["z"]),
                            "half": [(r["rect"][2] - r["rect"][0]) / 2, (r["rect"][3] - r["rect"][1]) / 2], "height": r["h"]} for r in place.rooms]})
(ROOT / "assets" / "levels" / "lieux.json").write_text(json.dumps({"places": info}, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
total["monuments"] = record("cathedrale", monument, 0) + sum(record(f"tour_{k}", m, 0) for k, m in enumerate(skyline))
# Au loin : la terre en gros carres, et la mer.
far = Mesh()
D = 64
for x in np.arange(X0 - 1024, X0 + SPAN + 1024, D):
    for y in np.arange(Y0 - 1024, Y0 + SPAN + 1024, D):
        if coast(x + D / 2, y + D / 2) < -D * 0.4:
            q = [(x, y), (x + D, y), (x + D, y + D), (x, y + D)]
            far.face([(*k, float(altitude(*k)) - 5.4) for k in q], "earth" if limit(x, y) > 0 else "plaster",
                     (0.16, 0.22, 0.09) if limit(x, y) > 0 else (0.42, 0.36, 0.30))
total["loin"] = record("loin", far, 0)
sea = Mesh()
for x in range(int(-3072 * K), int(6144 * K), 128):  # la mer seulement ; les canaux ont leur eau
    for y in range(int(-5120 * K), int(5120 * K), 128):
        if max(coast(a, b) for a in (x, x + 128) for b in (y, y + 128)) > -40:
            sea.face([(x, y, WATER), (x + 128, y, WATER), (x + 128, y + 128, WATER), (x, y + 128, WATER)], "water")
total["mer"] = record("mer", sea, 0)
# --- Obstacles a pied : une case de 50 cm par bit, pour les passants de l'IA ---
# Demi-longueur (x), demi-largeur (y) et hauteur de chaque objet pose au sol ; hauteur 0 : pas de mur pour Luca.
FEET = {"banc": (0.9, 0.25, 0.9), "scooter": (0.8, 0.2, 1.0), "velo": (0.85, 0.12, 1.0), "poubelle": (0.28, 0.28, 0.95), "bacs": (0.5, 1.4, 1.2),
        "borne": (0.1, 0.1, 0.95), "boite": (0.2, 0.28, 1.35), "borne_eau": (0.15, 0.15, 0.85), "panneau": (0.06, 0.06, 2.6), "haie": (1.6, 0.35, 1.05),
        "buisson": (0.6, 0.6, 0), "jardiniere": (0.3, 0.8, 0.6), "pot": (0.35, 0.35, 0.6), "kiosque": (1.6, 1.6, 0), "colonne": (0.65, 0.65, 0),
        "etal": (1.0, 1.45, 0), "terrasse": (1.15, 1.15, 0), "arret": (0.7, 2.0, 0), "statue": (2.2, 1.8, 0), "fontaine": (0.3, 0.3, 1.4), "feu": (0.1, 0.1, 3.0),
        "lampe": (0.12, 0.12, 0), "arbre": (0.2, 0.2, 0), "cypres": (0.3, 0.3, 0), "conteneur": (3.0, 1.2, 0), "tram": (9.2, 1.2, 0),
        **{f"v_{n}": (a, b, 0) for n, (a, b) in CAR_SIZE.items()}}
HALF, BODY = 0.5, 0.28
WIDE = int(SPAN / HALF)
full = np.repeat(np.repeat((shown < 0.2) | yards, 2, 0), 2, 1)
hx = (X0 + (np.arange(WIDE) + 0.5) * HALF).astype(np.float32)
hy = (Y0 + SPAN - (np.arange(WIDE) + 0.5) * HALF).astype(np.float32)


def spot(x0, x1, y0, y1):
    return (max(int((x0 - X0) / HALF) - 1, 0), min(int((x1 - X0) / HALF) + 2, WIDE),
            max(int((Y0 + SPAN - y1) / HALF) - 1, 0), min(int((Y0 + SPAN - y0) / HALF) + 2, WIDE))


def fill_shape(polygon):
    q = np.array(polygon)
    i0, i1, j0, j1 = spot(q[:, 0].min() - 1, q[:, 0].max() + 1, q[:, 1].min() - 1, q[:, 1].max() + 1)
    if i1 <= i0 or j1 <= j0:
        return
    X, Y = np.meshgrid(hx[i0:i1], hy[j0:j1])
    odd = np.zeros(X.shape, bool)
    for (x0, y0), (x1, y1) in zip(q, np.roll(q, -1, 0)):
        if y0 != y1:
            odd ^= ((y0 > Y) != (y1 > Y)) & (X < (x1 - x0) * (Y - y0) / (y1 - y0) + x0)
        n2 = (x1 - x0) ** 2 + (y1 - y0) ** 2
        if n2 > 1e-6:  # le bord, elargi de la largeur d'un corps
            t = np.clip(((X - x0) * (x1 - x0) + (Y - y0) * (y1 - y0)) / n2, 0, 1)
            odd |= np.hypot(X - x0 - t * (x1 - x0), Y - y0 - t * (y1 - y0)) < BODY
    full[j0:j1, i0:i1] |= odd


for b in buildings:
    fill_shape(b["outline"])
for t in towers:
    fill_shape(circle(*t[0], t[3] + 0.5, 20))
fill_shape([frame(-93, -55), frame(83, -55), frame(83, 55), frame(-93, 55)])
fill_shape(circle(fx, fy, 8.7, 16))
for name, place in places.items():
    f_, _, _, wide, deep, _, _ = lots[name]
    for shape_ in place.blocks:
        fill_shape(shape_)
    fill_shape([f_(-wide / 2, -deep / 2 + (0 if name != "fourriere" else 1)), f_(wide / 2, -deep / 2), f_(wide / 2, deep / 2), f_(-wide / 2, deep / 2)])
for n, items in placed.items():
    foot_ = FEET.get(n) or (None if n.startswith("v_") else FEET.get(n.rsplit("_", 1)[0]))
    if not foot_:
        continue
    lx, ly, high = foot_
    for x, z, my, yaw, scale in items:
        a, b = (lx, ly) if n[:5] == "arbre" or n == "cypres" else (lx * scale, ly * scale)
        c_, s_ = math.cos(yaw), math.sin(yaw)
        p = (x, -my)
        shape = [(p[0] + u * c_ - v * s_, p[1] + u * s_ + v * c_) for u, v in ((-a, -b), (a, -b), (a, b), (-a, b))]
        fill_shape(shape)
        if high:
            get(thins, p, Solid).ring(shape, z - 0.3, z + high * scale, True)
# Les poches fermees (derriere une rangee de voitures, dans une cour) comptent comme pleines.
runs, parent, before = [], [], []


def root(k):
    while parent[k] != k:
        parent[k] = parent[parent[k]]
        k = parent[k]
    return k


for j in range(WIDE):
    line = np.diff(np.concatenate(([1], full[j].astype(np.int8), [1])))
    begins, ends = np.where(line == -1)[0], np.where(line == 1)[0]
    now = []
    for s0, s1 in zip(begins.tolist(), ends.tolist()):
        k = len(parent)
        parent.append(k)
        runs.append((j, s0, s1))
        now.append((s0, s1, k))
    i = 0
    for s0, s1, k in now:
        while i < len(before) and before[i][1] <= s0:
            i += 1
        n2 = i
        while n2 < len(before) and before[n2][0] < s1:
            parent[root(before[n2][2])] = root(k)
            n2 += 1
        i = max(n2 - 1, i)
    before = now
size_of = {}
for k, (j, s0, s1) in enumerate(runs):
    q = root(k)
    size_of[q] = size_of.get(q, 0) + s1 - s0
for k, (j, s0, s1) in enumerate(runs):
    if size_of[root(k)] < 40000:  # moins d'un hectare
        full[j, s0:s1] = True
step(f"{len(size_of)} zones a pied, la plus grande {max(size_of.values()) // 4} m2")
with open(OUT / "obstacles.bin", "wb") as out:
    out.write(struct.pack("<4sIIfff", b"MILO", 1, WIDE, X0, -(Y0 + SPAN), HALF))
    out.write(np.packbits(full, axis=1, bitorder="little").tobytes())
step(f"obstacles : {100 * full.mean():.1f} % de cases pleines")
for (i, j) in sorted(set(solids) | set(thins)):
    name = f"col_{i}_{j}.col"
    write_solids(OUT / name, [solids.get((i, j), Solid()), thins.get((i, j), Solid())])
    collisions.append({"file": f"ville/{name}", "center": [X0 + (i + 0.5) * SECTOR, -(Y0 + (j + 0.5) * SECTOR)]})
names = [n for n in PROPS if placed[n]]
RANGES = {n: PROPS[n][1] for n in names}
for n in names:
    PROPS[n][0].write(OUT / f"objet_{n}.mdl")
NEAR = {n: mesh_ for n, mesh_ in details.build().items() if placed.get(n)}
for n, mesh_ in NEAR.items():
    print("PRES", n, mesh_.write(OUT / f"pres_{n}.mdl"), "au loin", len(PROPS[n][0].index) // 3)
with open(OUT / "ville.prp", "wb") as out:
    out.write(struct.pack("<4sII", b"MILP", 1, len(names)))
    for n in names:
        out.write(struct.pack("<I", len(placed[n])))
        out.write(np.array(placed[n], "<f4").tobytes())

# --- Trajet de mesure, dans le centre ---
graph = {}
for r in roads:
    for a, b in zip(r["points"], r["points"][1:]):
        if max(map(abs, a + b)) < 900 * K and not in_cathedral(a, 2) and not in_cathedral(b, 2):
            ka, kb = (round(a[0], 1), round(a[1], 1)), (round(b[0], 1), round(b[1], 1))
            graph.setdefault(ka, {})[kb] = graph.setdefault(kb, {})[ka] = math.dist(a, b)
seen, group = set(), []
for k in graph:
    if k not in seen:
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
stops = [min(group, key=lambda k: math.dist(k, p)) for p in
         (start, *((K * a, K * b) for a, b in ((250, 250), (600, 420), (800, -60), (640, -330), (860, -560), (300, -620), (-260, -420), (-300, 250))), start)]
trail = []
for a, b in zip(stops, stops[1:]):
    if a != b:
        trail += route(a, b)[:-1]
path = [trail[0]]
for p in trail[1:]:
    if math.dist(p, path[-1]) > 6:
        path.append(p)
import carte  # noqa: E402

side, levels_ = carte.write(OUT / "carte.bc1", water, built, grass, edge, foot, lanes, square_mask, X0, Y0, SPAN)
step(f"carte {side} x {side} pixels, {levels_} niveaux")
places_ = [{"name": n, "title": lot[2], "x": round(float(lot[5][0]), 1), "z": round(float(-lot[5][1]), 1)} for n, lot in lots.items()]
spawn = frame(150, 6)
level = {"spawn": [round(float(spawn[0]), 2), 0.2, round(float(-spawn[1]), 2)], "spawn_yaw": round(float(math.atan2(-ux, uy)), 3),
         "path": [[round(p[0], 1), 0, round(-p[1], 1)] for p in path], "boxes": [], "crates": [], "models": models,
         "collisions": collisions, "prop_models": [f"ville/objet_{n}.mdl" for n in names], "prop_ranges": [RANGES[n] for n in names],
         "prop_near": [f"ville/pres_{n}.mdl" if n in NEAR else "" for n in names],
         "props": "ville/ville.prp", "map": "ville/carte.bc1", "places": places_}
(ROOT / "assets" / "levels" / "ville.json").write_text(json.dumps(level, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")
size = sum(f.stat().st_size for f in OUT.iterdir())
step(f"VILLE {len(buildings)} batiments {len(towers)} tours {total} triangles, {len(models)} modeles, {len(collisions)} collisions, "
     f"{len(path)} points, {size // 1048576} Mo, plus gros {max(f.stat().st_size for f in OUT.iterdir()) // 1024} Ko")
