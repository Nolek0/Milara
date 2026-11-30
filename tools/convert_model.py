"""Transforme un modele glTF (.glb) en fichier du jeu (.mdl), avec des sommets compacts.

Usage : blender -b --factory-startup -P tools/convert_model.py -- entree.glb sortie.mdl
La 1re carte UV place la matiere, la 2e donne son numero (tools/materials.py) et l'occlusion.
"""
import json
import pathlib
import struct
import sys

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
position, normal, uv, color, layer, index = [], [], [], [], [], []
base = 0
for mesh in gltf["meshes"]:
    for part in mesh["primitives"]:
        at = part["attributes"]
        p = accessor(at["POSITION"])
        position.append(p)
        normal.append(accessor(at["NORMAL"]))
        uv.append(accessor(at["TEXCOORD_0"]))
        color.append(accessor(at["COLOR_0"])[:, :3] if "COLOR_0" in at else np.ones((len(p), 3)))
        layer.append(accessor(at["TEXCOORD_1"]))
        index.append(accessor(part["indices"]).ravel().astype(np.uint32) + base)
        base += len(p)
position, normal, uv, color, layer, index = (np.concatenate(x) for x in (position, normal, uv, color, layer, index))

layout = np.dtype([("p", "<f4", 3), ("n", "i1", 4), ("uv", "<f4", 2), ("c", "u1", 4)])
vertices = np.zeros(len(position), layout)
vertices["p"] = position
vertices["n"][:, :3] = np.round(normal * 127)
vertices["n"][:, 3] = np.round(np.clip(1 - layer[:, 1], 0, 1) * 127)  # ciel visible ; l'export glTF inverse v
vertices["uv"] = uv
vertices["c"][:, :3] = np.clip(np.round(color * 255), 0, 255)
vertices["c"][:, 3] = np.round(layer[:, 0] * 255)
vertices, inverse = np.unique(vertices, return_inverse=True)
index = inverse.ravel()[index].astype("<u4")

TARGET.parent.mkdir(parents=True, exist_ok=True)
with open(TARGET, "wb") as out:
    out.write(struct.pack("<4sIII6f", b"MILM", 2, len(vertices), len(index),
                          *position.min(0), *position.max(0)))
    out.write(vertices.tobytes())
    out.write(index.tobytes())
print("MODELE", len(vertices), "sommets", len(index) // 3, "triangles", TARGET.stat().st_size, "octets")
