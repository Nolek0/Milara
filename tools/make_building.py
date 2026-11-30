"""Fabrique un immeuble de test, en glTF.

Usage : blender -b --factory-startup -P tools/make_building.py -- sortie.glb largeur hauteur profondeur
Repere Blender : facade vers -y, origine au pied de la facade, au milieu. Metres.
Les matieres (tools/materials.py) sont appliquees en metres ; la 2e carte UV porte le numero de matiere.
"""
import pathlib
import sys

import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from materials import LAYERS  # noqa: E402

args = sys.argv[sys.argv.index("--") + 1:]
OUT, WIDTH, HEIGHT, DEPTH = args[0], float(args[1]), float(args[2]), float(args[3])

# Teintes (lumiere lineaire) des matieres neutres et peintes.
TINT = {"plaster": (0.98, 0.62, 0.30), "trim": (0.98, 0.90, 0.76), "shutter": (0.13, 0.30, 0.20),
        "stone": (1.0, 0.95, 0.9), "wood": (0.85, 0.75, 0.65)}
NUMBER = {name: i for i, name in enumerate(LAYERS)}
NUMBER["shop"] = 64  # vitrine : faux interieur dessine par box.frag, sans photo

verts, faces, uvs, layers, shades = [], [], [], [], []


def cuts(length):
    """Decoupe une longueur : fin pres des bords, la ou l'occlusion change vite."""
    if length < 0.45:
        return [0.0, 1.0]
    inner = max(1, round((length - 0.3) / 1.1))
    return [0.0] + [(0.15 + (length - 0.3) * i / inner) / length for i in range(inner + 1)] + [1.0]


def wall_(points, tile, shade=1.0):
    """Un mur decoupe, pour que l'occlusion par sommet soit precise."""
    a, b, c, d = (np.array(p, float) for p in points)
    us, vs = cuts(np.linalg.norm(b - a)), cuts(np.linalg.norm(d - a))

    def at(u, v):
        return tuple((a * (1 - u) + b * u) * (1 - v) + (d * (1 - u) + c * u) * v)

    for u0, u1 in zip(us, us[1:]):
        for v0, v1 in zip(vs, vs[1:]):
            quad([at(u0, v0), at(u1, v0), at(u1, v1), at(u0, v1)], tile, shade)


def quad(points, tile, shade=1.0, repeat=None):
    """4 points dans le sens inverse des aiguilles vus de dehors."""
    start = len(verts)
    verts.extend(points)
    faces.append((start, start + 1, start + 2, start + 3))
    scale = LAYERS[tile]["scale"] if tile in LAYERS else 0.0
    p = np.array(points)
    side = p[1] - p[0]
    side = side / (np.linalg.norm(side) or 1)
    up = p[3] - p[0]
    up = up - side * up.dot(side)
    up = up / (np.linalg.norm(up) or 1)
    tint = np.array(TINT.get(tile, (1, 1, 1)))
    for corner, point in zip(((0, 0), (1, 0), (1, 1), (0, 1)), p):
        uvs.append((point.dot(side) / scale, point.dot(up) / scale) if scale else corner)
        layers.append([NUMBER[tile] / 255.0, 1.0])
        shades.append(tint)


def front(x0, x1, z0, z1, y, tile, shade=1.0, part=None):
    quad([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], tile, shade, part)


