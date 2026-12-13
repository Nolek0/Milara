"""Verifie qu'on peut marcher partout dans un lieu (la villa du prologue, par exemple), avec les collisions du jeu.

Usage : python3 tools/verifier_lieu.py [dossier des donnees] [lieu] [dossier des images] [portes.json]
Lit levels/ville.json, levels/lieux.json et les fichiers de collision (.col) autour du lieu, fait une grille
de 10 cm et cherche un chemin a pied de l'entree vers chaque point du lieu (portes, escaliers, meubles compris).
Ecrit une image par etage (rouge : bloque, vert : on peut marcher, jaune : chemins trouves).
"""
import json
import math
import pathlib
import struct
import sys
import zlib
from collections import deque

import numpy as np

CELL = 0.10          # metres
RADIUS = 0.30        # Luca (config/gameplay.json)
STEP = 0.45          # marche franchie d'un coup
BODY = (0.45, 1.75)  # au-dessus des pieds : rien ne doit gener


def read_col(path):
    data = path.read_bytes()
    magic, version, count = struct.unpack_from("<4sII", data, 0)
    assert magic == b"MILC", path
    at = 12
    out = []
    for _ in range(count):
        n_p, n_i = struct.unpack_from("<II", data, at)
        at += 8
        p = np.frombuffer(data, "<f4", n_p * 3, at).reshape(-1, 3)
        at += n_p * 12
        i = np.frombuffer(data, "<u4", n_i, at).reshape(-1, 3)
        at += n_i * 4
        out.append((p, i))
    return out


def samples(tri, spacing):
    """Points sur chaque triangle, assez serres pour ne rien rater."""
    a, b, c = tri[:, 0], tri[:, 1], tri[:, 2]
    size = np.maximum(np.linalg.norm(b - a, axis=1), np.linalg.norm(c - a, axis=1))
    out = []
    for n in np.unique(np.clip(np.ceil(size / spacing).astype(int), 1, 400)):
        pick = np.clip(np.ceil(size / spacing).astype(int), 1, 400) == n
        u, v = np.meshgrid(np.arange(n + 1), np.arange(n + 1))
        keep = u + v <= n
        u, v = u[keep] / n, v[keep] / n
        A, B, C = a[pick], b[pick], c[pick]
        pts = A[:, None] + (B - A)[:, None] * u[None, :, None] + (C - A)[:, None] * v[None, :, None]
        out.append(pts.reshape(-1, 3))
    return np.concatenate(out) if out else np.zeros((0, 3))


def png(path, rgb):
    h, w, _ = rgb.shape
    raw = b"".join(b"\x00" + rgb[y].tobytes() for y in range(h))
    def chunk(kind, body):
        return struct.pack(">I", len(body)) + kind + body + struct.pack(">I", zlib.crc32(kind + body) & 0xFFFFFFFF)
    path.write_bytes(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 6)) + chunk(b"IEND", b""))


