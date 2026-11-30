"""Construit un personnage principal (pose en T) a partir des donnees de MakeHuman (CC0).

Usage : PERSO=luca|sofia blender -b --factory-startup -P tools/make_perso.py -- dossier_sortie [images] [tete]
Ecrit <perso>.blend et <perso>.glb, et avec "images" les vues de controle. Rien n'est mis dans le jeu.
"""
import json
import math
import os
import pathlib
import sys

import bpy
import numpy as np

args = sys.argv[sys.argv.index("--") + 1:]
OUT = pathlib.Path(args[0])
PICTURES = "images" in args[1:]
DATA = pathlib.Path(os.environ["LOCALAPPDATA"]) / "makehuman-community" / "makehuman" / "data"
PERSO = os.environ.get("PERSO", "luca")
REAL = ("don", "enzo", "marco", "dante", "giulia")  # peau detaillee, avec relief
WOMAN = PERSO in ("sofia", "giulia")
COAT = (0.235, 0.190, 0.125)  # trench de Giulia
TENUE = os.environ.get("TENUE") if PERSO in ("luca", "sofia", "giulia") else None  # tenue de data/garde_robe.json, pieces separees
WARDROBE = json.loads((pathlib.Path(__file__).resolve().parent.parent / "data" / "garde_robe.json").read_text(encoding="utf-8"))
OUT.mkdir(parents=True, exist_ok=True)

# Luca Moretti, 24 ans. Plusieurs tetes proposees : LUCA_TETE choisit, Yrn valide.
BODY = {
    "macrodetails/caucasian-male-young": 1.0,
    "macrodetails/universal-male-young-averagemuscle-averageweight": 0.45,
    "macrodetails/universal-male-young-maxmuscle-averageweight": 0.28,
    "macrodetails/universal-male-young-averagemuscle-minweight": 0.27,
    "macrodetails/height/male-young-averagemuscle-averageweight-maxheight": 0.22,
    "macrodetails/proportions/male-young-averagemuscle-averageweight-idealproportions": 0.8,
    "torso/torso-vshape-incr": 0.35, "neck/neck-scale-horiz-incr": 0.20,
    "expression/units/caucasian/mouth-corner-puller": 0.0,
}


def both(name, value):
    return {f"{name.replace('/', '/l-', 1)}": value, f"{name.replace('/', '/r-', 1)}": value}


TETES = {
    # A : le seducteur, jeune, machoire nette, petit sourire en coin
    "A": {"shape": {**both("eyes/eye-scale-incr", 0.45), **both("eyes/eye-corner2-up", 0.25), **both("eyes/eye-height2-decr", 0.15),
                    **both("cheek/cheek-bones-incr", 0.35), **both("cheek/cheek-volume-decr", 0.25), "head/head-age-decr": 0.35,
                    "chin/chin-bones-incr": 0.3, "chin/chin-prominent-incr": 0.2, "chin/chin-cleft-incr": 0.25, "nose/nose-width2-decr": 0.4,
                    "nose/nose-scale-horiz-decr": 0.2, "nose/nose-hump-incr": 0.1, "mouth/mouth-scale-horiz-incr": 0.2,
                    "mouth/mouth-lowerlip-volume-incr": 0.15, "mouth/mouth-angles-up": 0.45, "eyebrows/eyebrows-trans-down": 0.25},
          "brows": "eyebrow001", "iris": (0.50, 0.31, 0.16), "beard": 0.35, "lift": 0.50, "locks": 6, "long": 1.0},
    # B : le tenebreux, yeux noirs, sourcils epais et bas, cheveux plus longs
    "B": {"shape": {**both("eyes/eye-scale-incr", 0.50), **both("eyes/eye-corner2-up", 0.15), **both("eyes/eye-height2-decr", 0.40),
                    **both("eyes/eye-eyefold-down", 0.40), **both("cheek/cheek-bones-incr", 0.60), **both("cheek/cheek-volume-decr", 0.50),
                    "head/head-age-decr": 0.25, "head/head-oval": 0.35, "chin/chin-width-decr": 0.15, "chin/chin-bones-incr": 0.25,
                    "nose/nose-hump-incr": 0.35, "nose/nose-width2-decr": 0.35, "nose/nose-point-down": 0.10,
                    "mouth/mouth-lowerlip-volume-incr": 0.20, "mouth/mouth-upperlip-volume-incr": 0.10, "eyebrows/eyebrows-trans-down": 0.50,
                    "eyebrows/eyebrows-trans-forward": 0.3},
          "brows": "eyebrow004", "iris": (0.36, 0.52, 0.62), "beard": 0.75, "lift": 0.36, "locks": 4, "long": 1.30},
    # C : le beau gosse rase de pres, traits fins, yeux clairs
    "C": {"shape": {**both("eyes/eye-scale-incr", 0.60), **both("eyes/eye-corner2-up", 0.35), **both("cheek/cheek-bones-incr", 0.50),
                    **both("cheek/cheek-volume-decr", 0.35), "head/head-age-decr": 0.50, "head/head-triangular": 0.15, "head/head-oval": 0.25,
                    "chin/chin-prominent-incr": 0.2, "chin/chin-bones-incr": 0.2, "nose/nose-scale-horiz-decr": 0.30, "nose/nose-width2-decr": 0.4,
                    "nose/nose-point-up": 0.15, "mouth/mouth-lowerlip-volume-incr": 0.25, "mouth/mouth-cupidsbow-incr": 0.35,
                    "mouth/mouth-angles-up": 0.20, "eyebrows/eyebrows-trans-down": 0.15},
          "brows": "eyebrow002", "iris": (0.36, 0.52, 0.62), "beard": 0.10, "lift": 0.65, "locks": 6, "long": 1.1},
    # D : le parrain, machoire carree, barbe taillee, cheveux plaques
    "D": {"shape": {**both("eyes/eye-scale-incr", 0.30), **both("eyes/eye-height2-decr", 0.30), **both("cheek/cheek-bones-incr", 0.45),
                    **both("cheek/cheek-volume-decr", 0.40), "head/head-square": 0.35, "head/head-age-decr": 0.15, "chin/chin-bones-incr": 0.6,
                    "chin/chin-width-incr": 0.3, "chin/chin-prominent-incr": 0.35, "chin/chin-cleft-incr": 0.4, "nose/nose-hump-incr": 0.2,
                    "nose/nose-width2-decr": 0.25, "mouth/mouth-scale-horiz-incr": 0.2, "eyebrows/eyebrows-trans-down": 0.55,
                    "eyebrows/eyebrows-angle-down": 0.2},
          "brows": "eyebrow012", "iris": (0.30, 0.19, 0.10), "beard": 1.25, "lift": 0.14, "locks": 0, "long": 1.15},
}
TETE = TETES[os.environ.get("LUCA_TETE", "B")]
HEIGHT = 1.80
if PERSO == "sofia":  # Sofia Ferrante, 25 ans : elegante, froide, pommettes hautes, regard en amande
    BODY = {
        "macrodetails/caucasian-female-young": 1.0,
        "macrodetails/universal-female-young-averagemuscle-averageweight": 0.45,
        "macrodetails/universal-female-young-averagemuscle-minweight": 0.55,
        "macrodetails/height/female-young-averagemuscle-averageweight-maxheight": 0.15,
        "macrodetails/proportions/female-young-averagemuscle-averageweight-idealproportions": 0.8,
        "breast/female-young-averagemuscle-averageweight-averagecup-maxfirmness": 0.6,
        "neck/neck-scale-horiz-decr": 0.15, "neck/neck-scale-vert-incr": 0.25,
    }
    TETE = {"shape": {**both("eyes/eye-scale-incr", 0.65), **both("eyes/eye-corner2-up", 0.75), **both("eyes/eye-height2-decr", 0.15),
                      **both("cheek/cheek-bones-incr", 0.60), **both("cheek/cheek-volume-decr", 0.75), **both("cheek/cheek-inner-decr", 0.3),
                      "head/head-oval": 0.70, "head/head-scale-horiz-decr": 0.15, "chin/chin-width-decr": 0.40, "chin/chin-triangle": 0.15,
                      "chin/chin-jaw-drop-decr": 0.15, "nose/nose-scale-horiz-decr": 0.25, "nose/nose-width2-decr": 0.35, "nose/nose-point-width-decr": 0.35,
                      "nose/nose-hump-incr": 0.10, "nose/nose-point-up": 0.12, "nose/nose-nostrils-width-decr": 0.2,
                      "mouth/mouth-lowerlip-volume-incr": 0.65, "mouth/mouth-upperlip-volume-incr": 0.60, "mouth/mouth-upperlip-height-incr": 0.25,
                      "mouth/mouth-cupidsbow-incr": 0.35, "eyebrows/eyebrows-angle-up": 0.15},
            "brows": "eyebrow002", "iris": (0.26, 0.40, 0.24), "beard": 0.0, "lift": 0.3, "locks": 0, "long": 1.0}
    HEIGHT = 1.69 if TENUE else 1.79  # 1,71 m plus les talons
if PERSO == "giulia":  # Commissaire Giulia Sarti, 38 ans : droite, fatiguee, regard qui ne lache rien
    BODY = {
        "macrodetails/caucasian-female-young": 0.90, "macrodetails/caucasian-female-old": 0.10,
        "macrodetails/universal-female-young-averagemuscle-averageweight": 0.50, "macrodetails/universal-female-young-maxmuscle-averageweight": 0.05,
        "macrodetails/universal-female-old-averagemuscle-averageweight": 0.15, "macrodetails/universal-female-young-averagemuscle-minweight": 0.30, "neck/neck-scale-horiz-decr": 0.15, "neck/neck-scale-vert-incr": 0.20,
        "macrodetails/proportions/female-young-averagemuscle-averageweight-idealproportions": 0.5,
        "breast/female-young-averagemuscle-averageweight-averagecup-maxfirmness": 0.35,
    }
    TETE = {"shape": {**both("eyes/eye-scale-incr", 0.60), **both("eyes/eye-corner2-up", 0.30), **both("eyes/eye-bag-incr", 0.35), **both("eyes/eye-height2-decr", 0.15),
                      **both("eyes/eye-eyefold-down", 0.30), **both("cheek/cheek-bones-incr", 0.45), **both("cheek/cheek-volume-decr", 0.35),
                      "head/head-oval": 0.60, "head/head-scale-horiz-decr": 0.15, "chin/chin-width-decr": 0.45, "chin/chin-bones-decr": 0.15, "chin/chin-jaw-drop-decr": 0.20,
                      "nose/nose-hump-incr": 0.30, "nose/nose-scale-horiz-decr": 0.20, "nose/nose-width2-decr": 0.35, "nose/nose-point-width-decr": 0.35,
                      "mouth/mouth-angles-down": 0.05, "mouth/mouth-lowerlip-volume-incr": 0.40, "mouth/mouth-upperlip-volume-incr": 0.35,
                      "mouth/mouth-cupidsbow-incr": 0.20, "eyebrows/eyebrows-trans-up": 0.10, "eyebrows/eyebrows-angle-down": 0.10},
            "brows": "eyebrow002", "iris": (0.36, 0.24, 0.12), "beard": 0.0, "lift": 0.2, "locks": 0, "long": 1.0}
    HEIGHT = 1.72
if PERSO == "dante":  # Dante Varrone, 50 ans : chef du clan rival, trapu, crane rase, barbe, regard noir
    BODY = {
        "macrodetails/caucasian-male-young": 0.62, "macrodetails/caucasian-male-old": 0.38,
        "macrodetails/universal-male-young-maxmuscle-averageweight": 0.30, "macrodetails/universal-male-young-averagemuscle-maxweight": 0.20,
        "macrodetails/universal-male-young-averagemuscle-averageweight": 0.12, "macrodetails/universal-male-old-averagemuscle-averageweight": 0.22,
        "macrodetails/universal-male-old-averagemuscle-maxweight": 0.16,
        "torso/torso-scale-horiz-incr": 0.25, "stomach/stomach-pregnant-incr": 0.10, "neck/neck-scale-horiz-incr": 0.40, "neck/neck-scale-depth-incr": 0.25,
    }
    TETE = {"shape": {**both("eyes/eye-height2-decr", 0.35), **both("eyes/eye-eyefold-down", 0.45), **both("eyes/eye-bag-incr", 0.45),
                      **both("eyes/eye-corner2-up", 0.25), **both("cheek/cheek-bones-incr", 0.60), **both("cheek/cheek-volume-decr", 0.15),
                      "head/head-round": 0.25, "head/head-square": 0.25, "head/head-scale-vert-decr": 0.10, "chin/chin-width-incr": 0.40, "chin/chin-bones-incr": 0.30,
                      "nose/nose-width2-incr": 0.35, "nose/nose-scale-horiz-incr": 0.30, "nose/nose-flaring-incr": 0.35, "nose/nose-hump-incr": 0.15,
                      "nose/nose-volume-incr": 0.20, "mouth/mouth-scale-horiz-incr": 0.15, "mouth/mouth-lowerlip-volume-incr": 0.20,
                      "eyebrows/eyebrows-trans-down": 0.45, "eyebrows/eyebrows-angle-down": 0.55, "eyebrows/eyebrows-trans-forward": 0.7,
                      "forehead/forehead-nubian-incr": 0.10},
            "brows": "eyebrow012", "iris": (0.13, 0.085, 0.055), "beard": 2.4, "lift": 0.2, "locks": 0, "long": 1.0, "poils": 0.80}
    HEIGHT = 1.75
if PERSO == "marco":  # Marco Rinaldi, 25 ans : mecano, boucle, visage ouvert, un peu fatigue
    BODY = {
        "macrodetails/caucasian-male-young": 1.0,
        "macrodetails/universal-male-young-averagemuscle-averageweight": 0.62, "macrodetails/universal-male-young-averagemuscle-minweight": 0.18,
        "macrodetails/universal-male-young-maxmuscle-averageweight": 0.20,
        "macrodetails/proportions/male-young-averagemuscle-averageweight-idealproportions": 0.4,
    }
    TETE = {"shape": {**both("eyes/eye-scale-incr", 0.55), **both("eyes/eye-corner2-down", 0.15), **both("eyes/eye-bag-incr", 0.30),
                      **both("eyes/eye-height2-incr", 0.15), **both("cheek/cheek-bones-incr", 0.20), **both("cheek/cheek-volume-decr", 0.20),
                      "head/head-oval": 0.40, "head/head-age-decr": 0.15, "chin/chin-width-decr": 0.15, "chin/chin-bones-decr": 0.15,
                      "nose/nose-hump-incr": 0.35, "nose/nose-scale-horiz-incr": 0.15, "nose/nose-point-width-incr": 0.20, "nose/nose-scale-vert-incr": 0.10,
                      "mouth/mouth-scale-horiz-incr": 0.20, "mouth/mouth-angles-up": 0.25, "mouth/mouth-lowerlip-volume-incr": 0.20,
                      "eyebrows/eyebrows-angle-up": 0.15, "ears/l-ear-scale-incr": 0.15, "ears/r-ear-scale-incr": 0.15},
            "brows": "eyebrow009", "iris": (0.34, 0.20, 0.10), "beard": 0.55, "lift": 0.2, "locks": 0, "long": 1.0}
    HEIGHT = 1.77
if PERSO == "enzo":  # Enzo Carvelli, 45 ans : bras droit, costaud, regard clair et froid, cicatrice
    BODY = {
        "macrodetails/caucasian-male-young": 0.72, "macrodetails/caucasian-male-old": 0.28,
        "macrodetails/universal-male-young-maxmuscle-averageweight": 0.42, "macrodetails/universal-male-young-averagemuscle-averageweight": 0.20,
        "macrodetails/universal-male-young-averagemuscle-maxweight": 0.13, "macrodetails/universal-male-old-averagemuscle-averageweight": 0.25,
        "macrodetails/height/male-young-averagemuscle-averageweight-maxheight": 0.30,
        "torso/torso-vshape-incr": 0.35, "neck/neck-scale-horiz-incr": 0.40, "neck/neck-scale-depth-incr": 0.20,
    }
    TETE = {"shape": {**both("eyes/eye-height2-decr", 0.50), **both("eyes/eye-eyefold-down", 0.55), **both("eyes/eye-bag-incr", 0.30),
                      **both("eyes/eye-scale-incr", 0.15), **both("cheek/cheek-bones-incr", 0.45), **both("cheek/cheek-volume-decr", 0.30),
                      "head/head-square": 0.45, "head/head-scale-vert-incr": 0.10, "chin/chin-width-incr": 0.35, "chin/chin-bones-incr": 0.50,
                      "chin/chin-prominent-incr": 0.20, "nose/nose-hump-incr": 0.30, "nose/nose-width2-incr": 0.15, "nose/nose-trans-in": 0.12,
                      "nose/nose-scale-horiz-incr": 0.10, "mouth/mouth-angles-down": 0.10, "mouth/mouth-upperlip-volume-decr": 0.25,
                      "eyebrows/eyebrows-trans-down": 0.50, "eyebrows/eyebrows-angle-down": 0.40, "eyebrows/eyebrows-trans-forward": 0.6,
                      "forehead/forehead-nubian-incr": 0.15},
            "brows": "eyebrow012", "iris": (0.42, 0.52, 0.56), "beard": 2.2, "lift": 0.2, "locks": 0, "long": 1.0, "poils": 0.45}
    HEIGHT = 1.87
