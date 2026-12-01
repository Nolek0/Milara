"""Assemble les photos de matieres en un fichier du jeu : assets/textures/materials.mta.

Usage : blender -b --factory-startup -P tools/make_materials.py -- dossier_photos sortie.mta
Photos Poly Haven (CC0, voir docs/credits.md), en 1k : nom_Diffuse.jpg, nom_nor_gl.jpg, nom_Rough.jpg.
Couleur en BC3 (alpha = poli), relief en BC5, mipmaps compris.
"""
import pathlib
import struct
import sys

import bpy
import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from materials import LAYERS  # noqa: E402

SOURCE, TARGET = (pathlib.Path(a) for a in sys.argv[sys.argv.index("--") + 1:][:2])
SIZE = 1024
rng = np.random.default_rng(5)


def photo(name, kind):
    image = bpy.data.images.load(str(SOURCE / f"{name}_{kind}.jpg"))
    image.colorspace_settings.name = "Non-Color"  # valeurs du fichier, sans conversion
    if tuple(image.size) != (SIZE, SIZE):
        image.scale(SIZE, SIZE)
    data = np.empty(SIZE * SIZE * 4, np.float32)
    image.pixels.foreach_get(data)
    return np.flipud(data.reshape(SIZE, SIZE, 4)).astype(np.float64)[..., :3]


def neutral(color, mean=0.75):
    """Enleve la teinte et la luminosite moyennes : la couleur vient ensuite du modele."""
    return np.clip(color * (mean / color.mean((0, 1))), 0, 1)


def load(name):
    return photo(name, "Diffuse"), photo(name, "nor_gl")[..., :2], 1.0 - photo(name, "Rough")[..., 0]


def flat_normal():
    return np.full((SIZE, SIZE, 2), 0.5)