def main():
    data = pathlib.Path(sys.argv[1] if len(sys.argv) > 1 else "assets")
    name = sys.argv[2] if len(sys.argv) > 2 else "villa_ferrante"
    images = pathlib.Path(sys.argv[3]) if len(sys.argv) > 3 else None
    level = json.loads((data / "levels/ville.json").read_text())
    place = next(p for p in json.loads((data / "levels/lieux.json").read_text())["places"] if p["name"] == name)
    cx, cz = place["center"][0], place["center"][2]
    reach = max(place["half"]) + 8.0
    tris = []
    for c in level["collisions"]:
        if abs(c["center"][0] - cx) < 64 + reach and abs(c["center"][1] - cz) < 64 + reach:
            for p, i in read_col(data / "models" / c["file"]):
                if len(i):
                    tris.append(p[i])
    tri = np.concatenate(tris)
    lo = np.array([cx - reach, -8.0, cz - reach])
    hi = np.array([cx + reach, 14.0, cz + reach])
    keep = np.all((tri.max(axis=1) >= lo) & (tri.min(axis=1) <= hi), axis=1)
    tri = tri[keep]
    normal = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-9)
    up = np.abs(normal[:, 1]) > 0.55  # sols, marches, rampes (dans les deux sens : les faces ne sont pas toutes tournees pareil)
    print(f"{len(tri)} triangles de collision autour de {name}")

    nx, nz, ny = int((hi[0] - lo[0]) / CELL), int((hi[2] - lo[2]) / CELL), int((hi[1] - lo[1]) / CELL)
    def cells(pts):
        g = np.floor((pts - lo) / CELL).astype(int)
        ok = (g[:, 0] >= 0) & (g[:, 0] < nx) & (g[:, 1] >= 0) & (g[:, 1] < ny) & (g[:, 2] >= 0) & (g[:, 2] < nz)
        return g[ok]
    solid = np.zeros((nx, ny, nz), bool)
    floor = np.zeros((nx, ny, nz), bool)
    size = np.maximum(np.linalg.norm(tri[:, 1] - tri[:, 0], axis=1), np.linalg.norm(tri[:, 2] - tri[:, 0], axis=1))
    big = up & (size > 8.0)  # grands morceaux de sol : on les pose case par case, sans trous
    g = cells(samples(tri[~big], CELL * 0.5))
    solid[g[:, 0], g[:, 1], g[:, 2]] = True
    g = cells(samples(tri[up & ~big], CELL * 0.5))
    floor[g[:, 0], g[:, 1], g[:, 2]] = True
    for t in tri[big]:
        i0, i1 = [int(np.clip(np.floor((f(t[:, 0]) - lo[0]) / CELL), 0, nx - 1)) for f in (np.min, np.max)]
        k0, k1 = [int(np.clip(np.floor((f(t[:, 2]) - lo[2]) / CELL), 0, nz - 1)) for f in (np.min, np.max)]
        X, Z = np.meshgrid(lo[0] + (np.arange(i0, i1 + 1) + 0.5) * CELL, lo[2] + (np.arange(k0, k1 + 1) + 0.5) * CELL, indexing="ij")
        (ax, ay, az), (bx, by, bz), (cx_, cy_, cz_) = t
        det = (bz - cz_) * (ax - cx_) + (cx_ - bx) * (az - cz_)
        if abs(det) < 1e-9:
            continue
        l1 = ((bz - cz_) * (X - cx_) + (cx_ - bx) * (Z - cz_)) / det
        l2 = ((cz_ - az) * (X - cx_) + (ax - cx_) * (Z - cz_)) / det
        l3 = 1 - l1 - l2
        on = (l1 >= -1e-6) & (l2 >= -1e-6) & (l3 >= -1e-6)
        Y = np.floor((l1 * ay + l2 * by + l3 * cy_ - lo[1]) / CELL).astype(int)
        on &= (Y >= 0) & (Y < ny)
        ii, kk = np.nonzero(on)
        floor[ii + i0, Y[on], kk + k0] = True
        solid[ii + i0, Y[on], kk + k0] = True

    # Ce qui gene le corps : un obstacle a moins de RADIUS, entre BODY[0] et BODY[1] au-dessus des pieds.
    r = int(math.ceil(RADIUS / CELL))
    disk = [(i, j) for i in range(-r, r + 1) for j in range(-r, r + 1) if i * i + j * j <= r * r]
    near = np.zeros_like(solid)
    for i, j in disk:
        near |= np.roll(np.roll(solid, i, 0), j, 2)
    k0, k1 = int(BODY[0] / CELL), int(BODY[1] / CELL)
    body = np.zeros_like(solid)  # body[x, y, z] : quelque chose dans le volume du corps pose a la hauteur y
    for k in range(k0, k1 + 1):
        body[:, :ny - k, :] |= near[:, k:, :]
    stand = floor & ~body
    # Debout sur le dessus d'un sol : pas dans l'epaisseur d'un plancher (plafond de la cave, terrain sous le parquet).
    for k in range(1, 6):
        stand[:, :-k, :] &= ~floor[:, k:, :]

    def snap(point):
        gx, gy, gz = np.floor((np.array(point) - lo) / CELL).astype(int)
        best = None
        for d in range(0, 12):
            for y in (gy + d, gy - d):
                if 0 <= y < ny and stand[gx, y, gz]:
                    return (gx, y, gz)
            for ox, oz in ((1, 0), (-1, 0), (0, 1), (0, -1), (1, 1), (-1, -1), (1, -1), (-1, 1)):
                for y in range(max(gy - 6, 0), min(gy + 7, ny)):
                    if 0 <= gx + ox * d < nx and 0 <= gz + oz * d < nz and stand[gx + ox * d, y, gz + oz * d]:
                        best = best or (gx + ox * d, y, gz + oz * d)
            if best:
                return best
        return None

    start = snap(place["points"].get("entree", place["center"]))
    if not start:
        print("ECHEC : on ne peut pas se tenir a l'entree")
        return 1
    came = {start: None}
    todo = deque([start])
    climb = int(STEP / CELL)
    while todo:
        x, y, z = todo.popleft()
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
            a, c = x + dx, z + dz
            if not (0 <= a < nx and 0 <= c < nz):
                continue
            for dy in sorted(range(-climb, climb + 1), key=abs):
                b = y + dy
                if 0 <= b < ny and stand[a, b, c]:
                    q = (a, b, c)
                    if q not in came:
                        came[q] = (x, y, z)
                        todo.append(q)
                    break
    failures = 0
    paths = []
    reached = np.array(list(came.keys()))
    for point, at in place["points"].items():
        g = (np.array(at) - lo) / CELL
        flat = np.hypot(reached[:, 0] - g[0], reached[:, 2] - g[2]) * CELL
        lift = (g[1] - reached[:, 1]) * CELL
        if snap(at) not in came and np.any((flat < 1.3) & (lift > 0.3) & (lift < 1.4)):
            print(f"  ok     {point:16s} pose sur un meuble, a portee de main")
            continue
        goal = snap(at)
        if goal is None:
            print(f"  ECHEC {point:16s} on ne peut pas s'y tenir (meuble ou mur dessus)")
            failures += 1
            continue
        if goal not in came:
            print(f"  ECHEC {point:16s} injoignable a pied depuis l'entree")
            failures += 1
            continue
        n, q = 0, goal
        path = []
        while q:
            path.append(q)
            q = came[q]
        paths.append(path)
        off = math.hypot(*(np.array(goal)[[0, 2]] * CELL + lo[[0, 2]] - np.array(at)[[0, 2]]))
        print(f"  ok     {point:16s} {len(path) * CELL:5.1f} m de marche" + (f" (on s'arrete a {off:.1f} m du point)" if off > 0.3 else ""))
    doors = pathlib.Path(sys.argv[4]) if len(sys.argv) > 4 else None
    if doors:  # chaque porte : on passe d'un cote a l'autre en restant tout pres
        c, s = math.cos(place["yaw"]), math.sin(place["yaw"])
        cy = -place["center"][2]

        def world(u, v, h):
            return (place["center"][0] + u * c - v * s, place["center"][1] + h, -(cy + u * s + v * c))

        for d in json.loads(doors.read_text()):
            (mu, mv), (nu, nv), h = d["m"], d["n"], d["z"]
            a = snap(world(mu + nu * 0.7, mv + nv * 0.7, h))
            b = snap(world(mu - nu * 0.7, mv - nv * 0.7, h))
            middle = np.floor((np.array(world(mu, mv, h)) - lo) / CELL).astype(int)
            ok = False
            if a and b:
                seen, todo = {a}, deque([a])
                while todo and not ok:
                    x, y, z = todo.popleft()
                    for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                        q0, q2 = x + dx, z + dz
                        if abs(q0 - middle[0]) > 22 or abs(q2 - middle[2]) > 22:
                            continue
                        for dy in sorted(range(-climb, climb + 1), key=abs):
                            q = (q0, y + dy, q2)
                            if 0 <= q[1] < ny and stand[q]:
                                if q not in seen:
                                    seen.add(q)
                                    todo.append(q)
                                    ok = ok or q == b
                                break
            where = f"porte ({mu:.1f}, {mv:.1f}) a {h:.1f} m, large {d['w']:.1f}"
            if ok:
                print(f"  ok     {where}")
            else:
                print(f"  ECHEC  {where} : on ne passe pas")
                failures += 1
    if images:
        images.mkdir(parents=True, exist_ok=True)
        for label, height in (("cave", -3.88), ("rez", 0.12), ("etage", 4.52)):
            y = int((height - lo[1]) / CELL)
            band = slice(max(y - 3, 0), y + 4)
            rgb = np.full((nz, nx, 3), 30, np.uint8)
            rgb[floor[:, band, :].any(axis=1).T] = (90, 90, 90)
            rgb[(stand[:, band, :].any(axis=1)).T] = (60, 150, 70)
            rgb[(solid[:, y + 6:y + 14, :].any(axis=1)).T & ~(stand[:, band, :].any(axis=1)).T] = (190, 50, 45)
            reached = np.zeros((nx, nz), bool)
            for q in came:
                if band.start <= q[1] < band.stop:
                    reached[q[0], q[2]] = True
            rgb[reached.T] = (70, 200, 90)
            for path in paths:
                for q in path:
                    if band.start <= q[1] < band.stop:
                        rgb[q[2], q[0]] = (250, 220, 40)
            for point, at in place["points"].items():
                if abs(at[1] - height) < 1.5:
                    gx, gz = int((at[0] - lo[0]) / CELL), int((at[2] - lo[2]) / CELL)
                    rgb[max(gz - 2, 0):gz + 3, max(gx - 2, 0):gx + 3] = (60, 120, 255)
            png(images / f"{name}_{label}.png", np.repeat(np.repeat(rgb, 2, 0), 2, 1))
    print("Tout est bon." if failures == 0 else f"{failures} point(s) a corriger.")
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
