"""Agrandit le plan de Milara : data/ville.json et les zones de l'IA.

Usage : python tools/agrandir.py [echelle]   (1,5 par defaut, par rapport au plan d'origine)
Le plan est aussi recentre : la cathedrale devient le point zero, pour la ville comme pour l'IA.
Relancer avec une autre echelle repart de la precedente (le fichier garde son echelle).
"""
import json
import pathlib
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
CX, CY = -445.0, -257.0  # la cathedrale dans le plan d'origine
GOAL = float(sys.argv[1]) if len(sys.argv) > 1 else 1.5

path = ROOT / "data" / "ville.json"
city = json.loads(path.read_text(encoding="utf-8"))
was = city.get("echelle", 1.0)
ox, oy = (0.0, 0.0) if "echelle" in city else (CX, CY)
k = GOAL / was


def point(p):
    return [round((p[0] - ox) * k, 2), round((p[1] - oy) * k, 2)]


def line(points):
    return [point(p) for p in points]


for b in city["buildings"]:
    b["outline"] = line(b["outline"])
    b["holes"] = [line(h) for h in b["holes"]]
    b["height"] = round(b["height"] * (1 + (k - 1) * 0.4), 2)  # les immeubles montent un peu aussi
for r in city["roads"]:
    r["points"] = line(r["points"])
    r["width"] = round(r["width"] * k, 2)
for h in city["highways"]:
    h["points"] = line(h["points"])
    h["width"] = round(h["width"] * (1 + (k - 1) * 0.4), 2)
for r in city["ramps"] + city["rails"]:
    r["points"] = line(r["points"])
for name in ("canals", "waters", "parks", "quays"):
    city[name] = [line(p) for p in city[name]]
for name in ("island", "breakwater"):
    city[name] = line(city[name])
city["echelle"] = GOAL
path.write_text(json.dumps(city, separators=(",", ":"), ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")

rules = ROOT / "assets" / "ai" / "graphe_regles.json"
text = rules.read_text(encoding="utf-8")
data = json.loads(text)
for zone in data["zones"]:
    x, y = (zone["x"] - ox) * k, (-zone["z"] - oy) * k
    old = f'"nom": "{zone["nom"]}"'
    start = text.index(old)
    end = text.index("}", start)
    text = text[:start] + f'{old}, "x": {round(x)}, "z": {round(-y)}, "poids": {zone["poids"]}' + text[end:]
rules.write_text(text, encoding="utf-8", newline="\n")
print("ECHELLE", was, "->", GOAL, len(city["roads"]), "rues,", len(city["buildings"]), "immeubles")