def slope(height, strength):
    """Relief calcule a partir d'une hauteur, convention OpenGL."""
    dx = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * strength
    dy = (np.roll(height, -1, 0) - np.roll(height, 1, 0)) * strength
    n = np.stack([-dx, dy, np.ones_like(dx)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n[..., :2] * 0.5 + 0.5


def layer(name, spec):
    if "photo" in spec:
        color, normal, polish = load(spec["photo"])
        if spec.get("neutral"):
            color = neutral(color)
        return color, normal, polish
    if name == "shutter":  # lames peintes sur le grain du vrai bois
        wood, wood_normal, _ = load("wood_cabinet_worn_long")
        wood = neutral(np.repeat(wood.mean(-1, keepdims=True), 3, -1), 0.78)
        y, x = np.mgrid[0:SIZE, 0:SIZE] / SIZE
        inside = (x > 0.12) & (x < 0.88) & (y > 0.04) & (y < 0.96) & (np.abs(y - 0.5) > 0.025)
        phase = (y * 26) % 1.0
        height = np.where(inside, phase * 0.9 - 0.4, 1.0)
        shade = np.where(inside, 0.62 + 0.38 * phase, 1.0)
        normal = np.clip(slope(height, 1.2) + (wood_normal - 0.5) * 0.4, 0, 1)
        return 0.6 * wood * shade[..., None] + 0.4 * 0.78 * shade[..., None], normal, np.full((SIZE, SIZE), 0.35)
    if name == "glass":
        y = np.linspace(1.0, 0.6, SIZE)[:, None, None]
        return np.ones((SIZE, SIZE, 3)) * np.array([0.13, 0.16, 0.19]) * y, flat_normal(), np.ones((SIZE, SIZE))
    if name == "awning":  # toile rayee, trame fine
        x = np.mgrid[0:SIZE, 0:SIZE][1] / SIZE
        stripe = ((x * 8) % 2 < 1)[..., None]
        weave = 1 + 0.10 * (rng.random((SIZE, SIZE, 1)) - 0.5)
        color = np.where(stripe, [0.55, 0.10, 0.10], [0.86, 0.82, 0.74]) * weave
        return np.clip(color, 0, 1), slope(weave[..., 0], 3.0), np.full((SIZE, SIZE), 0.1)
    if name == "metal":  # fer forge peint
        grain = 1 + 0.12 * (rng.random((SIZE, SIZE)) - 0.5)
        return np.repeat((0.16 * grain)[..., None], 3, -1), slope(grain, 1.5), np.full((SIZE, SIZE), 0.45)
    if name in ("leafcard", "foliage"):
        return leaves(name == "leafcard")
    if name == "coat":  # peinture : tres fin grain d'orange
        g = rng.random((SIZE, SIZE))
        for _ in range(3):
            g = (g + np.roll(g, 1, 0) + np.roll(g, 1, 1) + np.roll(g, (1, 1), (0, 1))) / 4
        g = (g - g.mean()) / g.std()
        return np.repeat(np.clip(0.74 + 0.012 * g, 0, 1)[..., None], 3, -1), slope(g, 0.10), np.full((SIZE, SIZE), 0.45)
    raise ValueError(name)


def leaves(cut):
    """Feuilles dessinees une a une : grappe decoupee, ou feuillage qui se repete."""
    r = np.random.default_rng(21 if cut else 22)
    y, x = np.mgrid[0:SIZE, 0:SIZE] / SIZE
    color = np.ones((SIZE, SIZE, 3)) * np.array([0.40, 0.46, 0.30]) * (1.0 if cut else 0.45)
    height, alpha = np.zeros((SIZE, SIZE)), np.zeros((SIZE, SIZE))
    count = 170 if cut else 900
    for k in range(count):
        if cut:
            a, d = r.uniform(0, 6.283), 0.40 * np.sqrt(r.random())
            cx, cy = 0.5 + d * np.cos(a), 0.5 + d * np.sin(a)
            turn = a + r.normal(0, 0.7)
        else:
            cx, cy, turn = r.random(), r.random(), r.uniform(0, 6.283)
        length, depth = r.uniform(0.050, 0.085), k / count
        dx, dy = x - cx, y - cy
        if not cut:
            dx, dy = (dx + 0.5) % 1 - 0.5, (dy + 0.5) % 1 - 0.5
        u = (dx * np.cos(turn) + dy * np.sin(turn)) / length
        v = (-dx * np.sin(turn) + dy * np.cos(turn)) / length
        half_ = 0.52 * np.sqrt(np.clip(1 - u * u, 0, 1)) * (1 - 0.28 * u)  # ovale, pointu au bout
        inside = (np.abs(u) < 1) & (np.abs(v) < half_)
        tone = r.uniform(0.72, 1.18) * (0.62 + 0.45 * depth)
        hue = np.array([0.84 + r.uniform(-0.10, 0.12), 1.0, 0.52 + r.uniform(-0.08, 0.08)]) * 0.72
        vein = 1 + 0.16 * np.exp(-(v / 0.06) ** 2) - 0.06 * (np.sin((u * 5 - np.abs(v) * 4) * 6.283) > 0.6)
        shade = tone * vein * (0.92 + 0.16 * np.clip(v / np.maximum(half_, 1e-3), -1, 1))
        color = np.where(inside[..., None], hue * shade[..., None], color)
        height = np.where(inside, depth + 0.25 * (1 - np.abs(v) / np.maximum(half_, 1e-3)), height)
        alpha = np.where(inside, 1.0, alpha)
    return np.clip(color, 0, 1), slope(height, 2.0), alpha if cut else np.full((SIZE, SIZE), 0.12)


def blocks(channel):
    h, w = channel.shape
    if h < 4:  # les tout petits niveaux remplissent un bloc
        channel = np.tile(channel, (4 // h, 4 // w))
        h = w = 4
    return channel.reshape(h // 4, 4, w // 4, 4).swapaxes(1, 2).reshape(-1, 16)


def bc4(channel):
    a = np.round(blocks(channel) * 255).astype(np.int32)
    a0, a1 = a.max(1), a.min(1)
    ramp = [a0, a1] + [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)]
    index = np.abs(a[..., None] - np.stack(ramp, 1)[:, None, :]).argmin(2).astype(np.uint64)
    bits = np.zeros(len(a), np.uint64)
    for i in range(16):
        bits |= index[:, i] << np.uint64(3 * i)
    return a0.astype(np.uint64) | a1.astype(np.uint64) << np.uint64(8) | bits << np.uint64(16)


def bc1(color):
    c = np.stack([blocks(color[..., i]) for i in range(3)], -1) * 255
    mean = c.mean(1, keepdims=True)
    d = c - mean
    cov = np.einsum("bki,bkj->bij", d, d)
    axis = np.ones((len(c), 3)) / 3 ** 0.5
    for _ in range(6):
        axis = np.einsum("bij,bj->bi", cov, axis) + 1e-6
        axis /= np.linalg.norm(axis, axis=1, keepdims=True)
    t = np.einsum("bki,bi->bk", d, axis)
    ends = [np.clip(mean[:, 0] + axis * v[:, None], 0, 255) for v in (t.max(1), t.min(1))]
    packed = []
    for e in ends:
        q = np.round(e / 255 * np.array([31, 63, 31])).astype(np.uint32)
        packed.append(q[:, 0] << 11 | q[:, 1] << 5 | q[:, 2])
    v0, v1 = np.maximum(*packed), np.minimum(*packed)
    u0, u1 = (np.stack([(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31], 1) for v in (v0, v1))
    palette = np.stack([u0, u1, (2 * u0 + u1) / 3, (u0 + 2 * u1) / 3], 1)
    index = ((c[:, :, None] - palette[:, None]) ** 2).sum(3).argmin(2).astype(np.uint64)
    bits = np.zeros(len(c), np.uint64)
    for i in range(16):
        bits |= index[:, i] << np.uint64(2 * i)
    return v0.astype(np.uint64) | v1.astype(np.uint64) << np.uint64(16) | bits << np.uint64(32)


def join(first, second):
    return np.stack([first, second], 1).astype("<u8").tobytes()


def half(data):
    n = data.shape[0] // 2
    return data.reshape(n, 2, n, 2, *data.shape[2:]).mean((1, 3))


mips = 11  # de 1024 a 1 pixel
albedo = [[] for _ in range(mips)]
relief = [[] for _ in range(mips)]
for name, spec in LAYERS.items():
    color, normal, polish = layer(name, spec)
    color, n = np.clip(color, 0, 1) ** 2.2, normal * 2 - 1
    cover = (polish > 0.4).mean()
    for m in range(mips):
        if name == "leafcard" and 0 < m < 8:  # garde la meme quantite de feuilles au loin
            lo, hi = 0.3, 6.0
            for _ in range(18):
                k = (lo + hi) / 2
                lo, hi = (k, hi) if (np.clip(polish * k, 0, 1) > 0.4).mean() < cover else (lo, k)
            shown = np.clip(polish * lo, 0, 1)
        else:
            shown = polish
        albedo[m].append(join(bc4(shown), bc1(color ** (1 / 2.2))))
        relief[m].append(join(bc4(np.clip(n[..., 0] * 0.5 + 0.5, 0, 1)), bc4(np.clip(n[..., 1] * 0.5 + 0.5, 0, 1))))
        if m + 1 < mips:
            color, n, polish = half(color), half(n), half(polish)
    print("MATIERE", name, flush=True)

TARGET.parent.mkdir(parents=True, exist_ok=True)
with open(TARGET, "wb") as out:
    out.write(struct.pack("<4sIIII", b"MILT", 1, SIZE, len(LAYERS), mips))
    for group in (albedo, relief):
        for level in group:
            for data in level:
                out.write(data)
print("MATIERES", len(LAYERS), TARGET.stat().st_size, "octets")
