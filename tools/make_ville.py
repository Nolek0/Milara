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
import streetprops  # noqa: E402
from citymesh import Mesh, Solid, cathedral, circle, local, tower, write_solids  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "assets" / "models" / "ville"
CX, CY = -445.0, -257.0
X0, Y0, SPAN = -2560.0, -2816.0, 6144  # carte carree, 1 m par case
SECTOR, TILE = 128, 512
WATER = -2.2
rng = np.random.default_rng(8)
city = json.loads((ROOT / "data" / "ville.json").read_text(encoding="utf-8"))
clock = time.time()


def step(text):
    print(f"[{time.time() - clock:6.1f} s] {text}", flush=True)


def move(points):
    return [(p[0] - CX, p[1] - CY) for p in points]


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
    x, y = x + CX, y + CY
    along = -x * math.sin(SEA) + y * math.cos(SEA)
    out = x * math.cos(SEA) + y * math.sin(SEA)
    line = 1620 + 130 * np.sin(along / 310 + 0.4) + 70 * np.sin(along / 137 + 2.0) + 35 * np.sin(along / 61)
    return out - (line - 330 * np.exp(-((along + 520) / 260) ** 2))


def limit(x, y):
    """Distance a la limite de la ville, negative dedans."""
    x, y = x + CX, y + CY
    t = np.arctan2(y, x)
    d = np.arctan2(np.sin(t - 2.45), np.cos(t - 2.45))
    r = 2130 + 170 * np.sin(2 * t + 1.1) + 110 * np.sin(3 * t + 0.3) + 60 * np.sin(7 * t) + 820 * np.exp(-(d / 0.55) ** 2)
    return np.hypot(x, y) - r


def altitude(x, y):
    x, y = x + CX, y + CY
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
main = max((b for b in buildings if b["landmark"] and math.hypot(*middle(b["outline"])) < 200), key=lambda b: area(b["outline"]))
buildings.remove(main)
pts = np.array(main["outline"])
origin = pts.mean(0)
ux, uy = np.linalg.eigh(np.cov((pts - origin).T))[1][:, 1]
if ux < 0:
    ux, uy = -ux, -uy
GRAND = 1.4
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
    stamp(move(c), 8.0, canal)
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


cluster(240, 300, 210, KINDS)
cluster(1500, 420, 190, [("voile", 128, 22), ("torsade", 140, 20), ("lame", 112, 20), ("obus", 96, 17)])  # front de mer
cluster(-600, -900, 170, [("gradins", 116, 20), ("sablier", 104, 19), ("lame", 92, 18)])
buildings = [b for b in buildings if not any(
    math.dist(q, t[0]) < t[3] + 9 for t in towers for q in b["outline"] + [middle(b["outline"])])]
buildings = [b for b in buildings if min(water[cell(q)] for q in b["outline"]) > 0.5 or land_fill[cell(middle(b["outline"]))]]
for b in buildings:
    mask(b["outline"], built)
    for h in b["holes"]:
        mask(h, yards)
for t in towers:
    mask(circle(*t[0], t[3] + 1, 20), built)
mask([frame(-93, -55), frame(83, -55), frame(83, 55), frame(-93, 55)], built)
built &= ~yards
keepout = spread(built, 2)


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
    top, color = ("roof", (0.70, 0.60, 0.54)) if b["height"] < 24 and not b["landmark"] and not quay else ("trim", (0.42, 0.40, 0.38))
    for tri in tessellate_polygon([[Vector((q[0], q[1], 0)) for q in ring] for ring in loops]):
        t = [(*flat[i], h) for i in tri]
        if np.cross(np.subtract(t[1], t[0]), np.subtract(t[2], t[0]))[2] < 0:
            t = t[::-1]
        mesh.face(t, top, color)
        solid.face(t)
step("immeubles")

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
            mesh.face([q(w, thick, 0), q(w, thick, 1), q(-w, thick, 1), q(-w, thick, 0)], "trim", grey, sky=0.45)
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
                mesh.face(f if s < 0 else f[::-1], "trim", grey)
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
                    mesh.prism(circle(*c, 1.0 if width > 10 else 0.6, 8), foot_h, ha - 1.6, "trim", grey, cap=False)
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

# --- Objets repetes ---
PROPS = streetprops.build()
placed = {name: [] for name in PROPS}
taken = set()


def put(name, p, yaw=0.0, scale=1.0, height=0.0, trunk=0.0):
    z = float(altitude(*p)) + height
    placed[name].append((p[0], z, -p[1], yaw, scale))
    if trunk:
        get(thins, p, Solid).ring(circle(*p, trunk, 4), z - 0.5, z + 4)


def put_at(name, p, yaw, z):
    placed[name].append((p[0], z, -p[1], yaw, 1.0))


for item in FACADE:
    put_at(*item)


