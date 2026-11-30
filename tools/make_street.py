"""Fabrique assets/levels/street.json : la rue de test de la phase 1.

Usage : python tools/make_street.py
Repere : la route suit l'axe z, y vers le haut, unites en metres.
"""
import json
import pathlib
import random

rng = random.Random(7)
boxes, crates, models = [], [], []


def box(center, size, color, material="plain", solid="solid"):
    boxes.append({
        "center": [round(v, 3) for v in center],
        "size": [round(v, 3) for v in size],
        "color": color, "material": material, "solid": solid,
    })


LENGTH = 160
ROAD = 9.0
PAVEMENT = 3.6
EDGE = ROAD / 2 + PAVEMENT
CURB = 0.15

box([0, -0.5, 0], [120, 1, LENGTH + 40], [0.25, 0.25, 0.26], "road")

# Marquages au sol : sans collision.
z = -LENGTH / 2 + 4
while z < LENGTH / 2 - 4:
    box([0, 0.004, z], [0.16, 0.008, 2.6], [0.82, 0.82, 0.78], solid="none")
    z += 6
for side in (-1, 1):
    box([side * (ROAD / 2 - 0.35), 0.004, 0], [0.12, 0.008, LENGTH], [0.75, 0.75, 0.70], solid="none")
for crossing in (-32, 34):
    for i in range(8):
        box([-ROAD / 2 + 0.95 + i * 1.02, 0.006, crossing], [0.5, 0.012, 3.2], [0.85, 0.85, 0.82], solid="none")

# Trottoirs et bordures.
for side in (-1, 1):
    box([side * (ROAD / 2 + PAVEMENT / 2), CURB / 2, 0], [PAVEMENT, CURB, LENGTH], [0.46, 0.44, 0.42], "paving")
    box([side * (ROAD / 2 + 0.08), CURB / 2 + 0.004, 0], [0.18, CURB + 0.008, LENGTH], [0.62, 0.61, 0.58], solid="none")

# Immeubles, tons chauds de Milan.
WALLS = [[0.72, 0.56, 0.38], [0.66, 0.44, 0.32], [0.76, 0.68, 0.54],
         [0.58, 0.50, 0.44], [0.70, 0.60, 0.50], [0.62, 0.38, 0.30]]
for side in (-1, 1):
    z = -LENGTH / 2
    while z < LENGTH / 2 - 6:
        width = rng.uniform(11, 18)
        if z + width > LENGTH / 2 - 6:
            width = LENGTH / 2 - z
        height = rng.choice([12.4, 15.6, 18.8, 22.0])
        depth = 12
        x = side * (EDGE + depth / 2)
        wall = rng.choice(WALLS)
        # Phase 2, etape 1 : cet immeuble devient un modele texture. La collision reste une boite.
        model = side == 1 and z < 12 < z + width
        box([x, height / 2, z + width / 2], [depth, height, width], wall, "hidden" if model else "windows")
        kept = len(boxes)
        # soubassement, corniche, porte
        base = [c * 0.6 for c in wall]
        box([side * (EDGE - 0.06), 0.45, z + width / 2], [0.14, 0.9, width - 0.1], [round(c, 3) for c in base], solid="none")
        box([side * (EDGE - 0.2), height + 0.15, z + width / 2], [0.6, 0.35, width], [0.55, 0.50, 0.45], solid="none")
        box([side * (EDGE - 0.04), 1.4, z + width / 2], [0.12, 2.5, 1.5], [0.16, 0.10, 0.07], solid="none")
        # une enseigne de temps en temps
        if rng.random() < 0.6:
            neon = rng.choice([[0.95, 0.35, 0.30], [0.30, 0.75, 0.85], [0.95, 0.75, 0.30]])
            box([side * (EDGE - 0.12), 3.3, z + width / 2], [0.2, 0.5, 3.2], neon, "light", "none")
        if model:
            del boxes[kept:]  # porte, corniche et enseigne sont dans le modele
            models.append({"file": "immeuble.mdl", "position": [side * EDGE, 0, round(z + width / 2, 3)],
                           "yaw": round(-side * 1.5707963, 6)})
            print("immeuble.mdl :", round(width, 3), height, depth)
        z += width
        if rng.random() < 0.35 and z < LENGTH / 2 - 24:
            z += 3.2  # ruelle

