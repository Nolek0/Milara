"""Plan d'ensemble de Milara : data/ville.json et un apercu PNG.

Usage : python (avec numpy) tools/make_city.py dossier_osm apercu.png
Rues, canaux et batiments : OpenStreetMap (c) contributors, ODbL, retournes, tournes et tordus, sans noms.
Cote, port, collines, autoroutes et pont sont inventes ici.
Repere : x vers la droite, y vers le haut sur l'apercu, metres.
"""
import json
import math
import pathlib
import struct
import sys
import zlib

import numpy as np

SOURCE, PREVIEW = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
ROOT = pathlib.Path(__file__).resolve().parent.parent
LAT, LON, EARTH = 45.4650, 9.1850, 6371000.0
WIDTHS = {"primary": 18.0, "secondary": 14.0, "tertiary": 10.5, "unclassified": 8.0, "residential": 8.0,
          "living_street": 6.0, "pedestrian": 6.0, "service": 4.0, "primary_link": 8.0, "secondary_link": 7.0,
          "tertiary_link": 7.0}
rng = np.random.default_rng(21)


# --- Forme du monde ---

def warp(x, y):
    a = math.radians(24)
    x, y = -x, y
    x, y = x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)
    return (x + 62 * math.sin(y / 330 + 0.7) + 20 * math.sin((x + y) / 105),
            y + 56 * math.sin(x / 300 + 2.1) + 18 * math.sin((x - y) / 120 + 1.0))


SEA = math.radians(-24)  # la mer est a l'est, les collines au nord-ouest


def coast(x, y):
    """Positif en mer : une cote en baies et en caps."""
    along = -x * math.sin(SEA) + y * math.cos(SEA)
    out = x * math.cos(SEA) + y * math.sin(SEA)
    line = 1620 + 130 * math.sin(along / 310 + 0.4) + 70 * math.sin(along / 137 + 2.0) + 35 * math.sin(along / 61)
    line -= 330 * math.exp(-((along + 520) / 260) ** 2)  # grande baie du port
    return out - line


def limit(t):
    r = 2130 + 170 * math.sin(2 * t + 1.1) + 110 * math.sin(3 * t + 0.3) + 60 * math.sin(7 * t)
    d = math.atan2(math.sin(t - 2.45), math.cos(t - 2.45))
    return r + 820 * math.exp(-(d / 0.55) ** 2)  # Le Colline debordent au nord-ouest


def land(p):
    return math.hypot(*p) < limit(math.atan2(p[1], p[0])) and coast(*p) < 0


def altitude(x, y):
    """Collines : bosses douces, plat en ville."""
    h = 0.0
    for cx, cy, r, top in ((-1980, 1680, 520, 120), (-2280, 1150, 430, 85), (-1480, 2180, 420, 70), (-1650, 1250, 330, 35)):
        h += top * np.exp(-(((x - cx) ** 2 + (y - cy) ** 2) / (r * r)))
    return h


# --- OpenStreetMap ---

nodes, ways, relations = {}, {}, {}
for name in ["ville-r.json"] + [f"ville-b{i}.json" for i in range(1, 10)]:
    for e in json.loads((SOURCE / name).read_text(encoding="utf-8"))["elements"]:
        if e["type"] == "node":
            nodes[e["id"]] = warp(math.radians(e["lon"] - LON) * EARTH * math.cos(math.radians(LAT)),
                                  math.radians(e["lat"] - LAT) * EARTH)
        elif e["type"] == "way" and (e["id"] not in ways or "tags" in e):
            ways[e["id"]] = e
        elif e["type"] == "relation":
            relations[e["id"]] = e


def line(way):
    return [nodes[n] for n in way["nodes"] if n in nodes]


def area(p):
    return 0.5 * sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1]))


def middle(p):
    return (sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p))


def number(text):
    try:
        return float(str(text).split()[0].replace(",", "."))
    except (ValueError, IndexError):
        return None


