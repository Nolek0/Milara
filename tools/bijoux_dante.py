# Chaine en or et medaillon de Dante, executes par make_perso.py.
gold_ = material("or", None, (0.83, 0.56, 0.18), 0.22)
gold_.node_tree.nodes["Principled BSDF"].inputs["Metallic"].default_value = 1.0
shift_ = len(body_t)
suit_ = parts["costume"]
keep_faces = [[int(v) for v in f] for f in base["fvert"][skin_faces] if body_t[f][:, 1].min() > EYE[1] - 4.5]
chest = BVHTree.FromPolygons([tuple(p) for p in body_t], [[int(v) for v in f] for f, g in zip(base["fvert"], base["group"]) if groups[g] == "body" and EYE[1] - 4.5 < body_t[f][:, 1].min() and np.abs(body_t[f][:, 0]).max() < 1.6])
axis_z = head["neck_01"][2]
loop = []
for t in np.linspace(0, 2 * math.pi, 73)[:-1]:  # t = 0 devant : un collier qui fait le tour du cou et descend sur la poitrine
    drop = max(math.cos(t), 0) ** 1.3
    y = EYE[1] - 1.60 - 0.52 * drop
    x = 0.66 * math.sin(t) * (1 - 0.18 * drop)
    if math.cos(t) > 0.15:
        hit, _, _, _ = chest.ray_cast(Vector((x, y, axis_z + 3)), Vector((0, 0, -1)))
        loop.append(np.array(hit) + np.array([0, 0, 0.05]))
    else:
        loop.append(np.array([x, y, axis_z + 0.62 * math.cos(t)]))
loop = np.array(loop)
for _ in range(6):
    loop = np.roll(loop, 1, 0) * 0.25 + loop * 0.5 + np.roll(loop, -1, 0) * 0.25
for k, p in enumerate(loop):  # le lissage ne doit pas rentrer dans la peau
    q, n_, _, _ = chest.find_nearest(Vector(p))
    q, n_ = np.array(q), np.array(n_)
    if n_.dot(q - np.array([0, q[1], axis_z - 0.05])) < 0:
        n_ = -n_
    gap = (p - q).dot(n_)
    if gap < 0.045:
        loop[k] = p + n_ * (0.045 - gap)
polys = []
for k in range(len(loop)):
    if math.cos(2 * math.pi * (k + 0.5) / len(loop)) < 0.12:
        continue  # derriere, la chaine est sous le col
    a_, b_ = loop[k], loop[(k + 1) % len(loop)]
    mid_, way = (a_ + b_) / 2, b_ - a_
    size = np.linalg.norm(way)
    way = way / size
    out_ = mid_ - np.array([0, mid_[1], axis_z])
    out_ /= np.linalg.norm(out_)
    side = np.cross(way, out_)
    side /= np.linalg.norm(side)
    out_ = np.cross(side, way)
    tilt = 0.5 if k % 2 else -0.5  # maillons croises
    flat, up_ = side * math.cos(tilt) + out_ * math.sin(tilt), out_ * math.cos(tilt) - side * math.sin(tilt)
    ring = []
    for i in range(8):
        u = 2 * math.pi * i / 8
        c = mid_ + way * math.cos(u) * size * 0.70 + flat * math.sin(u) * 0.052
        away = way * math.cos(u) * 0.8 + flat * math.sin(u)
        away /= np.linalg.norm(away)
        ring.append([c + (away * math.cos(w) + up_ * math.sin(w)) * 0.021 for w in (0.785, 2.356, 3.927, 5.498)])
    for i in range(8):
        for j in range(4):
            polys.append([ring[i][j], ring[(i + 1) % 8][j], ring[(i + 1) % 8][(j + 1) % 4], ring[i][(j + 1) % 4]])
extra("chaine", polys, "spine_03", gold_)
low = loop[int(np.argmin(loop[:, 1]))]
center = low + np.array([0, -0.15, 0.02])
face_ = []
disc = [[center + np.array([math.cos(u) * r_, math.sin(u) * r_, z_]) for u in np.linspace(0, 2 * math.pi, 20, endpoint=False)] for r_, z_ in ((0.125, -0.02), (0.13, 0.015), (0.112, 0.03), (0.10, 0.018))]
for a_, b_ in zip(disc, disc[1:]):
    for i in range(20):
        face_.append([a_[i], a_[(i + 1) % 20], b_[(i + 1) % 20], b_[i]])
face_ += [disc[-1], disc[0][::-1]]
for s_ in (-1, 1):  # un V au centre
    p0, p1 = center + np.array([s_ * 0.052, 0.055, 0.022]), center + np.array([0, -0.06, 0.022])
    w_ = np.array([0.016, 0, 0])
    face_.append([p0 - w_, p0 + w_, p1 + w_ + np.array([0, 0, 0.012]), p1 - w_ + np.array([0, 0, 0.012])])
extra("medaillon", face_, "spine_03", gold_)
print("DANTE chaine :", len(polys), "faces")
