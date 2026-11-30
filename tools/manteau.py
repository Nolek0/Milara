# Bas de long manteau, execute par make_perso.py (Enzo, Giulia) : une jupe de manteau posee par-dessus la veste, de la taille aux genoux.
# La couture est a la taille, sous une ceinture. Ouvert devant en bas, plis verticaux.
WAIST, KNEE = head["spine_01"][1] + (0.10 if PERSO == "giulia" else -0.05), head["calf_l"][1] + (0.10 if PERSO == "giulia" else -0.25)
LOOK_COAT = np.array(COAT if PERSO == "giulia" else (0.0165, 0.0165, 0.0180))
axis_z = head["pelvis"][2]
suit_ = parts["costume"]
wall = BVHTree.FromPolygons([tuple(p) for p in suit_.posed], [[int(v) for v in f] for f in suit_.faces if np.abs(suit_.posed[f][:, 0]).max() < 3.2])
TURNS, ROWS = 96, 26


def radius(angle, y):
    """Jusqu'ou va la veste dans cette direction."""
    out_ = Vector((math.sin(angle), 0, math.cos(angle)))
    hit, _, _, _ = wall.ray_cast(Vector((0, y, axis_z)) + out_ * 6, -out_)
    return math.hypot(hit[0], hit[2] - axis_z) if hit is not None else 0.0


angles_ = np.linspace(0, 2 * math.pi, TURNS + 1)  # 0 devant
heights = WAIST + (KNEE - WAIST) * np.linspace(0, 1, ROWS) ** 1.1
hip_y = head["thigh_l"][1] - 0.55
raw_ = np.array([[radius(a, max(y, hip_y)) for a in angles_] for y in heights])
for _ in range(5):  # lisse le tour, sans rentrer dans la veste
    raw_ = np.maximum(raw_, np.roll(raw_[:, :-1], 1, 1)[:, list(range(TURNS)) + [0]] * 0.5 + np.roll(raw_[:, :-1], -1, 1)[:, list(range(TURNS)) + [0]] * 0.5)
for k in range(1, ROWS):  # le tissu tombe : jamais plus etroit en bas
    raw_[k] = np.maximum(raw_[k], raw_[k - 1] * 0.995)
grid_, skin_, uv_, quads_ = [], [], [], []
for k, y in enumerate(heights):
    t = k / (ROWS - 1)
    for j, a in enumerate(angles_):
        fold = t ** 1.2 * (0.075 * math.sin(a * 9 + 0.7) + 0.035 * math.sin(a * 17))
        r_ = raw_[k, j] + 0.035 + 0.05 * min(t * 4, 1) + 0.42 * t ** 1.25 + fold
        lap = 0.0
        # devant : croise a la taille, puis s'ouvre
        shift = 0.03 + 0.20 * max(t - 0.10, 0) if PERSO == "giulia" else 0.03 + 0.12 * max(t - 0.25, 0)
        a_ = shift + (2 * math.pi - 2 * shift) * (j / TURNS)
        if j == TURNS and t < 0.12:
            lap = 0.02
        grid_.append([math.sin(a_) * (r_ + lap), y + 0.02 * math.sin(a * 5) * t, axis_z + math.cos(a_) * (r_ + lap)])
        uv_.append((j / TURNS, 1 - t))
        row = np.zeros(len(bones))
        thigh = 0.60 * float(np.clip((hip_y + 0.9 - y) / 2.5, 0, 1))
        left = float(np.clip(0.5 + math.sin(a_) * 1.3, 0, 1))
        row[bones.index("pelvis")] = 1 - thigh
        row[bones.index("thigh_l")], row[bones.index("thigh_r")] = thigh * left, thigh * (1 - left)
        skin_.append(row)
wide = TURNS + 1
for k in range(ROWS - 1):
    for j in range(TURNS):
        quads_.append([k * wide + j, (k + 1) * wide + j, (k + 1) * wide + j + 1, k * wide + j + 1])