def rings(members):
    parts = [list(ways[m["ref"]]["nodes"]) for m in members if m["type"] == "way" and m["ref"] in ways]
    out = []
    while parts:
        ring, moved = parts.pop(), True
        while ring[0] != ring[-1] and moved:
            moved = False
            for i, p in enumerate(parts):
                if p[0] == ring[-1]:
                    ring += p[1:]
                elif p[-1] == ring[-1]:
                    ring += p[-2::-1]
                else:
                    continue
                parts.pop(i)
                moved = True
                break
        if ring[0] == ring[-1] and len(ring) > 3:
            out.append([nodes[n] for n in ring[:-1] if n in nodes])
    return out


def clip(p, test=land):
    out, cur = [], []
    for a, b in zip(p, p[1:]):
        if test(a) and test(b):
            cur = cur or [a]
            cur.append(b)
        elif cur:
            out.append(cur)
            cur = []
    return out + ([cur] if len(cur) > 1 else [])


def spline(points, step=22.0, closed=False):
    """Courbe douce (Catmull-Rom) passant par les points."""
    p = [points[-1]] + points + points[:2] if closed else [points[0]] + points + [points[-1]]
    out = []
    for a, b, c, d in zip(p, p[1:], p[2:], p[3:]):
        n = max(2, int(math.dist(b, c) / step))
        for i in range(n):
            t = i / n
            out.append(tuple(0.5 * (2 * b[k] + (c[k] - a[k]) * t + (2 * a[k] - 5 * b[k] + 4 * c[k] - d[k]) * t * t
                                    + (3 * b[k] - a[k] - 3 * c[k] + d[k]) * t ** 3) for k in (0, 1)))
    return out + ([out[0]] if closed else [points[-1]])


roads, canals, waters, parks, rails = [], [], [], [], []
for w in ways.values():
    tags, p = w.get("tags", {}), line(w)
    if len(p) < 2 or "building" in tags:
        continue
    closed = w["nodes"][0] == w["nodes"][-1] and len(p) > 3
    kind = tags.get("highway")
    if kind in WIDTHS:
        if tags.get("tunnel") == "building_passage" or kind == "service" and tags.get("service") == "driveway":
            continue
        for c in clip(p):
            roads.append({"kind": kind, "width": WIDTHS[kind], "points": c,
                          "level": 1 if tags.get("bridge") == "yes" else -1 if tags.get("tunnel") == "yes" else 0})
    elif tags.get("waterway") in ("canal", "river") and tags.get("tunnel") not in ("yes", "culvert"):
        canals += clip(p)
    elif tags.get("natural") == "water" and closed:
        waters.append(p[:-1])
    elif tags.get("leisure") == "park" and closed and land(middle(p)):
        parks.append(p[:-1])
    elif tags.get("railway") and tags.get("tunnel") != "yes":
        rails += [{"kind": tags["railway"], "points": c} for c in clip(p)]

buildings = []


def add_building(outer, holes, tags, key):
    if len(outer) < 3 or abs(area(outer)) < 30 or not all(land(q) for q in outer[::2]):
        return
    levels, height = number(tags.get("building:levels")), number(tags.get("height"))
    if height is None:
        far = min(math.hypot(*middle(outer)) / 2000, 1.0)
        height = levels * 3.4 + 1.5 if levels else 12.0 - 4 * far + (key * 2654435761 % 1000) / 1000 * 11.0
    if abs(area(outer)) < 70:
        height = min(height, 7.0)
    sacred = tags.get("building") in ("cathedral", "church", "chapel", "basilica")
    buildings.append({"outline": outer if area(outer) > 0 else outer[::-1],
                      "holes": [h for h in holes if abs(area(h)) > 25],
                      "height": round(min(max(height, 3.5), 110.0), 1), "landmark": sacred})


for w in ways.values():
    tags, p = w.get("tags", {}), line(w)
    if "building" in tags and len(p) > 3 and w["nodes"][0] == w["nodes"][-1]:
        add_building(p[:-1], [], tags, w["id"])
