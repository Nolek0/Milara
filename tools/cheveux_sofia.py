# Coiffure de Sofia, executee par make_perso.py : longs cheveux chatains, raie de cote, grandes ondulations.
# Chaque meche est une courbe lisse : racine, souleve au-dessus du crane, puis chute le long d'une enveloppe autour de la tete.
PART = 0.16
suit_, shift_ = parts["costume"], len(body_t)
torso = [f for f, g in zip(base["fvert"], base["group"]) if groups[g] == "body" and EYE[1] - 5.5 < body_t[f][:, 1].min() and body_t[f][:, 1].max() < EYE[1] - 1.5]
whole = BVHTree.FromPolygons([tuple(p) for p in np.vstack([body_t, suit_.posed])],
                             [[int(v) for v in f] for f in torso] + [[int(v) + shift_ for v in f] for f in suit_.faces])
FRONT_Z, BACK_Z = 0.15, -1.50  # devant et derriere du crane, par rapport aux yeux
LEVELS = [0.9, 0.4, 0.0, -0.6, -1.2, -1.9, -2.6, -3.4, -4.2]
RX = [0.60, 0.80, 0.90, 0.92, 0.90, 0.97, 1.02, 0.98, 0.92]  # demi-largeur de la chevelure selon la hauteur
RZ = [0.80, 1.02, 1.06, 1.00, 0.92, 1.00, 1.12, 1.16, 1.16]  # demi-profondeur, derriere
CHEST = [0.0, 0.0, 0.0, 0.0, 0.10, 0.34, 0.62, 0.84, 0.98]  # les meches de devant avancent sur la poitrine


def part_at(z):
    """La raie part du front et se ferme au sommet du crane."""
    return PART * float(np.clip((z - EYE[2] + 1.35) / 0.6, 0, 1))


def step01(x):
    x = np.clip(x, 0, 1)
    return x * x * (3 - 2 * x)


def envelope(sgn, theta, high, depth):
    rx, rz = np.interp(-high, [-v for v in LEVELS], RX), np.interp(-high, [-v for v in LEVELS], RZ)
    front = float(step01((1.75 - theta) / 0.45))
    x = sgn * (rx + depth) * math.sin(theta)
    z = CENTRE[2] + (rz + depth) * math.cos(theta) + front * np.interp(-high, [-v for v in LEVELS], CHEST)
    x *= 1 - 0.16 * front * float(step01((-1.2 - high) / 1.8))
    return np.array([x, EYE[1] + high, z])


EDGE_H = [0.80, 0.55, 0.28, 0.0, -0.35, -0.80, -1.30, -2.0, -2.8, -3.6]
EDGE_X = [0.30, 0.49, 0.64, 0.69, 0.70, 0.70, 0.78, 0.92, 0.90, 0.82]  # bord de la chevelure devant : coins du front couverts, joues encadrees
EDGE_Z = [0.02, -0.06, -0.20, -0.32, -0.38, -0.36, -0.30, -0.12, 0.10, 0.25]


def on_skin(p, gap):
    q, m = surface(p)
    return q + m * gap


def fallen(sgn, theta, high, depth):
    """Ou passe une meche a une hauteur donnee : le bord du visage devant, l'enveloppe sur les cotes et derriere."""
    front = float(step01((1.50 - theta) / 0.50))
    side = envelope(sgn, theta, high, depth)
    ahead = np.array([sgn * (np.interp(-high, [-v for v in EDGE_H], EDGE_X) + depth * 0.7 + 0.25 * max(theta - 1.0, 0)),
                      EYE[1] + high, EYE[2] + np.interp(-high, [-v for v in EDGE_H], EDGE_Z) - 0.35 * max(theta - 0.95, 0)])
    p = ahead * front + side * (1 - front)
    if high > 0.30:  # au-dessus des oreilles, les cheveux collent au crane
        p = on_skin(p, 0.045 + depth * 0.8)
    return p


