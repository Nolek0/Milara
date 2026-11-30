"""Transforme le trace OpenStreetMap en plan de Centro : data/centro.json et un apercu PNG.

Usage : python (avec numpy) tools/make_map.py centro.json apercu.png
Donnees (c) OpenStreetMap contributors, licence ODbL. Aucun nom de lieu n'est garde.
Le trace est retourne, tourne et tordu : Milara n'est pas une copie exacte de Milan.
Repere du jeu : x et z au sol, en metres, centre de Centro en 0.
"""
import json
import math
import pathlib
import struct
import sys
import zlib

import numpy as np

SOURCE, PREVIEW = sys.argv[1:3]
ROOT = pathlib.Path(__file__).resolve().parent.parent
LAT, LON = 45.4650, 9.1885
EARTH = 6371000.0

WIDTHS = {"residential": 8.5, "service": 5.0, "pedestrian": 7.0, "tertiary": 11.0, "secondary": 14.0, "primary": 16.0,
          "unclassified": 8.0, "living_street": 6.5}
WALK = ("footway", "steps", "path")


def warp(x, y):
    """Miroir, rotation, puis ondulations douces : les rues droites deviennent courbes."""
    a = math.radians(24)
    x, y = -x * 1.06, y * 1.06
    x, y = x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)
    return (x + 16 * math.sin(y / 118 + 0.7) + 9 * math.sin((x + y) / 71),
            y + 14 * math.sin(x / 104 + 2.1) + 8 * math.sin((x - y) / 83 + 1.0))


def inside(p):
    """Contour irregulier de ce premier Centro."""
    t = math.atan2(p[1], p[0])
    edge = 300 + 34 * math.sin(2 * t + 0.6) + 24 * math.sin(3 * t + 2.0) + 15 * math.sin(5 * t)
    return math.hypot(*p) < edge


data = json.loads(pathlib.Path(SOURCE).read_text(encoding="utf-8"))["elements"]
nodes, ways = {}, {}
for e in data:
    if e["type"] == "node":
        nodes[e["id"]] = warp(math.radians(e["lon"] - LON) * EARTH * math.cos(math.radians(LAT)),
                              math.radians(e["lat"] - LAT) * EARTH)
    elif e["type"] == "way" and (e["id"] not in ways or "tags" in e):
        ways[e["id"]] = e


def line(way):
    return [nodes[n] for n in way["nodes"] if n in nodes]


def rings(members):
    """Recolle les morceaux d'un contour."""
    parts = [list(ways[m["ref"]]["nodes"]) for m in members if m["type"] == "way" and m["ref"] in ways]
    out = []
    while parts:
        ring = parts.pop()
        moved = True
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


def area(p):
    return 0.5 * sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(p, p[1:] + p[:1]))


def middle(p):
    return (sum(q[0] for q in p) / len(p), sum(q[1] for q in p) / len(p))


def number(text):
    try:
        return float(str(text).split()[0].replace(",", "."))
    except (ValueError, IndexError):
        return None


buildings, landmarks, squares, parks = [], [], [], []


def add_building(outer, holes, tags, key):
    if len(outer) < 3 or abs(area(outer)) < 18 or not inside(middle(outer)):
        return
    kind = tags.get("building", "yes")
    levels, height = number(tags.get("building:levels")), number(tags.get("height"))
    if height is None:
        height = levels * 3.4 + 1.5 if levels else 13.0 + (key * 2654435761 % 1000) / 1000 * 9.0
    height = round(min(max(height, 4.0), 48.0), 1)
    # Les monuments ne sont pas repris : leur place est gardee pour nos propres formes (etape 6).
    if kind in ("cathedral", "church", "chapel", "basilica") or tags.get("historic") in ("monument", "castle"):
        landmarks.append({"outline": outer, "height": height})
    else:
        if area(outer) < 0:
            outer = outer[::-1]
        buildings.append({"outline": outer, "holes": [h for h in holes if abs(area(h)) > 20], "height": height})


roads, paths, trams = [], [], []
for w in ways.values():
    tags = w.get("tags", {})
    p = line(w)
    closed = len(p) > 3 and w["nodes"][0] == w["nodes"][-1]
    if "building" in tags and closed:
        add_building(p[:-1], [], tags, w["id"])
    elif tags.get("railway") == "tram" and tags.get("tunnel") != "yes":
        trams.append(p)
    elif "highway" in tags and tags.get("tunnel") != "yes" and number(tags.get("layer", 0)) in (0.0, None) \
            and tags.get("indoor") != "yes":
        kind = tags["highway"]
        if closed and (tags.get("area") == "yes" or kind == "pedestrian" and abs(area(p[:-1])) > 150):
            squares.append(p[:-1])
        elif kind in WIDTHS:
            roads.append({"kind": kind, "width": WIDTHS[kind], "points": p, "nodes": w["nodes"]})
        elif kind in WALK:
            paths.append(p)
    elif closed and tags.get("place") == "square":
        squares.append(p[:-1])
    elif closed and tags.get("leisure") in ("park", "garden"):
        parks.append(p[:-1])
