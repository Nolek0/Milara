"""Transforme un modele glTF (.glb) en fichier du jeu (.mdl) : sommets compacts et texture BC3.

Usage : blender -b --factory-startup -P tools/convert_model.py -- entree.glb sortie.mdl
Blender ne sert qu'a lire l'image. Un seul materiau, une seule texture par modele.
"""
import json
import pathlib
import struct
import sys
import tempfile

import bpy
import numpy as np

SOURCE, TARGET = (pathlib.Path(a) for a in sys.argv[sys.argv.index("--") + 1:][:2])
data = SOURCE.read_bytes()
magic, _, _ = struct.unpack_from("<4sII", data)
assert magic == b"glTF", "fichier .glb attendu"
length, _ = struct.unpack_from("<II", data, 12)
gltf = json.loads(data[20:20 + length])
binary = data[20 + length + 8:]
TYPES = {5120: np.int8, 5121: np.uint8, 5122: np.int16, 5123: np.uint16, 5125: np.uint32, 5126: np.float32}
COUNTS = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def accessor(index):
    a = gltf["accessors"][index]
    view = gltf["bufferViews"][a["bufferView"]]
    kind, n = np.dtype(TYPES[a["componentType"]]), COUNTS[a["type"]]
    start = view.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = view.get("byteStride", kind.itemsize * n)
    raw = np.ndarray((a["count"], n), kind, binary, start, (stride, kind.itemsize)).copy()
    if a.get("normalized"):
        raw = raw.astype(np.float32) / np.iinfo(kind).max
    return raw


def identity(node):
    return not any(k in node for k in ("matrix", "rotation", "translation", "scale", "children"))


assert all(identity(n) for n in gltf["nodes"]), "appliquer les transformations dans Blender"
position, normal, uv, color, index = [], [], [], [], []
base = 0
for mesh in gltf["meshes"]:
    for part in mesh["primitives"]:
        at = part["attributes"]
        p = accessor(at["POSITION"])
        position.append(p)
        normal.append(accessor(at["NORMAL"]))
        uv.append(accessor(at["TEXCOORD_0"]))
        color.append(accessor(at["COLOR_0"])[:, :3] if "COLOR_0" in at else np.ones((len(p), 3)))
        index.append(accessor(part["indices"]).ravel().astype(np.uint32) + base)
        base += len(p)
position, normal, uv, color, index = (np.concatenate(x) for x in (position, normal, uv, color, index))

layout = np.dtype([("p", "<f4", 3), ("n", "i1", 4), ("uv", "<f4", 2), ("c", "u1", 4)])
vertices = np.zeros(len(position), layout)
vertices["p"] = position
vertices["n"][:, :3] = np.round(normal * 127)
vertices["uv"] = uv
vertices["c"][:, :3] = np.clip(np.round(color * 255), 0, 255)
vertices["c"][:, 3] = 255
vertices, inverse = np.unique(vertices, return_inverse=True)
index = inverse.ravel()[index].astype("<u4")

# --- Texture ---
gltf_image = gltf["images"][0]
view = gltf["bufferViews"][gltf_image["bufferView"]]
with tempfile.TemporaryDirectory() as folder:
    png = pathlib.Path(folder) / "t.png"
    png.write_bytes(binary[view.get("byteOffset", 0):view.get("byteOffset", 0) + view["byteLength"]])
    image = bpy.data.images.load(str(png))
    image.alpha_mode = "CHANNEL_PACKED"
    width, height = image.size
    pixels = np.empty(width * height * 4, np.float32)
    image.pixels.foreach_get(pixels)
pixels = np.flipud(pixels.reshape(height, width, 4))  # haut en premier, comme en glTF
assert width == height and width & (width - 1) == 0, "texture carree, puissance de 2"


def bc3(rgba):
    """Compression BC3 : couleur sur 8 octets, alpha (brillance) sur 8 octets, par bloc 4 x 4."""
    h, w = rgba.shape[:2]
    blocks = rgba.reshape(h // 4, 4, w // 4, 4, 4).swapaxes(1, 2).reshape(-1, 16, 4)
    a = np.round(blocks[..., 3] * 255).astype(np.int32)
    a0, a1 = a.max(1), a.min(1)
    ramp = [a0, a1] + [((7 - i) * a0 + i * a1) // 7 for i in range(1, 7)]
    ai = np.abs(a[..., None] - np.stack(ramp, 1)[:, None, :]).argmin(2).astype(np.uint64)
    abits = np.zeros(len(a), np.uint64)
    for i in range(16):
        abits |= ai[:, i] << np.uint64(3 * i)
    alpha = a0.astype(np.uint64) | a1.astype(np.uint64) << np.uint64(8) | abits << np.uint64(16)

    c = blocks[..., :3] * 255
    mean = c.mean(1, keepdims=True)
    d = c - mean
    axis = np.ones((len(c), 3)) / 3 ** 0.5
    cov = np.einsum("bki,bkj->bij", d, d)
    for _ in range(6):
        axis = np.einsum("bij,bj->bi", cov, axis) + 1e-6
        axis /= np.linalg.norm(axis, axis=1, keepdims=True)
    t = np.einsum("bki,bi->bk", d, axis)
    e0 = np.clip(mean[:, 0] + axis * t.max(1, keepdims=True), 0, 255)
    e1 = np.clip(mean[:, 0] + axis * t.min(1, keepdims=True), 0, 255)

    def pack(e):
        q = np.round(e / 255 * np.array([31, 63, 31])).astype(np.uint32)
        return q[:, 0] << 11 | q[:, 1] << 5 | q[:, 2]

    def unpack(v):
        return np.stack([(v >> 11) * 255 / 31, (v >> 5 & 63) * 255 / 63, (v & 31) * 255 / 31], 1)

    v0, v1 = pack(e0), pack(e1)
    v0, v1 = np.maximum(v0, v1), np.minimum(v0, v1)
    u0, u1 = unpack(v0), unpack(v1)
    palette = np.stack([u0, u1, (2 * u0 + u1) / 3, (u0 + 2 * u1) / 3], 1)
    ci = ((c[:, :, None] - palette[:, None]) ** 2).sum(3).argmin(2).astype(np.uint64)
    cbits = np.zeros(len(c), np.uint64)
    for i in range(16):
        cbits |= ci[:, i] << np.uint64(2 * i)
    rgb = v0.astype(np.uint64) | v1.astype(np.uint64) << np.uint64(16) | cbits << np.uint64(32)
    return np.stack([alpha, rgb], 1).astype("<u8").tobytes()


# Petits niveaux calcules en lumiere lineaire, arret a 16 pixels : les cases ne se melangent pas.
mips, level = [], pixels.astype(np.float64)
level[..., :3] = np.clip(level[..., :3], 0, 1) ** 2.2
while level.shape[0] >= 16:
    shown = level.copy()
    shown[..., :3] = shown[..., :3] ** (1 / 2.2)
    mips.append(bc3(shown))
    n = level.shape[0] // 2
    level = level.reshape(n, 2, n, 2, 4).mean((1, 3))

TARGET.parent.mkdir(parents=True, exist_ok=True)
with open(TARGET, "wb") as out:
    out.write(struct.pack("<4sIIIII6f", b"MILM", 1, len(vertices), len(index), width, len(mips),
                          *position.min(0), *position.max(0)))
    out.write(vertices.tobytes())
    out.write(index.tobytes())
    for mip in mips:
        out.write(mip)
print("MODELE", len(vertices), "sommets", len(index) // 3, "triangles", len(mips), "niveaux", TARGET.stat().st_size, "octets")