# Immeubles au bout de la rue, et derriere les ruelles.
for end in (-1, 1):
    box([0, 10, end * (LENGTH / 2 + 6)], [34, 20, 12], [0.60, 0.52, 0.45], "windows")
for side in (-1, 1):
    box([side * (EDGE + 18), 8, 0], [12, 16, LENGTH + 10], [0.52, 0.46, 0.42], "windows")

# Lampadaires.
for i, z in enumerate(range(-72, 73, 16)):
    side = 1 if i % 2 else -1
    x = side * (ROAD / 2 + 0.6)
    box([x, 2.6, z], [0.14, 5.2, 0.14], [0.14, 0.15, 0.16], solid="thin")
    box([x - side * 0.7, 5.2, z], [1.5, 0.1, 0.12], [0.14, 0.15, 0.16], solid="none")
    box([x - side * 1.3, 5.1, z], [0.5, 0.12, 0.24], [1.0, 0.90, 0.68], "light", "none")

# Bancs et bornes.
for z in (-44, -12, 20, 52):
    box([EDGE - 0.75, CURB + 0.25, z], [0.5, 0.5, 1.8], [0.34, 0.22, 0.14], solid="thin")
for z in range(-28, 30, 4):
    box([-(ROAD / 2 + 0.35), CURB + 0.4, z + 0.5], [0.2, 0.8, 0.2], [0.22, 0.23, 0.25], solid="thin")

# Marches devant une entree, pour tester les escaliers.
for step in range(4):
    box([EDGE - 0.9 - step * -0.0, CURB + 0.09 + step * 0.18, -6.0 + step * 0.36],
        [1.6, 0.18, 0.36], [0.50, 0.48, 0.46])
box([EDGE - 0.9, CURB + 0.36, -3.8], [1.6, 0.72, 1.6], [0.50, 0.48, 0.46])

# Caisses a pousser.
for i in range(14):
    size = rng.choice([0.5, 0.6, 0.8])
    x = rng.uniform(1.5, 3.4) * rng.choice([-1, 1])
    crates.append({
        "center": [round(x, 2), size / 2 + 0.05 + (i % 3) * 0.9, round(-2 + i * 0.9 + rng.uniform(-0.2, 0.2), 2)],
        "size": [size] * 3,
        "color": rng.choice([[0.62, 0.42, 0.22], [0.52, 0.36, 0.20], [0.70, 0.50, 0.28]]),
    })

out = pathlib.Path(__file__).resolve().parent.parent / "assets" / "levels" / "street.json"
out.parent.mkdir(parents=True, exist_ok=True)
level = {"spawn": [0.0, 0.1, -14.0], "spawn_yaw": 0.0}
# Boucle de mesure : la route, puis les deux trottoirs.
path = [[0, 0, 70], [6.9, 0, 66], [6.9, 0, 20], [2.0, 0, 8], [-2.0, 0, -6], [-6.9, 0, -20],
        [-6.9, 0, -68], [0, 0, -72], [3.0, 0, -30], [0, 0, 0]]
lines = ["{", f'  "spawn": {json.dumps(level["spawn"])},', f'  "spawn_yaw": {level["spawn_yaw"]},',
         f'  "path": {json.dumps(path)},']
for name, items, last in (("boxes", boxes, False), ("models", models, False), ("crates", crates, True)):
    lines.append(f'  "{name}": [')
    lines.append(",\n".join("    " + json.dumps(item) for item in items))
    lines.append("  ]" if last else "  ],")
lines.append("}")
out.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
print(len(boxes), "boites,", len(crates), "caisses")
