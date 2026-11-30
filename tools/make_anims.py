"""Adapte les animations Mixamo (FBX sans personnage) au squelette de Milara : un seul fichier .anm.

Usage : blender -b --factory-startup -P tools/make_anims.py -- dossier_fbx luca_0.npz sortie.anm
Le squelette du jeu est en pose T, rotations nulles : on garde la rotation de chaque os par rapport a sa pose T.
"""
import pathlib
import struct
import sys

import bpy
import numpy as np

args = sys.argv[sys.argv.index("--") + 1:]
SRC, SKELETON, DST = pathlib.Path(args[0]), np.load(args[1], allow_pickle=False), pathlib.Path(args[2])
MAP = {"pelvis": "Hips", "spine_01": "Spine", "spine_02": "Spine1", "spine_03": "Spine2", "neck_01": "Neck", "head": "Head"}
for side, long_ in (("l", "Left"), ("r", "Right")):
    MAP.update({f"clavicle_{side}": f"{long_}Shoulder", f"upperarm_{side}": f"{long_}Arm", f"lowerarm_{side}": f"{long_}ForeArm",
                f"hand_{side}": f"{long_}Hand", f"thigh_{side}": f"{long_}UpLeg", f"calf_{side}": f"{long_}Leg",
                f"foot_{side}": f"{long_}Foot", f"ball_{side}": f"{long_}ToeBase"})
    for ours, theirs in (("thumb", "Thumb"), ("index", "Index"), ("middle", "Middle"), ("ring", "Ring"), ("pinky", "Pinky")):
        for k in (1, 2, 3):
            MAP[f"{ours}_0{k}_{side}"] = f"{long_}Hand{theirs}{k}"
AIM = {}  # os dont on recopie la direction, et vers quel os
for side in "lr":
    AIM.update({f"upperarm_{side}": f"lowerarm_{side}", f"lowerarm_{side}": f"hand_{side}", f"thigh_{side}": f"calf_{side}", f"calf_{side}": f"foot_{side}"})
LOOPS = ("idle", "walk", "walking", "jog", "run", "sprint", "strafe", "driving", "talking", "texting", "climbing", "treading", "sneak", "falling idle", "arc")
MOVES = ("walk", "walking", "jog", "run", "sprint", "strafe", "sneak", "arc")  # sur place : le jeu avance lui-meme
ONCE = ("start", "stop", "turn", "to ", "jump", "slide", "entering", "exiting", "open", "dying", "kneel", "landing", "crouched to")
all_bones, all_parents = SKELETON["bones"].tolist(), SKELETON["parents"].tolist()
HEADS = dict(zip(all_bones, SKELETON["heads"]))
bones = [b for b in all_bones if b in MAP]
order = []
while len(order) < len(bones):
    for b in bones:
        p = all_parents[all_bones.index(b)]
        if b not in order and (p not in bones or p in order):
            order.append(b)
bones = order
parent = {b: (all_parents[all_bones.index(b)] if all_parents[all_bones.index(b)] in bones else None) for b in bones}
C = np.array([[1, 0, 0], [0, 0, 1], [0, -1, 0]], float)  # Blender vers jeu


def between(a, b):
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), float(a @ b)
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


def quat(m):
    """Quaternion x, y, z, w."""
    t = np.trace(m)
    if t > 0:
        s = np.sqrt(t + 1) * 2
        q = [(m[2, 1] - m[1, 2]) / s, (m[0, 2] - m[2, 0]) / s, (m[1, 0] - m[0, 1]) / s, s / 4]
    else:
        i = int(np.argmax(np.diag(m)))
        j, k = (i + 1) % 3, (i + 2) % 3
        s = np.sqrt(max(1 + m[i, i] - m[j, j] - m[k, k], 1e-12)) * 2
        q = [0, 0, 0, (m[k, j] - m[j, k]) / s]
        q[i], q[j], q[k] = s / 4, (m[j, i] + m[i, j]) / s, (m[k, i] + m[i, k]) / s
    return np.array(q) / np.linalg.norm(q)


def rot(matrix):
    m = np.array(matrix.to_3x3(), float)
    return m / np.linalg.norm(m, axis=0)


