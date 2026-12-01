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
    "grass": {"photo": "grass_ground", "scale": 3.0},
    "bark": {"photo": "bark_platanus", "scale": 1.2},
    "brick": {"photo": "brick_wall_006", "scale": 3.0},
    "marble": {"photo": "marble_01", "scale": 3.0, "neutral": True},
    "cobble": {"photo": "cobblestone_floor_08", "scale": 1.8, "neutral": True},
    "concrete": {"photo": "concrete_wall_007", "scale": 3.0, "neutral": True},
    "corrugated": {"photo": "corrugated_iron_02", "scale": 2.4, "neutral": True},
    "fabric": {"photo": "cotton_jersey", "scale": 0.35, "neutral": True},
    "planks": {"photo": "weathered_brown_planks", "scale": 1.6},
    "slates": {"photo": "roof_slates_02", "scale": 3.0, "neutral": True},
    "oldplaster": {"photo": "plastered_wall_04", "scale": 3.0, "neutral": True},
    "clay": {"photo": "clay_plaster", "scale": 1.0, "neutral": True},
    "rollshutter": {"photo": "painted_metal_shutter", "scale": 2.0, "neutral": True},
    "gravel": {"photo": "gravel_floor_02", "scale": 2.0, "neutral": True},
    "leafcard": {"scale": 0.0},  # couche 26 : feuilles decoupees
    "foliage": {"scale": 0.9},  # couche 27 : feuillage serre
    "coat": {"scale": 1.0},  # couche 28 : metal peint et plastique
    "bronze": {"photo": "metal_plate_02", "scale": 2.0, "neutral": True},
    "leather": {"photo": "brown_leather", "scale": 0.45, "neutral": True},
    "carbon": {"scale": 0.25},
    "gauges": {"scale": 0.0},  # compteurs en haut, ecran en bas
    "headlamp": {"scale": 0.0},
    "tailamp": {"scale": 0.0},
    "grille": {"scale": 0.4},
    "tyre": {"scale": 0.0},
}