g_ = np.random.default_rng(5)
h_, w_ = 1024, 2048
weave_ = 1 + 0.10 * (soft_noise(g_, h_, w_, 3) - 0.5) + 0.08 * (soft_noise(g_, h_, w_, 60) - 0.5)
col = np.arange(w_) / w_
row_i = np.arange(h_)[:, None] / h_
edge_dark = 1 - 0.28 * (np.abs(col - 0.018) < 0.0012) - 0.28 * (np.abs(col - 0.982) < 0.0012) - 0.22 * (np.abs(col - 0.5) < 0.0010)
cloth_ = weave_ * edge_dark[None] * (1 - 0.25 * (np.abs(row_i - 0.03) < 0.0015))
cloth_img = save_image("manteau", LOOK_COAT[None, None] * cloth_[..., None], np.ones((h_, w_)))
look_ = material("manteau", cloth_img, (1, 1, 1), 0.95)
look_.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.10
objects.append(build("manteau", np.array(grid_), np.array(quads_), np.array(uv_), np.array(quads_), np.array(skin_), look_))
# ceinture : un anneau de tissu a la taille
belt_h = 0.17 if PERSO == "giulia" else 0.10
ring_ = raw_[0] + 0.10
belt = []
for j in range(TURNS):
    def at(i, dy, extra_):
        a = angles_[i]
        rr = ring_[i if i < TURNS else 0] + extra_
        return np.array([math.sin(a) * rr, WAIST + dy, axis_z + math.cos(a) * rr])
    top_, low_ = belt_h / 2, -belt_h / 2
    belt.append([at(j, low_, 0.02), at(j + 1, low_, 0.02), at(j + 1, top_, 0.0), at(j, top_, 0.0)])
    belt.append([at(j, top_, 0.0), at(j + 1, top_, 0.0), at(j + 1, top_, -0.16), at(j, top_, -0.16)])
    belt.append([at(j, low_, -0.10), at(j + 1, low_, -0.10), at(j + 1, low_, 0.02), at(j, low_, 0.02)])
belt_look = material("ceinture", None, tuple(LOOK_COAT * 0.82), 0.95)
belt_look.node_tree.nodes["Principled BSDF"].inputs["Specular IOR Level"].default_value = 0.10
extra("ceinture", belt, "spine_01", belt_look)
if PERSO == "giulia":  # boucle et pan de ceinture
    z_ = axis_z + ring_[0] + 0.04
    metal_ = material("boucle", None, (0.06, 0.045, 0.03), 0.4)
    frame = []
    outer = [(-0.13, -0.12), (0.13, -0.12), (0.13, 0.12), (-0.13, 0.12)]
    inner = [(-0.085, -0.07), (0.085, -0.07), (0.085, 0.07), (-0.085, 0.07)]
    for i in range(4):
        o0, o1, i0, i1 = outer[i], outer[(i + 1) % 4], inner[i], inner[(i + 1) % 4]
        frame.append([np.array([o0[0], WAIST + o0[1], z_ + 0.03]), np.array([o1[0], WAIST + o1[1], z_ + 0.03]), np.array([i1[0], WAIST + i1[1], z_ + 0.03]), np.array([i0[0], WAIST + i0[1], z_ + 0.03])])
    extra("boucle", frame, "spine_01", metal_)
    tail_pts = [(0.10, 0.0), (0.30, -0.20), (0.36, -0.55), (0.38, -0.85)]
    flap = []
    for (x0, y0), (x1, y1) in zip(tail_pts, tail_pts[1:]):
        dz = lambda x, y: axis_z + float(np.interp(-y, [0, 0.85], [ring_[0] + 0.03, ring_[0] + 0.24])) - 0.10 * x  # noqa: E731
        flap.append([np.array([x0 - 0.075, WAIST + y0, dz(x0, y0)]), np.array([x0 + 0.075, WAIST + y0, dz(x0, y0)]),
                     np.array([x1 + 0.075, WAIST + y1, dz(x1, y1)]), np.array([x1 - 0.075, WAIST + y1, dz(x1, y1)])])
    extra("pan", flap + [q[::-1] for q in flap], "pelvis", belt_look)
else:  # Enzo : trois boutons sombres sous la taille
    dark = material("boutons", None, (0.008, 0.008, 0.009), 0.35)
    knobs = []
    for dy in (-0.35, -0.85, -1.35):
        k = int(np.argmin(np.abs(heights - (WAIST + dy))))
        r_ = math.hypot(grid_[k * wide + 3][0], grid_[k * wide + 3][2] - axis_z) + 0.02
        c_ = np.array([0.20, WAIST + dy, axis_z + math.sqrt(max(r_ ** 2 - 0.04, 0.01))])
        knobs.append([c_ + np.array([0.065 * math.cos(u), 0.065 * math.sin(u), 0.02]) for u in np.linspace(0, 2 * math.pi, 12, endpoint=False)])
    extra("boutons", knobs, "pelvis", dark)
print("MANTEAU", PERSO, 2 * len(quads_), "triangles")
