"""Les matieres du jeu, dans l'ordre des couches de materials.mta.

scale : taille en metres d'une repetition (0 = la photo remplit la face).
neutral : sans teinte, la couleur est donnee par le modele.
L'ordre est repris dans assets/shaders/box.frag (plaster 0, asphalt 3, pavement 4, road 11).
"""
LAYERS = {
    "plaster": {"photo": "painted_plaster_wall", "scale": 2.0, "neutral": True},
    "stone": {"photo": "sandstone_blocks_08", "scale": 3.0},
    "roof": {"photo": "clay_roof_tiles_02", "scale": 2.5},
    "asphalt": {"photo": "asphalt_02", "scale": 3.0},
    "pavement": {"photo": "concrete_pavement", "scale": 1.8},
    "wood": {"photo": "wood_cabinet_worn_long", "scale": 1.0},
    "trim": {"photo": "beige_wall_001", "scale": 3.0, "neutral": True},
    "shutter": {"scale": 0.0},
    "glass": {"scale": 0.0},
    "awning": {"scale": 0.0},
    "metal": {"scale": 1.0},
    "road": {"photo": "asphalt_04", "scale": 4.0},  # asphalte propre ; les fissures viennent de "asphalt"
}