for e in relations.values():
    if "building" in e.get("tags", {}):
        holes = rings([m for m in e["members"] if m.get("role") == "inner"])
        for outer in rings([m for m in e["members"] if m.get("role") in ("outer", "")]):
            add_building(outer, holes, e["tags"], e["id"])

# I Canali : un reseau invente, ouvert sur la baie du port.
canals += [spline(c, 12) for c in (
    [(1330, -700), (1120, -560), (860, -470), (620, -560), (330, -470), (90, -590), (-210, -500), (-420, -560)],
    [(860, -470), (780, -190), (930, 60), (1180, 170), (1460, 240), (1700, 300)],
    [(620, -560), (520, -780), (660, -1010), (900, -1130), (1170, -1210)],
    [(330, -470), (250, -240), (420, -60), (640, -30), (780, -190)],
    [(520, -780), (250, -860), (60, -1080), (170, -1360), (420, -1480)])]

# --- Autoroutes inventees ---

ring = []
for i in range(44):
    t = 2 * math.pi * i / 44
    r = 1390 + 150 * math.sin(2 * t + 2.2) + 120 * math.sin(3 * t + 0.4) + 50 * math.sin(5 * t + 1.0)
    p = (r * math.cos(t), r * math.sin(t))
    while coast(*p) > -120:
        p = (p[0] * 0.97, p[1] * 0.97)
    ring.append(p)
outer = []
for deg in range(34, 294, 8):
    t = math.radians(deg)
    r = limit(t) + 150 + 60 * math.sin(4 * t)
    outer.append((r * math.cos(t), r * math.sin(t)))
highways = [
    {"name": "anello esterno", "width": 24.0, "height": 1.0, "points": spline(outer)},
    {"name": "viadotto nord", "width": 18.0, "height": 17.0, "points": spline(
        [(-2250, 180), (-1850, 330), (-1480, 300), (-1080, 470), (-640, 420), (-260, 560), (150, 700), (520, 1230),
         (900, 1120), (1180, 900), (1390, 560), (1430, 300)])},
    {"name": "tangenziale", "width": 24.0, "height": 9.0, "points": spline(ring, closed=True)},
    {"name": "sopraelevata", "width": 18.0, "height": 17.0, "points": spline(
        [(640, 2560), (560, 2330), (430, 1880), (620, 1420), (500, 980), (640, 560), (560, 160), (700, -240), (520, -640), (600, -1080),
         (380, -1500), (420, -1900), (260, -2260), (150, -2500)])},
    {"name": "autostrada ovest", "width": 24.0, "height": 9.0, "points": spline(
        [(-2480, -1060), (-2300, -960), (-1950, -760), (-1600, -800), (-1210, -560), (-900, -620), (-560, -820), (-120, -780), (240, -900),
         (560, -860), (900, -980), (1190, -860)])},
    {"name": "strada delle colline", "width": 14.0, "height": 6.0, "points": spline(
        [(-700, 660), (-1010, 830), (-1250, 1010), (-1430, 1240), (-1640, 1500), (-1560, 1800), (-1760, 2030)])},
    {"name": "ponte del porto", "width": 20.0, "height": 32.0, "points": spline(
        [(1190, -860), (1420, -700), (1700, -650), (2050, -640), (2400, -520), (2640, -300)])},
]
for h in highways:
    h["points"] = [p for p in h["points"] if h["name"] == "ponte del porto" or math.hypot(*p) < 3400]


def crossings(a, b):
    """Points ou deux lignes se croisent."""
    A, B = np.array(a), np.array(b)
    p, r = A[:-1], A[1:] - A[:-1]
    q, s = B[:-1], B[1:] - B[:-1]
    den = r[:, None, 0] * s[None, :, 1] - r[:, None, 1] * s[None, :, 0]
    d = q[None] - p[:, None]
    with np.errstate(divide="ignore", invalid="ignore"):
        t = (d[..., 0] * s[None, :, 1] - d[..., 1] * s[None, :, 0]) / den
        u = (d[..., 0] * r[:, None, 1] - d[..., 1] * r[:, None, 0]) / den
    i, j = np.nonzero((t >= 0) & (t < 1) & (u >= 0) & (u < 1) & (den != 0))
    return [(int(x), int(y), tuple(p[x] + r[x] * t[x, y])) for x, y in zip(i, j)]