def course(root, n, theta_shift=0.0, depth_shift=0.0, length_shift=0.0, count=26):
    """Trajet complet d'une meche."""
    sgn = 1.0 if root[0] > part_at(root[2]) else -1.0
    high, rz = root[1] - EYE[1], root[2] - EYE[2]
    top_ = float(step01((high - 0.05) / 0.65))
    u = float(np.clip((FRONT_Z - rz) / (FRONT_Z - BACK_Z), 0, 1))
    theta = top_ * (0.88 + 2.22 * u ** 1.1) + (1 - top_) * max(azimuth(root), 1.0)
    theta = float(np.clip(theta + theta_shift, 0.85, 3.45))
    depth = 0.015 + 0.12 * top_ * float(step01((high - 0.5) / 0.5)) + depth_shift
    tip = -(2.6 + 0.75 * top_ + 0.35 * math.sin(theta * 2 + 1)) + length_shift - 0.15 * (theta > 2)
    pts = [root + n * 0.004]
    goal_h = 0.30
    if high > goal_h + 0.25:  # du crane vers la tempe, a plat sur le crane
        goal = fallen(sgn, theta, goal_h, depth)
        for f_ in (0.18, 0.42, 0.70):
            p = root * (1 - f_) + goal * f_
            p[1] = root[1] * (1 - f_ ** 1.7) + goal[1] * f_ ** 1.7
            lift = 0.035 + (0.05 + depth * 0.8) * min(1, f_ * 2.2) + 0.05 * float(step01((0.95 - abs(u - 0.35) * 2)))
            pts.append(on_skin(p, lift))
        start_ = goal_h
    else:
        start_ = min(0.20, high - 0.22)
    for h_ in np.linspace(start_, tip, 8):
        pts.append(fallen(sgn, theta, h_, depth * (1.0 if h_ > -2 else 0.8)))
    path = curve([np.array(p) for p in pts], count)
    for _ in range(2):
        path[1:-1] = path[:-2] * 0.25 + path[1:-1] * 0.5 + path[2:] * 0.25
    return path, sgn, theta


def even(path, count):
    """Redecoupe une meche en points reguliers, sans cassure."""
    at = np.linspace(0, len(path) - 1, count)
    return np.stack([np.interp(at, np.arange(len(path)), path[:, k]) for k in range(path.shape[1])], 1)


def outward(path):
    out = path - np.array([0, 0, CENTRE[2]])
    out[:, 1] = np.clip((path[:, 1] - EYE[1] - 0.2) * 0.9, 0, 1)
    return out / np.linalg.norm(out, axis=1, keepdims=True)


def waves(path, phase, size):
    """Grandes ondulations, de plus en plus marquees vers les pointes."""
    drop = EYE[1] + 0.25 - path[:, 1]
    amount = (step01((drop - 0.55) / 1.5) * size)[:, None]
    out = outward(path)
    along = np.gradient(path, axis=0)
    along /= np.linalg.norm(along, axis=1, keepdims=True)
    across = np.cross(along, out)
    turn = (drop * 3.4 + phase)[:, None]
    return path + across * np.sin(turn) * 0.30 * amount + out * (np.cos(turn) * 0.26 + 0.08) * amount


def rest_on_body(path):
    """Les pointes se posent sur les epaules et le buste sans entrer dedans."""
    push = np.zeros(len(path))
    for k, p in enumerate(path):
        if p[1] < EYE[1] - 1.6:
            q, m, _, dist = whole.find_nearest(Vector(p))
            q, m = np.array(q), np.array(m)
            ref = np.array([0.0, min(q[1], EYE[1] - 2.4), CENTRE[2] + 0.15])
            if m.dot(q - ref) < 0:
                m = -m
            push[k] = max(0.07 - (p - q).dot(m), 0) if dist < 0.9 else 0
            if push[k]:
                path[k] = p + m * push[k]
    for _ in range(3 if not push.any() else 7):
        path[1:-1] = path[:-2] * 0.25 + path[1:-1] * 0.5 + path[2:] * 0.25
    return path