def free(p, road=0.9):
    c = cell(p)
    key = (int(p[0] // 4), int(p[1] // 4))
    if keepout[c] or edge[c] < road or shown[c] < 1.5 or key in taken or lanes[c] < 2:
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
            gap = 28.0 if kind == "lamp" else 11.0 if avenue else 17.0
            while target < travelled + length:
                t = target - travelled
                for s in (-1, 1):
                    if kind == "lamp" and (int(target / gap) % 2 == 0) != (s > 0):
                        continue
                    off = (r["width"] / 2 + (1.3 if not walk else -0.8)) * s
                    p = (a[0] + dx * t - dy * off, a[1] + dy * t + dx * off)
                    if not free(p):
                        continue
                    if kind == "lamp":
                        put("lampe", p, math.atan2(-dx * s, dy * s), trunk=0.16)
                    elif avenue or rng.random() < 0.3:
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
    if cafes < 1500 and (far < 520 or canal[j, i] < 8 or rng.random() < 0.10) and not in_cathedral(p, 6) and free(p, 3.5):
        turn = rng.uniform(0, 6.28)
        put(f"terrasse_{int(p[0] // 30 + p[1] // 30) % 4}", p, turn, trunk=0.4)
        for seat in circle(p[0], p[1], 0.95, 3, 0.4 + turn):
            if rng.random() < 0.6:
                put(f"assis_{int(rng.integers(8))}", seat, math.atan2(p[1] - seat[1], p[0] - seat[0]))
        cafes += 1

# --- Vie de rue : voitures garees, passages, mobilier, gens ---
life = np.random.default_rng(31)
nodes = {}
for r in roads:
    if r["kind"] in ("pedestrian", "service"):
        continue
    for a, b in zip(r["points"], r["points"][1:]):
        if math.dist(a, b) < 0.1:
            continue
        for p, q in ((a, b), (b, a)):
            nodes.setdefault((round(p[0], 1), round(p[1], 1)), []).append((q, r["width"], r["kind"]))
cross_grid = {}
for p, links in nodes.items():
    if len(links) >= 3:
        cross_grid.setdefault((int(p[0] // 24), int(p[1] // 24)), []).append(p)


def near_crossing(p, reach):
    gx_, gy_ = int(p[0] // 24), int(p[1] // 24)
    return any(math.dist(p, q) < reach for i in (-1, 0, 1) for j in (-1, 0, 1) for q in cross_grid.get((gx_ + i, gy_ + j), ()))


VARIANTS = (8, 10, 14, 18)
striped = set()
for p, links in nodes.items():
    if len(links) < 3 or max(v[1] for v in links) < 8:
        continue
    for q, width, kind in links:
        d = math.dist(p, q)
        others = [v[1] for v in links if v[0] != q]
        away = max(others) / 2 + 3.2
        u = ((q[0] - p[0]) / d, (q[1] - p[1]) / d)
        c = (p[0] + u[0] * away, p[1] + u[1] * away)
        key = (int(c[0] // 7), int(c[1] // 7))
        if width < 7.5 or key in striped or abs(edge[cell(c)] + width / 2) > 1.2 or lanes[cell(c)] < 0.5 or d + 6 < away:
            continue
        striped.add(key)
        put(f"passage_{min(VARIANTS, key=lambda v: abs(v - width + 0.6))}", c, math.atan2(u[1], u[0]))
        if kind in ("primary", "secondary") or max(others) > 12:
            for s in (-1, 1):
                e = (c[0] - u[1] * (width / 2 + 0.7) * s - u[0] * 1.9, c[1] + u[0] * (width / 2 + 0.7) * s - u[1] * 1.9)
                if edge[cell(e)] > 0.2 and not built[cell(e)] and s > 0:
                    put("feu", e, math.atan2(u[1], u[0]))
        for s in (-1, 1):
            for k in (-2, -1, 0, 1, 2):
                e = (c[0] - u[1] * (width / 2 + 0.5) * s + u[0] * k * 1.1, c[1] + u[0] * (width / 2 + 0.5) * s + u[1] * k * 1.1)
                if abs(k) == 2 and edge[cell(e)] > 0.1 and not built[cell(e)]:
                    put("borne", e)

CARS = [n for n in PROPS if n.startswith(("citadine", "berline"))]
VANS = [n for n in PROPS if n.startswith("fourgon")]
count = 0
for r in roads:
    if r["kind"] not in ("residential", "unclassified", "tertiary", "secondary") or r["width"] < 8 or r["level"] != 0:
        continue
    fill = 0.30 + 0.45 * life.random()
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
                off = (r["width"] / 2 - 1.0) * s
                p = (a[0] + dx * t - dy * off, a[1] + dy * t + dx * off)
                if life.random() > fill or not -1.7 < edge[cell(p)] < -0.5 or near_crossing(p, 12) or lanes[cell(p)] < 1:
                    continue
                name = VANS[int(life.integers(len(VANS)))] if life.random() < 0.07 else CARS[int(life.integers(len(CARS)))]
                turn = math.atan2(dy, dx) + (math.pi if s > 0 else 0)
                put(name, p, turn)
                f_ = local(p[0], p[1], dx, dy)
                get(thins, p, Solid).ring([f_(-2.0, -0.85), f_(2.0, -0.85), f_(2.0, 0.85), f_(-2.0, 0.85)], float(altitude(*p)) - 0.2, float(altitude(*p)) + 1.4, True)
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
            pos += 7.0
            for s in (-1, 1):
                off = (r["width"] / 2 + (0.9 if not walk else -0.9)) * s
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
                if life.random() > 0.46 or not free(p, 0.35):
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
for spots, amount, choice in ((rim & near_town, 13000, "bord"), (inner & near_town, 9000, "milieu")):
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

# La grande place : marche, passants, jardinieres, statues.
for u in np.arange(70, 250, 8.0):
    for v in (-70, -62):
        p = plain(u, v)
        if free(p, 1.0):
            put(f"etal_{int(life.integers(4))}", p, math.atan2(uy, ux), trunk=0.8)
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
    m.prism(circle(fx, fy, r, 12), h0, h1, "trim", stone, taper=k)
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
                    get(solids, (k[0] + 1, k[1] + 1), Solid).face([(*k, 0), (k[0] + SECTOR, k[1], 0), (k[0] + SECTOR, k[1] + SECTOR, 0), (k[0], k[1] + SECTOR, 0)])
        record(name, mesh, 900, f"ville/{name}.gnd")
step("sol")

total = {}
for label, store, reach in (("base", base, 900), ("detail", detail, 160)):
    for (i, j), mesh in sorted(store.items()):
        total[label] = total.get(label, 0) + record(f"{label}_{i}_{j}", mesh, reach)
total["monuments"] = record("cathedrale", monument, 0) + sum(record(f"tour_{k}", m, 0) for k, m in enumerate(skyline))
# Au loin : la terre en gros carres, et la mer.
far = Mesh()
D = 64
for x in np.arange(X0 - 1024, X0 + SPAN + 1024, D):
    for y in np.arange(Y0 - 1024, Y0 + SPAN + 1024, D):
        if coast(x + D / 2, y + D / 2) < -D * 0.4:
            q = [(x, y), (x + D, y), (x + D, y + D), (x, y + D)]
            far.face([(*k, float(altitude(*k)) - 3.4) for k in q], "earth" if limit(x, y) > 0 else "plaster",
                     (0.16, 0.22, 0.09) if limit(x, y) > 0 else (0.42, 0.36, 0.30))
total["loin"] = record("loin", far, 0)
sea = Mesh()
for x in range(-3072, 6144, 128):  # la mer seulement ; les canaux ont leur eau
    for y in range(-5120, 5120, 128):
        if max(coast(a, b) for a in (x, x + 128) for b in (y, y + 128)) > -40:
            sea.face([(x, y, WATER), (x + 128, y, WATER), (x + 128, y + 128, WATER), (x, y + 128, WATER)], "water")
total["mer"] = record("mer", sea, 0)
for (i, j) in sorted(set(solids) | set(thins)):
    name = f"col_{i}_{j}.col"
    write_solids(OUT / name, [solids.get((i, j), Solid()), thins.get((i, j), Solid())])
    collisions.append({"file": f"ville/{name}", "center": [X0 + (i + 0.5) * SECTOR, -(Y0 + (j + 0.5) * SECTOR)]})
names = [n for n in PROPS if placed[n]]
RANGES = {n: PROPS[n][1] for n in names}
for n in names:
    PROPS[n][0].write(OUT / f"objet_{n}.mdl")
with open(OUT / "ville.prp", "wb") as out:
    out.write(struct.pack("<4sII", b"MILP", 1, len(names)))
    for n in names:
        out.write(struct.pack("<I", len(placed[n])))
        out.write(np.array(placed[n], "<f4").tobytes())

# --- Trajet de mesure, dans le centre ---
graph = {}
for r in roads:
    for a, b in zip(r["points"], r["points"][1:]):
        if max(map(abs, a + b)) < 900 and not in_cathedral(a, 2) and not in_cathedral(b, 2):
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
         (start, (250, 250), (600, 420), (800, -60), (640, -330), (860, -560), (300, -620), (-260, -420), (-300, 250), start)]
trail = []
for a, b in zip(stops, stops[1:]):
    if a != b:
        trail += route(a, b)[:-1]
path = [trail[0]]
for p in trail[1:]:
    if math.dist(p, path[-1]) > 6:
        path.append(p)
spawn = frame(150, 6)
level = {"spawn": [round(float(spawn[0]), 2), 0.2, round(float(-spawn[1]), 2)], "spawn_yaw": round(float(math.atan2(-ux, uy)), 3),
         "path": [[round(p[0], 1), 0, round(-p[1], 1)] for p in path], "boxes": [], "crates": [], "models": models,
         "collisions": collisions, "prop_models": [f"ville/objet_{n}.mdl" for n in names], "prop_ranges": [RANGES[n] for n in names],
         "props": "ville/ville.prp"}
(ROOT / "assets" / "levels" / "ville.json").write_text(json.dumps(level, separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")
size = sum(f.stat().st_size for f in OUT.iterdir())
step(f"VILLE {len(buildings)} batiments {len(towers)} tours {total} triangles, {len(models)} modeles, {len(collisions)} collisions, "
     f"{len(path)} points, {size // 1048576} Mo, plus gros {max(f.stat().st_size for f in OUT.iterdir()) // 1024} Ko")