if PERSO == "don":  # Don Aurelio Ferrante, 65 ans : gros baron, visage lourd, cou epais, paupieres tombantes
    BODY = {
        "macrodetails/caucasian-male-young": 0.40, "macrodetails/caucasian-male-old": 0.60,
        "macrodetails/universal-male-old-averagemuscle-averageweight": 0.35, "macrodetails/universal-male-young-averagemuscle-averageweight": 0.20,
        "macrodetails/universal-male-old-averagemuscle-maxweight": 0.28, "macrodetails/universal-male-young-averagemuscle-maxweight": 0.17,
        "stomach/stomach-pregnant-incr": 0.35,
        "macrodetails/proportions/male-old-averagemuscle-maxweight-uncommonproportions": 0.3,
        "neck/neck-scale-horiz-incr": 0.25, "neck/neck-scale-depth-incr": 0.15, "neck/neck-double-incr": 0.30,
    }
    TETE = {"shape": {**both("eyes/eye-height2-decr", 0.40), **both("eyes/eye-eyefold-down", 0.75), **both("eyes/eye-bag-incr", 0.80),
                      **both("eyes/eye-bag-out", 0.4), **both("eyes/eye-corner2-down", 0.20),
                      **both("cheek/cheek-volume-decr", 0.15), **both("cheek/cheek-bones-incr", 0.40), **both("cheek/cheek-trans-down", 0.20),
                      "head/head-square": 0.20, "head/head-rectangular": 0.20, "chin/chin-width-incr": 0.15, "chin/chin-prominent-incr": 0.25, "chin/chin-bones-incr": 0.35,
                      "nose/nose-hump-incr": 0.40, "nose/nose-scale-horiz-incr": 0.30, "nose/nose-point-width-incr": 0.40, "nose/nose-volume-incr": 0.25,
                      "nose/nose-flaring-incr": 0.25, "mouth/mouth-laugh-lines-in": 0.10, "mouth/mouth-angles-down": 0.25,
                      "mouth/mouth-upperlip-volume-decr": 0.3, "eyebrows/eyebrows-trans-down": 0.35, "eyebrows/eyebrows-angle-down": 0.35,
                      "eyebrows/eyebrows-trans-forward": 0.6},
            "brows": "eyebrow009", "iris": (0.22, 0.15, 0.10), "beard": 1.0, "lift": 0.2, "locks": 0, "long": 1.0}
    HEIGHT = 1.76
    if os.environ.get("DON", "2") == "2":  # variante plus vieille et plus virile
        BODY.update({
            "macrodetails/caucasian-male-young": 0.12, "macrodetails/caucasian-male-old": 0.88,
            "macrodetails/universal-male-old-averagemuscle-averageweight": 0.20, "macrodetails/universal-male-young-averagemuscle-averageweight": 0.0,
            "macrodetails/universal-male-old-averagemuscle-maxweight": 0.34, "macrodetails/universal-male-young-averagemuscle-maxweight": 0.0,
            "macrodetails/universal-male-old-maxmuscle-averageweight": 0.28, "macrodetails/universal-male-old-maxmuscle-maxweight": 0.18,
            "torso/torso-scale-horiz-incr": 0.30, "torso/torso-vshape-incr": 0.35, "stomach/stomach-pregnant-incr": 0.30,
            "neck/neck-scale-horiz-incr": 0.40, "neck/neck-scale-depth-incr": 0.25, "neck/neck-double-incr": 0.20})
        TETE["shape"].update({**both("cheek/cheek-volume-decr", 0.40), **both("cheek/cheek-bones-incr", 0.55), **both("cheek/cheek-inner-decr", 0.35),
                              **both("eyes/eye-eyefold-down", 0.85), **both("eyes/eye-height2-decr", 0.50), **both("eyes/eye-bag-incr", 0.70),
                              "head/head-age-incr": 0.25, "head/head-square": 0.40, "chin/chin-bones-incr": 0.70, "chin/chin-width-incr": 0.30,
                              "chin/chin-prominent-incr": 0.45, "chin/chin-cleft-incr": 0.35, "nose/nose-hump-incr": 0.60,
                              "eyebrows/eyebrows-trans-down": 0.50, "eyebrows/eyebrows-angle-down": 0.55, "eyebrows/eyebrows-trans-forward": 0.9,
                              "forehead/forehead-nubian-incr": 0.20})
        TETE["beard"] = 1.8
if os.environ.get("FOULE"):  # passant : le visage change, le corps aussi un peu
    mixed = np.random.default_rng(int(os.environ["FOULE"]))
    for key_ in list(TETE["shape"]):
        TETE["shape"][key_] = float(np.clip(TETE["shape"][key_] * mixed.uniform(0.1, 1.2), 0, 1))
    for key_ in ("head/head-round", "head/head-rectangular", "head/head-oval", "nose/nose-volume-incr", "nose/nose-point-up", "nose/nose-scale-vert-incr",
                 "mouth/mouth-scale-horiz-incr", "mouth/mouth-scale-horiz-decr", "chin/chin-width-incr", "chin/chin-height-incr", "head/head-fat-incr"):
        if mixed.random() < 0.45:
            TETE["shape"][key_] = TETE["shape"].get(key_, 0.0) + float(mixed.uniform(0.2, 0.6))
    TETE["iris"] = ((0.30, 0.19, 0.10), (0.36, 0.24, 0.12), (0.26, 0.40, 0.24), (0.36, 0.52, 0.62))[int(mixed.integers(4))]
    TETE["locks"] = 0
    HEIGHT = float(HEIGHT * mixed.uniform(0.95, 1.02))
SHAPE = {**BODY, **TETE["shape"]}
BROWS = TETE["brows"]
SHOES = "shoes01" if PERSO in ("sofia", "marco") else "shoes03"
EYES = "brownlight"
SUIT = "male_casualsuit05" if PERSO == "giulia" else "male_casualsuit01" if PERSO == "dante" else "male_worksuit01" if PERSO == "marco" else "female_elegantsuit01" if PERSO == "sofia" else "male_elegantsuit01"


def load(path):
    return np.load(DATA / path, allow_pickle=False)


base = load("3dobjs/base.npz")
targets = load("targets.npz")
body = base["coord"].astype(float)
for name, weight in SHAPE.items():
    key = f"targets/{name}"
    if weight and key + ".index" in targets.files:
        body[targets[key + ".index"]] += targets[key + ".vector"].astype(float) * 1e-3 * weight
    elif weight:
        print("ABSENT", name)
groups, start = [], base["fgidx"].tolist() + [len(base["fgstr"])]
text = b"".join(base["fgstr"].tolist()).decode()
for a, b in zip(start, start[1:]):
    groups.append(text[a:b])
rest = base["coord"].astype(float)


class Part:
    """Un morceau habille sur le corps : vetement, cheveux, yeux."""

    def __init__(self, folder, name, piece=None):
        z, p = load(f"{folder}/{name}/{name}.npz"), load(f"{folder}/{name}/{name}.mhpxy")
        self.faces, self.uvs, self.uv = z["fvert"], z["fuvs"], z["texco"]
        if piece:  # seulement le haut ou le bas : on garde les morceaux du maillage du bon cote
            root = np.arange(self.faces.max() + 1)

            def find(a):
                while root[a] != a:
                    root[a] = root[root[a]]
                    a = root[a]
                return a

            for q in self.faces:
                for v in q[1:]:
                    root[find(v)] = find(q[0])
            label = np.array([find(q[0]) for q in self.faces])
            lowest = {k: z["coord"][np.unique(self.faces[label == k])][:, 1].min() for k in np.unique(label)}
            keep_ = np.array([(lowest[k] < -3) == (piece == "bas") for k in label])
            self.faces, self.uvs = self.faces[keep_], self.uvs[keep_]
        self.refs, self.weights = p["ref_vIdxs"], p["weights"].astype(float)
        self.hidden = p["deleteVerts"] if "deleteVerts" in p.files else np.zeros(len(body), bool)
        if self.refs.ndim == 1:
            self.refs, self.weights = self.refs[:, None], self.weights[:, None]
        self.coords = (body[self.refs] * self.weights[..., None]).sum(1)
        if "offsets" in p.files:
            scale = np.ones(3)
            idx = p["tmat_scale_idx"].reshape(3, 2)
            for value, (i, j) in zip(p["tmat_scale"], idx):  # l'axe est celui ou l'ecart du corps de base est le plus grand
                axis = int(np.argmax(np.abs(rest[i] - rest[j])))
                scale[axis] = abs(body[i, axis] - body[j, axis]) / float(value)
            self.coords = self.coords + p["offsets"].astype(float) * scale


parts = {"costume": Part("clothes", SUIT), "yeux": Part("eyes", "low-poly"),
         "sourcils": Part("eyebrows", BROWS), "chaussures": Part("clothes", SHOES)}
LASHES = "eyelashes02" if WOMAN else "eyelashes01"  # courts et naturels pour les hommes
parts["cils"] = Part("eyelashes", LASHES)
if PERSO == "sofia":
    del parts["chaussures"]  # escarpins modelises dans talons_sofia.py

if TENUE:
    parts.pop("costume", None)
    parts.pop("chaussures", None)
    WORN = {}
    for piece_id in WARDROBE["tenues"][TENUE]["pieces"]:
        info_ = WARDROBE["pieces"][piece_id]
        part_ = Part("clothes", info_["source"], None if info_["type"] == "chaussures" else info_["type"])
        if info_["type"] != "chaussures":  # la peau cachee : seulement du cote de la piece
            ys = part_.coords[np.unique(part_.faces)][:, 1]
            side_ok = body[:, 1] > ys.min() - 0.15 if info_["type"] == "haut" else body[:, 1] < ys.max() + 0.15
            part_.hidden = part_.hidden & side_ok
        parts[info_["type"]], WORN[info_["type"]] = part_, info_
    if "haut" in parts and "bas" in parts and WORN["haut"]["source"] != WORN["bas"]["source"]:  # le pantalon passe sous le haut
        top_c = parts["haut"].coords[np.unique(parts["haut"].faces)]
        low_c = parts["bas"].coords
        mid_z = low_c[np.unique(parts["bas"].faces)][:, 2].mean()
        belt_ = (body[:, 1] > top_c[:, 1].min() - 0.5) & (body[:, 1] < top_c[:, 1].min() + 1.6) & (np.abs(body[:, 0]) < 2.2)
        parts["haut"].hidden = parts["haut"].hidden | belt_  # la taille est toujours couverte
        top_c = top_c[(top_c[:, 1] < 2.6) & (np.abs(top_c[:, 0]) < 2.4)]
        BINS = 60
        slot = lambda c: ((np.arctan2(c[:, 0], c[:, 2] - mid_z) / (2 * np.pi) + 0.5) * BINS).astype(int) % BINS  # noqa: E731
        hem_ = np.full(BINS, np.inf)
        np.minimum.at(hem_, slot(top_c), top_c[:, 1])
        full_ = np.isfinite(hem_)  # les directions sans point prennent la valeur voisine
        at_ = np.arange(BINS)
        hem_ = np.interp(at_, np.concatenate([at_[full_] - BINS, at_[full_], at_[full_] + BINS]), np.tile(hem_[full_], 3))
        over = low_c[:, 1] - hem_[slot(low_c)]  # hauteur du pantalon au-dessus du bord du haut
        inward = np.stack([low_c[:, 0], 0 * low_c[:, 0], low_c[:, 2] - mid_z], -1)
        inward /= np.linalg.norm(inward, axis=1, keepdims=True) + 1e-9
        parts["bas"].coords = low_c - inward * (0.22 * np.clip((over + 0.30) / 0.45, 0, 1))[:, None]
        keep_ = ~(over[parts["bas"].faces] > 0.22).all(1)
        parts["bas"].faces, parts["bas"].uvs = parts["bas"].faces[keep_], parts["bas"].uvs[keep_]
parts["dents"], parts["langue"] = Part("teeth", "teeth_base"), Part("tongue", "tongue01")
# --- Squelette et poids ---
skel = json.loads((DATA / "rigs" / "game_engine.mhskel").read_text(encoding="utf-8"))
raw = json.loads((DATA / "rigs" / "default_weights.mhw").read_text(encoding="utf-8"))["weights"]
bones = [b for b in skel["bones"] if b != "Root"]
weights = np.zeros((len(body), len(bones)))
for k, name in enumerate(bones):
    info = skel["bones"][name]
    for ref in info.get("weights_reference") or info.get("reference") or []:
        for v, w in raw.get(ref, []):
            weights[v, k] += w
parent = {n: skel["bones"][n]["parent"] for n in bones}
# Les os oublies (visage, poitrine) suivent la tete ou le buste.
claimed = {r for n in bones for r in (skel["bones"][n].get("weights_reference") or skel["bones"][n].get("reference") or [])}
for ref, pairs in raw.items():
    if ref not in claimed:
        to = "spine_03" if "breast" in ref else "pelvis" if "pelvis" in ref else "head"
        for v, w in pairs:
            weights[v, bones.index(to)] += w
lost = weights.sum(1) < 1e-6
weights[lost, bones.index("head")] = 1.0
weights /= weights.sum(1, keepdims=True)


def joint(name):
    return body[skel["joints"][name]].mean(0)


head = {n: joint(skel["bones"][n]["head"]) for n in bones}
skel_hip = head["pelvis"].copy()
tail = {n: joint(skel["bones"][n]["tail"]) for n in bones}
for part in parts.values():
    part.skin = np.maximum((weights[part.refs] * part.weights[..., None]).sum(1), 0)
    part.skin /= np.maximum(part.skin.sum(1, keepdims=True), 1e-9)

# --- Pose en T : bras a l'horizontale ---


def between(a, b):
    """Rotation qui amene la direction a sur b."""
    a, b = a / np.linalg.norm(a), b / np.linalg.norm(b)
    v, c = np.cross(a, b), float(a.dot(b))
    k = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]])
    return np.eye(3) + k + k @ k / (1 + c)


moves = {n: (np.eye(3), np.zeros(3)) for n in bones}  # p -> R p + t


def children(name):
    out = [name]
    for n in bones:
        if parent[n] == name:
            out += children(n)
    return out


for side, sign in (("l", 1.0), ("r", -1.0)):
    chain = [("upperarm", "lowerarm"), ("lowerarm", "hand"), ("hand", "middle_01")]
    for bone, following in chain:
        R, t = moves[f"{bone}_{side}"]
        a = R @ head[f"{bone}_{side}"] + t
        b = R @ head[f"{following}_{side}"] + t
        turn = between(b - a, np.array([sign, 0.0, 0.0]))
        for n in children(f"{bone}_{side}"):
            r0, t0 = moves[n]
            moves[n] = (turn @ r0, turn @ (t0 - a) + a)
    # l'epaule monte un peu, comme dans la vraie vie
    c = head[f"clavicle_{side}"]
    lift = between(np.array([sign, 0, 0]), np.array([sign * math.cos(0.10), math.sin(0.10), 0]))
    for n in children(f"clavicle_{side}"):
        r0, t0 = moves[n]
        if n == f"clavicle_{side}":
            moves[n] = (lift @ r0, lift @ (t0 - c) + c)
        else:
            shoulder = r0 @ head[f"upperarm_{side}"] + t0 if n == f"upperarm_{side}" else None
            s = moves[f"clavicle_{side}"][0] @ head[f"upperarm_{side}"] + moves[f"clavicle_{side}"][1]
            moves[n] = (r0, t0 + s - head[f"upperarm_{side}"])
            del shoulder

if PERSO == "sofia" and not TENUE:  # pied cambre dans l'escarpin : le talon monte, les orteils restent a plat
    ANGLE = math.radians(33)
    for side in ("l", "r"):
        for bone, angle in ((f"foot_{side}", ANGLE), (f"ball_{side}", -ANGLE)):
            c_, s_ = math.cos(angle), math.sin(angle)
            turn = np.array([[1, 0, 0], [0, c_, -s_], [0, s_, c_]])
            R, t = moves[bone]
            at = R @ head[bone] + t
            for n in children(bone):
                r0, t0 = moves[n]
                moves[n] = (turn @ r0, turn @ (t0 - at) + at)
M = np.array([moves[n][0] for n in bones])
T = np.array([moves[n][1] for n in bones])


def pose(points, skin):
    every = np.einsum("bij,vj->vbi", M, points) + T[None]
    return (every * skin[..., None]).sum(1)


body_t = pose(body, weights)
for part in parts.values():
    part.posed = pose(part.coords, part.skin)
for n in bones:
    R, t = moves[n]
    head[n], tail[n] = R @ head[n] + t, R @ tail[n] + t
