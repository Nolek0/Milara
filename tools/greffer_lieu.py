"""Remplace un seul lieu dans des collisions deja publiees, sans toucher au reste de la ville.

Usage : python3 tools/greffer_lieu.py <donnees publiees> <ville refabriquee (assets)> <lieu> <sortie>
La ville refabriquee n'est pas identique au reste pres (objets places au hasard) : on garde les anciens
triangles hors du terrain du lieu, et on prend les nouveaux dedans. Ecrit les .col changes et les modeles du lieu.
"""
import json
import math
import pathlib
import shutil
import struct
import sys

import numpy as np


def read_col(path):
    data = path.read_bytes()
    _, _, count = struct.unpack_from("<4sII", data, 0)
    at, out = 12, []
    for _ in range(count):
        n_p, n_i = struct.unpack_from("<II", data, at)
        at += 8
        p = np.frombuffer(data, "<f4", n_p * 3, at).reshape(-1, 3)
        at += n_p * 12
        i = np.frombuffer(data, "<u4", n_i, at).reshape(-1, 3)
        at += n_i * 4
        out.append((p, i))
    return out


def write_col(path, parts):
    with open(path, "wb") as f:
        f.write(struct.pack("<4sII", b"MILC", 1, len(parts)))
        for p, i in parts:
            f.write(struct.pack("<II", len(p), i.size))
            f.write(np.asarray(p, "<f4").tobytes())
            f.write(np.asarray(i, "<u4").tobytes())


def main():
    old, new, name, out = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2]), sys.argv[3], pathlib.Path(sys.argv[4])
    place = next(p for p in json.loads((new / "levels/lieux.json").read_text())["places"] if p["name"] == name)
    cx, cz = place["center"][0], place["center"][2]
    c, s = math.cos(place["yaw"]), math.sin(place["yaw"])
    hx, hz = place["half"]

    def inside(points):
        dx, dz = points[:, 0] - cx, points[:, 2] - cz
        return (np.abs(dx * c - dz * s) < hx) & (np.abs(-dx * s - dz * c) < hz)

    (out / "models/ville").mkdir(parents=True, exist_ok=True)
    level = json.loads((old / "levels/ville.json").read_text())
    reach = math.hypot(hx, hz) + 64 * 1.5
    changed = 0
    for entry in level["collisions"]:
        if math.hypot(entry["center"][0] - cx, entry["center"][1] - cz) > reach:
            continue
        rel = "models/" + entry["file"]
        a, b = read_col(old / rel), read_col(new / rel) if (new / rel).exists() else []
        parts = []
        for k, (p, i) in enumerate(a):
            keep = ~inside(p[i].mean(axis=1)) if len(i) else np.zeros(0, bool)
            tri = [p[i[keep]]]
            if k == 0 and k < len(b) and len(b[k][1]):  # le lieu n'a que des collisions pleines
                q, j = b[k]
                tri.append(q[j[inside(q[j].mean(axis=1))]])
            tri = np.concatenate(tri) if len(tri) > 1 else tri[0]
            parts.append((tri.reshape(-1, 3), np.arange(len(tri) * 3, dtype=np.uint32).reshape(-1, 3)))
        before = sum(len(i) for _, i in a)
        after = sum(len(i) for _, i in parts)
        if any(len(i) != len(j) or not np.array_equal(p[i], q[j]) for (p, i), (q, j) in zip(a, parts)):
            write_col(out / rel, parts)
            changed += 1
            print(f"{rel}: {before} -> {after} triangles")
    for kind in ("lieu", "dedans"):
        shutil.copy(new / f"models/ville/{kind}_{name}.mdl", out / f"models/ville/{kind}_{name}.mdl")
    print(changed, "collisions changees")


if __name__ == "__main__":
    main()