PART_LINE = []
for z_ in np.linspace(EYE[2] - 0.02, EYE[2] - 0.62, 22):
    q_, m_ = surface(np.array([part_at(z_), EYE[1] + 1.35, z_]))
    PART_LINE.append((q_, m_))

clumps = []
for _ in range(230):
    q, n = pick_root()
    depth_ = dice.uniform(-0.015, 0.09)
    path, sgn, theta = course(q, n, dice.normal(0, 0.05), depth_, dice.normal(0, 0.16))
    path = waves(path, 1.6 * theta + 1.2 * sgn + dice.normal(0, 0.30), dice.uniform(0.85, 1.2))
    clumps.append((q, path, depth_, sgn))
clump_roots = np.array([c[0] for c in clumps])
clump_sides = np.array([c[3] for c in clumps])
spread_t = np.linspace(0, 1, 26)[:, None]


def lay(layer, width, gather, loose, variant_bias):
    q, n = pick_root()
    same = (clump_sides == (1 if q[0] > part_at(q[2]) else -1)) | (clump_roots[:, 2] < EYE[2] - 1.35) & (q[2] < EYE[2] - 1.35)
    far = np.linalg.norm(clump_roots - q, axis=1) + 9 * ~same
    _, guide, depth_, _ = clumps[int(np.argsort(far)[dice.choice(3, p=(0.7, 0.2, 0.1))])]
    crown = float(np.clip((EYE[2] - 0.85 - q[2]) / 0.4, 0, 1)) * float(q[1] - EYE[1] > 0.6)
    if layer == "fond" and density(q) < 0.6:
        return
    own, sgn, theta = course(q, n, dice.normal(0, 0.45) * crown, depth_ + dice.normal(0, 0.02), dice.normal(0, 0.14))
    own = waves(own, 1.6 * theta + 1.2 * sgn, 1.0)
    pull = step01((spread_t - 0.12) * 1.6) * gather * (1 - 0.5 * crown)
    off = dice.normal(0, 1, 3) * loose * (1, 0.3, 1)
    path = own * (1 - pull) + guide * pull + off * step01(spread_t * 1.6) * (1 - 0.45 * spread_t)
    path = path[:max(int(26 * dice.uniform(0.84, 1.0)), 12)]
    for k in range(1, len(path)):  # le haut ne rentre pas dans le crane, le visage reste degage
        if path[k][1] > EYE[1] - 1.4:
            h_ = path[k][1] - EYE[1]
            if path[k][2] - EYE[2] > -0.45 and h_ < 0.80:
                path[k][0] = sgn * max(abs(path[k][0]), np.interp(-h_, [-v for v in EDGE_H], EDGE_X) - 0.03)
            s_, m_ = surface(path[k])
            gap = (path[k] - s_).dot(m_)
            if gap < 0.02:
                path[k] = path[k] + m_ * (0.02 - gap)
    path = rest_on_body(path)
    out = outward(path)
    roll = dice.normal(0, 0.15)  # chaque ruban est un peu vrille : pas de plaque
    side = np.cross(np.gradient(path, axis=0), out)
    side /= np.linalg.norm(side, axis=1, keepdims=True) + 1e-9
    face_n = out * math.cos(roll) + side * math.sin(roll)
    strand(q, n, 1, width * dice.uniform(0.75, 1.3), swept, 0, int((variant_bias + dice.integers(2)) % 4), 6, 0, (even(path, 20), even(face_n, 20)))


for _ in range(650):
    lay("fond", 0.22, 0.45, 0.05, 0)
for _ in range(1250):
    lay("dessus", 0.14, 0.88, 0.055, int(dice.integers(4)))
for _ in range(380):
    lay("fin", 0.07, 0.55, 0.10, 2)