floor = min(part.posed[:, 1].min() for part in parts.values()) if (PERSO != "sofia" or TENUE) and TENUE != "corps" else body_t[:13000, 1].min() - (0.06 if PERSO == "sofia" else 0)
SCALE = HEIGHT / (body_t[:13000, 1].max() - floor)  # taille sans les cheveux
# Le haut des chaussettes reste cache sous le pantalon.
if "chaussures" in parts:
    shoes, hem = parts["chaussures"], (parts["costume"].posed if "costume" in parts else parts["bas"].posed[np.unique(parts["bas"].faces)])[:, 1].min()
    keep = (shoes.posed[shoes.faces][:, :, 1] < hem + 0.30).any(1)
    shoes.faces, shoes.uvs = shoes.faces[keep], shoes.uvs[keep]


def place(p):
    p = np.asarray(p)
    return np.stack([p[..., 0], -p[..., 2], p[..., 1] - floor], -1) * SCALE


# --- Cheveux : objet a part, meches une a une, avec leurs propres os ---
from mathutils import Vector  # noqa: E402
from mathutils.bvhtree import BVHTree  # noqa: E402

dice = np.random.default_rng(24)
EYE = parts["yeux"].posed.mean(0)
skull_faces = [f for f, g in zip(base["fvert"], base["group"]) if groups[g] == "body" and body_t[f][:, 1].min() > EYE[1] - 1.6]
tree = BVHTree.FromPolygons([tuple(p) for p in body_t], [[int(v) for v in f] for f in skull_faces])
CENTRE = EYE + np.array([0, 0.25, -0.95])  # milieu du crane


def azimuth(p):
    return np.arctan2(np.abs(p[0] - CENTRE[0]), p[2] - CENTRE[2])


ANGLES = [0.0, 0.35, 0.62, 0.85, 1.05, 1.22, 1.36, 1.50, 1.85, 2.05, 2.3, 2.7, 3.15]
# Bas du degrade (peau) et haut (cheveux pleins), au-dessus des yeux, selon l'angle (0 devant, pi derriere).
LOW = [0.59, 0.60, 0.66, 0.54, 0.16, -0.22, -0.32, -0.10, -0.15, -0.62, -0.95, -1.15, -1.18]
FULL = [0.76, 0.78, 0.86, 0.82, 0.60, 0.22, 0.12, 0.10, 0.06, -0.36, -0.66, -0.86, -0.88]
WAVE = 0.42
if PERSO == "giulia":  # cheveux tires en arriere
    LOW = [0.70, 0.69, 0.64, 0.50, 0.26, -0.06, -0.12, -0.10, -0.36, -0.66, -0.84, -0.93, -0.95]
    FULL = [0.84, 0.83, 0.78, 0.66, 0.42, 0.10, 0.02, 0.02, -0.22, -0.50, -0.68, -0.77, -0.79]
if PERSO == "dante":  # crane rase : la repousse suit l'implantation
    LOW = [0.66, 0.74, 0.86, 0.66, 0.16, -0.22, -0.32, -0.02, -0.06, -0.46, -0.74, -0.88, -0.90]
    FULL = [1.00, 1.04, 1.12, 0.96, 0.50, 0.20, 0.14, 0.28, 0.24, -0.02, -0.28, -0.44, -0.48]
if PERSO == "marco":  # naturel, a peine degrade
    LOW = [0.60, 0.62, 0.60, 0.44, 0.12, -0.20, -0.28, -0.06, -0.10, -0.46, -0.72, -0.86, -0.88]
    FULL = [0.74, 0.76, 0.76, 0.66, 0.42, 0.24, 0.20, 0.24, 0.18, -0.08, -0.32, -0.46, -0.48]
if PERSO == "enzo":  # degrade bas, net, cheveux courts
    LOW = [0.60, 0.62, 0.60, 0.42, 0.10, -0.34, -0.40, -0.28, -0.32, -0.60, -0.84, -0.98, -1.00]
    FULL = [0.74, 0.77, 0.78, 0.72, 0.70, 0.68, 0.66, 0.66, 0.64, 0.56, 0.40, 0.24, 0.20]
if PERSO == "don":  # tempes degarnies, nuque courte
    LOW = [0.64, 0.70, 0.86, 0.66, 0.16, -0.22, -0.32, 0.02, 0.00, -0.35, -0.60, -0.78, -0.80]
    FULL = [0.82, 0.88, 1.06, 1.00, 0.78, 0.46, 0.40, 0.42, 0.36, 0.10, -0.16, -0.36, -0.40]
    WAVE = 0.20
if PERSO == "sofia":  # pas de degrade : cheveux longs, front degage
    LOW = [0.74, 0.72, 0.65, 0.50, 0.28, 0.06, 0.00, 0.00, -0.05, -0.45, -0.80, -0.95, -0.98]
    FULL = [0.90, 0.88, 0.82, 0.68, 0.44, 0.20, 0.14, 0.14, 0.08, -0.30, -0.65, -0.80, -0.83]


def density(p):
    """0 sur la peau, 1 dans les cheveux pleins : le degrade."""
    a, high = azimuth(p), p[1] - EYE[1]
    lo, hi = np.interp(a, ANGLES, LOW), np.interp(a, ANGLES, FULL)
    t = float(np.clip((high - lo) / (hi - lo), 0, 1))
    return t * t * (3 - 2 * t)


def flow_noise(p, seed):
    """Petites ondulations coherentes : les meches bougent par groupes."""
    q = (p - CENTRE) * 2.3 + seed
    return math.sin(q[0] * 1.7 + 1.3 * math.sin(q[2] * 1.1)) * math.cos(q[2] * 1.3 + q[1] * 0.9)


def surface(p):
    """Point de peau le plus proche, et sa normale vers dehors."""
    q, n, _, _ = tree.find_nearest(Vector(p))
    q, n = np.array(q), np.array(n)
    if n.dot(q - CENTRE) < 0:
        n = -n
    return q, n


roots, areas = [], []
for f in skull_faces:
    quad = body_t[f]
    m = quad.mean(0)
    if PERSO in REAL and abs(m[0] - CENTRE[0]) > (0.80 if PERSO == "giulia" else 0.66) and m[1] - EYE[1] < 0.26 and azimuth(m) < 2.0:
        continue  # rien sur l'oreille
    if density(m) > 0.02 and (abs(m[0] - CENTRE[0]) < (0.80 if PERSO == "giulia" else 0.76) or m[1] - EYE[1] > 0.30):
        roots.append(quad)
        areas.append(np.linalg.norm(np.cross(quad[2] - quad[0], quad[3] - quad[1])))
areas = np.array(areas) / sum(areas)
HAIR_BONES = {}


def hair_bone(name, start_, end_, up="head"):
    HAIR_BONES[name] = (np.array(start_, float), np.array(end_, float), up)


hair_bone("cheveux_avant_1", EYE + (0, 0.85, -0.25), EYE + (0, 1.25, -0.75))
hair_bone("cheveux_avant_2", EYE + (0, 1.25, -0.75), EYE + (0, 1.30, -1.35), "cheveux_avant_1")
hair_bone("cheveux_dessus_1", EYE + (0, 1.15, -0.95), EYE + (0, 1.05, -1.60))
hair_bone("cheveux_dessus_2", EYE + (0, 1.05, -1.60), EYE + (0, 0.65, -2.05), "cheveux_dessus_1")
hair_bone("cheveux_arriere_1", EYE + (0, 0.45, -1.90), EYE + (0, -0.10, -2.05))
hair_bone("cheveux_arriere_2", EYE + (0, -0.10, -2.05), EYE + (0, -0.65, -1.95), "cheveux_arriere_1")
for s_, name_ in ((1, "g"), (-1, "d")):
    hair_bone(f"cheveux_cote_{name_}", EYE + (0.72 * s_, 0.55, -0.80), EYE + (0.80 * s_, 0.25, -1.55))
for k_ in (1, 2, 3):
    hair_bone(f"meche_{k_}", EYE + (0.20, 1.02 - 0.28 * k_, -0.02 + 0.05 * k_), EYE + (0.24, 0.74 - 0.28 * k_, 0.03 + 0.05 * k_), "head" if k_ == 1 else f"meche_{k_ - 1}")
if PERSO == "sofia":  # cheveux longs : trois chaines souples, gauche, droite et dos
    HAIR_BONES = {}
    for name_, x_, z_ in (("g", 0.85, -0.75), ("d", -0.85, -0.75), ("dos", 0.0, -1.95)):
        for k_ in range(4):
            hair_bone(f"cheveux_{name_}_{k_ + 1}", EYE + (x_, 0.30 - 0.85 * k_, z_), EYE + (x_, -0.55 - 0.85 * k_, z_), "head" if k_ == 0 else f"cheveux_{name_}_{k_}")
ALL = bones + list(HAIR_BONES)
hv, hf, huv, hn, hw = [], [], [], [], []
STRIPS = []  # (premier point, nombre de rangs, a garder toujours)


def strand(root, n, length, width, style, lift, variant, steps=6, puff=0.0, guide=None, dry=False, phase=0.0, curl=0.0):
    """Une meche : un ruban qui part de la peau et suit la coiffure."""
    p = root + n * 0.015
    direction = n
    seg = length / steps
    spine, normals = [p], [n]
    for k in range(steps if guide is None else 0):
        t = (k + 1) / steps
        want = style(p, t)
        _, m = surface(p)
        if style is not lock:  # les meches epousent le crane
            want = want - m * want.dot(m) * 0.92
            want = want + np.cross(want, m) * WAVE * math.sin(4.2 * length * t + phase) * min(1, t * 2.5) + m * curl * max(t - 0.55, 0) * 2.2
            want = want / np.linalg.norm(want)
        mix = min(1.0, (t * 1.6) ** 0.8 + 0.1)
        direction = n * lift * (1 - mix) + want * mix + direction * 0.35
        direction = direction / np.linalg.norm(direction)
        p = p + direction * seg
        q, m = surface(p)
        gap = (p - q).dot(m)
        rise = puff * math.sin(math.pi * min(0.04 + t * 0.96, 1.0)) ** 0.7 * float(np.clip((1.08 - abs(p[0] - CENTRE[0])) / 0.60, 1.0, 1)) * float(np.clip((p[2] - CENTRE[2] + 1.15) / 0.5, 0.15, 1)) * float(np.clip((p[1] - EYE[1] + 0.10) / 0.55, 0.45, 1)) if puff else 0.0  # epaisseur de la coiffure
        low = 0.022 + rise * 0.75 + 0.10 * lift * np.sin(np.pi * min(t, 0.9)) if style is not lock else 0.10
        top_gap = 0.035 + 0.22 * curl * max(t - 0.5, 0) * 2 + rise * 1.05 + 0.34 * lift * np.sin(np.pi * min(0.15 + t * 0.85, 1.0))
        if gap < low:
            p = q + m * low
        elif style is not lock and gap > top_gap:
            p = q + m * top_gap
        spine.append(p)
        normals.append(m)
    for _ in range(0 if guide is not None else 5 if puff else 3):  # courbes souples
        spine = [spine[0]] + [spine[k - 1] * 0.25 + spine[k] * 0.5 + spine[k + 1] * 0.25 for k in range(1, steps)] + [spine[-1]]
    if dry:
        return np.array(spine), np.array(normals)
    if guide is not None:
        spine, normals = list(guide[0]), list(guide[1])
        steps = len(spine) - 1
    first = len(hv)
    STRIPS.append((first, steps + 1, style.__name__ == "lock" or (style.__name__ == "moust" and PERSO == "don")))
    for k, (p, m) in enumerate(zip(spine, normals)):
        t = k / steps
        along_ = spine[min(k + 1, steps)] - spine[max(k - 1, 0)]
        side = np.cross(along_, m)
        side /= np.linalg.norm(side) + 1e-9
        half = width * (0.45 + 0.65 * np.sin(np.pi * min(0.12 + t * 0.80, 1))) / 2
        row = bones_for(p, t, style)
        for s in (-1, 1):
            hv.append(p + side * half * s + m * 0.012 * (1 - abs(s)))
            u = (variant + (0.04 if s < 0 else 0.96)) / 4
            huv.append((u, (1 - t) * 0.95))
            out_ = p - CENTRE
            if PERSO == "sofia":  # sous la tete, les cheveux tombent droit
                out_ = out_ * (1, 0.3 if out_[1] < 0 else 1, 1)
            hn.append(m * 0.6 + out_ / np.linalg.norm(out_) * 0.4)
            hw.append(row)
    for k in range(steps):
        a = first + 2 * k
        hf.append((a, a + 1, a + 3, a + 2))


def bones_for(p, t, style):
    row = np.zeros(len(ALL))
    if PERSO == "sofia":
        depth_ = (EYE[1] + 0.30 - p[1]) / 0.85
        if depth_ <= 0:
            row[ALL.index("head")] = 1
            return row
        back_ = float(np.clip((-0.9 - (p[2] - EYE[2])) / 0.6, 0, 1))
        for chain_, share in (("dos", back_), ("g" if p[0] > 0 else "d", 1 - back_)):
            k_ = min(int(depth_), 3)
            f_ = min(depth_ - k_, 1.0)
            row[ALL.index(f"cheveux_{chain_}_{k_ + 1}")] += share * f_
            row[ALL.index(f"cheveux_{chain_}_{k_}" if k_ else "head")] += share * (1 - f_)
        return row
    free = float(np.clip((t - 0.15) / 0.7, 0, 1)) ** 1.2
    if style.__name__ == "moust":
        row[ALL.index("head")] = 1
        return row
    if style is lock:
        k = min(int(t * 3), 2)
        row[ALL.index(f"meche_{k + 1}")] = 1.0 if t > 0.12 else t / 0.12
        row[ALL.index("head")] = 1.0 - row.sum()
        return row
    a = azimuth(p)
    high = p[1] - EYE[1]
    if high > 0.72 and a < 1.5:
        one, two, strength = "cheveux_avant_1", "cheveux_avant_2", 0.85
    elif high > 0.60:
        one, two, strength = "cheveux_dessus_1", "cheveux_dessus_2", 0.75
    elif a > 2.1:
        one, two, strength = "cheveux_arriere_1", "cheveux_arriere_2", 0.8
    else:
        one = two = f"cheveux_cote_{'g' if p[0] > CENTRE[0] else 'd'}"
        strength = 0.45
    row[ALL.index(one)] += free * strength * (1 - 0.5 * free)
    row[ALL.index(two)] += free * strength * 0.5 * free
    row[ALL.index("head")] = 1.0 - row.sum()
    return row


def swept(p, t):
    """Tout plaque en arriere ; les cotes passent au-dessus de l'oreille, la nuque tombe."""
    side, a, high = p[0] - CENTRE[0], azimuth(p), p[1] - EYE[1]
    back = float(np.clip((a - 1.5) / 0.7, 0, 1))
    if a < 1.45 and high < 0.02:  # pattes
        d = np.array([0.0, -1.0, -0.15])
    else:
        d = np.array([-0.10 * side, 0.15 * (high > 0.7) - 0.22 * (high < 0.6), -1.0]) * (1 - back) + np.array([-0.30 * side, -1.0, -0.10]) * back
    d[0] += flow_noise(p, 0.0) * 0.12
    return d / np.linalg.norm(d)


def lock(p, t):
    """La meche rebelle qui tombe sur le front."""
    d = np.array([0.16 - 0.45 * t, -0.75 - 0.25 * t, 0.50 * (1 - t) ** 2 - 0.10])
    return d / np.linalg.norm(d)


def pick_root():
    while True:
        quad = roots[dice.choice(len(roots), p=areas)]
        u, v = dice.random(2)
        q, n = surface((quad[0] * (1 - u) + quad[1] * u) * (1 - v) + (quad[3] * (1 - u) + quad[2] * u) * v)
        if dice.random() < density(q):
            return q, n


def curve(points, count):
    """Courbe souple passant par les points (Catmull-Rom)."""
    pts = np.array([2 * points[0] - points[1], *points, 2 * points[-1] - points[-2]])
    out = []
    for u in np.linspace(0, len(points) - 1, count):
        k = min(int(u), len(points) - 2)
        w, (a, b, c, d) = u - k, pts[k:k + 4]
        out.append(0.5 * (2 * b + (c - a) * w + (2 * a - 5 * b + 4 * c - d) * w ** 2 + (3 * b - a - 3 * c + d) * w ** 3))
    return np.array(out)