def box(x0, x1, y0, y1, z0, z1, tile, shade=1.0):
    c = min(0.025, (x1 - x0) * 0.2, (y1 - y0) * 0.3, (z1 - z0) * 0.2)
    if min(x1 - x0, y1 - y0, z1 - z0) < 0.055:
        c = 0.0  # barreaux et croisillons : trop fins pour un biseau
    if c > 0:
        # face avant rentree, puis 4 biseaux autour
        a0, a1, b0, b1, y = x0 + c, x1 - c, z0 + c, z1 - c, y0 + c
        front(a0, a1, b0, b1, y0, tile)
        quad([(a0, y0, b1), (a1, y0, b1), (x1, y, z1), (x0, y, z1)], tile)
        quad([(x0, y, z0), (x1, y, z0), (a1, y0, b0), (a0, y0, b0)], tile)
        quad([(a1, y0, b0), (x1, y, z0), (x1, y, z1), (a1, y0, b1)], tile)
        quad([(x0, y, z0), (a0, y0, b0), (a0, y0, b1), (x0, y, z1)], tile)
        y0 = y
    else:
        front(x0, x1, z0, z1, y0, tile, shade)
    quad([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], tile, shade * 0.95)
    quad([(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], tile, shade * 0.95)
    quad([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], tile, shade)
    quad([(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)], tile, shade * 0.55)


def glazing(x0, x1, z0, z1, y, columns, rows, tile="wood", pane="glass"):
    """Une fenetre : vitre unique, cadre et croisillons en relief."""
    front(x0, x1, z0, z1, y, pane)
    bar, out = 0.055, y - 0.05
    for i in range(columns + 1):
        x = x0 + (x1 - x0 - bar) * i / columns
        box(x, x + bar, out, y, z0, z1, tile)
    for i in range(rows + 1):
        z = z0 + (z1 - z0 - bar) * i / rows
        box(x0, x1, out + 0.01, y, z, z + bar, tile)


def opening(x0, x1, z0, z1, ox0, ox1, oz0, oz1, wall, fill, depth):
    """Un pan de mur avec une ouverture en retrait."""
    def part(a, b, c, d):
        wall_([(a, 0, c), (b, 0, c), (b, 0, d), (a, 0, d)], wall)

    # l'arete de l'ouverture est coupee en biseau
    c = 0.03
    e0, e1, g1 = ox0 - c, ox1 + c, oz1 + c
    g0 = oz0 - c if oz0 > z0 else oz0
    part(x0, e0, z0, z1)
    part(e1, x1, z0, z1)
    if oz0 > z0:
        part(e0, e1, z0, g0)
        quad([(e0, 0, g0), (e1, 0, g0), (ox1, c, oz0), (ox0, c, oz0)], wall)
    part(e0, e1, g1, z1)
    quad([(ox0, c, oz1), (ox1, c, oz1), (e1, 0, g1), (e0, 0, g1)], wall)
    quad([(e0, 0, g0), (ox0, c, oz0), (ox0, c, oz1), (e0, 0, g1)], wall)
    quad([(ox1, c, oz0), (e1, 0, g0), (e1, 0, g1), (ox1, c, oz1)], wall)
    quad([(ox0, c, oz0), (ox0, depth, oz0), (ox0, depth, oz1), (ox0, c, oz1)], wall, 0.75)
    quad([(ox1, depth, oz0), (ox1, c, oz0), (ox1, c, oz1), (ox1, depth, oz1)], wall, 0.75)
    quad([(ox0, c, oz0), (ox1, c, oz0), (ox1, depth, oz0), (ox0, depth, oz0)], wall, 0.85)
    quad([(ox0, depth, oz1), (ox1, depth, oz1), (ox1, c, oz1), (ox0, c, oz1)], wall, 0.5)
    if fill == "window":
        glazing(ox0, ox1, oz0, oz1, depth, 2, 3)
    elif fill == "shop":
        glazing(ox0, ox1, oz0, oz1, depth, 2, 1, "metal", "shop")
    else:  # porte a panneaux
        front(ox0, ox1, oz0, oz1, depth, "wood", 0.8)
        mid = (ox0 + ox1) / 2
        for a, b in ((ox0 + 0.1, mid - 0.08), (mid + 0.08, ox1 - 0.1)):
            for c, d in ((0.2, 1.0), (1.2, 2.7)):
                box(a, b, depth - 0.05, depth, oz0 + c, oz0 + d, "wood")
        box(mid - 0.03, mid + 0.03, depth - 0.07, depth, oz0, oz1, "wood", 0.6)


half = WIDTH / 2
GROUND = 4.2
bays = max(3, round(WIDTH / 2.7))
bay = WIDTH / bays
floors = max(1, round((HEIGHT - GROUND) / 3.3))
storey = (HEIGHT - GROUND) / floors

for b in range(bays):
    x0 = -half + b * bay
    x1, mid = x0 + bay, x0 + bay / 2
    if b == bays // 2:
        opening(x0, x1, 0, GROUND, mid - 0.85, mid + 0.85, 0.0, 3.0, "stone", "door", 0.35)
    else:
        opening(x0, x1, 0, GROUND, mid - bay * 0.38, mid + bay * 0.38, 0.5, 3.1, "stone", "shop", 0.18)
        # store en toile
        a, c = mid - bay * 0.42, mid + bay * 0.42
        quad([(a, -1.0, 2.75), (c, -1.0, 2.75), (c, -0.02, 3.35), (a, -0.02, 3.35)], "awning")
        quad([(a, -0.02, 3.34), (c, -0.02, 3.34), (c, -1.0, 2.74), (a, -1.0, 2.74)], "awning", 0.45)
        quad([(a, -1.0, 2.52), (c, -1.0, 2.52), (c, -1.0, 2.75), (a, -1.0, 2.75)], "awning", 0.9, (1, 0.2))
    for f in range(floors):
        z0 = GROUND + f * storey
        z1 = z0 + storey
        w0, w1, s0, s1 = mid - 0.55, mid + 0.55, z0 + 0.75, z0 + 2.55
        balcony = f == 0 and b % 2 == 0
        if balcony:
            s0 = z0 + 0.15
        opening(x0, x1, z0, z1, w0, w1, s0, s1, "plaster", "window", 0.22)
        box(w0 - 0.14, w1 + 0.14, -0.10, 0.0, s1, s1 + 0.20, "trim")
        if not balcony:
            box(w0 - 0.14, w1 + 0.14, -0.16, 0.0, s0 - 0.12, s0, "trim")
        for side in (w0 - 0.57, w1 + 0.02):  # volets ouverts
            box(side, side + 0.55, -0.06, 0.0, s0, s1, "shutter")
        if balcony:
            e0, e1 = mid - 1.05, mid + 1.05
            box(e0, e1, -0.85, 0.0, z0 - 0.02, z0 + 0.13, "trim")
            box(e0, e1, -0.85, -0.80, z0 + 1.05, z0 + 1.10, "metal")
            for k in range(13):
                p = e0 + k * (e1 - e0 - 0.03) / 12
                box(p, p + 0.03, -0.84, -0.81, z0 + 0.13, z0 + 1.05, "metal")
            for p in (e0, e1 - 0.04):
                box(p, p + 0.04, -0.82, 0.0, z0 + 1.05, z0 + 1.10, "metal")

# Bandeaux, pilastres d'angle et corniche.
box(-half, half, -0.14, 0.0, GROUND - 0.25, GROUND, "trim")
box(-half, half, -0.10, 0.0, HEIGHT - storey - 0.1, HEIGHT - storey + 0.06, "trim")
for x in (-half, half - 0.4):
    box(x, x + 0.4, -0.07, 0.0, GROUND, HEIGHT, "stone")
box(-half, half, -0.32, 0.0, HEIGHT - 0.12, HEIGHT + 0.12, "trim")
box(-half - 0.02, half + 0.02, -0.50, 0.0, HEIGHT + 0.12, HEIGHT + 0.32, "trim")

# Cotes, arriere et toit a deux pans.
steps = max(1, round(DEPTH / 4))
rows = max(1, round(HEIGHT / 4))
for r in range(rows):
    z0, z1 = HEIGHT * r / rows, HEIGHT * (r + 1) / rows
    for s in range(steps):
        y0, y1 = DEPTH * s / steps, DEPTH * (s + 1) / steps
        quad([(half, y0, z0), (half, y1, z0), (half, y1, z1), (half, y0, z1)], "plaster")
        quad([(-half, y1, z0), (-half, y0, z0), (-half, y0, z1), (-half, y1, z1)], "plaster")
    for b in range(bays):
        x0 = -half + b * bay
        quad([(x0 + bay, DEPTH, z0), (x0, DEPTH, z0), (x0, DEPTH, z1), (x0 + bay, DEPTH, z1)], "plaster")
top, ridge = HEIGHT + 0.32, HEIGHT + 2.3
for b in range(bays):
    x0, x1 = -half + b * bay, -half + (b + 1) * bay
    quad([(x0, -0.5, top), (x1, -0.5, top), (x1, DEPTH / 2, ridge), (x0, DEPTH / 2, ridge)], "roof")
    quad([(x1, DEPTH, top), (x0, DEPTH, top), (x0, DEPTH / 2, ridge), (x1, DEPTH / 2, ridge)], "roof")
for x, order in ((half, 1), (-half, -1)):
    tri = [(x, 0, HEIGHT), (x, DEPTH, HEIGHT), (x, DEPTH / 2, ridge), (x, DEPTH / 2, ridge)]
    quad(tri if order > 0 else [tri[1], tri[0], tri[2], tri[3]], "plaster")
for x in (-half * 0.5, half * 0.4):
    box(x, x + 0.8, DEPTH * 0.35, DEPTH * 0.35 + 0.8, HEIGHT + 1.2, HEIGHT + 3.2, "stone")



def bake():
    """Occlusion ambiante par sommet : part du ciel visible, par lancer de rayons."""
    reach = 2.5
    ground = len(verts)
    extra = verts + [(-40, -40, 0), (40, -40, 0), (40, 40, 0), (-40, 40, 0)]
    tree = BVHTree.FromPolygons(extra, faces + [(ground, ground + 1, ground + 2, ground + 3)])
    rng = np.random.default_rng(3)
    u, v = rng.random(48), rng.random(48)
    r, a = np.sqrt(u), 2 * np.pi * v
    rays = np.stack([r * np.cos(a), r * np.sin(a), np.sqrt(1 - u)], 1)
    known = {}
    for face in faces:
        p = np.array([verts[i] for i in face], float)
        n = np.cross(p[1] - p[0], p[2] - p[0])
        if np.linalg.norm(n) < 1e-9:
            continue
        n /= np.linalg.norm(n)
        t = np.cross(n, (0, 0, 1) if abs(n[2]) < 0.9 else (1, 0, 0))
        t /= np.linalg.norm(t)
        world = rays @ np.stack([t, np.cross(n, t), n])
        middle = p.mean(0)
        for i, point in zip(face, p):
            inward = middle - point
            start = point + n * 0.012 + inward * min(0.03 / (np.linalg.norm(inward) + 1e-9), 0.5)
            key = tuple(np.round(np.concatenate([start, n]), 3))
            if key not in known:
                hidden = 0.0
                origin = Vector(start)
                for ray in world:
                    distance = tree.ray_cast(origin, Vector(ray), reach)[3]
                    if distance is not None:
                        hidden += (1.0 - distance / reach) ** 0.7
                known[key] = max(0.0, 1.0 - hidden / len(world))
            layers[i][1] = known[key]


bake()
mesh = bpy.data.meshes.new("immeuble")
mesh.from_pydata(verts, [], faces)
for name, values in (("UVMap", uvs), ("Matiere", layers)):
    mesh.uv_layers.new(name=name).data.foreach_set("uv", np.array(values, dtype=np.float32).ravel())
color = mesh.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
rgba = np.ones((len(shades), 4), dtype=np.float32)
rgba[:, :3] = np.clip(shades, 0, 1)
color.data.foreach_set("color", rgba.ravel())
mesh.materials.append(bpy.data.materials.new("matieres"))
for item in list(bpy.data.objects):
    bpy.data.objects.remove(item)
bpy.context.scene.collection.objects.link(bpy.data.objects.new("immeuble", mesh))
bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_yup=True, export_vertex_color="ACTIVE")
print("IMMEUBLE", len(faces) * 2, "triangles", bays, "travees", floors, "etages")
