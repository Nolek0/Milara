# Trench de Giulia, execute par make_perso.py : le bas de la veste est prolonge jusqu'aux genoux, plus ceinture et insigne.
coat = parts["costume"]
img = bpy.data.images.load(str(DATA / f"clothes/{SUIT}/{SUIT}_diffuse.png"))
iw, ih = img.size
pix = np.empty(iw * ih * 4, np.float32)
img.pixels.foreach_get(pix)
pix = pix.reshape(ih, iw, 4)
mid_uv = coat.uv[coat.uvs].mean(1)
tone_ = pix[np.clip((mid_uv[:, 1] * ih).astype(int), 0, ih - 1), np.clip((mid_uv[:, 0] * iw).astype(int), 0, iw - 1), :3]
is_coat = (np.ptp(tone_, axis=1) < 0.07) & (tone_.max(1) > 0.12)
edges_ = {}
for f, ok in zip(coat.faces, is_coat):
    if not ok:
        continue
    for a, b in zip(f, np.roll(f, -1)):
        if a != b:
            edges_.setdefault((min(a, b), max(a, b)), []).append((int(a), int(b)))
low_y = np.percentile(coat.posed[np.unique(coat.faces[is_coat])][:, 1], 1)
hem = [pairs[0] for pairs in edges_.values() if len(pairs) == 1 and max(coat.posed[pairs[0][0]][1], coat.posed[pairs[0][1]][1]) < low_y + 0.45
       and abs(coat.posed[pairs[0][0]][1] - coat.posed[pairs[0][1]][1]) < 0.22
       and not (abs(coat.posed[pairs[0][0]][0]) < 0.42 and coat.posed[pairs[0][0]][2] > head["pelvis"][2] + 0.3)]
knee_y = head["calf_l"][1] + 0.10
pelvis_z = head["pelvis"][2]
ROWS = 12
points_, lookup, uv_, quads_, skin_ = [], {}, [], [], []


def column(v):
    if v in lookup:
        return lookup[v]
    lookup[v] = len(points_)
    p = coat.posed[v]
    out_ = np.array([p[0], 0, p[2] - pelvis_z])
    out_ /= np.linalg.norm(out_) + 1e-9
    turn = math.atan2(p[0], p[2] - pelvis_z)
    for k in range(ROWS + 1):
        t = k / ROWS
        flare = 0.50 * t ** 0.9 + 0.07 * t * math.sin(turn * 7 + 0.6) + 0.03 * t * math.sin(turn * 13)  # plis verticaux
        q = np.array([p[0], p[1] + (knee_y - p[1]) * t, p[2]]) + out_ * (flare + 0.012)
        points_.append(q)
        uv_.append((turn / 6.283 + 0.5, 1 - t))
        row = np.zeros(len(bones))
        thigh = 0.55 * t
        left = float(np.clip(0.5 + q[0] * 1.2, 0, 1))
        row[bones.index("pelvis")] = 1 - thigh
        row[bones.index("thigh_l")], row[bones.index("thigh_r")] = thigh * left, thigh * (1 - left)
        skin_.append(row)
    return lookup[v]


for a, b in hem:
    ca, cb = column(a), column(b)
    for k in range(ROWS):
        quads_.append([ca + k, ca + k + 1, cb + k + 1, cb + k])
if quads_:
    grain_ = np.random.default_rng(5)
    h_, w_ = 512, 1024
    weave_ = 1 + 0.11 * (soft_noise(grain_, h_, w_, 3) - 0.5) + 0.08 * (soft_noise(grain_, h_, w_, 50) - 0.5)
    cloth_img = save_image("trench", np.array(COAT)[None, None] * weave_[..., None], np.ones((h_, w_)))
    look_ = material("trench", cloth_img, (1, 1, 1), 0.95)
    look_.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.10
    objects.append(build("trench", np.array(points_), np.array(quads_), np.array(uv_), np.array(quads_), np.array(skin_), look_))
print("GIULIA trench :", len(hem), "bords,", 2 * len(quads_), "triangles")
# insigne sur la poitrine, a gauche
solid_ = BVHTree.FromPolygons([tuple(p) for p in coat.posed], [[int(v) for v in f] for f in coat.faces])
hit, nrm, _, _ = solid_.ray_cast(Vector((0.62, EYE[1] - 3.45, head["spine_03"][2] + 4)), Vector((0, 0, -1)))
if hit is not None:
    hit, nrm = np.array(hit), np.array(nrm)
    nrm = nrm if nrm[2] > 0 else -nrm
    ux = np.cross([0, 1, 0], nrm)
    ux /= np.linalg.norm(ux)
    uy = np.cross(nrm, ux)
    shape_ = [(-0.13, 0.16), (-0.06, 0.135), (0, 0.18), (0.06, 0.135), (0.13, 0.16), (0.135, -0.02), (0.08, -0.14), (0, -0.20), (-0.08, -0.14), (-0.135, -0.02)]
    rim_ = [hit + ux * x + uy * y + nrm * 0.015 for x, y in shape_]
    top_r = [hit + ux * x * 0.88 + uy * y * 0.88 + nrm * 0.045 for x, y in shape_]
    faces_b = [[rim_[i], rim_[(i + 1) % 10], top_r[(i + 1) % 10], top_r[i]] for i in range(10)] + [top_r]
    metal = material("insigne", None, (0.80, 0.62, 0.26), 0.28)
    metal.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 1.0
    extra("insigne", faces_b, "spine_03", metal)
    enamel = material("email", None, (0.03, 0.06, 0.20), 0.25)
    star = []
    for i in range(10):
        r_, a_ = (0.075 if i % 2 == 0 else 0.032), math.pi / 2 + i * math.pi / 5
        star.append(hit + ux * r_ * math.cos(a_) + uy * r_ * math.sin(a_) + nrm * 0.052)
    extra("etoile", [[star[i], star[(i + 1) % 10], hit + nrm * 0.062] for i in range(10)], "spine_03", enamel)