for e in data:
    tags = e.get("tags", {})
    if e["type"] == "relation" and "building" in tags:
        holes = rings([m for m in e["members"] if m.get("role") == "inner"])
        for outer in rings([m for m in e["members"] if m.get("role") in ("outer", "")]):
            add_building(outer, holes, tags, e["id"])


def clip(p):
    """Morceaux d'une ligne a l'interieur du contour."""
    out, cur = [], []
    for a, b in zip(p, p[1:]):
        if inside(a) or inside(b):
            cur = cur or [a]
            cur.append(b)
        elif cur:
            out.append(cur)
            cur = []
    return out + ([cur] if len(cur) > 1 else [])


roads = [{"kind": r["kind"], "width": r["width"], "points": c} for r in roads for c in clip(r["points"])]
paths = [c for p in paths for c in clip(p)]
trams = [c for p in trams for c in clip(p)]
squares = [s for s in squares if inside(middle(s))]
parks = [s for s in parks if inside(middle(s))]


def rounded(value):
    if isinstance(value, float):
        return round(value, 2)
    if isinstance(value, dict):
        return {k: rounded(v) for k, v in value.items()}
    if isinstance(value, (list, tuple)):
        return [rounded(v) for v in value]
    return value


result = {"source": "(c) OpenStreetMap contributors, ODbL", "buildings": buildings, "landmarks": landmarks,
          "roads": roads, "paths": paths, "squares": squares, "parks": parks, "trams": trams}
out = ROOT / "data" / "centro.json"
out.parent.mkdir(exist_ok=True)
out.write_text(json.dumps(rounded(result), separators=(",", ":")) + "\n", encoding="utf-8", newline="\n")

# --- Apercu ---
SIZE, SPAN = 1400, 760.0
image = np.full((SIZE, SIZE, 3), (226, 220, 208), np.uint8)
yy, xx = np.mgrid[0:SIZE, 0:SIZE]


def px(p):
    return ((p[0] / SPAN + 0.5) * SIZE, (0.5 - p[1] / SPAN) * SIZE)


def fill(polygons, color):
    q = [np.array([px(p) for p in poly]) for poly in polygons if len(poly) > 2]
    if not q:
        return
    low = np.maximum(np.floor(np.min([a.min(0) for a in q], 0)).astype(int), 0)
    high = np.minimum(np.ceil(np.max([a.max(0) for a in q], 0)).astype(int) + 1, SIZE)
    if (high <= low).any():
        return
    X, Y = xx[low[1]:high[1], low[0]:high[0]] + 0.5, yy[low[1]:high[1], low[0]:high[0]] + 0.5
    odd = np.zeros(X.shape, bool)
    for a in q:
        b = np.roll(a, -1, 0)
        for (x0, y0), (x1, y1) in zip(a, b):
            if y0 != y1:
                odd ^= ((y0 > Y) != (y1 > Y)) & (X < (x1 - x0) * (Y - y0) / (y1 - y0) + x0)
    image[low[1]:high[1], low[0]:high[0]][odd] = color


def stroke(points, width, color):
    half = width / 2
    for a, b in zip(points, points[1:]):
        d = math.hypot(b[0] - a[0], b[1] - a[1]) or 1.0
        nx, ny = -(b[1] - a[1]) / d * half, (b[0] - a[0]) / d * half
        fill([[(a[0] + nx, a[1] + ny), (b[0] + nx, b[1] + ny), (b[0] - nx, b[1] - ny), (a[0] - nx, a[1] - ny)]], color)
        fill([[(b[0] + half * math.cos(t), b[1] + half * math.sin(t)) for t in np.linspace(0, 6.283, 12)]], color)


for s in squares:
    fill([s], (206, 194, 172))
for s in parks:
    fill([s], (150, 180, 120))
for p in paths:
    stroke(p, 2.2, (214, 204, 186))
for r in roads:
    stroke(r["points"], r["width"], (206, 194, 172) if r["kind"] == "pedestrian" else (92, 94, 98))
for t in trams:
    stroke(t, 0.9, (190, 120, 60))
for b in buildings:
    k = min(b["height"] / 40, 1.0)
    fill([b["outline"]] + b["holes"], (int(196 - 70 * k), int(128 - 50 * k), int(92 - 30 * k)))
for b in landmarks:
    fill([b["outline"]], (120, 90, 160))
raw = np.concatenate([np.zeros((SIZE, 1), np.uint8), image.reshape(SIZE, -1)], 1).tobytes()


def chunk(k, b):
    return struct.pack(">I", len(b)) + k + b + struct.pack(">I", zlib.crc32(k + b))


pathlib.Path(PREVIEW).write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0))
                                  + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))
print(len(buildings), "batiments,", len(landmarks), "monuments,", len(roads), "rues,", len(paths), "passages,",
      len(squares), "places,", len(trams), "lignes de tram,", out.stat().st_size, "octets")
print("rues : %.1f km" % (sum(math.dist(a, b) for r in roads for a, b in zip(r["points"], r["points"][1:])) / 1000))
