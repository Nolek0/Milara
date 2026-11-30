"""Fabrique un immeuble texture de test, en glTF.

Usage : blender -b --factory-startup -P tools/make_building.py -- sortie.glb largeur hauteur profondeur
Repere Blender : facade vers -y, origine au pied de la facade, au milieu. Metres.
Les textures sont dessinees ici par calcul, rien n'est telecharge.
"""
import math
import sys

import bpy
import numpy as np

args = sys.argv[sys.argv.index("--") + 1:]
OUT, WIDTH, HEIGHT, DEPTH = args[0], float(args[1]), float(args[2]), float(args[3])
SIZE = 1024
rng = np.random.default_rng(11)


# --- Texture : 16 cases de 256 pixels. Alpha = brillance (vitres). ---

def noise(h, w, cell):
    grid = rng.random((h // cell + 2, w // cell + 2))
    y, x = np.mgrid[0:h, 0:w] / cell
    iy, ix = y.astype(int), x.astype(int)
    fy, fx = y - iy, x - ix
    fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
    return ((grid[iy, ix] * (1 - fx) + grid[iy, ix + 1] * fx) * (1 - fy)
            + (grid[iy + 1, ix] * (1 - fx) + grid[iy + 1, ix + 1] * fx) * fy)


def flat(color, grain, h=256, w=256):
    n = (noise(h, w, 4) - 0.5) * grain + (noise(h, w, 32) - 0.5) * grain * 1.4
    out = np.empty((h, w, 4))
    out[..., :3] = np.array(color) * (1 + n[..., None])
    out[..., 3] = 0.0
    return out


def plaster():
    return flat((0.80, 0.63, 0.44), 0.12)


def stone():
    t = flat((0.62, 0.57, 0.50), 0.18)
    for row in range(4):
        y = row * 64
        t[y:y + 3, :, :3] *= 0.62
        for x in range((row % 2) * 64, 256, 128):
            t[y:y + 64, x:x + 3, :3] *= 0.62
    return t


def window():
    t = flat((0.30, 0.22, 0.15), 0.10)  # cadre en bois
    glass = flat((0.10, 0.14, 0.19), 0.25)
    glass[..., :3] *= np.linspace(1.5, 0.7, 256)[:, None, None]
    glass[..., 3] = 1.0
    for y0, y1 in ((14, 82), (90, 162), (170, 242)):
        for x0, x1 in ((16, 121), (135, 240)):
            t[y0:y1, x0:x1] = glass[y0:y1, x0:x1]
    return t


def shutter():
    t = flat((0.16, 0.30, 0.24), 0.10)
    for y in range(20, 236, 12):
        t[y:y + 4, 24:232, :3] *= 0.5
        t[y + 4:y + 6, 24:232, :3] *= 1.35
    return t


def door():
    t = flat((0.30, 0.17, 0.10), 0.16)
    for x0, x1 in ((18, 120), (136, 238)):
        for y0, y1 in ((20, 110), (126, 236)):
            t[y0:y1, x0:x1, :3] *= 0.8
            t[y0:y0 + 4, x0:x1, :3] *= 0.5
            t[y1 - 4:y1, x0:x1, :3] *= 1.5
    t[:, 126:130, :3] *= 0.3
    t[124:134, 110:118, :3] = (0.75, 0.60, 0.25)
    return t


def shop():
    t = flat((0.10, 0.10, 0.11), 0.10)
    glass = flat((0.16, 0.17, 0.18), 0.3)
    glass[150:, :, :3] = flat((0.42, 0.30, 0.18), 0.5)[150:, :, :3]  # etageres
    glass[..., 3] = 0.9
    t[14:244, 12:244] = glass[14:244, 12:244]
    t[:, 125:131, :] = (0.10, 0.10, 0.11, 0.0)
    return t


def roof():
    t = flat((0.50, 0.26, 0.17), 0.22)
    for y in range(0, 256, 32):
        t[y:y + 5, :, :3] *= 0.5
    for x in range(0, 256, 16):
        t[:, x:x + 3, :3] *= 0.75
    return t


def awning():
    t = flat((0.62, 0.15, 0.13), 0.08)
    for x in range(0, 256, 64):
        t[:, x:x + 32, :3] = flat((0.86, 0.82, 0.74), 0.08)[:, x:x + 32, :3]
    return t


TILES = {"plaster": plaster(), "stone": stone(), "window": window(), "shutter": shutter(),
         "door": door(), "shop": shop(), "roof": roof(), "awning": awning(),
         "metal": flat((0.13, 0.14, 0.15), 0.15), "trim": flat((0.74, 0.69, 0.60), 0.10)}
atlas = np.full((SIZE, SIZE, 4), 0.5)
place = {}
for i, (name, tile) in enumerate(TILES.items()):
    row, col = divmod(i, 4)
    atlas[row * 256:row * 256 + 256, col * 256:col * 256 + 256] = np.clip(tile, 0, 1)
    place[name] = (col, row)

image = bpy.data.images.new("facade", SIZE, SIZE, alpha=True)
image.alpha_mode = "CHANNEL_PACKED"
image.pixels.foreach_set(np.flipud(atlas).astype(np.float32).ravel())
image.file_format = "PNG"
image.pack()

# --- Geometrie ---

verts, faces, uvs, shades = [], [], [], []


def quad(points, tile, shade=1.0, repeat=None):
    """4 points dans le sens inverse des aiguilles vus de dehors. La case remplit la face."""
    start = len(verts)
    verts.extend(points)
    faces.append((start, start + 1, start + 2, start + 3))
    col, row = place[tile]
    u1, v1 = repeat or (1.0, 1.0)
    m = 6 / 256  # marge contre le melange des cases au loin
    for (u, v), z in zip(((0, 0), (u1, 0), (u1, v1), (0, v1)), points):
        u, v = m + u * (1 - 2 * m), m + v * (1 - 2 * m)
        uvs.append(((col + u) / 4, 1 - (row + 1 - v) / 4))
        # plus sombre au pied du mur : lumiere pre-calculee tres simple
        shades.append(shade * (0.72 + 0.28 * min(z[2] / 2.0, 1.0)))


def front(x0, x1, z0, z1, y, tile, shade=1.0, part=None):
    quad([(x0, y, z0), (x1, y, z0), (x1, y, z1), (x0, y, z1)], tile, shade, part)


def box(x0, x1, y0, y1, z0, z1, tile, shade=1.0):
    front(x0, x1, z0, z1, y0, tile, shade, (min((x1 - x0) / 2, 1), min((z1 - z0) / 2, 1)))
    quad([(x1, y0, z0), (x1, y1, z0), (x1, y1, z1), (x1, y0, z1)], tile, shade * 0.95, (0.2, 1))
    quad([(x0, y1, z0), (x0, y0, z0), (x0, y0, z1), (x0, y1, z1)], tile, shade * 0.95, (0.2, 1))
    quad([(x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)], tile, shade, (1, 0.2))
    quad([(x0, y1, z0), (x1, y1, z0), (x1, y0, z0), (x0, y0, z0)], tile, shade * 0.55, (1, 0.2))


def opening(x0, x1, z0, z1, ox0, ox1, oz0, oz1, wall, fill, depth):
    """Un pan de mur avec une ouverture en retrait."""
    front(x0, ox0, z0, z1, 0, wall, 1, (0.3, 1))
    front(ox1, x1, z0, z1, 0, wall, 1, (0.3, 1))
    if oz0 > z0:
        front(ox0, ox1, z0, oz0, 0, wall, 1, (0.5, 0.4))
    front(ox0, ox1, oz1, z1, 0, wall, 1, (0.5, 0.4))
    quad([(ox0, 0, oz0), (ox0, depth, oz0), (ox0, depth, oz1), (ox0, 0, oz1)], wall, 0.75, (0.2, 1))
    quad([(ox1, depth, oz0), (ox1, 0, oz0), (ox1, 0, oz1), (ox1, depth, oz1)], wall, 0.75, (0.2, 1))
    quad([(ox0, 0, oz0), (ox1, 0, oz0), (ox1, depth, oz0), (ox0, depth, oz0)], wall, 0.85, (1, 0.2))
    quad([(ox0, depth, oz1), (ox1, depth, oz1), (ox1, 0, oz1), (ox0, 0, oz1)], wall, 0.5, (1, 0.2))
    front(ox0, ox1, oz0, oz1, depth, fill, 0.95)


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

mesh = bpy.data.meshes.new("immeuble")
mesh.from_pydata(verts, [], faces)
layer = mesh.uv_layers.new(name="UVMap")
layer.data.foreach_set("uv", np.array(uvs, dtype=np.float32).ravel())
color = mesh.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
rgba = np.ones((len(shades), 4), dtype=np.float32)
rgba[:, :3] = np.array(shades, dtype=np.float32)[:, None]
color.data.foreach_set("color", rgba.ravel())

material = bpy.data.materials.new("facade")
material.use_nodes = True
nodes, links = material.node_tree.nodes, material.node_tree.links
texture = nodes.new("ShaderNodeTexImage")
texture.image = image
shader = nodes["Principled BSDF"]
links.new(texture.outputs["Color"], shader.inputs["Base Color"])
mesh.materials.append(material)
for item in list(bpy.data.objects):
    bpy.data.objects.remove(item)
bpy.context.scene.collection.objects.link(bpy.data.objects.new("immeuble", mesh))
bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_yup=True,
                          export_vertex_color="ACTIVE", export_image_format="AUTO")
print("IMMEUBLE", len(faces) * 2, "triangles", bays, "travees", floors, "etages")
