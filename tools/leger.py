# Versions legeres pour la Switch, executees par make_perso.py quand LEGER=0 (de pres), 1 (mi-distance) ou 2 (de loin).
# Les poids du squelette et les mouvements du visage sont gardes.
LEVEL = int(os.environ["LEGER"])
BUDGET = {  # triangles vises par piece, pour les trois niveaux (0 : piece supprimee)
    "corps": (7600, 2800, 900), "costume": (3600, 1600, 520), "haut": (2400, 1100, 380), "bas": (1400, 600, 220), "chaussures": (900, 320, 90),
    "dents": (1500, 0, 0), "langue": (90, 0, 0), "cils": (180, 0, 0), "sourcils": (130, 70, 20), "yeux": (172, 60, 32),
    "degrade": (760, 480, 200), "raie": (42, 0, 0), "manteau": (1300, 560, 200), "ceinture": (160, 80, 0), "escarpin_l": (620, 220, 70),
    "escarpin_r": (620, 220, 70), "semelle_l": (60, 0, 0), "semelle_r": (60, 0, 0), "chaine": (700, 240, 0), "medaillon": (90, 0, 0),
    "montre": (80, 40, 0), "boitier": (40, 0, 0), "cadran": (18, 0, 0), "chevaliere": (60, 0, 0),
    "cheveux": (8000, 2900, 700), "barbe": (3000, 900, 0),
}
picker = np.random.default_rng(3)


def keys_of(obj):
    """Formes du visage d'un objet : nom -> decalages."""
    if not obj.data.shape_keys:
        return {}
    blocks = obj.data.shape_keys.key_blocks
    base_ = np.empty(len(obj.data.vertices) * 3)
    blocks[0].data.foreach_get("co", base_)
    out = {}
    for b_ in blocks[1:]:
        co_ = np.empty_like(base_)
        b_.data.foreach_get("co", co_)
        out[b_.name] = (co_ - base_).reshape(-1, 3)
    return out


def put_keys(obj, deltas):
    if not deltas:
        return
    base_ = np.empty(len(obj.data.vertices) * 3)
    obj.data.vertices.foreach_get("co", base_)
    obj.shape_key_add(name="Basis")
    for name_, d_ in deltas.items():
        if np.abs(d_).max() < 2e-4:
            continue
        b_ = obj.shape_key_add(name=name_)
        b_.slider_max = 1.5
        b_.data.foreach_set("co", base_ + d_.ravel())
        b_.value = 0.0