if PERSO in ("luca", "don"):
    # Meches guides : des paquets ondules. Chaque ruban suit le guide le plus proche et s'y resserre vers la pointe (cheveux coiffes mouilles).
    guides = []
    for _ in range(330):
        q, n = pick_root()
        a, high = azimuth(q), q[1] - EYE[1]
        top_ = float(np.clip((high - 0.25) / 0.5, 0, 1))
        front = float(np.clip((1.15 - a) / 0.8, 0, 1)) * top_
        nape = float(np.clip((a - 1.7) / 0.5, 0, 1)) * float(np.clip((0.1 - high) / 0.5, 0, 1))
        patch = a < 1.45 and high < 0.10
        # masse sur les cotes plutot qu'en hauteur
        wide = float(np.clip((abs(q[0] - CENTRE[0]) - 0.30) / 0.35, 0, 1)) * float(np.clip((high - 0.12) / 0.5, 0, 1)) * (1 - 0.6 * nape)
        length = 0.11 if patch else (0.24 + 0.60 * top_ + 0.25 * front - 0.08 * nape if PERSO == "don" else 0.50 + 0.45 * top_ + 0.30 * front - 0.24 * nape)
        puff = 0.0 if patch else ((0.045 + 0.07 * top_) if PERSO == "don" else (0.12 + 0.14 * wide + 0.02 * front)) * dice.uniform(0.8, 1.1)
        lift = 0.02 if patch else 0.07 + 0.06 * front + 0.12 * wide
        spine, normals = strand(q, n, length * dice.uniform(0.85, 1.15), 0, swept, lift, 0, 10, puff, None, True,
                                2.5 * flow_noise(q, 4.0) + dice.normal(0, 0.5), (0.2 + 0.8 * nape) * float(not patch))
        guides.append((q, spine, normals, int(dice.integers(4))))
    guide_roots = np.array([g[0] for g in guides])
    for layer, count in (("sous", 700), ("dessus", 1300), ("fin", 450)):
        for _ in range(count):
            q, n = pick_root()
            _, spine, normals, variant = guides[int(np.argmin(np.linalg.norm(guide_roots - q, axis=1)))]
            t = np.linspace(0, 1, len(spine))[:, None]
            tight = 0.30 if layer == "dessus" else 0.85 if layer == "fin" else 0.55
            keep_ = 1 - (1 - tight) * np.clip(t * 1.3, 0, 1)
            path = spine + (q - spine[0]) * keep_
            if layer == "sous":
                path = path - normals * 0.35 * np.sin(np.pi * np.clip(t, 0, 1)) * 0.12
            elif layer == "fin":
                path = path + normals * dice.uniform(0.0, 0.035) * t + np.cross(normals, np.gradient(path, axis=0)) * dice.normal(0, 0.25) * t
            for k in range(1, len(path)):  # jamais dans la peau
                s_, m_ = surface(path[k])
                gap = (path[k] - s_).dot(m_)
                if gap < 0.025:
                    path[k] = s_ + m_ * 0.025
            width = {"sous": 0.13, "dessus": 0.085, "fin": 0.035}[layer] * dice.uniform(0.7, 1.25) * (0.6 if len(spine) and np.linalg.norm(spine[-1] - spine[0]) < 0.2 else 1)
            strand(q, n, 1, width, swept, 0, (variant + int(dice.integers(2))) % 4, 6, 0, (path, normals))

    # La petite meche rebelle : part de la raie, monte un peu, puis retombe en virgule sur le front.
    # (x, hauteur au-dessus des yeux, distance a la peau)
    MAIN = [(0.13, 0.86, 0.02), (0.17, 0.82, 0.17), (0.25, 0.68, 0.20), (0.32, 0.52, 0.15), (0.33, 0.38, 0.10), (0.27, 0.27, 0.07)]
    STRAY = [(0.07, 0.84, 0.02), (0.08, 0.79, 0.14), (0.13, 0.68, 0.15), (0.18, 0.56, 0.10), (0.17, 0.46, 0.06)]
    for shape_, count, spread, width in ((MAIN, 15, 0.055, 0.040), (STRAY, 5, 0.030, 0.022), (MAIN, 4, 0.10, 0.014)) if PERSO == "luca" else ():
        for _ in range(count):
            off, cut, rise = dice.normal(0, spread), dice.uniform(0.78, 1.0), dice.normal(0, 0.014)
            pts = []
            for k, (x, y, z) in enumerate(shape_):
                t = k / (len(shape_) - 1)
                q, n = surface(EYE + np.array([x + off * (1 - 0.82 * t), y + 0.25 * off * (1 - t), 0.35]))
                pts.append(q + n * max(z + rise, 0.02))
            path = curve(pts, 24)[:max(int(24 * cut), 8)]
            path = path[np.linspace(0, len(path) - 1, 11).round().astype(int)]
            front_n = np.array([surface(p_)[1] for p_ in path])
            strand(path[0], front_n[0], 1, width * dice.uniform(0.7, 1.2), lock, 0, int(dice.integers(4)), 6, 0, (path, front_n))
EAR_POINTS = np.zeros(len(body), bool)  # les vrais points des oreilles
for side_ in "lr":
    for which in ("trans-up",):  # deplace toute l'oreille d'un bloc
        key_ = f"targets/ears/{side_}-ear-{which}"
        if key_ + ".index" in targets.files:
            move_ = np.linalg.norm(targets[key_ + ".vector"].astype(float), axis=1)
            EAR_POINTS[targets[key_ + ".index"][move_ > 0.9 * move_.max()]] = True
for _ in range(3):  # on retire l'anneau de crane autour du pavillon
    edge_ = np.zeros(len(body), bool)
    for f_ in base["fvert"]:
        if EAR_POINTS[f_].any() and not EAR_POINTS[f_].all():
            edge_[f_] = True
    EAR_POINTS &= ~edge_
ear_file = pathlib.Path(__file__).parent / "oreilles.py"
exec(compile(ear_file.read_text(encoding="utf-8"), ear_file.name, "exec"))
if PERSO in ("luca", "don"):
    fill_ears()
if PERSO != "luca":
    style_ = pathlib.Path(__file__).parent / f"cheveux_{PERSO}.py"
    exec(compile(style_.read_text(encoding="utf-8"), style_.name, "exec"))
if PERSO in ("marco", "dante", "enzo"):
    fill_ears()


def ramp(x, lo, hi):
    return np.clip((np.asarray(x, float) - lo) / (hi - lo), 0, 1)


def beard_at(points):
    """Barbe taillee : 1 dans la barbe, 0 dehors. Contour net sur la joue, moustache reliee, cou rase."""
    p = np.atleast_2d(points) - EYE
    down, side, ahead = -p[:, 1], np.abs(p[:, 0]), p[:, 2]
    cheek = np.interp(side, [0.0, 0.26, 0.36, 0.48, 0.60, 0.70, 0.80], [0.55, 0.57, 0.66, 0.73, 0.58, 0.22, 0.02])
    neck = np.interp(ahead, [-1.05, -0.85, -0.60, -0.35, 0.0], [0.74, 0.92, 1.16, 1.34, 1.46])
    b = ramp(down - cheek, -0.02, 0.09) * (1 - ramp(down - neck, -0.12, 0.03)) * ramp(ahead, -0.99, -0.90)
    b *= 1 - (side < 0.12) * ramp(ahead, 0.16, 0.22) * (down < 0.58)  # pas sur le nez
    lips = ((side / 0.33) ** 4 + (np.abs(down - 0.805) / 0.130) ** 4)
    b *= ramp(lips, 0.8, 1.15)
    hollow = ramp(side, 0.09, 0.13) * (1 - ramp(side, 0.22, 0.28)) * ramp(down, 0.89, 0.92) * (1 - ramp(down, 0.96, 1.00))
    return np.clip(b * (1 - 0.75 * hollow), 0, 1)


# La barbe : poils courts, objet a part, collee a la tete.
BEARD = dict(v=[], f=[], uv=[], n=[])
spots, sizes = [], []
for f_ in skull_faces:
    quad = body_t[f_]
    if beard_at(quad.mean(0))[0] > 0.02 and abs(quad[:, 0].mean() - CENTRE[0]) < 0.80:
        spots.append(quad)
        sizes.append(np.linalg.norm(np.cross(quad[2] - quad[0], quad[3] - quad[1])))
if spots and TETE.get("poils"):  # seulement pour une barbe en volume
    sizes = np.array(sizes) / sum(sizes)
    for pick in dice.choice(len(spots), 2700 if PERSO == "luca" else 9000, p=sizes):
        quad = spots[pick]
        u, v = dice.random(2)
        root = (quad[0] * (1 - u) + quad[1] * u) * (1 - v) + (quad[3] * (1 - u) + quad[2] * u) * v
        q, n = surface(root)
        if dice.random() > beard_at(q)[0]:
            continue
        if PERSO != "luca" and dice.random() > max(float(np.clip((EYE[1] - q[1] - 0.62) / 0.30, 0.0, 1)), 0.75 * (abs(q[0]) < 0.34 and EYE[1] - q[1] > 0.58)):
            continue  # sur les joues, la barbe est peinte et se fond
        r_ = q - EYE
        down, side = -r_[1], abs(r_[0])
        flow = np.array([np.sign(r_[0]) * 0.10, -1.0, 0.05])
        if down < 0.76 and side < 0.36:  # moustache : peignee vers les coins
            flow = np.array([np.sign(r_[0]) * (1.0 if side > 0.04 else 0.35), -0.42, 0.05])
        elif down > 0.95 and side < 0.30:  # menton : vers l'avant
            flow = np.array([0.0, -1.0, 0.45])
        flow = flow + dice.normal(0, 0.16, 3)
        flow -= n * flow.dot(n) * 0.75
        flow /= np.linalg.norm(flow)
        long_ = (0.085 + 0.050 * (down > 0.95 and side < 0.34) - 0.025 * (side > 0.58) - 0.02 * (down < 0.76)) * dice.uniform(0.75, 1.25) * (TETE["poils"] if TETE["poils"] < 1 else 1)
        width = dice.uniform(0.026, 0.044) * (1 if PERSO == "luca" else 0.36 if down > 0.8 else 0.26)
        column = int(dice.integers(4))
        across = np.cross(flow, n)
        across /= np.linalg.norm(across)
        tip = q + flow * long_ + n * (0.020 if PERSO == "luca" else 0.012)
        mid_ = q + flow * long_ * 0.5 + n * 0.018
        first = len(BEARD["v"])
        for c_, half_, t_ in ((q - n * 0.004, width, 1.0), (mid_, width * 0.9, 0.5), (tip, width * 0.8, 0.0)):
            for s in (-1, 1):
                BEARD["v"].append(c_ + across * half_ * s)
                BEARD["uv"].append(((column + (0.12 if s < 0 else 0.88)) / 4, 0.02 + 0.84 * t_))
                BEARD["n"].append(n)
        BEARD["f"] += [(first, first + 1, first + 3, first + 2), (first + 2, first + 3, first + 5, first + 4)]
    print("LUCA barbe :", len(BEARD["f"]) // 2, "poils,", 2 * len(BEARD["f"]), "triangles")
hv, huv, hn, hw = np.array(hv), np.array(huv), np.array(hn), np.array(hw)
hf, hq = np.array(hf), np.array(hf)
# Degrade : une fine coque, objet des cheveux, dont la texture passe de la peau nue aux cheveux pleins. La tete reste chauve.
fade_faces = []
for f_ in skull_faces:
    m = body_t[f_].mean(0)
    a_ = azimuth(m)
    high_ = m[1] - EYE[1]
    if high_ < np.interp(a_, ANGLES, LOW) - 0.10:
        continue
    if (abs(m[0] - CENTRE[0]) > 0.83 and high_ < 0.16) if PERSO == "sofia" else EAR_POINTS[f_].any():  # pas sur l'oreille
        continue
    fade_faces.append([int(v) for v in f_])
fade_ids = sorted({v for f_ in fade_faces for v in f_})
fade_map = {v: k for k, v in enumerate(fade_ids)}
fade_n = np.array([surface(body_t[v])[1] for v in fade_ids])
fade_v = body_t[fade_ids] + fade_n * 0.010
fade_f = np.array([[fade_map[v] for v in f_] for f_ in fade_faces])
fade_uv, fade_q = [], []
for f_ in fade_faces:
    turn = [math.atan2(body_t[v][0] - CENTRE[0], body_t[v][2] - CENTRE[2]) for v in f_]
    turn = [t + 2 * math.pi if t < 0 and max(turn) - min(turn) > math.pi else t for t in turn]
    first = len(fade_uv)
    for v, t in zip(f_, turn):
        fade_uv.append(((t + math.pi) / (2 * math.pi) / 1.02, (body_t[v][1] - EYE[1] + 1.6) / 3.2))
    fade_q.append([first, first + 1, first + 2, first + 3])
fade_uv, fade_q = np.array(fade_uv), np.array(fade_q)
fade_w = np.zeros((len(fade_ids), len(ALL)))
fade_w[:, ALL.index("head")] = 1
print(f"LUCA cheveux : {len(hq)} rubans, {2 * len(hf)} triangles, {len(HAIR_BONES)} os")

# --- Blender ---
for item in list(bpy.data.objects):
    bpy.data.objects.remove(item)
scene = bpy.context.scene
arm = bpy.data.armatures.new("squelette")
rig = bpy.data.objects.new(PERSO.capitalize(), arm)
scene.collection.objects.link(rig)
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")
made = {}
for n in bones:
    e = arm.edit_bones.new(n)
    e.head, e.tail = place(head[n]), place(tail[n])
    if e.length < 0.005:
        e.tail = e.head + (e.tail - e.head).normalized() * 0.01 if (e.tail - e.head).length > 0 else (e.head[0], e.head[1], e.head[2] + 0.01)
    made[n] = e
for n in bones:
    if parent[n] in made:
        made[n].parent = made[parent[n]]
for n, (start_, end_, up) in HAIR_BONES.items():
    e = arm.edit_bones.new(n)
    e.head, e.tail = place(start_), place(end_)
    made[n] = e
for n, (_, _, up) in HAIR_BONES.items():
    made[n].parent = made[up]
bpy.ops.object.mode_set(mode="OBJECT")


def material(name, image=None, color=(1, 1, 1), rough=0.6, alpha=False, skin=False, sheen=0.0):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    b = m.node_tree.nodes["Principled BSDF"]
    b.inputs["Roughness"].default_value = rough
    b.inputs["Specular IOR Level"].default_value = 0.10 if name == "costume" and PERSO != "luca" else (0.11 if PERSO == "sofia" else 0.08) if name == "cheveux" else 0.06 if name == "degrade" else 0.35
    if image:
        t = m.node_tree.nodes.new("ShaderNodeTexImage")
        t.image = bpy.data.images.load(str(image))
        mix = m.node_tree.nodes.new("ShaderNodeMix")
        mix.data_type, mix.blend_type = "RGBA", "MULTIPLY"
        mix.inputs["Factor"].default_value = 1.0
        mix.inputs[7].default_value = (*color, 1)
        m.node_tree.links.new(t.outputs["Color"], mix.inputs[6])
        m.node_tree.links.new(mix.outputs[2], b.inputs["Base Color"])
        if alpha:
            m.node_tree.links.new(t.outputs["Alpha"], b.inputs["Alpha"])
    else:
        b.inputs["Base Color"].default_value = (*color, 1)
    if skin:
        b.inputs["Subsurface Weight"].default_value = 0.22 if PERSO in REAL else 0.12
        b.inputs["Subsurface Radius"].default_value = (0.01, 0.004, 0.002)
    b.inputs["Sheen Weight"].default_value = sheen
    return m


USED = {}


def build(name, coords, faces, uv, uvs, skin, mat, names=None, normals=None):
    used = np.unique(faces)
    USED[name] = used
    remap = np.full(len(coords), -1)
    remap[used] = np.arange(len(used))
    polys, loops = [], []
    for f, u in zip(faces, uvs):
        quad = [int(v) for v in f]
        if quad[3] == quad[0] or quad[3] == quad[2]:
            quad, u = quad[:3], u[:3]
        polys.append([int(remap[v]) for v in quad])
        loops += [uv[k] for k in u]
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(p) for p in place(coords[used])], [], polys)
    mesh.uv_layers.new(name="UVMap").data.foreach_set("uv", np.array(loops, np.float32).ravel())
    mesh.polygons.foreach_set("use_smooth", [True] * len(polys))
    mesh.materials.append(mat)
    mesh.update()
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    table = skin[used]
    if normals is not None:
        v = normals[used]
        v = np.stack([v[:, 0], -v[:, 2], v[:, 1]], -1)
        mesh.normals_split_custom_set_from_vertices([tuple(q / np.linalg.norm(q)) for q in v])
    for k, bone in enumerate(names or bones):
        hit = np.nonzero(table[:, k] > 0.002)[0]
        if len(hit):
            g = obj.vertex_groups.new(name=bone)
            for v in hit:
                g.add([int(v)], float(table[v, k]), "REPLACE")
    obj.parent = rig
    obj.modifiers.new("squelette", "ARMATURE").object = rig
    return obj


def repaint(source, name, paint):
    """Retouche une texture et la garde a cote du modele."""
    image = bpy.data.images.load(str(source))
    w, h = image.size
    data = np.empty(w * h * 4, np.float32)
    image.pixels.foreach_get(data)
    data = paint(data.reshape(h, w, 4))
    out = bpy.data.images.new(name, w, h, alpha=True)
    out.alpha_mode = "STRAIGHT"
    out.pixels.foreach_set(np.clip(data, 0, 1).astype(np.float32).ravel())
    out.filepath_raw, out.file_format = str(OUT / f"{name}.png"), "PNG"
    out.save()
    return OUT / f"{name}.png"


