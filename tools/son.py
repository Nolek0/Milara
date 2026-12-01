"""Sons compresses du jeu (.son) : ADPCM 4 bits, mono ou stereo."""
import pathlib
import shutil
import struct
import subprocess

import numpy as np

INDEX = [-1, -1, -1, -1, 2, 4, 6, 8] * 2
STEP = [7, 8, 9, 10, 11, 12, 13, 14, 16, 17, 19, 21, 23, 25, 28, 31, 34, 37, 41, 45, 50, 55, 60, 66, 73, 80, 88, 97, 107, 118, 130, 143, 157, 173, 190, 209, 230, 253, 279, 307, 337, 371, 408,
        449, 494, 544, 598, 658, 724, 796, 876, 963, 1060, 1166, 1282, 1411, 1552, 1707, 1878, 2066, 2272, 2499, 2749, 3024, 3327, 3660, 4026, 4428, 4871, 5358, 5894, 6484, 7132, 7845, 8630,
        9493, 10442, 11487, 12635, 13899, 15289, 16818, 18500, 20350, 22385, 24623, 27086, 29794, 32767]


def _channel(samples):
    value, index, out = 0, 0, bytearray(len(samples))
    for i, s in enumerate(samples):
        step = STEP[index]
        d = s - value
        code = 0
        if d < 0:
            code, d = 8, -d
        change = step >> 3
        if d >= step:
            code |= 4
            d -= step
            change += step
        if d >= step >> 1:
            code |= 2
            d -= step >> 1
            change += step >> 1
        if d >= step >> 2:
            code |= 1
            change += step >> 2
        value += -change if code & 8 else change
        value = max(-32768, min(32767, value))
        index = max(0, min(88, index + INDEX[code]))
        out[i] = code
    return np.frombuffer(bytes(out), np.uint8)


def write(path, audio, rate):
    """audio : tableau (n,) ou (n, 2), entre -1 et 1."""
    audio = np.asarray(audio, float)
    if audio.ndim == 1:
        audio = audio[:, None]
    pcm = np.clip(np.round(audio * 32767), -32768, 32767).astype(int)
    codes = [_channel(pcm[:, c].tolist()) for c in range(pcm.shape[1])]
    if len(codes) == 1:
        c = codes[0] if len(codes[0]) % 2 == 0 else np.append(codes[0], 0)
        data = (c[0::2] | (c[1::2] << 4)).astype(np.uint8)
    else:
        data = (codes[0] | (codes[1] << 4)).astype(np.uint8)
    path = pathlib.Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(b"MILS" + struct.pack("<4I", 1, rate, pcm.shape[1], len(pcm)) + data.tobytes())


def ffmpeg():
    for p in (shutil.which("ffmpeg"), r"C:\Program Files\Krita (x64)\bin\ffmpeg.exe"):
        if p and pathlib.Path(p).exists():
            return p
    return None


def read(path, rate):
    """N'importe quel fichier son, en mono (il faut ffmpeg, fourni avec Krita)."""
    tool = ffmpeg()
    if not tool:
        raise SystemExit("ffmpeg introuvable : installe Krita, il le contient.")
    raw = subprocess.run([tool, "-loglevel", "error", "-i", str(path), "-ac", "1", "-ar", str(rate), "-f", "s16le", "-"], capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.int16) / 32768.0


def tidy(x, rate):
    """Coupe les blancs, adoucit les bords et met toutes les voix au meme niveau."""
    if len(x) == 0:
        return x
    where = np.flatnonzero(np.abs(x) > max(np.abs(x).max() * 0.02, 0.003))
    if len(where):
        x = x[max(where[0] - int(0.03 * rate), 0):where[-1] + int(0.12 * rate)].copy()
    n = min(int(0.012 * rate), len(x) // 2)
    if n:
        x[:n] *= np.linspace(0, 1, n)
        x[-n:] *= np.linspace(1, 0, n)
    loud = x[np.abs(x) > 0.01]
    level = np.sqrt(np.mean(loud ** 2)) if len(loud) else 1.0
    x = x * (0.13 / max(level, 1e-4))
    return np.tanh(x * 1.1) / 1.1
