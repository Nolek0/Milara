"""La carte de la ville (bouton -) : une image vue du ciel, faite avec la ville.

Appelee par make_ville.py. Ecrit assets/models/ville/carte.bc1 :
  'MAP1', largeur, hauteur, niveaux (int32), x0, z0, metres par pixel (float32),
  puis chaque niveau en BC1 (DXT1), du plus grand au plus petit.
Le coin (x0, z0) est en haut a gauche, en coordonnees du jeu (z vers le sud).
"""
import struct

import numpy as np

STEP = 4  # 4 metres par pixel
# Couleurs (sRGB) : fond sombre et rues claires, lisible d'un coup d'oeil.
SEA = (34, 64, 98)
LAND = (47, 51, 56)
COUNTRY = (52, 66, 52)
PARK = (58, 92, 60)
BUILT = (74, 78, 86)
SQUARE = (96, 96, 100)
FOOT = (120, 120, 124)
ROAD = (196, 198, 202)
HIGHWAY = (222, 176, 72)


def picture(water, built, grass, edge, foot, lanes, square, span):
    """Image RVB a 4 m par pixel, en moyennant des cases de 1 m (bords doux)."""
    size = span // STEP
    out = np.zeros((size, size, 3), np.float32)
    rows = 64
    for k in range(0, span, rows):
        sl = slice(k, min(k + rows, span))
        img = np.empty((sl.stop - sl.start, span, 3), np.float32)
        img[:] = LAND
        img[grass[sl]] = PARK
        img[square[sl]] = SQUARE
        img[built[sl]] = BUILT
        img[foot[sl] < 0] = FOOT
        img[edge[sl] < 0] = ROAD
        img[lanes[sl] < 0] = HIGHWAY
        img[water[sl] <= 0] = SEA
        h = (sl.stop - sl.start) // STEP
        out[k // STEP:k // STEP + h] = img.reshape(h, STEP, span // STEP, STEP, 3).mean((1, 3))
    return out


def bc1(img):
    """Compression BC1 : 4x4 pixels en 8 octets (deux couleurs et quatre nuances)."""
    h, w, _ = img.shape
    b = img.reshape(h // 4, 4, w // 4, 4, 3).transpose(0, 2, 1, 3, 4).reshape(h // 4, w // 4, 16, 3)
    mean = b.mean(2, keepdims=True)
    d = b - mean
    axis = np.ones((h // 4, w // 4, 3), np.float32)
    cov = np.einsum("...ki,...kj->...ij", d, d)
    for _ in range(6):  # direction principale des couleurs du bloc
        axis = np.einsum("...ij,...j->...i", cov, axis)
        axis /= np.maximum(np.linalg.norm(axis, axis=-1, keepdims=True), 1e-6)
    proj = np.einsum("...ki,...i->...k", d, axis)
    hi = np.take_along_axis(b, proj.argmax(-1)[..., None, None].repeat(3, -1), 2)[..., 0, :]
    lo = np.take_along_axis(b, proj.argmin(-1)[..., None, None].repeat(3, -1), 2)[..., 0, :]

    def pack(c):
        c = np.clip(np.round(c), 0, 255).astype(np.uint32)
        return ((c[..., 0] * 31 + 127) // 255 << 11) | ((c[..., 1] * 63 + 127) // 255 << 5) | ((c[..., 2] * 31 + 127) // 255)

    def unpack(v):
        r, g, bb = (v >> 11) & 31, (v >> 5) & 63, v & 31
        return np.stack([(r << 3) | (r >> 2), (g << 2) | (g >> 4), (bb << 3) | (bb >> 2)], -1).astype(np.float32)

    c0, c1 = pack(hi), pack(lo)
    swap = c0 < c1
    c0, c1 = np.where(swap, c1, c0), np.where(swap, c0, c1)
    p0, p1 = unpack(c0), unpack(c1)
    pal = np.stack([p0, p1, (2 * p0 + p1) / 3, (p0 + 2 * p1) / 3], 2)  # (h, w, 4, 3)
    err = ((b[:, :, :, None, :] - pal[:, :, None, :, :]) ** 2).sum(-1)
    idx = err.argmin(-1).astype(np.uint32)
    idx[c0 == c1] = 0
    bits = np.zeros(idx.shape[:2], np.uint32)
    for i in range(16):
        bits |= idx[..., i] << (2 * i)
    out = np.zeros((h // 4, w // 4), dtype=[("c0", "<u2"), ("c1", "<u2"), ("bits", "<u4")])
    out["c0"], out["c1"], out["bits"] = c0, c1, bits
    return out.tobytes()


def write(path, water, built, grass, edge, foot, lanes, square, x0, y0, span):
    img = picture(water, built, grass, edge, foot, lanes, square, span)
    levels = []
    while True:
        levels.append(bc1(img))
        if (img.shape[0] // 2) % 4 or img.shape[0] <= 16:
            break
        img = img.reshape(img.shape[0] // 2, 2, img.shape[1] // 2, 2, 3).mean((1, 3))
    size = span // STEP
    with open(path, "wb") as out:
        out.write(b"MAP1")
        out.write(struct.pack("<3i3f", size, size, len(levels), x0, -(y0 + span), float(STEP)))
        for data in levels:
            out.write(data)
    return size, len(levels)