def suit_paint(a):
    if PERSO == "giulia":  # trench kaki, chemise blanche, jean bleu nuit
        h, w = a.shape[:2]
        r = np.random.default_rng(33)
        c = a[..., :3]
        light = c.mean(-1, keepdims=True)
        X, Y = np.meshgrid(np.arange(w) / w, np.arange(h) / h)
        red = (c[..., 0] > c[..., 1] + 0.06) | (c[..., 0] > 0.55)
        jean_ = (Y < 0.445) & (X < 0.60)
        white_ = ((X > 0.58) & (Y > 0.69) & (X < 0.70)) | ((X > 0.835) & (Y > 0.44) & (Y < 0.76) & (X < 0.96)) | ((X < 0.21) & (Y > 0.78) & (X < 0.16)) | ((X < 0.21) & (Y > 0.785) & (Y < 0.82)) | ((X > 0.60) & (X < 0.81) & (Y > 0.36) & (Y < 0.44))
        weave = 1 + 0.09 * (soft_noise(r, h, w, 3) - 0.5) + 0.06 * (soft_noise(r, h, w, 45) - 0.5)
        trench = np.array(COAT) ** (1 / 2.2) * np.clip(light / 0.25, 0.88, 1.06) * weave[..., None]
        cotton = np.array((0.78, 0.77, 0.75)) * (0.95 + 0.07 * soft_noise(r, h, w, 8))[..., None]
        jean = c * np.array((0.30, 0.32, 0.40))
        a[..., :3] = np.where(jean_[..., None], jean, np.where(white_[..., None], cotton, trench))
        del red
        return a
    if PERSO == "dante":  # chemise bordeaux en tissu mat, jean presque noir
        h, w = a.shape[:2]
        r = np.random.default_rng(22)
        c = a[..., :3]
        light = c.mean(-1, keepdims=True)
        X, Y = np.meshgrid(np.arange(w) / w, np.arange(h) / h)
        shirt_ = ((X < 0.355) & (Y < 0.70) & (Y > 0.0) & ~((X > 0.36) & (Y < 0.5)) | (X > 0.715) & (Y < 0.80)) & ~((X < 0.31) & (Y > 0.69))
        shade = np.clip(light / 0.30, 0.40, 1.5) ** 1.15
        XX, YY = np.meshgrid(np.arange(w), np.arange(h))
        weave = 1 + 0.10 * np.sin(XX * 1.57) * np.sin(YY * 1.57) + 0.16 * (soft_noise(r, h, w, 3) - 0.5) + 0.10 * (soft_noise(r, h, w, 40) - 0.5)
        silk = np.array((0.260, 0.040, 0.048)) * shade * weave[..., None]
        jean = c * np.array((0.34, 0.34, 0.36)) * (1 + 0.20 * (soft_noise(r, h, w, 3) - 0.5))[..., None]
        a[..., :3] = np.where(shirt_[..., None], silk, jean)
        return a
    if PERSO == "marco":  # salopette delavee, t-shirt gris, taches de cambouis
        h, w = a.shape[:2]
        r = np.random.default_rng(12)
        c = a[..., :3]
        shirt_ = (c.min(-1) > 0.90)[..., None]
        cloth_ = c * np.array((0.42, 0.46, 0.50)) * (0.80 + 0.35 * soft_noise(r, h, w, 120))[..., None]
        tee = np.array((0.30, 0.295, 0.28)) * (0.82 + 0.26 * soft_noise(r, h, w, 60) + 0.10 * soft_noise(r, h, w, 4))[..., None]
        out = np.where(shirt_, tee, cloth_)
        dirt = np.clip((soft_noise(r, h, w, 170) * 0.6 + soft_noise(r, h, w, 45) * 0.4 - 0.60) * 4.0, 0, 1) * (0.6 + 0.4 * soft_noise(r, h, w, 8))
        drops = np.clip((soft_noise(r, h, w, 11) - 0.93) * 14, 0, 1) * (dirt > 0.02)
        m = np.clip(0.62 * dirt + 0.7 * drops, 0, 0.85)[..., None]
        a[..., :3] = out * (1 - m) + np.array((0.030, 0.027, 0.024)) * m
        return a
    if PERSO == "sofia":  # tailleur noir a fines rayures grises : veste cintree et jupe
        h, w = a.shape[:2]
        r = np.random.default_rng(14)
        c = a[..., :3].copy()
        jacket = ((c[..., 0] - c[..., 1]) > 0.04) | (c.max(-1) < 0.17) | (c.max(-1) > 0.45)
        grow = jacket.copy()
        for k in range(1, 7):
            grow |= np.roll(jacket, k, 1) | np.roll(jacket, -k, 1)
        lines_ = np.clip((c.mean(-1) - 0.24) / 0.25, 0, 1) * grow
        weave = 1 + 0.16 * (soft_noise(r, h, w, 3) - 0.5) + 0.10 * (soft_noise(r, h, w, 50) - 0.5)
        a[..., :3] = np.where(grow[..., None], np.array((0.088, 0.088, 0.096)) + 0.10 * lines_[..., None], np.array((0.085, 0.085, 0.092))) * weave[..., None]
        return a
    """Costume bleu nuit presque noir a fines rayures, chemise noire, cravate bordeaux unie."""
    h, w = a.shape[:2]
    c = a[..., :3]
    light = c.mean(-1, keepdims=True)
    X = np.arange(w)[None, :]
    Y = np.arange(h)[:, None]
    neck = (X > 0.30 * w) & (X < 0.50 * w) & (Y > 0.80 * h)  # col et cravate
    blue = (c[..., 2] > c[..., 0] + 0.045) & neck
    closed = blue.copy()
    for shift in range(-5, 6):
        closed |= np.roll(blue, shift, 0) | np.roll(blue, shift, 1)
    blue = closed & neck
    for shift in range(1, 13):  # les rayures blanches de la cravate en font partie
        closed |= np.roll(blue, shift, 0) & np.roll(blue, shift - 13, 0)
        closed |= np.roll(blue, shift, 1) & np.roll(blue, shift - 13, 1)
    tie = closed[..., None]
    shirt = (light > 0.20) & ~tie
    if PERSO == "don":
        shirt &= ~((X > 0.73 * w) & (Y > 0.84 * h))[..., None] & ((X < 0.62 * w) | (Y < 0.27 * h))[..., None]
    shoes = ((X > 0.72 * w) & (Y < 0.54 * h) & (Y > 0.27 * h))[..., None] & (PERSO != "don")
    grain = light / 0.165
    cloth = np.array((0.030, 0.033, 0.046)) * np.clip(grain, 0.2, 1.6) * 1.9
    lying = (X > 0.73 * w) & (Y > 0.84 * h)  # cette manche est couchee dans la texture
    stripe = np.where(lying, np.abs((Y % 26) - 13) < 1.0, np.abs((X % 26) - 13) < 1.0)[..., None]
    cloth = cloth + stripe * 0.070
    black = np.array((0.055, 0.055, 0.060)) * (0.35 + 1.1 * light)
    if PERSO == "enzo":  # provisoire : tout en noir, sans rayures
        wool = np.random.default_rng(6)
        cloth = (np.array((0.0165, 0.0165, 0.0180)) ** (1 / 2.2) * np.clip(grain, 0.75, 1.2) * (1 + 0.14 * (soft_noise(wool, h, w, 3) - 0.5))[..., None])
        black = np.array((0.035, 0.034, 0.036)) * (0.4 + 1.0 * light)
    if PERSO == "don":  # chemise blanche
        black = np.array((0.045, 0.042, 0.045)) * (0.4 + 1.0 * light)
        linen = np.random.default_rng(7)
        YY, XX = np.mgrid[0:h, 0:w]
        thread = 1 + 0.035 * np.sin(XX * 1.3) + 0.035 * np.sin(YY * 1.3) + 0.12 * (soft_noise(linen, h, w, 3) - 0.5) + 0.06 * (soft_noise(linen, h, w, 70) - 0.5)
        cloth = np.array((0.60, 0.55, 0.46)) * (0.80 + 0.20 * np.clip(grain, 0.2, 1.6)) * thread[..., None]
    wine = np.array((0.42, 0.28, 0.09) if PERSO == "don" else (0.045, 0.045, 0.050) if PERSO == "enzo" else (0.36, 0.030, 0.055)) * (0.75 + 0.25 * np.clip(light, 0.25, 0.7))
    out = np.where(shirt, black, cloth)
    out = np.where(tie, wine, out)
    a[..., :3] = np.where(shoes, c, out)
    return a


def eye_paint(a):
    """Iris vert gris, blanc de l'oeil garde."""
    c = a[..., :3]
    vivid = np.clip((c.max(-1, keepdims=True) - c.min(-1, keepdims=True) - 0.10) / 0.15, 0, 1)
    grey = c.mean(-1, keepdims=True)
    iris = grey * np.array(TETE["iris"]) * 1.7
    a[..., :3] = c * (1 - vivid) + iris * vivid
    return a


def save_image(name, color, alpha):
    h, w = alpha.shape
    out = bpy.data.images.new(name, w, h, alpha=True)
    out.pixels.foreach_set(np.concatenate([np.clip(color, 0, 1) ** (1 / 2.2), np.clip(alpha, 0, 1)[..., None]], -1).astype(np.float32).ravel())
    out.filepath_raw, out.file_format = str(OUT / f"{name}.png"), "PNG"
    out.save()
    return OUT / f"{name}.png"


def hair_texture():
    """Quatre rubans de vrais cheveux fins : teintes melees, racine sombre, reflet, pointes effilees."""
    h, w = 1024, 1024
    r = np.random.default_rng(6)
    color, alpha, depth = np.zeros((h, w, 3)), np.zeros((h, w)), np.zeros((h, w))
    t = np.linspace(0, 1, h)[:, None]  # 0 pointe, 1 racine
    for k in range(4):
        x0, span = k * w // 4, w // 4
        x = (np.arange(span) / span)[None, :]
        clumps = r.normal(0.5, 0.15, 5 + k)
        for _ in range(170):
            c = clumps[int(r.integers(len(clumps)))] * 0.6 + r.normal(0.5, 0.19) * 0.4
            bend, curl = r.normal(0, 0.06), r.normal(0, 0.02)
            tip = abs(r.normal(0, 0.13))
            width = r.uniform(0.006, 0.013)
            line = 0.5 + (c - 0.5) * (0.55 + 0.45 * t) + bend * np.sin(np.pi * t) + curl * np.sin(7 * t + r.uniform(0, 6))
            body_ = np.clip(1.5 - np.abs(x - line) / width, 0, 1) * np.clip((t - tip) / 0.10, 0, 1)
            body_ *= np.clip((0.93 + r.normal(0, 0.02) - t) / 0.05, 0, 1) * ((x > 0.015) & (x < 0.985))
            z = r.random()
            tone = float(np.exp(r.normal(-0.05, 0.55)))
            shade = np.array((0.0190, 0.0112, 0.0072) if PERSO != "don" else (0.19, 0.185, 0.18) if r.random() < 0.65 else (0.065, 0.062, 0.060)) * tone * (0.35 + 0.65 * z)
            glow = 1 + 1.3 * np.exp(-((t - 0.62 - 0.05 * np.sin(9 * c)) / 0.10) ** 2) + 0.35 * (1 - t)  # reflet et pointes plus claires
            glow = glow * (1 - 0.45 * np.clip((t - 0.80) / 0.15, 0, 1))  # racines sombres
            over = body_ * (z >= depth[:, x0:x0 + span] - 0.15)
            m = over[..., None]
            color[:, x0:x0 + span] = color[:, x0:x0 + span] * (1 - m) + shade * glow[..., None] * m
            depth[:, x0:x0 + span] = np.where(over > 0.5, z, depth[:, x0:x0 + span])
            alpha[:, x0:x0 + span] = np.maximum(alpha[:, x0:x0 + span], body_)
    color = np.where(alpha[..., None] > 0.02, color, np.array((0.009, 0.0058, 0.0042)))
    if os.environ.get("FOULE"):
        color = color * np.array(eval(os.environ.get("CHEVEUX", "(1,1,1)")))
    return save_image("cheveux", color, alpha)


