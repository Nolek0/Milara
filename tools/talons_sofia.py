# Escarpins de Sofia, executes par make_perso.py : coque pointue, semelle et talon fin, accroches au pied cambre.
ground_ = floor
leather = material("cuir", None, (0.012, 0.011, 0.012), 0.16)
leather.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.6
red_sole = material("semelle", None, (0.10, 0.012, 0.016), 0.35)
for side_name, sign_ in (("l", 1.0), ("r", -1.0)):
    ank, toe_ = head[f"foot_{side_name}"], head[f"ball_{side_name}"]
    near_ = np.array([v for v in sorted({int(v) for f, g in zip(base["fvert"], base["group"]) if groups[g] == "body" for v in f})
                      if sign_ * body_t[v][0] > 0 and body_t[v][1] < ank[1] + 0.35 and weights[v, bones.index(f"foot_{side_name}")] + weights[v, bones.index(f"ball_{side_name}")] > 0.6])
    pts_ = body_t[near_]
    z0, z1 = pts_[:, 2].min(), pts_[:, 2].max()
    rows_, STEPS, RINGS = [], 80, 13
    for k in range(STEPS):
        s = k / (STEPS - 1)
        z = z0 - 0.03 + s * (z1 - z0 + 0.22)
        cut = pts_[np.abs(pts_[:, 2] - min(max(z, z0 + 0.10), z1 - 0.10)) < 0.16]
        low, left_, right_ = cut[:, 1].min() - 0.035, cut[:, 0].min() - 0.03, cut[:, 0].max() + 0.03
        under = cut[cut[:, 1] < low + 0.45]
        left_, right_ = min(left_, under[:, 0].min() - 0.03), max(right_, under[:, 0].max() + 0.03)
        top_h = cut[:, 1].max() + 0.035 - low
        rows_.append([z, low, (left_ + right_) / 2, (right_ - left_) / 2, top_h, s])
    rows_ = np.array(rows_)
    for _ in range(12):
        rows_[1:-1, 1:5] = rows_[:-2, 1:5] * 0.25 + rows_[1:-1, 1:5] * 0.5 + rows_[2:, 1:5] * 0.25
    lines = []
    tip_center = rows_[int(0.75 * STEPS), 2]
    for z, low, mid_, half_, top_h, s in rows_:
        pinch = 1 - 0.95 * float(np.clip((s - 0.80) / 0.20, 0, 1)) ** 2.2  # bout pointu
        back = math.sqrt(max(1 - ((0.07 - s) / 0.07) ** 2, 0.02)) if s < 0.07 else 1.0  # talon arrondi
        mid_ = mid_ + (tip_center - mid_) * float(np.clip((s - 0.75) / 0.25, 0, 1))
        half_ = half_ * pinch * back
        if s > 0.80:
            top_h = top_h * (1 - 0.72 * ((s - 0.80) / 0.20) ** 1.5)
        closed = float(np.clip((s - 0.56) / 0.18, 0, 1))  # decollete en U arrondi
        wall = 0.50 if s < 0.15 else 0.50 - 0.22 * min((s - 0.15) / 0.20, 1)  # decollete bas sur les cotes
        limit = min(wall / max(top_h, 0.3), 0.95)
        phi_max = math.acos(min(math.cos(math.asin(limit)) * max(1 - closed ** 2, 0) ** 0.66, 1.0))
        for flip in (-1, 1):
            lines.append([np.array([mid_ + flip * half_ * math.cos(phi) ** 0.75, low + top_h * math.sin(phi) ** 0.9, z])
                          for phi in np.linspace(0, phi_max, RINGS)])
    shell, sole = [], []
    for k in range(STEPS - 1):
        for flip in (0, 1):
            a_, b_ = lines[2 * k + flip], lines[2 * k + 2 + flip]
            for r_ in range(RINGS - 1):
                q_ = [a_[r_], b_[r_], b_[r_ + 1], a_[r_ + 1]]
                shell.append(q_ if flip == 0 else q_[::-1])
        sole.append([lines[2 * k][0], lines[2 * k + 1][0], lines[2 * k + 3][0], lines[2 * k + 2][0]])
    for r_ in range(RINGS - 1):  # fond du talon
        shell.append([lines[0][r_], lines[0][r_ + 1], lines[1][r_ + 1], lines[1][r_]])
    heel_at = rows_[9]
    disc_ = []
    for h_, rad in ((1.0, 0.21), (0.72, 0.12), (0.35, 0.065), (0.0, 0.055)):
        y_ = ground_ + (heel_at[1] + 0.03 - ground_) * h_
        zc = heel_at[0] + 0.10 * (1 - h_) * 0.6
        disc_.append([np.array([heel_at[2] + rad * math.cos(t_), y_, zc + rad * math.sin(t_)]) for t_ in np.linspace(0, 2 * math.pi, 14, endpoint=False)])
    for a_, b_ in zip(disc_, disc_[1:]):
        for t_ in range(14):
            shell.append([a_[t_], a_[(t_ + 1) % 14], b_[(t_ + 1) % 14], b_[t_]])
    shell.append(disc_[-1])
    for name_, polys, mat_ in ((f"escarpin_{side_name}", shell, leather), (f"semelle_{side_name}", sole, red_sole)):
        extra(name_, polys, f"foot_{side_name}", mat_)
        o_ = objects[-1]
        o_.data.polygons.foreach_set("use_smooth", [True] * len(o_.data.polygons))
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(o_.data)
        bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=0.0006)
        bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
        bm.to_mesh(o_.data)
        bm.free()
print("SOFIA talons :", round((rows_[9][1] - ground_) * 10, 1), "cm")