def direction(points, i):
    a, b = points[max(i - 1, 0)], points[min(i + 2, len(points) - 1)]
    d = math.dist(a, b) or 1.0
    return ((b[0] - a[0]) / d, (b[1] - a[1]) / d)


def curve(a, da, b, db, pull):
    out = []
    for i in range(19):
        t = i / 18
        h = (2 * t ** 3 - 3 * t * t + 1, t ** 3 - 2 * t * t + t, -2 * t ** 3 + 3 * t * t, t ** 3 - t * t)
        out.append(tuple(h[0] * a[k] + h[1] * da[k] * pull + h[2] * b[k] + h[3] * db[k] * pull for k in (0, 1)))
    return out


ramps, junctions = [], []
for x in range(len(highways)):
    for y in range(x + 1, len(highways)):
        A, B = highways[x]["points"], highways[y]["points"]
        for i, j, p in crossings(A, B):
            if any(math.dist(p, q) < 260 for q in junctions):
                continue
            junctions.append(p)
            for si in (-9, 9):
                for sj in (-9, 9):
                    a, b = min(max(i + si, 0), len(A) - 1), min(max(j + sj, 0), len(B) - 1)
                    if math.dist(A[a], p) < 60 or math.dist(B[b], p) < 60:
                        continue
                    da, db = direction(A, a), direction(B, b)
                    s, u = (1 if si < 0 else -1), (1 if sj > 0 else -1)
                    ramps.append({"points": curve(A[a], (da[0] * s, da[1] * s), B[b], (db[0] * u, db[1] * u), 240),
                                  "from": highways[x]["height"], "to": highways[y]["height"]})
over, exits = 0, 0
main = ("primary", "secondary", "tertiary")
for h in highways:
    H, last = h["points"], []
    box = np.array(H)
    low, high = box.min(0) - 20, box.max(0) + 20
    for r in roads:
        q = np.array(r["points"])
        if (q.max(0) < low).any() or (q.min(0) > high).any():
            continue
        for i, j, p in crossings(H, r["points"]):
            over += 1
            if r["kind"] in main and h["name"] not in ("ponte del porto", "anello esterno") and all(math.dist(p, o) > 430 for o in last):
                if any(math.dist(p, o) < 260 for o in junctions):
                    continue
                last.append(p)
                exits += 1
                dr = direction(r["points"], j)
                for s in (-1, 1):
                    k = min(max(i + s * 8, 0), len(H) - 1)
                    dh = direction(H, k)
                    end = (p[0] + dr[0] * 45 * s, p[1] + dr[1] * 45 * s)
                    ramps.append({"points": curve(H[k], (-dh[0] * s, -dh[1] * s), end, (dr[0] * s, dr[1] * s), 120),
                                  "from": h["height"], "to": 0.0})
bridges = 0
for c in canals:
    box = np.array(c)
    for r in roads:
        q = np.array(r["points"])
        if (q.max(0) < box.min(0)).any() or (q.min(0) > box.max(0)).any():
            continue
        bridges += len(crossings(c, r["points"]))