def fine_texture(tints, light=None, share=0.0):
    """Quatre rubans de cheveux tres fins, separes, aux bords transparents. light : teinte d'une partie des cheveux (poivre et sel)."""
    h, w = 1024, 2048
    r = np.random.default_rng(16)
    color, alpha = np.zeros((h, w, 3)), np.zeros((h, w))
    t = np.linspace(0, 1, h)[:, None]  # 0 pointe, 1 racine
    tints = np.array(tints)
    for k in range(4):
        x0, span = k * w // 4, w // 4
        x = (np.arange(span) / span)[None, :]
        order = np.sort(r.random(230))  # du fond vers le dessus
        groups_ = r.uniform(0.12, 0.88, 7)
        for z in order:
            g = groups_[int(r.integers(7))]
            c = g * 0.55 + r.normal(0.5, 0.20) * 0.45
            line = 0.5 + (c - 0.5) * (0.62 + 0.38 * t) + r.normal(0, 0.035) * np.sin(np.pi * t) + r.normal(0, 0.012) * np.sin(6 * t + r.uniform(0, 6))
            half = r.uniform(0.0022, 0.0055) * (0.55 + 0.45 * np.clip(t * 2.5, 0, 1))
            tip = abs(r.normal(0, 0.17))
            body_ = np.clip(1.6 - np.abs(x - line) / half, 0, 1)
            body_ = body_ * np.clip((t - tip) / 0.12, 0, 1) * np.clip((0.925 + r.normal(0, 0.022) - t) / 0.05, 0, 1) * np.clip(np.minimum(x, 1 - x) / 0.03, 0, 1)
            tone = float(np.exp(r.normal(0, 0.60))) * (0.40 + 0.60 * z)
            glow = 1 + 0.55 * (1 - t) + 0.45 * np.exp(-((t - 0.70) / 0.12) ** 2)
            glow = glow * (1 - 0.35 * np.clip((t - 0.80) / 0.18, 0, 1))
            m = body_[..., None]
            color[:, x0:x0 + span] = color[:, x0:x0 + span] * (1 - m) + (np.array(light) if light is not None and r.random() < share else tints[k]) * tone * glow[..., None] * m
            alpha[:, x0:x0 + span] = np.maximum(alpha[:, x0:x0 + span], body_)
    flat = np.repeat(tints, w // 4, 0)[None] * 0.5
    color = np.where(alpha[..., None] > 0.02, color, flat)
    return save_image("cheveux", color, alpha)


def fade_texture():
    """Le degrade : petits poils de plus en plus serres, de la peau nue aux cheveux pleins."""
    h, w = 1024, 2048
    r = np.random.default_rng(8)
    turn = np.abs(((np.arange(w) + 0.5) / w * 1.02) * 2 * np.pi - np.pi)[None, :]
    turn = np.where(turn > np.pi, 2 * np.pi - turn, turn)
    high = (((np.arange(h) + 0.5) / h) * 3.2 - 1.6)[:, None]
    lo, hi = np.interp(turn, ANGLES, LOW), np.interp(turn, ANGLES, FULL)
    wavy = 0.006 * np.sin(turn * 37 + 2 * np.sin(turn * 11)) + 0.004 * np.sin(turn * 93)  # bord irregulier
    d = np.clip((high + wavy - lo) / (hi - lo), 0, 1)
    d = d * d * (3 - 2 * d)
    field = r.random((h, w))
    for k in range(1, 4):  # petits traits vers le bas
        field = np.minimum(field, np.roll(field, -k, 0) + 0.05 * k)
    field = np.argsort(np.argsort(field[::, ::].ravel())).reshape(h, w) / (h * w)
    dots = np.clip((d * 1.12 - field) / 0.10, 0, 1)
    alpha = np.clip(dots * (0.45 + 0.5 * d) * np.clip(d / 0.06, 0, 1) + 0.80 * d ** 1.1, 0, 1)
    alpha = np.maximum(alpha, np.clip((d - 0.55) / 0.2, 0, 1))
    tone = (0.6 + 0.8 * r.random((h, w)))[..., None]
    if PERSO == "dante":  # ombre de repousse tres courte, poivre et sel
        salt = (r.random((h, w)) < 0.22)[..., None]
        shadow = np.clip(dots * 0.34 + 0.16 * d, 0, 0.5) * np.clip(d / 0.6, 0, 1) ** 1.3
        shadow = shadow * (1 - 0.45 * np.clip((high - 0.95) / 0.35, 0, 1))  # plus clairseme sur le dessus
        return save_image("degrade", np.where(salt, np.array((0.22, 0.21, 0.20)), np.array((0.020, 0.018, 0.017))) * tone, shadow)
    if PERSO == "enzo":  # tempes grises
        temple = np.exp(-((turn - 1.40) / 0.55) ** 4) * np.clip((0.62 - high) / 0.25, 0, 1)
        salt = (r.random((h, w)) < 0.12 + 0.55 * temple)[..., None]
        return save_image("degrade", np.where(salt, np.array((0.24, 0.225, 0.21)), np.array((0.0150, 0.0115, 0.0095))) * tone, alpha)
    return save_image("degrade", np.array((0.0320, 0.0170, 0.0100) if PERSO == "giulia" else (0.0130, 0.0078, 0.0052) if PERSO == "marco" else (0.150, 0.115, 0.092) if PERSO == "don" else (0.0420, 0.0185, 0.0090) if PERSO == "sofia" else (0.0125, 0.0080, 0.0058)) * tone, alpha)


def raster(face, h, w):
    """Peint dans la texture une valeur donnee par sommet."""
    value = np.zeros((h, w), np.float32)
    texco = base["texco"]
    for f, u in zip(base["fvert"][skin_faces], base["fuvs"][skin_faces]):
        if face[f].max() < 0.02:
            continue
        for tri in ((0, 1, 2), (0, 2, 3)):
            q = texco[u[list(tri)]] * (w, h)
            s = face[f[list(tri)]]
            lo, hi = np.maximum(np.floor(q.min(0)).astype(int), 0), np.minimum(np.ceil(q.max(0)).astype(int) + 1, (w, h))
            if (hi <= lo).any():
                continue
            X, Y = np.meshgrid(np.arange(lo[0], hi[0]) + 0.5, np.arange(lo[1], hi[1]) + 0.5)
            d = (q[1, 1] - q[2, 1]) * (q[0, 0] - q[2, 0]) + (q[2, 0] - q[1, 0]) * (q[0, 1] - q[2, 1])
            if abs(d) < 1e-9:
                continue
            k0 = ((q[1, 1] - q[2, 1]) * (X - q[2, 0]) + (q[2, 0] - q[1, 0]) * (Y - q[2, 1])) / d
            k1 = ((q[2, 1] - q[0, 1]) * (X - q[2, 0]) + (q[0, 0] - q[2, 0]) * (Y - q[2, 1])) / d
            k2 = 1 - k0 - k1
            inside = (k0 > -0.02) & (k1 > -0.02) & (k2 > -0.02)
            view = value[lo[1]:hi[1], lo[0]:hi[0]]
            view[inside] = np.maximum(view, k0 * s[0] + k1 * s[1] + k2 * s[2])[inside]
    return value


def makeup_paint(a):
    """Sofia : teint mat et uni, levres bordeaux, paupieres fumees, un peu de contour sur les joues."""
    h, w = a.shape[:2]
    eyes = parts["yeux"].coords
    left = eyes[eyes[:, 0] > 0].mean(0)
    p = body - eyes.mean(0)
    down, side, ahead = -p[:, 1], np.abs(p[:, 0]), p[:, 2]
    skin_ = a[..., :3] * np.array((0.95, 0.83, 0.73))
    ex, ey = (side - left[0]) / 0.21, (p[:, 1] - 0.03) / 0.115
    lid = np.exp(-(ex ** 2 + ey ** 2) ** 1.6) * (ahead > -0.5)
    cheek = np.exp(-((side - 0.50) / 0.17) ** 2 - ((down - 0.42 + 0.5 * (side - 0.50)) / 0.10) ** 2) * (ahead > -0.9)
    blush = np.exp(-((side - 0.44) / 0.16) ** 2 - ((down - 0.27) / 0.10) ** 2) * (ahead > -0.8)
    mouth = np.exp(-((side / 0.24) ** 4) - ((down - 0.615 - 0.25 * side ** 2) / 0.125) ** 4) * (ahead > -0.4)
    red = skin_[..., 0] / np.maximum(skin_[..., 1], 1e-3)
    zone = raster(mouth, h, w)
    inside_ = red[zone > 0.5]
    print("SOFIA levres : rouge/vert", np.percentile(inside_, [10, 50, 80, 95]).round(2))
    lo, hi = 1.38, 1.62
    lips = ((0.30 + 0.70 * np.clip((red - lo) / (hi - lo), 0, 1)) * np.clip(zone * 1.5 - 0.35, 0, 1))[..., None]
    plain = PERSO == "giulia"  # presque pas maquillee
    for field, tint, strength in ((cheek, (0.50, 0.33, 0.25), 0.12 if plain else 0.30), (blush, (0.80, 0.42, 0.38), 0.16), (lid, (0.20, 0.12, 0.10) if plain else (0.10, 0.06, 0.055), 0.20 if plain else 0.58)):
        m = (raster(field, h, w) * strength)[..., None]
        skin_ = skin_ * (1 - m) + np.array(tint) * m
    tone = skin_.mean(-1, keepdims=True)
    m = lips * (0.45 if plain else 0.82)
    rouge = np.array((0.46, 0.17, 0.15) if plain else (0.40, 0.065, 0.085))
    a[..., :3] = skin_ * (1 - m) + rouge * (0.55 + 0.9 * tone) * m
    if plain:  # cernes, petites rides, grain de peau
        r = np.random.default_rng(41)
        under = raster(np.exp(-(((side - left[0]) / 0.17) ** 2) - ((down - 0.145) / 0.055) ** 2) * (ahead > -0.8), h, w)
        crease = wrinkles(a) * 0.30
        fine_, blotch = soft_noise(r, h, w, 5), soft_noise(r, h, w, 30)
        c = a[..., :3] * (1 - 0.20 * under[..., None] * np.array((0.75, 1.0, 0.80)))
        c = c * (0.97 + 0.06 * fine_)[..., None] * (1 - 0.05 * (blotch - 0.5)[..., None] * np.array((-0.4, 1, 1)))
        freckles = np.clip((soft_noise(r, h, w, 4) - 0.86) * 9, 0, 1) * raster(np.exp(-((side - 0.32) / 0.24) ** 2 - ((down - 0.30) / 0.14) ** 2) * (ahead > -0.6), h, w)
        a[..., :3] = c * (1 - 0.13 * freckles[..., None] * np.array((0.7, 1.0, 1.1))) * (1 - 0.06 * crease[..., None])
        relief = 0.72 - 0.35 * crease - 0.015 * soft_noise(r, h, w, 3) + 0.03 * (fine_ - 0.5)
        save_image("rides", np.repeat(np.clip(relief, 0, 1)[..., None] ** 2.2, 3, -1), np.ones((h, w)))
    return a


def soft_noise(r, h, w, size):
    """Bruit doux : taches de la taille donnee, en pixels."""
    n = r.random((max(h // size, 2), max(w // size, 2)))
    y, x = np.linspace(0, n.shape[0] - 1.001, h), np.linspace(0, n.shape[1] - 1.001, w)
    y0, x0 = y.astype(int), x.astype(int)
    fy, fx = (y - y0)[:, None], (x - x0)[None, :]
    fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
    top_, low_ = n[y0][:, x0] * (1 - fx) + n[y0][:, x0 + 1] * fx, n[y0 + 1][:, x0] * (1 - fx) + n[y0 + 1][:, x0 + 1] * fx
    return top_ * (1 - fy) + low_ * fy


def old_skin(a, crease, beard):
    """Peau d'homme age : rougeurs, pores, taches, veinules, cernes, barbe de trois jours blanche et grise ; et son relief."""
    h, w = a.shape[:2]
    r = np.random.default_rng(31)
    p = body - parts["yeux"].coords.mean(0)
    side, high = np.abs(p[:, 0]), p[:, 1]
    front = p[:, 2] > -0.8
    nose_ = raster(np.exp(-((side / 0.20) ** 2) - ((high + 0.48) / 0.16) ** 2) * front, h, w)
    cheeks = raster(np.exp(-(((side - 0.50) / 0.22) ** 2) - ((high + 0.42) / 0.20) ** 2) * front, h, w)
    under = raster(np.exp(-(((side - 0.33) / 0.17) ** 2) - ((high + 0.13) / 0.07) ** 2) * front, h, w)
    ears = raster((side > 0.86) * 1.0, h, w)
    blotch = soft_noise(r, h, w, 40) * 0.6 + soft_noise(r, h, w, 14) * 0.4
    fine_ = soft_noise(r, h, w, 5)
    pores = np.clip((soft_noise(r, h, w, 3) - 0.66) * 4, 0, 1)
    c = a[..., :3] * np.array((0.93, 0.90, 0.88))
    worn = {"don": 1.0, "enzo": 0.35, "marco": 0.22, "dante": 0.55}[PERSO]
    red = worn * np.clip((0.48 * nose_ + 0.42 * cheeks + 0.25 * ears) * (0.35 + 1.1 * blotch) + 0.22 * (blotch - 0.45), 0, 0.85)[..., None]
    c = c * (1 - red) + c * np.array((1.02, 0.72, 0.66)) * red
    veins = np.exp(-((soft_noise(r, h, w, 22) - 0.5) / 0.012) ** 2) * np.clip(nose_ + 0.8 * cheeks, 0, 1)  # petites veines
    c = c * (1 - 0.14 * worn * veins[..., None] * np.array((0.25, 1, 0.9)))
    spots = np.clip((soft_noise(r, h, w, 9) - 0.90) * 12, 0, 1) * (soft_noise(r, h, w, 90) > 0.45)
    c = c * (1 - 0.22 * worn * spots[..., None] * np.array((0.7, 1, 1.15)))
    c = c * (1 - (0.30 if worn == 1 else 0.18) * under[..., None] * np.array((0.8, 1.0, 0.85)))  # cernes
    c = c * (0.96 + 0.08 * fine_)[..., None] * (1 - 0.05 * pores[..., None])
    zone = np.clip(beard * 1.25, 0, 1)
    if PERSO == "enzo":  # les pattes rejoignent la barbe
        zone = np.clip(zone + raster(np.exp(-((side - 0.72) / 0.13) ** 4 - ((high + 0.35) / 0.38) ** 4) * (p[:, 2] < -0.42) * (p[:, 2] > -0.95), h, w) * 0.75, 0, 1)
    c = c * (1 - 0.20 * zone[..., None] * np.array((1.0, 0.95, 0.85)))  # ombre de la barbe
    stub = r.random((h, w))
    stub = np.maximum(stub, np.roll(stub, 1, 0) * 0.99)
    tone = r.random((h, w))
    thick_ = 0.16 * TETE["beard"]
    hairs = (stub > 1 - thick_ * zone) & (zone > 0.05)
    grey = np.where(tone > (0.42 if PERSO == "don" else 0.80 if PERSO == "enzo" else 0.66 if PERSO == "dante" else 2.0), 0.62 + 0.25 * r.random((h, w)), 0.10)
    if PERSO == "dante":  # cou : repousse a peine visible
        hairs = hairs * (1 - 0.85 * raster((high < -1.22) * 1.0, h, w))
    m = (hairs * (0.62 if TETE["beard"] < 1.5 else 0.72))[..., None]
    c = c * (1 - m) + grey[..., None] * m
    if PERSO == "dante":  # tatouages du cou : un serpent a gauche, une rose des vents a droite
        turn_ = np.arctan2(p[:, 0], p[:, 2] + 0.95)
        neck_ = (high < -1.05) & (high > -3.2) & (side < 1.5)
        U = raster(np.where(neck_, turn_ + 10, 0), h, w) - 10
        V = raster(np.where(neck_, high + 10, 0), h, w) - 10
        good = (U > -4) & (V > -4)
        rows = np.clip((V + 2.75) / 1.35, 0, 1)
        middle = 1.02 + 0.30 * np.sin(V * 6.6 + 0.6)
        off = (U - middle) * 0.62
        thick = 0.075 * np.clip((V + 2.80) / 0.5, 0.15, 1) * np.clip((-1.36 - V) / 0.02, 0, 1)
        inside = np.clip((thick - np.abs(off)) / 0.008, 0, 1)
        scales = np.maximum(np.abs(((off * 22 + V * 24) % 1) - 0.5), np.abs(((off * 22 - V * 24) % 1) - 0.5)) > 0.36
        edge = np.clip(1 - np.abs(np.abs(off) - thick) / 0.013, 0, 1) * (thick > 0)
        ink = np.maximum(edge, inside * np.where(scales, 0.85, 0.30))
        hx, hy = (U - 0.86) * 0.62, V + 1.32  # la tete
        skull = np.hypot(hx / 0.085, hy / 0.11)
        ink = np.maximum(ink, np.clip((1 - skull) * 8, 0, 1) * np.where(np.hypot(hx + 0.03, hy - 0.02) < 0.016, 0, 0.85))
        su, sv = (U + 1.08) * 0.62, V + 1.78  # la rose des vents
        sr, sa = np.hypot(su, sv), np.arctan2(su, sv)
        big = 0.075 + 0.225 * np.abs(np.cos(sa * 2)) ** 9
        small = 0.07 + 0.11 * np.abs(np.sin(sa * 2)) ** 9
        half_ = (np.sin(sa * 4) > 0)
        ink = np.maximum(ink, np.where(sr < big, np.where(half_, 0.90, 0.28), 0))
        ink = np.maximum(ink, np.where((sr < small) & (sr >= big), 0.60, 0))
        for ring_ in (0.135, 0.205):
            ink = np.maximum(ink, np.clip(1 - np.abs(sr - ring_) / 0.007, 0, 1) * 0.9)
        ink = np.where(good, ink, 0)
        for _ in range(2):  # encre un peu diffusee dans la peau
            ink = (ink * 2 + np.roll(ink, 1, 0) + np.roll(ink, -1, 0) + np.roll(ink, 1, 1) + np.roll(ink, -1, 1)) / 6
        ink = (ink * (0.70 + 0.12 * fine_))[..., None]
        c = c * (1 - ink) + np.array((0.075, 0.090, 0.105)) * ink
    if PERSO == "marco":  # mains pleines de cambouis
        fingers = weights[:, [k for k, n in enumerate(bones) if any(q in n for q in ("thumb", "index", "middle", "ring", "pinky"))]].sum(1)
        dirt_r = np.random.default_rng(88)
        palm = weights[:, [k for k, n in enumerate(bones) if "hand" in n]].sum(1)
        hand_ = raster(np.clip(fingers + 0.7 * palm, 0, 1), h, w)
        grime = np.clip(hand_ * (0.15 + 1.2 * soft_noise(dirt_r, h, w, 14)) * (0.5 + 0.9 * soft_noise(dirt_r, h, w, 5)), 0, 0.72)[..., None]
        c = c * (1 - grime) + np.array((0.070, 0.060, 0.052)) * grime
    if PERSO == "marco":  # cambouis : joue, front, machoire
        smear = raster((np.exp(-((p[:, 0] + 0.52) / 0.13) ** 2 - ((high + 0.36 + 0.4 * (p[:, 0] + 0.52)) / 0.07) ** 2)
                        + 0.8 * np.exp(-((p[:, 0] - 0.22) / 0.15) ** 2 - ((high - 0.45) / 0.045) ** 2)
                        + 0.7 * np.exp(-((p[:, 0] - 0.45) / 0.09) ** 2 - ((high + 0.85) / 0.06) ** 2)) * front, h, w)
        smear = np.clip(smear * (0.25 + 1.3 * soft_noise(r, h, w, 12)) * (0.5 + 0.8 * soft_noise(r, h, w, 4)), 0, 0.75)[..., None]
        c = c * (1 - smear) + np.array((0.050, 0.042, 0.036)) * smear
    if PERSO == "enzo":  # cicatrice : du sourcil gauche a la joue
        X, Y = raster(np.where(front, p[:, 0] + 5, 0), h, w) - 5, raster(np.where(front, p[:, 1] + 5, 0), h, w) - 5
        path_x = 0.40 + 0.16 * (0.22 - Y) - 0.035 * np.sin((Y + 0.1) * 4)
        away = np.abs(X - path_x)
        along_ = np.clip((0.33 - Y) / 0.10, 0, 1) * np.clip((Y + 0.52) / 0.22, 0, 1) * (1 - np.exp(-((Y + 0.02) / 0.10) ** 4))
        scar = np.exp(-(away / (0.0105 + 0.0025 * np.sin(Y * 9))) ** 2) * along_ * (X > -4) * (Y > -4)
        halo = np.exp(-(away / 0.034) ** 2) * along_ * (X > -4) * (Y > -4)
        c = c * (1 - 0.10 * halo[..., None] * np.array((0.0, 1.0, 0.9)))
        c = c * (1 - 0.62 * scar[..., None]) + np.array((0.80, 0.60, 0.54)) * 0.62 * scar[..., None]
        crease = np.maximum(crease, 0.75 * np.exp(-(away / 0.011) ** 2) * along_ * (X > -4) * (Y > -4))
    a[..., :3] = c
    relief = 0.72 - 0.55 * crease - 0.025 * pores + 0.06 * (fine_ - 0.5) + 0.05 * (blotch - 0.5) + 0.035 * hairs
    save_image("rides", np.repeat(np.clip(relief, 0, 1)[..., None] ** 2.2, 3, -1), np.ones((h, w)))
    return a


def grey_brows(a):
    """Sourcils poivre et sel."""
    grain = np.random.default_rng(4).random(a.shape[:2])
    grain = (grain + np.roll(grain, 1, 0) + np.roll(grain, 2, 0)) / 3
    a[..., :3] = (0.14 + 0.70 * np.clip((grain - 0.25) * 2, 0, 1) ** 1.2)[..., None] * np.array((1.0, 0.98, 0.95))
    return a


def wrinkles(a):
    """Rides du Don : front, entre les sourcils, coins des yeux, sillons du nez a la bouche. Retourne un creux par pixel (0 a 1)."""
    h, w = a.shape[:2]
    p = body - parts["yeux"].coords.mean(0)
    X, Y = raster(np.where(p[:, 2] > -0.75, p[:, 0] + 5, 0), h, w) - 5, raster(np.where(p[:, 2] > -0.75, p[:, 1] + 5, 0), h, w) - 5
    ax = np.abs(X)
    depth = np.zeros((h, w))

    def line(distance, width, strength):
        np.maximum(depth, np.exp(-(distance / width) ** 2) * strength, out=depth)

    for k, (y, power, reach) in enumerate(((0.36, 0.7, 0.36), (0.47, 1.0, 0.46), (0.58, 0.9, 0.44), (0.70, 0.5, 0.34))):  # front
        wave = 0.022 * np.sin(X * 5.2 + k * 1.3) + 0.010 * np.sin(X * 13 + k) - 0.10 * ax ** 2
        broken = 0.80 + 0.20 * np.sin(X * 9 + k * 2.1) * np.sin(X * 23 + k)  # jamais un trait continu
        line(Y - y - wave, 0.016, power * broken * np.exp(-(ax / reach) ** 4))
        line(Y - y - wave - 0.05 - 0.02 * np.sin(X * 7), 0.012, 0.35 * power * np.exp(-((ax - 0.12 * k) / 0.16) ** 4))
    for x0 in (-0.075, 0.065):  # entre les sourcils
        line(X - x0 * (1 + 0.5 * (Y - 0.15)), 0.018, 0.7 * np.exp(-((Y - 0.17) / 0.10) ** 4))
    for k, slope in enumerate((0.45, 0.10, -0.28, -0.6)):  # pattes d'oie
        line(Y + 0.01 - slope * (ax - 0.50) - 0.02 * np.sin(ax * 20), 0.010, 0.40 * np.exp(-((ax - 0.555) / 0.05) ** 4))
    fold = 0.20 + 0.55 * np.clip(-Y - 0.48, 0, 1)  # sillons
    line(ax - fold - 0.015 * np.sin(Y * 9), 0.035, 0.8 * np.exp(-((Y + 0.66) / 0.17) ** 4))
    line(Y + 0.135 + 0.35 * (ax - 0.33) ** 2 * 3, 0.016, 0.5 * np.exp(-((ax - 0.33) / 0.15) ** 4))  # poches
    return np.where((X > -4.9) & (Y > -4.9), depth, 0)


def beard_paint(a):
    """Barbe de deux jours, peinte la ou se trouvent menton, joues basses et moustache."""
    h, w = a.shape[:2]
    eyes = parts["yeux"].coords.mean(0)
    p = body - eyes
    down, side, ahead = -p[:, 1], np.abs(p[:, 0]), p[:, 2]
    face = ramp(down, 0.42, 0.62) * (1 - ramp(down, 1.25, 1.60)) * ramp(ahead, -0.75, -0.35)
    face *= np.maximum(ramp(down, 0.62, 0.95), 1 - ramp(side, 0.28, 0.42))
    lips = np.exp(-((side / 0.30) ** 4) - ((down - 0.80) / 0.115) ** 4)
    face = np.clip(face * (1 - 1.3 * lips), 0, 1)
    value = raster(face, h, w)
    a[..., :3] *= np.array((0.90, 0.80, 0.70))  # peau mate, mediterraneenne
    if PERSO in REAL:
        crease = wrinkles(a) * {"enzo": 0.55, "marco": 0.10, "dante": 0.95}[PERSO] if PERSO in ("enzo", "marco", "dante") else wrinkles(a) if os.environ.get("DON", "2") != "2" else np.clip(wrinkles(a) * 1.5, 0, 1)
        above = np.clip(np.roll(crease, 3, 0) - crease, 0, 1)
        a[..., :3] = a[..., :3] * (1 - 0.12 * crease[..., None]) * (1 + 0.10 * above[..., None])
        a[..., :3] = a[..., :3].mean(-1, keepdims=True) * 0.12 + a[..., :3] * 0.88
        mid_tone = np.median(a[..., :3][crease > min(0.3, 0.5 * crease.max())], 0)  # la muqueuse du nez deborde sur la joue : on l'efface
        pink = np.clip((a[..., 0] / np.maximum(a[..., 1], 1e-3) - 1.62) / 0.15, 0, 1) * raster(
            np.exp(-(((np.abs((body - parts["yeux"].coords.mean(0))[:, 0]) - 0.20) / 0.14) ** 4) - (((body - parts["yeux"].coords.mean(0))[:, 1] + 0.54) / 0.10) ** 4), h, w)
        a[..., :3] = a[..., :3] * (1 - pink[..., None]) + mid_tone * pink[..., None]
    grain = np.random.default_rng(1).random((h, w))
    if PERSO in REAL:
        return old_skin(a, crease, value)
    if TENUE:  # boxer
        hip = skel_hip
        q_ = body - hip
        arm_ = weights[:, [k for k, n in enumerate(bones) if any(t in n for t in ("arm", "hand", "thumb", "index", "middle", "ring", "pinky"))]].sum(1) > 0.3
        height_ = raster(np.where(arm_, 4, np.clip(q_[:, 1], -4, 4)) + 10, h, w) - 10
        mask = np.clip((0.92 - height_) / 0.02, 0, 1) * np.clip((height_ + 1.72) / 0.02, 0, 1) * (height_ > -5)
        band = np.clip((height_ - 0.70) / 0.02, 0, 1)
        cloth_n = np.random.default_rng(9)
        tone_ = 0.95 + 0.10 * (soft_noise(cloth_n, h, w, 3) - 0.5)
        a[..., :3] = a[..., :3] * (1 - mask[..., None]) + (np.array((0.12, 0.125, 0.14)) * (1 + 0.5 * band[..., None])) * tone_[..., None] * mask[..., None]
        save_image("peau_mat", np.repeat(((0.48 + 0.50 * mask) ** 2.2)[..., None], 3, -1), np.ones((h, w)))
    mark = np.clip((np.clip(value * 1.35, 0, 1) * (0.20 + 0.30 * grain) * TETE["beard"])[..., None], 0, 0.85)
    a[..., :3] = a[..., :3] * (1 - mark) + np.array((0.16, 0.10, 0.075)) * mark
    return a


hidden = np.zeros(len(body), bool)
for part in parts.values():
    hidden |= part.hidden
if PERSO == "sofia" and not TENUE:  # les orteils sont dans l'escarpin
    for side in ("l", "r"):
        hidden |= weights[:, bones.index(f"ball_{side}")] > 0.70
skin_faces = np.array([groups[g] == "body" for g in base["group"]])
skin_faces &= ~hidden[base["fvert"]].any(1)
objects = [build("corps", body_t, base["fvert"][skin_faces], base["texco"], base["fuvs"][skin_faces], weights,
                 material("peau", repaint(DATA / f"skins/textures/{'old' if PERSO == 'don' else 'middleage' if PERSO in ('enzo', 'dante', 'giulia') else 'young'}_lightskinned_{'female' if WOMAN else 'male'}_diffuse.png", "peau",
                                          makeup_paint if WOMAN else beard_paint), (1, 1, 1), 0.48, skin=True))]
if PERSO in REAL:  # relief des rides
    nodes, links = objects[0].data.materials[0].node_tree.nodes, objects[0].data.materials[0].node_tree.links
    tex, bump = nodes.new("ShaderNodeTexImage"), nodes.new("ShaderNodeBump")
    tex.image = bpy.data.images.load(str(OUT / "rides.png"))
    tex.image.colorspace_settings.name = "Non-Color"
    bump.inputs["Strength"].default_value, bump.inputs["Distance"].default_value = 0.9, 0.006
    links.new(tex.outputs["Color"], bump.inputs["Height"])
    links.new(bump.outputs["Normal"], nodes["Principled BSDF"].inputs["Normal"])
looks = {
    "costume": material("costume", repaint(DATA / f"clothes/{SUIT}/{SUIT}_diffuse.png", "costume", suit_paint), (1, 1, 1), 0.95 if PERSO != "luca" else 0.85),
    "yeux": material("yeux", repaint(DATA / f"eyes/materials/{EYES}_eye.png", "yeux", eye_paint), (1, 1, 1), 0.12),
    "sourcils": material("sourcils", repaint(DATA / f"eyebrows/{BROWS}/{BROWS}.png", "sourcils", grey_brows) if PERSO == "don" else DATA / f"eyebrows/{BROWS}/{BROWS}.png", (1, 1, 1) if PERSO == "don" else (0.16, 0.13, 0.11) if PERSO in ("enzo", "marco", "dante", "giulia") else (0.30, 0.22, 0.17), 0.7, True),
    "chaussures": material("chaussures", DATA / f"clothes/{SHOES}/{SHOES}_diffuse.png", (0.22, 0.19, 0.17) if PERSO == "marco" else (1, 1, 1), 0.80 if PERSO == "marco" else 0.35),
}
if PERSO != "luca" and not TENUE and (DATA / f"clothes/{SUIT}/{SUIT}_normal.png").exists():  # plis du tissu
    tree_ = looks["costume"].node_tree
    tex, bend = tree_.nodes.new("ShaderNodeTexImage"), tree_.nodes.new("ShaderNodeNormalMap")
    tex.image = bpy.data.images.load(str(DATA / f"clothes/{SUIT}/{SUIT}_normal.png"))
    tex.image.colorspace_settings.name = "Non-Color"
    tree_.links.new(tex.outputs["Color"], bend.inputs["Color"])
    tree_.links.new(bend.outputs["Normal"], tree_.nodes["Principled BSDF"].inputs["Normal"])
def garment(kind, info_):
    """Matiere d'une piece de la garde-robe : couleur unie, ombres du tissu, trame et plis. Toujours mat."""
    src = info_["source"]
    folder = DATA / "clothes" / src
    matter = info_["matiere"]
    if matter == "costume":
        return material(kind, repaint(folder / f"{src}_diffuse.png", kind, suit_paint), (1, 1, 1), 0.92)
    if matter == "cuir":
        return material(kind, folder / f"{src}_diffuse.png", tuple(info_.get("couleur", (1, 1, 1))), 0.55)

    def paint(a):
        h, w = a.shape[:2]
        r = np.random.default_rng(len(src) * 7 + len(kind))
        c, tint = a[..., :3].copy(), np.array(info_["couleur"])
        light = c.mean(-1)
        weave = 1 + 0.12 * (soft_noise(r, h, w, 3) - 0.5) + 0.08 * (soft_noise(r, h, w, 45) - 0.5)
        if matter == "laine":
            YY, XX = np.mgrid[0:h, 0:w]
            weave = weave * (1 + 0.16 * np.sin(XX * 0.9) * np.cos(YY * 0.45 + np.sin(XX * 0.9)))
        if matter == "jean":
            base_ = np.clip(light / max(np.median(light[light > 0.04]), 0.05), 0.35, 2.2)
            a[..., :3] = tint * (base_ ** 0.75 * weave)[..., None]
        elif matter == "unie":
            base_ = np.clip(light / 0.55, 0.62, 1.12)
            a[..., :3] = tint * (base_ * weave)[..., None]
        else:
            a[..., :3] = tint * weave[..., None]
            if "couleur2" in info_:  # ce qui est raye rouge sur le modele est la chemise dessous
                second = np.zeros((h, w), bool)
                X, Y = np.meshgrid(np.arange(w) / w, np.arange(h) / h)
                second |= ((X > 0.58) & (X < 0.70) & (Y > 0.69)) | ((X > 0.835) & (X < 0.96) & (Y > 0.44) & (Y < 0.76))
                second |= ((X < 0.21) & (Y > 0.785) & (Y < 0.82)) | ((X < 0.16) & (Y > 0.78)) | ((X > 0.60) & (X < 0.81) & (Y > 0.36) & (Y < 0.44))
                shade_ = np.clip(light / 0.25, 0.65, 1.12)
                a[..., :3] = np.where(second[..., None], np.array(info_["couleur2"]) * weave[..., None], a[..., :3] * shade_[..., None])
            shadow = folder / f"{src}_ao.png"
            if shadow.exists():
                im = bpy.data.images.load(str(shadow))
                if tuple(im.size) == (w, h):
                    ao = np.empty(w * h * 4, np.float32)
                    im.pixels.foreach_get(ao)
                    a[..., :3] *= (0.45 + 0.55 * ao.reshape(h, w, 4)[..., :1])
        return a

    m = material(kind, repaint(folder / f"{src}_diffuse.png", kind, paint), (1, 1, 1), 0.95)
    m.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.08 if matter != "unie" else 0.25
    folds = folder / f"{src}_normal.png"
    if folds.exists():
        tex, bend = m.node_tree.nodes.new("ShaderNodeTexImage"), m.node_tree.nodes.new("ShaderNodeNormalMap")
        tex.image = bpy.data.images.load(str(folds))
        tex.image.colorspace_settings.name = "Non-Color"
        m.node_tree.links.new(tex.outputs["Color"], bend.inputs["Color"])
        m.node_tree.links.new(bend.outputs["Normal"], m.node_tree.nodes["Principled BSDF"].inputs["Normal"])
    return m


if TENUE and (OUT / "peau_mat.png").exists() and PERSO == "luca":
    skin_mat = objects[0].data.materials[0].node_tree
    tex = skin_mat.nodes.new("ShaderNodeTexImage")
    tex.image = bpy.data.images.load(str(OUT / "peau_mat.png"))
    tex.image.colorspace_settings.name = "Non-Color"
    skin_mat.links.new(tex.outputs["Color"], skin_mat.nodes["Principled BSDF"].inputs["Roughness"])
if TENUE:
    for kind_, info_ in WORN.items():
        looks[kind_] = garment(kind_, info_)
looks["dents"] = material("dents", DATA / "teeth/materials/teeth.png", (0.62, 0.56, 0.46), 0.35)
looks["langue"] = material("langue", DATA / "tongue/tongue01/tongue01_diffuse.png", (1, 1, 1), 0.4)
if "cils" in parts:
    looks["cils"] = material("cils", DATA / f"eyelashes/{LASHES}/{LASHES}.png", (0.16, 0.15, 0.14) if PERSO == "don" else (0.02, 0.015, 0.012), 0.8, True)
for name, part in parts.items():
    objects.append(build(name, part.posed, part.faces, part.uv, part.uvs, part.skin, looks[name]))
hair_look = material("cheveux", *((fine_texture(((0.044, 0.0185, 0.0085), (0.052, 0.0230, 0.0105), (0.064, 0.0295, 0.0135), (0.048, 0.0205, 0.0095))), (1, 1, 1), 0.50) if PERSO == "sofia"
        else (fine_texture(((0.030, 0.028, 0.027), (0.042, 0.040, 0.038), (0.055, 0.052, 0.050), (0.036, 0.034, 0.032)), (0.36, 0.35, 0.335) if os.environ.get("DON", "2") != "2" else (0.50, 0.485, 0.46), 0.58 if os.environ.get("DON", "2") != "2" else 0.76), (1, 1, 1), 0.52)
        if PERSO == "don" else (fine_texture(((0.016, 0.0115, 0.0085), (0.022, 0.0160, 0.0115), (0.030, 0.0220, 0.0160), (0.019, 0.0140, 0.0100)), (0.20, 0.19, 0.18), 0.13), (1, 1, 1), 0.52)
        if PERSO == "enzo" else (fine_texture(((0.022, 0.0125, 0.0075), (0.030, 0.0170, 0.0100), (0.042, 0.0245, 0.0140), (0.026, 0.0145, 0.0085))), (1, 1, 1), 0.48)
        if PERSO == "marco" else (fine_texture(((0.014, 0.0110, 0.0090), (0.020, 0.0155, 0.0125), (0.028, 0.0220, 0.0175), (0.017, 0.0135, 0.0110)), (0.34, 0.33, 0.31), 0.20), (1, 1, 1), 0.52)
        if PERSO == "dante" else (fine_texture(((0.030, 0.0155, 0.0085), (0.038, 0.0200, 0.0110), (0.050, 0.0270, 0.0145), (0.033, 0.0170, 0.0095)), (0.22, 0.20, 0.18), 0.035), (1, 1, 1), 0.46)
        if PERSO == "giulia" else (hair_texture(), (0.85, 0.80, 0.78), 0.46)), True)
if len(hv):  # Dante est rase
    objects.append(build("cheveux", hv, hf, huv, np.array(hf), hw, hair_look, ALL, hn))
objects.append(build("degrade", fade_v, fade_f, fade_uv, fade_q, fade_w, material("degrade", fade_texture(), (1, 1, 1), 0.85, True), ALL, fade_n))
if PERSO == "sofia":  # la raie : un fin trait de peau entre les deux cotes
    rv, rn = [], []
    for k_, (q_, m_) in enumerate(PART_LINE):
        half_ = 0.017 * math.sin(math.pi * min(0.15 + 0.85 * k_ / (len(PART_LINE) - 1), 1)) + 0.002
        rv += [q_ + m_ * 0.013 - np.array([half_, 0, 0]), q_ + m_ * 0.013 + np.array([half_, 0, 0])]
        rn += [m_, m_]
    rf = np.array([[2 * k_, 2 * k_ + 1, 2 * k_ + 3, 2 * k_ + 2] for k_ in range(len(PART_LINE) - 1)])
    row_ = np.zeros((len(rv), len(ALL)))
    row_[:, ALL.index("head")] = 1
    objects.append(build("raie", np.array(rv), rf, np.zeros((len(rv), 2)), rf, row_, material("raie", None, (0.40, 0.23, 0.16), 0.6), ALL, np.array(rn)))
if BEARD["f"]:
    row_ = np.zeros((len(BEARD["v"]), len(ALL)))
    row_[:, ALL.index("head")] = 1
    look = material("barbe", OUT / "cheveux.png", (1, 1, 1), 0.85, True)
    objects.append(build("barbe", np.array(BEARD["v"]), np.array(BEARD["f"]), np.array(BEARD["uv"]), np.array(BEARD["f"]), row_, look, ALL, np.array(BEARD["n"])))


def extra(name, polys, bone, mat):
    """Petit accessoire accroche a un seul os. polys en coordonnees MakeHuman."""
    points = np.array([p for q in polys for p in q])
    faces_, k = [], 0
    for q in polys:
        faces_.append(list(range(k, k + len(q))))
        k += len(q)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(p) for p in place(points)], [], faces_)
    mesh.uv_layers.new(name="UVMap")
    mesh.materials.append(mat)
    obj = bpy.data.objects.new(name, mesh)
    scene.collection.objects.link(obj)
    obj.vertex_groups.new(name=bone).add(list(range(len(points))), 1.0, "REPLACE")
    obj.parent = rig
    obj.modifiers.new("squelette", "ARMATURE").object = rig
    objects.append(obj)


face_file = pathlib.Path(__file__).parent / "visages.py"
exec(compile(face_file.read_text(encoding="utf-8"), face_file.name, "exec"))
# Montre en or au poignet gauche.
if PERSO == "sofia" and not TENUE:
    shoe_ = pathlib.Path(__file__).parent / "talons_sofia.py"
    exec(compile(shoe_.read_text(encoding="utf-8"), shoe_.name, "exec"))
if PERSO in ("enzo", "giulia") and not TENUE:
    coat_file = pathlib.Path(__file__).parent / "manteau.py"
    exec(compile(coat_file.read_text(encoding="utf-8"), coat_file.name, "exec"))
if PERSO == "giulia" and not TENUE:
    coat_file = pathlib.Path(__file__).parent / "trench_giulia.py"
    exec(compile(coat_file.read_text(encoding="utf-8"), coat_file.name, "exec"))
if PERSO == "don":  # chevaliere en or a la main droite
    ring_gold = material("or", None, (0.83, 0.58, 0.22), 0.25)
    ring_gold.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 1.0
    b0, b1 = head["ring_01_r"], tail["ring_01_r"]
    way_ = (b1 - b0) / np.linalg.norm(b1 - b0)
    mid_ = b0 * 0.45 + b1 * 0.55
    flesh = body_t[weights[:, bones.index("ring_01_r")] > 0.5]
    flesh = flesh[np.abs((flesh - mid_) @ way_) < 0.12]
    mid_ = mid_ + (flesh.mean(0) - mid_) - way_ * ((flesh.mean(0) - mid_) @ way_)
    u1 = np.cross(way_, (0, 1.0, 0))
    u1 /= np.linalg.norm(u1)
    u2 = np.cross(u1, way_)
    rad_ = np.linalg.norm((flesh - mid_) - np.outer((flesh - mid_) @ way_, way_), axis=1).max() + 0.008
    band_ = []
    for k in range(20):
        t0, t1 = 2 * math.pi * k / 20, 2 * math.pi * (k + 1) / 20
        d0, d1 = u1 * math.cos(t0) + u2 * math.sin(t0), u1 * math.cos(t1) + u2 * math.sin(t1)
        band_.append([mid_ + d0 * rad_ - way_ * 0.03, mid_ + d1 * rad_ - way_ * 0.03, mid_ + d1 * rad_ + way_ * 0.03, mid_ + d0 * rad_ + way_ * 0.03])
        band_.append([mid_ + d0 * (rad_ + 0.02) - way_ * 0.03, mid_ + d1 * (rad_ + 0.02) - way_ * 0.03, mid_ + d1 * (rad_ + 0.02) + way_ * 0.03, mid_ + d0 * (rad_ + 0.02) + way_ * 0.03])
    top_ = u2 if u2[1] > 0 else -u2
    plate = [mid_ + top_ * (rad_ + 0.035) + way_ * 0.06 * math.cos(t) + u1 * 0.06 * math.sin(t) for t in np.linspace(0, 2 * math.pi, 12, endpoint=False)]
    extra("chevaliere", band_ + [plate, plate[::-1]], "ring_01_r", ring_gold)
if PERSO == "dante":
    gold_file = pathlib.Path(__file__).parent / "bijoux_dante.py"
    exec(compile(gold_file.read_text(encoding="utf-8"), gold_file.name, "exec"))
if PERSO != "luca":
    extra = lambda *_: None  # noqa: E731
gold = material("or", None, (0.83, 0.58, 0.22), 0.25)
gold.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 1.0
dark_ = material("cadran", None, (0.02, 0.02, 0.025), 0.15)
w0, w1 = head["lowerarm_l"], head["hand_l"]
axis = (w1 - w0) / np.linalg.norm(w1 - w0)
at_ = w1 - axis * 0.02
ring = []
e1 = np.cross(axis, (0, 0, 1.0))
e1 /= np.linalg.norm(e1)
e2 = np.cross(axis, e1)
wrist = body_t[(np.abs((body_t - at_) @ axis) < 0.06) & (np.linalg.norm(body_t - at_, axis=1) < 0.6)]
for k in range(20):
    t = 2 * np.pi * k / 20
    d = e1 * np.cos(t) + e2 * np.sin(t)
    reach = max([(q - at_) @ d for q in wrist if ((q - at_) / np.linalg.norm(q - at_)) @ d > 0.9] or [0.3]) + 0.025
    ring.append((at_ + d * reach, d))
band = []
for (p, d), (q, g) in zip(ring, ring[1:] + ring[:1]):
    a_, b_ = axis * 0.07, axis * -0.07
    band += [[p + b_ + d * 0.03, p + a_ + d * 0.03, q + a_ + g * 0.03, q + b_ + g * 0.03], [p + a_, p + a_ + d * 0.03, q + a_ + g * 0.03, q + a_][::-1]]
extra("montre", band, "hand_l", gold)
p, d = max(ring, key=lambda v: v[1][1])
side_ = np.cross(axis, d)
disc = [p + d * 0.075 + axis * 0.16 * np.cos(t) + side_ * 0.16 * np.sin(t) for t in np.linspace(0, 2 * np.pi, 20, endpoint=False)]
edge_ = [q - d * 0.07 for q in disc]
extra("boitier", [[a_, b_, c_, e_] for a_, b_, c_, e_ in zip(edge_, edge_[1:] + edge_[:1], disc[1:] + disc[:1], disc)], "hand_l", gold)
extra("cadran", [disc, disc[::-1]], "hand_l", dark_)
if os.environ.get("LEGER"):
    light_file = pathlib.Path(__file__).parent / "leger.py"
    exec(compile(light_file.read_text(encoding="utf-8"), light_file.name, "exec"))
    if os.environ.get("JEU"):
        game_file = pathlib.Path(__file__).parent / "export_jeu.py"
        exec(compile(game_file.read_text(encoding="utf-8"), game_file.name, "exec"))
bpy.context.view_layer.update()
top = max((o.matrix_world @ v.co).z for o in objects for v in o.data.vertices)
span = [f(v.co.x for o in objects for v in o.data.vertices) for f in (min, max)]
triangles = {o.name: sum(len(p.vertices) - 2 for p in o.data.polygons) for o in objects}
print(f"LUCA taille {top:.2f} m, envergure {span[1] - span[0]:.2f} m, {len(bones)} os, triangles {triangles}, total {sum(triangles.values())}")
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / f"{PERSO}.blend"))