def thin(obj, strips, budget):
    """Cheveux et barbe : moins de rubans, plus larges, avec moins de segments."""
    mesh = obj.data
    total = 2 * len(mesh.polygons)
    if total <= budget:
        return
    if PERSO == "don":  # la moustache : un tiers des poils suffit, plus larges
        lip = [k for k, s in enumerate(strips) if s[2]]
        kept_ = set(int(v) for v in picker.permutation(lip)[:{0: 210, 1: 90, 2: 24}[LEVEL]])
        strips = [(s[0], s[1], k in kept_) if not s[2] or k in kept_ else (s[0], s[1], None) for k, s in enumerate(strips)]
    must = [k for k, s in enumerate(strips) if s[2]]
    others = [k for k, s in enumerate(strips) if s[2] is False]
    rows_goal = {"marco": (7, 5, 3), "sofia": (8, 6, 4), "giulia": (7, 6, 4)}.get(PERSO, (5, 4, 3))[LEVEL]
    if obj.name == "barbe":
        rows_goal = 2
    cost = lambda s: 2 * (min(s[1], rows_goal) - 1)  # noqa: E731
    keep_must = LEVEL == 0 or PERSO == "don"
    used_ = sum(cost(strips[k]) for k in must) if keep_must else 0
    chosen = list(must) if keep_must else []
    pool_ = others if keep_must else others + must
    for k in picker.permutation(pool_):
        if used_ >= budget:
            break
        chosen.append(int(k))
        used_ += cost(strips[k])
    chosen.sort()
    grow = min((len(strips) / max(len(chosen), 1)) ** 0.62, {0: 2.6, 1: 4.0, 2: 4.2 if PERSO == "sofia" else 6.5}[LEVEL])
    rise = {0: 0.0015, 1: 0.006, 2: 0.011}[LEVEL] if obj.name == "cheveux" else 0.0
    co = np.empty(len(mesh.vertices) * 3)
    mesh.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    uv_v = np.zeros((len(mesh.vertices), 2))
    loops_v = np.empty(len(mesh.loops), np.int64)
    mesh.loops.foreach_get("vertex_index", loops_v)
    luv = np.empty(len(mesh.loops) * 2)
    mesh.uv_layers[0].data.foreach_get("uv", luv)
    uv_v[loops_v] = luv.reshape(-1, 2)
    nor = np.zeros((len(mesh.vertices), 3))
    cn = np.empty(len(mesh.loops) * 3)
    mesh.corner_normals.foreach_get("vector", cn)
    nor[loops_v] = cn.reshape(-1, 3)
    deltas = keys_of(obj)
    ids, new_co, faces_ = [], [], []
    for k in chosen:
        first, rows, _ = strips[k]
        take = np.unique(np.linspace(0, rows - 1, min(rows, rows_goal)).round().astype(int))
        start_ = len(ids)
        g_ = (1.9 if PERSO == "don" else 1.0) if strips[k][2] else grow
        for r_ in take:
            a_, b_ = first + 2 * r_, first + 2 * r_ + 1
            mid = (co[a_] + co[b_]) / 2
            up_ = nor[a_] * rise * min(r_ / max(rows - 1, 1) * 4, 1) * (not strips[k][2])
            new_co += [mid + (co[a_] - mid) * g_ + up_, mid + (co[b_] - mid) * g_ + up_]
            ids += [a_, b_]
        for q in range(len(take) - 1):
            p = start_ + 2 * q
            faces_.append((p, p + 1, p + 3, p + 2))
    ids = np.array(ids)
    fresh = bpy.data.meshes.new(obj.name)
    fresh.from_pydata([tuple(c) for c in new_co], [], faces_)
    fresh.uv_layers.new(name="UVMap")
    order = np.array([v for f in faces_ for v in f])
    fresh.uv_layers[0].data.foreach_set("uv", uv_v[ids[order]].astype(np.float32).ravel())
    fresh.polygons.foreach_set("use_smooth", [True] * len(faces_))
    for m_ in mesh.materials:
        fresh.materials.append(m_)
    fresh.update()
    fresh.normals_split_custom_set_from_vertices([tuple(v / (np.linalg.norm(v) + 1e-9)) for v in nor[ids]])
    weights_ = [[(g.group, g.weight) for g in mesh.vertices[int(v)].groups] for v in ids]
    obj.shape_key_clear()
    bone_names = [g.name for g in obj.vertex_groups]
    obj.data = fresh
    obj.vertex_groups.clear()
    for n_ in bone_names:  # les groupes vivent dans le maillage
        obj.vertex_groups.new(name=n_)
    for v, pairs in enumerate(weights_):
        for g, w in pairs:
            obj.vertex_groups[g].add([v], w, "REPLACE")
    put_keys(obj, {n: d[ids] for n, d in deltas.items()})


def slim(obj, budget):
    """Reduit un maillage en gardant UV, poids et formes du visage."""
    count = sum(len(p.vertices) - 2 for p in obj.data.polygons)
    if count <= budget * 1.05:
        return
    deltas = keys_of(obj)
    old = np.empty(len(obj.data.vertices) * 3)
    obj.data.vertices.foreach_get("co", old)
    old = old.reshape(-1, 3)
    if deltas:
        obj.shape_key_clear()
    if obj.name == "corps":  # le visage et les mains gardent plus de detail
        guard = obj.vertex_groups.new(name="garde")
        eye_at = place(EYE)
        face_w = np.exp(-(np.linalg.norm((old - eye_at - np.array([0, 0.02, -0.03])) / np.array([0.075, 0.09, 0.085]), axis=1)) ** 4)
        for v in range(len(old)):
            guard.add([v], float(0.02 + 0.98 * face_w[v]), "REPLACE")
    bpy.context.view_layer.objects.active = obj
    mod = obj.modifiers.new("leger", "DECIMATE")
    mod.ratio = budget / count
    mod.use_collapse_triangulate = True
    if obj.name == "corps":
        mod.vertex_group = "garde"
        mod.invert_vertex_group = True
        mod.vertex_group_factor = 1.0 if LEVEL == 0 else 0.35
    while obj.modifiers[0].name != "leger":
        bpy.ops.object.modifier_move_up({"object": obj}, modifier="leger") if bpy.app.version < (4, 0) else bpy.ops.object.modifier_move_to_index(modifier="leger", index=0)
    bpy.ops.object.modifier_apply(modifier="leger")
    if obj.name == "corps":
        obj.vertex_groups.remove(obj.vertex_groups["garde"])
    now = np.empty(len(obj.data.vertices) * 3)
    obj.data.vertices.foreach_get("co", now)
    now = now.reshape(-1, 3)
    if deltas:
        tree_ = KDTree(len(old))
        for k, c in enumerate(old):
            tree_.insert(Vector(c), k)
        tree_.balance()
        near_ = [tree_.find_n(Vector(c), 3) for c in now]
        idx = np.array([[q[1] for q in n_] for n_ in near_])
        w_ = np.array([[1 / (q[2] + 1e-5) ** 2 for q in n_] for n_ in near_])
        w_ /= w_.sum(1, keepdims=True)
        put_keys(obj, {n: (d[idx] * w_[..., None]).sum(1) for n, d in deltas.items()})