# Lisiere : des cheveux tres fins plantes juste sur la ligne du front et des tempes, pour que tout parte de la peau.
edge_roots = []
for quad_ in roots:
    for _ in range(6):
        u_, v_ = dice.random(2)
        p_ = (quad_[0] * (1 - u_) + quad_[1] * u_) * (1 - v_) + (quad_[3] * (1 - u_) + quad_[2] * u_) * v_
        if azimuth(p_) < 1.35 and 0.05 < density(p_) < 0.97 and p_[1] > EYE[1] - 0.05:
            edge_roots.append(p_)
print("SOFIA lisiere :", len(edge_roots))
for k_ in range(420):
    q, n = surface(edge_roots[int(dice.integers(len(edge_roots)))])
    if k_ < 120 and density(q) > 0.5:
        continue
    path, sgn, theta = course(q, n, dice.normal(0, 0.06), dice.normal(0.0, 0.015), 0)
    baby = k_ < 120  # petits cheveux de naissance
    path = waves(path, 1.6 * theta + 1.2 * sgn, 1.0)[:7 if baby else int(26 * dice.uniform(0.8, 1.0))]
    for k in range(1, len(path)):
        if path[k][1] > EYE[1] - 1.4:
            s_, m_ = surface(path[k])
            gap = (path[k] - s_).dot(m_)
            if gap < 0.018:
                path[k] = path[k] + m_ * (0.018 - gap)
    if not baby:
        path = rest_on_body(path)
    strand(q, n, 1, (0.035 if baby else 0.085) * dice.uniform(0.7, 1.3), swept, 0, int(dice.integers(4)), 6, 0,
           (even(path, 8 if baby else 18), even(outward(path), 8 if baby else 18)))


def sofia_texture():
    """Quatre rubans de cheveux tres fins, separes, aux bords transparents ; chatain chaud, pointes plus claires."""
    h, w = 1024, 2048
    r = np.random.default_rng(16)
    color, alpha = np.zeros((h, w, 3)), np.zeros((h, w))
    t = np.linspace(0, 1, h)[:, None]  # 0 pointe, 1 racine
    tints = np.array(((0.044, 0.0185, 0.0085), (0.052, 0.0230, 0.0105), (0.064, 0.0295, 0.0135), (0.048, 0.0205, 0.0095)))
    for k in range(4):
        x0, span = k * w // 4, w // 4
        x = (np.arange(span) / span)[None, :]
        order = np.sort(r.random(230))  # du fond vers le dessus
        groups_ = r.uniform(0.12, 0.88, 7)
        for z in order:
            g = groups_[int(r.integers(7))]
            c = g * 0.55 + r.normal(0.5, 0.20) * 0.45
            line = 0.5 + (c - 0.5) * (0.62 + 0.38 * t) + r.normal(0, 0.035) * np.sin(np.pi * t) + r.normal(0, 0.012) * np.sin(6 * t + r.uniform(0, 6))
            half = r.uniform(0.0022, 0.0055) * (0.55 + 0.45 * np.clip(t * 2.5, 0, 1))
            tip = abs(r.normal(0, 0.17))
            body_ = np.clip(1.6 - np.abs(x - line) / half, 0, 1)
            body_ = body_ * np.clip((t - tip) / 0.12, 0, 1) * np.clip((0.925 + r.normal(0, 0.022) - t) / 0.05, 0, 1) * np.clip(np.minimum(x, 1 - x) / 0.03, 0, 1)
            tone = float(np.exp(r.normal(0, 0.60))) * (0.40 + 0.60 * z)
            glow = 1 + 0.55 * (1 - t) + 0.45 * np.exp(-((t - 0.70) / 0.12) ** 2)
            glow = glow * (1 - 0.35 * np.clip((t - 0.80) / 0.18, 0, 1))
            m = body_[..., None]
            color[:, x0:x0 + span] = color[:, x0:x0 + span] * (1 - m) + tints[k] * tone * glow[..., None] * m
            alpha[:, x0:x0 + span] = np.maximum(alpha[:, x0:x0 + span], body_)
    flat = np.repeat(tints, w // 4, 0)[None] * 0.5
    color = np.where(alpha[..., None] > 0.02, color, flat)
    return save_image("cheveux", color, alpha)