# Les immeubles sur le passage des autoroutes et des bretelles laissent la place.
corridor = [(np.array(h["points"]), h["width"] / 2 + 5) for h in highways] + [(np.array(r["points"]), 8.0) for r in ramps]
corridor += [(np.array(c), 17.0) for c in canals]  # canal et quais
cells = {}
for points, reach in corridor:
    for a, b in zip(points, points[1:]):
        for t in np.linspace(0, 1, max(2, int(np.hypot(*(b - a)) / 5)), endpoint=False):
            p = a + (b - a) * t
            cells.setdefault((int(p[0] // 40), int(p[1] // 40)), []).append((p[0], p[1], reach))


def blocked(outline):
    pts = []
    for a, b in zip(outline, outline[1:] + outline[:1]):
        n = max(1, int(math.dist(a, b) / 6))
        pts += [(a[0] + (b[0] - a[0]) * i / n, a[1] + (b[1] - a[1]) * i / n) for i in range(n)]
    for x, y in pts:
        for i in (-1, 0, 1):
            for j in (-1, 0, 1):
                for px, py, reach in cells.get((int(x // 40) + i, int(y // 40) + j), ()):
                    if (px - x) ** 2 + (py - y) ** 2 < reach * reach:
                        return True
    return False


before = len(buildings)
buildings = [b for b in buildings if not blocked(b["outline"])]
removed = before - len(buildings)

# --- Port et collines, inventes ---

ux, uy = math.cos(SEA), math.sin(SEA)


def shore(along):
    out = 1000.0
    while coast(out * ux - along * uy, out * uy + along * ux) < 0 and out < 2600:
        out += 4
    return out


def at(along, out):
    return (out * ux - along * uy, out * uy + along * ux)


quays, ships = [], []
for along, length, width, bend in ((-820, 300, 120, -60), (-610, 420, 95, 30), (-430, 360, 140, 70), (-220, 260, 90, -20),
                                   (60, 190, 60, 40), (640, 220, 46, -35), (830, 170, 40, 20)):
    s = shore(along) - 70
    poly = [at(along - width / 2, s), at(along + width / 2, s), at(along + width / 2 + bend, s + length),
            at(along + bend * 0.8, s + length + width * 0.25), at(along - width / 2 + bend, s + length * 0.92)]
    quays.append(poly)
    if width > 80:
        for k in range(int(length // 75)):
            f = 110 + k * 75
            cx = along + bend * f / length
            w, d = width * 0.30, 27
            buildings.append({"outline": [at(cx - w, s + f), at(cx - w, s + f + 2 * d), at(cx + w, s + f + 2 * d), at(cx + w, s + f)][::-1],
                              "holes": [], "height": round(float(rng.uniform(8, 15)), 1), "landmark": False})
island = [(2640 + (230 + 40 * math.sin(3 * t) + 25 * math.sin(5 * t + 1)) * math.cos(t),
           -180 + (300 + 45 * math.sin(2 * t + 1)) * math.sin(t)) for t in np.linspace(0, 2 * math.pi, 40, endpoint=False)]
breakwater = spline([at(-1080, shore(-1080) - 20), at(-1120, shore(-1080) + 330), at(-960, shore(-1080) + 620), at(-700, shore(-1080) + 740)])

hill_roads = []
for pts in ([(-1430, 1240), (-1620, 1180), (-1800, 1290), (-1960, 1220), (-2120, 1060), (-2330, 1130), (-2420, 1380),
             (-2260, 1560), (-2080, 1500), (-1960, 1640), (-2110, 1800), (-1990, 1960), (-1800, 1890), (-1760, 2030)],
            [(-1760, 2030), (-1620, 2220), (-1400, 2160), (-1330, 2320), (-1130, 2260), (-1060, 2050), (-880, 1980), (-700, 1890)],
            [(-1800, 1290), (-1860, 1480), (-1760, 1600), (-1640, 1500)],
            [(-2330, 1130), (-2480, 960), (-2360, 760), (-2180, 660), (-2030, 420)]):
    s = spline(pts, 14)
    hill_roads.append(s)
    for part in clip(s, lambda p: math.hypot(*p) < limit(math.atan2(p[1], p[0])) + 60):
        roads.append({"kind": "tertiary", "width": 8.0, "points": part, "level": 0})
villas = 0
for s in hill_roads:
    for i in range(6, len(s) - 4, 5):
        side = 1 if (i // 5) % 2 else -1
        d = direction(s, i)
        gap = float(rng.uniform(24, 42)) * side
        c = (s[i][0] - d[1] * gap, s[i][1] + d[0] * gap)
        w, l = float(rng.uniform(6, 10)), float(rng.uniform(8, 14))
        poly = [(c[0] + d[0] * a * l - d[1] * b * w, c[1] + d[1] * a * l + d[0] * b * w) for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1))]
        if land(c) and not blocked(poly) and min(math.dist(c, q) for q in s) > 18:
            buildings.append({"outline": poly, "holes": [], "height": round(float(rng.uniform(6, 10)), 1), "landmark": False})
            villas += 1


def rounded(v):
    if isinstance(v, (float, np.floating)):
        return round(float(v), 1)
    if isinstance(v, dict):
        return {k: rounded(x) for k, x in v.items()}
    if isinstance(v, (list, tuple)):
        return [rounded(x) for x in v]
    return v


out = ROOT / "data" / "ville.json"
out.parent.mkdir(exist_ok=True)
out.write_text(json.dumps(rounded({"source": "(c) OpenStreetMap contributors, ODbL", "buildings": buildings, "roads": roads,
                                   "highways": highways, "ramps": ramps, "canals": canals, "waters": waters, "parks": parks,
                                   "rails": rails, "quays": quays, "island": island, "breakwater": breakwater}),
                          separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")

# --- Apercu ---
SIZE, SPAN, CX, CY = 2400, 6700.0, 60.0, 60.0
image = np.zeros((SIZE, SIZE, 3), np.float64)
gy, gx = np.mgrid[0:SIZE, 0:SIZE]
wx, wy = (gx / SIZE - 0.5) * SPAN + CX, (0.5 - gy / SIZE) * SPAN + CY
along, outward = -wx * math.sin(SEA) + wy * math.cos(SEA), wx * math.cos(SEA) + wy * math.sin(SEA)
shoreline = (1620 + 130 * np.sin(along / 310 + 0.4) + 70 * np.sin(along / 137 + 2.0) + 35 * np.sin(along / 61)
             - 330 * np.exp(-((along + 520) / 260) ** 2))
sea = outward > shoreline
depth = np.clip((outward - shoreline) / 700, 0, 1)[..., None]
theta = np.arctan2(wy, wx)
near = np.arctan2(np.sin(theta - 2.45), np.cos(theta - 2.45))
border = (2130 + 170 * np.sin(2 * theta + 1.1) + 110 * np.sin(3 * theta + 0.3) + 60 * np.sin(7 * theta)
          + 820 * np.exp(-(near / 0.55) ** 2))
inner = np.hypot(wx, wy) < border
h = altitude(wx, wy)
shade = np.clip(1 + (np.gradient(h, axis=1) + np.gradient(h, axis=0)) * 0.35, 0.6, 1.35)[..., None]
green = np.clip(h / 25, 0, 1)[..., None]
image[:] = np.where(inner[..., None], np.array((222, 214, 198)), np.array((176, 190, 146)))
image = image * (1 - green) + np.array((150, 172, 112)) * green
image *= shade
image = np.where(sea[..., None], np.array((120, 168, 196)) * (1 - depth) + np.array((70, 118, 160)) * depth, image)


def px(p):
    return (((p[0] - CX) / SPAN + 0.5) * SIZE, (0.5 - (p[1] - CY) / SPAN) * SIZE)


def fill(polygons, color):
    q = [np.array([px(p) for p in poly]) for poly in polygons if len(poly) > 2]
    if not q:
        return
    low = np.maximum(np.floor(np.min([a.min(0) for a in q], 0)).astype(int), 0)
    high = np.minimum(np.ceil(np.max([a.max(0) for a in q], 0)).astype(int) + 1, SIZE)
    if (high <= low).any():
        return
    X, Y = gx[low[1]:high[1], low[0]:high[0]] + 0.5, gy[low[1]:high[1], low[0]:high[0]] + 0.5
    odd = np.zeros(X.shape, bool)
    for a in q:
        b = np.roll(a, -1, 0)
        for (x0, y0), (x1, y1) in zip(a, b):
            if y0 != y1:
                odd ^= ((y0 > Y) != (y1 > Y)) & (X < (x1 - x0) * (Y - y0) / (y1 - y0) + x0)
    image[low[1]:high[1], low[0]:high[0]][odd] = color


def stroke(points, width, color):
    half = max(width, 4.2) / 2
    for a, b in zip(points, points[1:]):
        d = math.hypot(b[0] - a[0], b[1] - a[1])
        if d < 0.01:
            continue
        ex, ey = (b[0] - a[0]) / d * half * 0.5, (b[1] - a[1]) / d * half * 0.5
        nx, ny = -(b[1] - a[1]) / d * half, (b[0] - a[0]) / d * half
        fill([[(a[0] + nx - ex, a[1] + ny - ey), (b[0] + nx + ex, b[1] + ny + ey),
               (b[0] - nx + ex, b[1] - ny + ey), (a[0] - nx - ex, a[1] - ny - ey)]], color)


for p in parks:
    fill([p], (142, 178, 112))
for p in quays + [island]:
    fill([p], (190, 184, 172))
stroke(breakwater, 22, (150, 146, 140))
for p in waters:
    if land(middle(p)):
        fill([p], (110, 162, 192))
for p in canals:
    stroke(p, 20, (84, 146, 186))
for r in rails:
    if r["kind"] == "rail":
        stroke(r["points"], 4, (150, 130, 120))
for kind, color in (("service", (196, 188, 174)), ("pedestrian", (204, 186, 156)), ("living_street", (150, 150, 152)),
                    ("residential", (150, 150, 152)), ("unclassified", (150, 150, 152)), ("tertiary", (124, 124, 128)),
                    ("secondary", (104, 104, 110)), ("primary", (84, 84, 92))):
    for r in roads:
        if r["kind"].replace("_link", "") == kind:
            stroke(r["points"], r["width"], color)
for b in buildings:
    k = min(b["height"] / 45, 1.0)
    fill([b["outline"]] + b["holes"], (120, 90, 160) if b["landmark"] else (200 - 80 * k, 134 - 56 * k, 98 - 36 * k))
for r in ramps:
    stroke(r["points"], 9, (240, 190, 90))
for hw in sorted(highways, key=lambda v: v["height"]):
    stroke(hw["points"], hw["width"] + 14, (60, 50, 50))
    stroke(hw["points"], hw["width"], (236, 150, 50) if hw["height"] < 12 else (222, 84, 60))
raw = np.concatenate([np.zeros((SIZE, 1), np.uint8), np.clip(image, 0, 255).astype(np.uint8).reshape(SIZE, -1)], 1).tobytes()


def chunk(k, b):
    return struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b))


PREVIEW.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))
                    + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def km(points):
    return sum(math.dist(a, b) for a, b in zip(points, points[1:])) / 1000


alleys = sum(km(r["points"]) for r in roads if r["kind"] in ("pedestrian", "service", "living_street"))
print(len(buildings), "batiments (", removed, "retires pour les autoroutes et les canaux,", villas, "villas )")
print("rues %.0f km dont ruelles %.0f km ; autoroutes %.1f km ; bretelles %d ; sorties %d ; echangeurs %d" % (
    sum(km(r["points"]) for r in roads), alleys, sum(km(h["points"]) for h in highways), len(ramps), exits, len(junctions)))
print("rues sous une autoroute", over, "; ponts sur canaux", bridges, "; ponts d'OSM", sum(r["level"] == 1 for r in roads),
      "; tunnels", sum(r["level"] == -1 for r in roads))
print("terre %.1f km2" % (float((inner & ~sea).sum()) * (SPAN / SIZE) ** 2 / 1e6), out.stat().st_size, "octets")
