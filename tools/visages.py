# Mouvements du visage, executes par make_perso.py : formes (shape keys) communes a tous les personnages.
# Le jeu melange ces formes : clignements automatiques, paroles, emotions.
from mathutils.kdtree import KDTree

UNITS = {  # nom de la forme : cibles MakeHuman
    "cligne_g": {"eye-left-closure": 1.0}, "cligne_d": {"eye-right-closure": 1.0},
    "yeux_ecarquilles": {"eye-left-opened-up": 1.0, "eye-right-opened-up": 1.0},
    "yeux_plisses": {"eye-left-slit": 1.0, "eye-right-slit": 1.0},
    "bouche_ouverte": {"mouth-open": 1.0}, "levres_ecartees": {"mouth-parling": 1.0}, "levres_rondes": {"mouth-pursing": 0.6, "mouth-protusion": 0.6},
    "levres_serrees": {"mouth-compression": 1.0}, "levres_etirees": {"mouth-retraction": 1.0}, "levre_relevee": {"mouth-elevation": 0.8, "mouth-upward-retraction": 0.5},
    "sourire": {"mouth-corner-puller": 1.0}, "coins_bas": {"mouth-depression": 1.0, "mouth-depression-retraction": 0.3},
    "sourcils_fronces": {"eyebrows-left-down": 1.0, "eyebrows-right-down": 1.0},
    "sourcils_hauts": {"eyebrows-left-up": 1.0, "eyebrows-right-up": 1.0},
    "sourcils_inquiets": {"eyebrows-left-inner-up": 1.0, "eyebrows-right-inner-up": 1.0},
    "sourcil_g_haut": {"eyebrows-left-up": 1.0, "eyebrows-left-extern-up": 0.5},
    "nez_plisse": {"nose-left-elevation": 1.0, "nose-right-elevation": 1.0, "nose-compression": 0.4},
    "narines": {"nose-left-dilatation": 1.0, "nose-right-dilatation": 1.0},
    "cou_tendu": {"neck-platysma": 1.0},
}
EMOTIONS = {
    "neutre": {},
    "clignement": {"cligne_g": 1, "cligne_d": 1},
    "parle": {"bouche_ouverte": 0.45, "levres_ecartees": 0.4},
    "joie": {"sourire": 0.95, "levres_ecartees": 0.5, "yeux_plisses": 0.45, "bouche_ouverte": 0.12},
    "colere": {"sourcils_fronces": 1.25, "yeux_plisses": 0.45, "nez_plisse": 0.55, "narines": 0.8, "levre_relevee": 0.35, "levres_ecartees": 0.5, "coins_bas": 0.4, "cou_tendu": 0.5},
    "peur": {"sourcils_hauts": 0.55, "sourcils_inquiets": 1.0, "yeux_ecarquilles": 1.0, "levres_etirees": 0.30, "bouche_ouverte": 0.22, "levres_ecartees": 0.35, "coins_bas": 0.3, "cou_tendu": 0.7},
    "choc": {"sourcils_hauts": 0.75, "sourcils_inquiets": 0.75, "yeux_ecarquilles": 1.0, "bouche_ouverte": 0.65, "levres_rondes": 0.15},
    "tristesse": {"sourcils_inquiets": 1.0, "coins_bas": 0.9, "cligne_g": 0.28, "cligne_d": 0.28, "levres_serrees": 0.2},
    "degout": {"nez_plisse": 1.0, "levre_relevee": 0.8, "yeux_plisses": 0.6, "sourcils_fronces": 0.5, "coins_bas": 0.4},
    "mefiance": {"sourcil_g_haut": 0.8, "sourcils_fronces": 0.35, "yeux_plisses": 0.7, "levres_serrees": 0.5},
}
face_verts = [v for v in range(len(body_t)) if body_t[v][1] > EYE[1] - 1.7 and v < 13400]
near_face = KDTree(len(face_verts))
for k_, v_ in enumerate(face_verts):
    near_face.insert(Vector(body_t[v_]), k_)
near_face.balance()
HAIRY = {"cheveux": hv, "degrade": fade_v} if len(hv) else {"degrade": fade_v}
if BEARD["f"]:
    HAIRY["barbe"] = np.array(BEARD["v"])
follow = {}
for name_, verts_ in HAIRY.items():
    table_ = []
    for k0_, p_ in enumerate(verts_):
        if name_ == "barbe":  # un poil suit sa racine, sans s'etirer
            p_ = verts_[k0_ - k0_ % 6]
        elif name_ == "cheveux" and PERSO == "don" and k0_ >= MOUSTACHE_AT:
            p_ = verts_[k0_ - (k0_ - MOUSTACHE_AT) % 12]
        if p_[1] > EYE[1] + 0.95 or p_[2] < EYE[2] - 1.0 or p_[1] < EYE[1] - 1.7:
            table_.append((0, 0.0))
            continue
        _, k_, d_ = near_face.find(Vector(p_))
        table_.append((face_verts[k_], math.exp(-(d_ / 0.16) ** 2)))
    follow[name_] = (np.array([t[0] for t in table_]), np.array([t[1] for t in table_]))
by_name = {o.name: o for o in objects}
missing_ = 0
for shape_name, recipe in UNITS.items():
    delta = np.zeros_like(body)
    for unit, amount_ in recipe.items():
        key = f"targets/expression/units/caucasian/{unit}"
        if key + ".index" not in targets.files:
            print("ABSENT", unit)
            continue
        delta[targets[key + ".index"]] += targets[key + ".vector"].astype(float) * 1e-3 * amount_
    moved = {"corps": delta}
    for name_, part in parts.items():
        moved[name_] = (delta[part.refs] * part.weights[..., None]).sum(1)
    for name_, (which_, share_) in follow.items():
        moved[name_] = delta[which_] * share_[:, None]
    for name_, change in moved.items():
        obj = by_name.get(name_)
        if obj is None or name_ not in USED:
            continue
        change = change[USED[name_]]
        if np.abs(change).max() < 0.002:
            continue
        if obj.data.shape_keys is None:
            obj.shape_key_add(name="Basis")
        block = obj.shape_key_add(name=shape_name)
        rest_ = np.empty(len(obj.data.vertices) * 3)
        obj.data.vertices.foreach_get("co", rest_)
        step_ = np.stack([change[:, 0], -change[:, 2], change[:, 1]], -1) * SCALE
        block.data.foreach_set("co", (rest_.reshape(-1, 3) + step_).ravel())
        block.slider_max = 1.5
        block.value = 0.0
print("VISAGE", len(UNITS), "mouvements,", {o.name: len(o.data.shape_keys.key_blocks) - 1 for o in objects if o.data.shape_keys})


def feel(name):
    for o in objects:
        if o.data.shape_keys:
            for b_ in o.data.shape_keys.key_blocks[1:]:
                b_.value = EMOTIONS[name].get(b_.name, 0.0)
