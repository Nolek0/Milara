"""Assemble les trois niveaux d'un personnage en un fichier .prs pour le jeu.

Usage : blender -b --factory-startup -P tools/make_prs.py -- dossier_npz sortie nom...
Textures en BC3 (PC et Switch), avec mipmaps dont la couverture est gardee pour les cheveux.
"""
import pathlib
import struct
import sys

import numpy as np

args = sys.argv[sys.argv.index("--") + 1:]
SRC, DST, NAMES = pathlib.Path(args[0]), pathlib.Path(args[1]), args[2:]
source = (pathlib.Path(__file__).parent / "make_materials.py").read_text(encoding="utf-8")
code = source[source.index("def blocks(channel):"):source.index("def half(data):")]
exec(compile(code, "bc", "exec"))  # bc1, bc4, join : le meme compresseur que la ville


def half2(a):
    h, w = a.shape[:2]
    if h > 1:
        a = (a[0::2] + a[1::2]) / 2
    if w > 1:
        a = (a[:, 0::2] + a[:, 1::2]) / 2
    return a


def padded(a):
    h, w = a.shape[:2]
    return np.tile(a, (max(1, 4 // h), max(1, 4 // w), 1))


def texture(px, cut):
    h, w = px.shape[:2]
    out, mips = [], 0
    rgb, alpha = np.clip(px[..., :3], 0, 1).astype(float) ** 2.2, px[..., 3:].astype(float)
    rgb = rgb.copy()
    goal = float((alpha > 0.4).mean())
    while True:
        a = alpha
        if cut and mips and 0 < goal < 1:  # garde la meme part de pixels pleins
            lo, hi = 0.2, 6.0
            for _ in range(14):
                mid = (lo + hi) / 2
                lo, hi = (lo, mid) if float((alpha * mid > 0.4).mean()) > goal else (mid, hi)
            a = np.clip(alpha * lo, 0, 1)
        c, k = padded(rgb ** (1 / 2.2)), padded(a)
        rows = []
        for y in range(0, c.shape[0], 256):  # par bandes : moins de memoire
            rows.append(join(bc4(k[y:y + 256, :, 0]), bc1(c[y:y + 256])))
        out.append(b"".join(rows))
        mips += 1
        if max(rgb.shape[:2]) == 1:
            break
        rgb, alpha = half2(rgb), half2(alpha)
    return struct.pack("<III", w, h, mips) + b"".join(struct.pack("<I", len(b)) + b for b in out)


def text(name):
    return name.encode()[:31].ljust(32, b"\0")


for name in NAMES:
    lods = [np.load(SRC / f"{name}_{k}.npz", allow_pickle=False) for k in range(3)]
    base = lods[0]
    bones, parents = base["bones"].tolist(), base["parents"].tolist()
    keys = base["keys"].tolist()
    textures = [k[4:] for k in base.files if k.startswith("tex_")]
    blob = [struct.pack("<4sIIIII", b"MILC", 1, len(bones), len(textures), len(lods), len(keys))]
    order, done = [], set()
    while len(order) < len(bones):  # les parents d'abord
        before = len(order)
        for k in range(len(bones)):
            if k not in done and (not parents[k] or bones.index(parents[k]) in done):
                order.append(k)
                done.add(k)
        assert len(order) > before, "boucle dans le squelette"
    heads, tails = base["heads"][order], base["tails"][order]
    moved = np.zeros(256, np.uint8)
    moved[order] = np.arange(len(order))
    bones, parents = [bones[k] for k in order], [parents[k] for k in order]
    for k, bone in enumerate(bones):
        up = bones.index(parents[k]) if parents[k] else -1
        assert up < k, (bone, "parent apres son enfant")
        blob.append(text(bone) + struct.pack("<i3f3f", up, *heads[k], *tails[k]))
    for tex in textures:
        part = base["part_names"].tolist().index(tex)
        blob.append(texture(base["tex_" + tex], bool(base["parts"][part][2] & 1)))
    blob += [text(k) for k in keys]
    for d in lods:
        v, n, u, j, w, i = d["v"], d["n"], d["u"], d["j"], d["w"], d["i"]
        wi = np.round(w * 255).astype(int)
        wi[:, 0] += 255 - wi.sum(1)
        n = n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-9)
        row = np.zeros(len(v), dtype=[("p", "<f4", 3), ("n", "i1", 4), ("u", "<f4", 2), ("j", "u1", 4), ("w", "u1", 4)])
        row["p"], row["u"], row["j"], row["w"] = v, u, moved[j], np.clip(wi, 0, 255)
        row["n"][:, :3] = np.round(n * 127)
        blob.append(struct.pack("<III", len(v), len(i), len(d["parts"])))
        for p, (start, count, flags) in enumerate(d["parts"]):
            blob.append(struct.pack("<IIIIf", start, count, textures.index(str(d["part_names"][p])), flags, d["rough"][p]))
        blob += [row.tobytes(), i.astype("<u4").tobytes()]
        theirs = d["keys"].tolist()
        for key in keys:
            if key not in theirs:
                blob.append(struct.pack("<I", 0))
                continue
            k = theirs.index(key)
            ids, delta = d[f"m{k}_i"], d[f"m{k}_d"]
            r = np.zeros(len(ids), dtype=[("i", "<u4"), ("d", "<f4", 3)])
            r["i"], r["d"] = ids, delta
            blob.append(struct.pack("<I", len(ids)) + r.tobytes())
    DST.mkdir(parents=True, exist_ok=True)
    (DST / f"{name}.prs").write_bytes(b"".join(blob))
    print("PRS", name, len(bones), "os", len(textures), "textures", (DST / f"{name}.prs").stat().st_size // 1024, "Ko", flush=True)
