# Ecrit un personnage allege (LEGER=0, 1 ou 2) pour tools/make_prs.py. Execute par make_perso.py quand JEU est donne.
# Repere du jeu : y vers le haut, z vers l'avant, metres, pieds en 0.
def game(c):
    c = np.asarray(c, float)
    return np.stack([c[..., 0], c[..., 2], -c[..., 1]], -1)


BLEND = ("degrade", "sourcils", "cils")
CUT = ("cheveux", "barbe")
bone_heads = {n: game(place(head[n])) for n in bones}
bone_heads.update({n: game(place(v[0])) for n, v in HAIR_BONES.items()})
bone_parent = {n: (parent[n] if parent[n] in bones else "") for n in bones}
bone_parent.update({n: v[2] for n, v in HAIR_BONES.items()})
bone_tails = {n: game(place(tail[n])) for n in bones}
bone_tails.update({n: game(place(v[1])) for n, v in HAIR_BONES.items()})
slot = {n: k for k, n in enumerate(ALL)}
V, N, U, J, W, I, PARTS, TEX = [], [], [], [], [], [], [], {}
KEYS = sorted({b.name for o in objects if o.data.shape_keys for b in o.data.shape_keys.key_blocks[1:]})
MOVES = {k: [] for k in KEYS}
first = 0
index_at = 0
for obj in sorted(objects, key=lambda o: (o.name in CUT) + 2 * (o.name.split(".")[0] in BLEND)):
    mesh = obj.data
    role = obj.name.split(".")[0]
    mesh.calc_loop_triangles()
    tri = np.empty(len(mesh.loop_triangles) * 3, np.int64)
    mesh.loop_triangles.foreach_get("loops", tri)
    lv = np.empty(len(mesh.loops), np.int64)
    mesh.loops.foreach_get("vertex_index", lv)
    uv = np.empty(len(mesh.loops) * 2)
    mesh.uv_layers[0].data.foreach_get("uv", uv)
    uv = uv.reshape(-1, 2)
    nor = np.empty(len(mesh.loops) * 3)
    mesh.corner_normals.foreach_get("vector", nor)
    nor = nor.reshape(-1, 3)
    co = np.empty(len(mesh.vertices) * 3)
    mesh.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    used = np.unique(tri)
    key = np.concatenate([lv[used, None], np.round(uv[used] * 8192), np.round(nor[used] * 24)], 1).astype(np.int64)
    _, rep, back = np.unique(key, axis=0, return_index=True, return_inverse=True)
    back = back.ravel()
    of_loop = np.full(len(mesh.loops), -1)
    of_loop[used] = back
    pick_l = used[rep]
    vid = lv[pick_l]
    V.append(game(co[vid]))
    N.append(game(nor[pick_l]))
    U.append(uv[pick_l])
    names_g = [g.name for g in obj.vertex_groups]
    joint = np.zeros((len(vid), 4), np.uint8)
    weight = np.zeros((len(vid), 4))
    for k, v in enumerate(vid):
        pairs = sorted(((g.weight, slot[names_g[g.group]]) for g in mesh.vertices[int(v)].groups if names_g[g.group] in slot), reverse=True)[:4]
        total = sum(w for w, _ in pairs)
        if total <= 0:
            pairs, total = [(1.0, slot["head"])], 1.0
        for q, (w, b) in enumerate(pairs):
            joint[k, q], weight[k, q] = b, w / total
    J.append(joint)
    W.append(weight)
    I.append(of_loop[tri] + first)
    if mesh.shape_keys:
        blocks_ = mesh.shape_keys.key_blocks
        for b in blocks_[1:]:
            c2 = np.empty(len(mesh.vertices) * 3)
            b.data.foreach_get("co", c2)
            d = game((c2.reshape(-1, 3) - co)[vid])
            hit = np.nonzero(np.abs(d).max(1) > 1e-4)[0]
            if len(hit):
                MOVES[b.name].append((hit + first, d[hit]))
    mat = mesh.materials[0]
    bsdf = mat.node_tree.nodes["Principled BSDF"]
    image, tint = None, np.ones(3)
    for node in mat.node_tree.nodes:
        if node.type == "TEX_IMAGE" and node.outputs["Color"].links and node.outputs["Color"].links[0].to_node.type == "MIX":
            image = node.image
            tint = np.array(node.outputs["Color"].links[0].to_node.inputs[7].default_value[:3])
    if LEVEL == 0:
        if image is not None:
            size_ = [max(4, 2 ** int(round(math.log2(max(v, 4))))) for v in image.size]
            if tuple(size_) != tuple(image.size):
                image.scale(*size_)
            px = np.empty(size_[0] * size_[1] * 4, np.float32)
            image.pixels.foreach_get(px)
            px = px.reshape(size_[1], size_[0], 4)
            rgb = px[..., :3]
            if image.colorspace_settings.name != "sRGB":
                rgb = np.clip(rgb, 0, 1) ** (1 / 2.2)
            px = np.concatenate([np.clip(np.clip(rgb, 0, 1) ** 2.2 * tint, 0, 1) ** (1 / 2.2), px[..., 3:]], -1)
        else:
            flat = np.clip(np.array(bsdf.inputs["Base Color"].default_value[:3]), 0, 1) ** (1 / 2.2)
            px = np.ones((4, 4, 4), np.float32)
            px[..., :3] = flat
        if role not in BLEND + CUT:
            px[..., 3] = 1.0
        TEX[obj.name] = px.astype(np.float32)
    rough = bsdf.inputs["Roughness"].default_value if not bsdf.inputs["Roughness"].links else 0.5
    flags = (1 if role in CUT else 0) | (2 if role in BLEND else 0) | (4 if role == "corps" else 0) | (8 if bsdf.inputs["Metallic"].default_value > 0.5 else 0) | (16 if role in ("manteau", "pan", "trench") else 0) | (32 if role in CUT else 0) | (64 if role == "yeux" else 0)
    count = len(tri)
    PARTS.append((obj.name, index_at, count, flags, rough))
    index_at += count
    first += len(vid)
out_dir = pathlib.Path(os.environ["JEU"])
out_dir.mkdir(parents=True, exist_ok=True)
data_ = dict(v=np.concatenate(V), n=np.concatenate(N), u=np.concatenate(U), j=np.concatenate(J), w=np.concatenate(W), i=np.concatenate(I),
             part_names=np.array([p[0] for p in PARTS]), parts=np.array([p[1:4] for p in PARTS]), rough=np.array([p[4] for p in PARTS]),
             bones=np.array(ALL), parents=np.array([bone_parent[n] for n in ALL]), heads=np.array([bone_heads[n] for n in ALL]),
             tails=np.array([bone_tails[n] for n in ALL]), keys=np.array(KEYS))
for k, name in enumerate(KEYS):
    chunks = MOVES[name]
    data_[f"m{k}_i"] = np.concatenate([c[0] for c in chunks]) if chunks else np.zeros(0, int)
    data_[f"m{k}_d"] = np.concatenate([c[1] for c in chunks]) if chunks else np.zeros((0, 3))
for name, px in TEX.items():
    data_["tex_" + name] = px
label = os.environ.get("NOM") or PERSO + (f"_{TENUE}" if TENUE else "")
np.savez(out_dir / f"{label}_{LEVEL}.npz", **data_)
print(f"JEU {label} niveau {LEVEL} : {first} points, {index_at // 3} triangles, {len(PARTS)} pieces, {len(ALL)} os, {len(KEYS)} formes")
sys.exit(0)