def convert(path, name):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(path), automatic_bone_orientation=False)
    rig = next((o for o in bpy.data.objects if o.type == "ARMATURE"), None)
    if rig is None or not rig.animation_data or not rig.animation_data.action:
        return None
    action = rig.animation_data.action
    start, end = (int(round(v)) for v in action.frame_range)
    prefix = next((b.name[:-4] for b in rig.data.bones if b.name.endswith("Hips")), None)
    if prefix is None:
        return None
    theirs = {b: prefix + MAP[b] for b in bones if prefix + MAP[b] in rig.data.bones}
    scene = bpy.context.scene
    scene.frame_set(start)
    world0 = rig.matrix_world.copy()
    rest = {b: C @ rot(world0 @ rig.data.bones[n].matrix_local) for b, n in theirs.items()}
    place = {b: C @ np.array(world0 @ rig.data.bones[n].head_local) for b, n in theirs.items()}
    fix = {}
    for b, to in AIM.items():
        fix[b] = between(HEADS[to] - HEADS[b], place[to] - place[b])
    for side in "lr":  # pied : seulement l'ouverture
        mine, other = HEADS[f"ball_{side}"] - HEADS[f"foot_{side}"], place[f"ball_{side}"] - place[f"foot_{side}"]
        flat = np.array([1, 0, 1])
        fix[f"foot_{side}"] = fix[f"ball_{side}"] = between(mine * flat, other * flat)
    tall = place["pelvis"][1]
    frames = end - start + 1
    D = np.zeros((frames, len(bones), 3, 3))
    hips = np.zeros((frames, 3))
    for f in range(frames):
        scene.frame_set(start + f)
        world = rig.matrix_world
        for k, b in enumerate(bones):
            if b in theirs:
                D[f, k] = C @ rot(world @ rig.pose.bones[theirs[b]].matrix) @ rest[b].T @ fix.get(b, np.eye(3))
            else:
                D[f, k] = D[f, bones.index(parent[b])] if parent[b] else np.eye(3)
        hips[f] = (C @ np.array(world @ rig.pose.bones[theirs["pelvis"]].head) - place["pelvis"]) / tall
    low = name.lower()
    once = any(w in low for w in ONCE) and "idle" not in low.split()[-1:]
    loop = not once and any(w in low for w in LOOPS)
    moves = any(w in low.split() or w in low for w in MOVES) and not once
    seconds = max(frames - 1, 1) / 30.0
    drift = hips[-1] - hips[0]
    speed = 0.0
    if moves and loop:
        speed = float(np.hypot(drift[0], drift[2]) / seconds)
        hips = hips - np.outer(np.linspace(0, 1, frames), drift * (1, 0, 1))
    if loop and frames > 2:  # la derniere image repete la premiere
        D, hips, frames = D[:-1], hips[:-1], frames - 1
    # Les pieds touchent le sol : notre squelette n'a pas exactement les memes jambes.
    scale = HEADS["pelvis"][1]
    lowest = np.full(frames, 1e9)
    for f in range(frames):
        pos = {}
        for k, b in enumerate(bones):
            p = parent[b]
            pos[b] = HEADS[b] + hips[f] * scale if p is None else pos[p] + D[f, bones.index(p)] @ (HEADS[b] - HEADS[p])
        lowest[f] = min(pos[f"{j}_{s}"][1] - HEADS[f"{j}_{s}"][1] for j in ("foot", "ball") for s in "lr")
    grounded = not any(w in low for w in ("fall", "climb", "hang", "tread", "driv", "car", "horn", "sitting", "jump", "ladder", "roll"))
    if grounded:
        hips[:, 1] -= np.percentile(lowest, 3) / scale
    turns = np.zeros((frames, len(bones), 4))
    for f in range(frames):
        for k, b in enumerate(bones):
            local = D[f, k] if parent[b] is None else D[f, bones.index(parent[b])].T @ D[f, k]
            turns[f, k] = quat(local)
    for k in range(len(bones)):  # pas de saut de signe
        for f in range(1, frames):
            if turns[f, k] @ turns[f - 1, k] < 0:
                turns[f, k] *= -1
    arm = place["lowerarm_l"] - place["upperarm_l"]
    print(f"ANIM {name:26s} {frames:4d} images {'boucle' if loop else 'une fois':8s} {speed * scale:4.2f} m/s  sol {lowest.min():+.3f}  bras {np.round(arm / np.linalg.norm(arm), 2)}  os {len(theirs)}", flush=True)
    return name, frames, loop, speed * scale, hips, turns


def label(stem):
    out = ""
    for k, c in enumerate(stem):
        if c.isupper() and k and not stem[k - 1].isupper() and stem[k - 1] not in " _-":
            out += " "
        out += c.lower()
    return " ".join(out.replace("_", " ").replace("(", "").replace(")", "").split())


clips = []
for path in sorted(SRC.rglob("*.fbx")):
    group = path.parent.name if path.parent != SRC else ""
    name = (f"{group} " if group else "") + label(path.stem)
    try:
        clip = convert(path, name)
    except Exception as error:  # noqa: BLE001
        print("ECHEC", name, error, flush=True)
        continue
    if clip is None:
        print("SANS ANIMATION", name, flush=True)
    else:
        clips.append(clip)


def text(name):
    return name.encode("ascii", "ignore")[:31].ljust(32, b"\0")


blob = [struct.pack("<4sIII", b"MILA", 1, len(bones), len(clips))] + [text(b) for b in bones]
for name, frames, loop, speed, hips, turns in clips:
    blob.append(text(name) + struct.pack("<IIff", frames, int(loop), 30.0, speed))
    blob.append(hips.astype("<f4").tobytes())
    blob.append(np.round(turns * 32767).astype("<i2").tobytes())
DST.parent.mkdir(parents=True, exist_ok=True)
DST.write_bytes(b"".join(blob))
print("ANIMS", len(clips), "animations,", sum(c[1] for c in clips), "images,", DST.stat().st_size // 1024, "Ko")