if PICTURES:
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.cycles.use_denoising = True
    if PERSO != "luca":
        scene.cycles.transparent_max_bounces = 96  # sinon les cheveux superposes deviennent noirs
    try:
        prefs = bpy.context.preferences.addons["cycles"].preferences
        prefs.compute_device_type = "OPTIX"
        prefs.get_devices()
        for d in prefs.devices:
            d.use = d.type == "OPTIX"
        scene.cycles.device = "GPU"
    except Exception as error:  # noqa: BLE001
        print("Rendu sur processeur :", error)
    scene.view_settings.view_transform = "AgX"
    world = bpy.data.worlds.new("fond")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.42, 0.44, 0.47, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.55

    def light(x, y, z, size, power, aim=(0, 0, 1.1)):
        l = bpy.data.lights.new("lampe", "AREA")
        l.size, l.energy = size, power
        o = bpy.data.objects.new("lampe", l)
        o.location = (x, y, z)
        o.rotation_euler = (o.location - __import__("mathutils").Vector(aim)).to_track_quat("Z", "Y").to_euler()
        scene.collection.objects.link(o)
        return o

    light(-2.2, -3.2, 3.2, 2.0, 190)
    light(2.8, -2.2, 2.0, 2.5, 80)
    light(0.5, 3.2, 3.0, 1.8, 35)
    if PERSO != "luca":
        light(-2.0, 2.6, 2.2, 2.5, 35)
        light(2.6, -2.4, 2.6, 2.5, 45)
    ground = bpy.data.meshes.new("sol")
    ground.from_pydata([(-30, -30, -0.004), (30, -30, -0.004), (30, 30, -0.004), (-30, 30, -0.004)], [], [(0, 1, 2, 3)])
    ground.materials.append(material("sol", None, (0.33, 0.34, 0.36), 0.9))
    plane = bpy.data.objects.new("sol", ground)
    scene.collection.objects.link(plane)
    cam = bpy.data.cameras.new("camera")
    eye = bpy.data.objects.new("camera", cam)
    scene.collection.objects.link(eye)
    scene.camera = eye
    from mathutils import Vector

    def shot(name, where, aim, w, h, ortho=None, lens=85):
        eye.location = where
        eye.rotation_euler = (Vector(where) - Vector(aim)).to_track_quat("Z", "Y").to_euler()
        cam.type = "ORTHO" if ortho else "PERSP"
        if ortho:
            cam.ortho_scale = ortho
        cam.lens = lens
        scene.render.resolution_x, scene.render.resolution_y = w, h
        scene.render.filepath = str(OUT / f"{name}.png")
        bpy.ops.render.render(write_still=True)

    mid = top / 2
    face_ = place(EYE)
    if PERSO == "sofia":
        face_[2] -= 0.055
    if "tete" in args:  # la tete seule, pour validation
        world.node_tree.nodes["Background"].inputs[0].default_value = (0.20, 0.21, 0.23, 1)
        bpy.data.objects.remove(plane)
        rim = light(0.8, 0.9, 2.2, 0.8, 3 if PERSO == "luca" else 0.5, tuple(face_))
        who = os.environ.get("LUCA_TETE", "B") if PERSO == "luca" else PERSO
        zoom = 1.30 if PERSO == "sofia" else 1.0  # cheveux longs : cadre plus large
        shot(f"tete_{who}_face", (0, -1.15, face_[2] + 0.01), (0, -0.02, face_[2] - 0.005), 700, 820, None, 100 / zoom)
        shot(f"tete_{who}_34", (-0.62, -0.97, face_[2] + 0.03), (0, -0.01, face_[2] - 0.005), 700, 820, None, 100 / zoom)
        shot(f"tete_{who}_profil", (-1.25, -0.10, face_[2] + 0.02), (0, -0.07, face_[2] - 0.005), 700, 820, None, 100 / zoom)
        shot(f"tete_{who}_dos", (-0.55, 1.05, face_[2] + 0.04), (0, 0.05, face_[2] - 0.005), 700, 820, None, 100 / zoom)
        print("LUCA tete", who)
        if "tenue" in args:
            for tag, spot in (("face", (0, -5.2, 1.0)), ("34", (-3.3, -4.0, 1.15)), ("dos", (0.8, 5.1, 1.0))):
                shot(f"tenue_{tag}", spot, (0, 0, 0.92), 760, 900, None, 78)
        if "oreille" in args:
            for tag, y_, aim_y in (("profil", 0.0, 0.0), ("arriere", 0.75, 0.0)):
                shot(f"oreille_{tag}", (-1.15 if tag == "profil" else -0.85, y_, place(EYE)[2] + 0.02), (0, aim_y, place(EYE)[2] - 0.03), 620, 620, None, 150)
        if "yeux" in args:
            for mood in ("neutre", "clignement"):
                feel(mood)
                shot(f"yeux_{mood}", (-0.16, -0.80, place(EYE)[2] + 0.01), (-0.005, -0.02, place(EYE)[2] - 0.005), 620, 340, None, 190)
            feel("neutre")
        if "emotions" in args:
            for mood in EMOTIONS:
                feel(mood)
                shot(f"emotion_{mood}", (-0.42, -1.10, face_[2] + 0.0), (0, -0.02, face_[2] - 0.012), 480, 560, None, 112 / zoom ** 0.5)
            feel("neutre")
        if "pieds" in args:
            shot("pieds_cote", (1.3, -0.7, 0.35), (0, 0.02, 0.10), 800, 600, None, 70)
            shot("pieds_face", (-0.5, -1.4, 0.45), (0, 0.0, 0.12), 800, 600, None, 70)
            shot("corps_profil", (-4.6, -0.6, 1.15), (0, 0, 0.92), 900, 1200, None, 70)
            shot("corps", (-1.2, -4.6, 1.15), (0, 0, 0.92), 900, 1200, None, 70)
        sys.exit(0)
    shot("luca_face", (0, -6, mid), (0, 0, mid), 1300, 1300, 2.15)
    shot("luca_dos", (0, 6, mid), (0, 0, mid), 1300, 1300, 2.15)
    shot("luca_trois_quarts", (-3.6, -4.8, mid + 0.5), (0, 0, mid), 1200, 1300, 2.2)
    cinema = light(0.9, 0.9, 2.1, 0.8, 22, tuple(face_))
    shot("luca_visage", (-0.36, -1.0, face_[2] + 0.02), (0, -0.02, face_[2] - 0.01), 1000, 1100, None, 80)
    shot("luca_profil", (-1.15, -0.1, face_[2] + 0.05), (0, 0.03, face_[2] + 0.0), 1000, 1100, None, 75)
    for o in objects:
        o.hide_render = o.name in ("cheveux", "degrade")
    shot("luca_chauve", (-0.36, -1.0, face_[2] + 0.02), (0, -0.02, face_[2] - 0.01), 800, 880, None, 80)
    for o in objects:
        o.hide_render = o.name not in ("cheveux", "degrade")
    shot("luca_cheveux_seuls", (-0.36, -1.0, face_[2] + 0.12), (0, -0.02, face_[2] + 0.04), 800, 880, None, 80)
    for o in objects:
        o.hide_render = False
    # Portrait en pose naturelle : bras baisses, tete un peu tournee.
    from mathutils import Matrix
    for n, angle, axis_ in (("upperarm_l", 80, "Y"), ("upperarm_r", -80, "Y"), ("lowerarm_l", -4, "X"), ("head", -14, "Z"), ("neck_01", -8, "Z")):
        b = rig.pose.bones[n]
        m = b.matrix.copy()
        pivot = m.translation.copy()
        b.matrix = Matrix.Translation(pivot) @ Matrix.Rotation(math.radians(angle), 4, axis_) @ Matrix.Translation(-pivot) @ m
        bpy.context.view_layer.update()
    shot("luca_portrait", (-0.75, -2.5, face_[2] - 0.12), (0, 0, face_[2] - 0.22), 1000, 1250, None, 85)
    for b in rig.pose.bones:
        b.matrix_basis = Matrix.Identity(4)
    bpy.context.view_layer.update()
    bpy.data.objects.remove(cinema)
    for o in (plane, eye):
        bpy.data.objects.remove(o)
    for o in [o for o in bpy.data.objects if o.type == "LIGHT"]:
        bpy.data.objects.remove(o)

bpy.ops.export_scene.gltf(filepath=str(OUT / f"{PERSO}.glb"), export_format="GLB", export_image_format="WEBP",
                          export_image_quality=80, export_yup=True, export_skins=True)
print("LUCA glb", (OUT / f"{PERSO}.glb").stat().st_size // 1024, "Ko")