before_ = sum(len(p.vertices) - 2 for o in objects for p in o.data.polygons)
BEARD_STRIPS = [(6 * k, 3, False) for k in range(len(BEARD["f"]) // 2)]
for obj in list(objects):
    budget = BUDGET.get(obj.name.split(".")[0], (200, 60, 0))[LEVEL]
    if budget == 0:
        objects.remove(obj)
        bpy.data.objects.remove(obj)
    elif obj.name == "cheveux":
        thin(obj, STRIPS, budget)
    elif obj.name == "barbe":
        thin(obj, BEARD_STRIPS, budget)
    else:
        slim(obj, budget)
        if obj.name == "degrade":  # la coque reste au-dessus du crane simplifie
            off = (0.0, 0.0012, 0.0025)[LEVEL] if PERSO == "dante" else (0.0003, 0.0035, 0.008)[LEVEL]
            base_co = [v.co + v.normal * off for v in obj.data.vertices]
            moves_ = keys_of(obj)
            if moves_:
                obj.shape_key_clear()
            for v, c in zip(obj.data.vertices, base_co):
                v.co = c
            put_keys(obj, moves_)
after_ = {o.name: sum(len(p.vertices) - 2 for p in o.data.polygons) for o in objects}
print(f"LEGER {PERSO} niveau {LEVEL} : {before_} -> {sum(after_.values())} triangles", after_)
# --- Textures : une taille par role, divisee par 2 a mi-distance et par 4 de loin ---
SIZES = {"peau": 2048, "rides": 1024, "peau_mat": 512, "costume": 1024, "haut": 1024, "bas": 1024, "chaussures": 512, "cheveux": 1024,
         "degrade": 1024, "yeux": 256, "sourcils": 256, "cils": 256, "dents": 256, "langue": 128, "manteau": 512}
seen_, memory, was_ = {}, 0.0, 0.0
for obj in objects:
    for mat_ in obj.data.materials:
        for node in mat_.node_tree.nodes:
            if node.type != "TEX_IMAGE" or node.image is None or node.image.name in seen_:
                continue
            image = node.image
            seen_[image.name] = True
            w_i, h_i = image.size
            role = pathlib.Path(image.filepath).stem if pathlib.Path(image.filepath).stem in SIZES else obj.name.split(".")[0]
            limit = max(SIZES.get(role, 512) >> LEVEL, 64)
            if image.colorspace_settings.name == "Non-Color" and role not in ("rides", "peau_mat"):
                limit = min(limit, 512 >> LEVEL)  # relief des tissus
            was_ += w_i * h_i * 4 / 3
            ratio = min(1.0, limit / max(w_i, h_i))
            if ratio < 1.0:
                image.scale(max(int(w_i * ratio), 4), max(int(h_i * ratio), 4))
                image.pack()
            memory += image.size[0] * image.size[1] * 4 / 3  # BC3/BC7 : un octet par point, avec les mipmaps
print(f"TEXTURES {PERSO} niveau {LEVEL} : {len(seen_)} images, {was_ / 1e6:.1f} -> {memory / 1e6:.1f} Mo en memoire video")
