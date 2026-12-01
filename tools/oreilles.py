# Cheveux autour et derriere l'oreille, ajoutes apres la coiffure (elle ne change pas) : pas de trou de peau nue.
# EARS : nouvelles valeurs de LOW et FULL (ligne de pousse) a partir de l'angle 1.05, voir ANGLES.
EARS = {
    "luca": ([0.16, -0.20, -0.30, -0.14, -0.42, -0.80, -1.02], 0.17, 520),
    "don": ([0.16, -0.20, -0.30, -0.08, -0.36, -0.64, -0.80], 0.26, 620),
    "marco": ([0.12, -0.20, -0.28, -0.12, -0.38, -0.66, -0.82], 0.17, 300),
    "dante": ([0.16, -0.24, -0.36, -0.18, -0.44, -0.74, -0.88], 0.42, 0),
    "enzo": ([0.10, -0.34, -0.42, -0.32, -0.50, -0.80, -0.94], 0.72, 0),
}


def fill_ears():
    global dice, LOW, FULL
    if PERSO not in EARS:
        return
    low_, wide_, number = EARS[PERSO]
    old_dice, dice = dice, np.random.default_rng(77)
    first = len(hv)
    old_low, old_full = list(LOW), list(FULL)
    before = [density(quad.mean(0)) for quad in skull_quads]
    LOW[4:11] = low_
    for k in range(5, 11):
        FULL[k] = min(FULL[k], LOW[k] + wide_)
    spots_ = []
    for quad, was, ids in zip(skull_quads, before, skull_faces):
        if EAR_POINTS[ids].any():
            continue
        m = quad.mean(0)
        a, high = azimuth(m), m[1] - EYE[1]
        if 1.02 < a < 2.75 and high < 0.50 and density(m) > 0.08 and was < 0.90:
            spots_.append(quad)
    size_ = np.array([np.linalg.norm(np.cross(q[2] - q[0], q[3] - q[1])) for q in spots_]) if spots_ else np.array([])
    ear_xyz = body_t[:len(EAR_POINTS)][EAR_POINTS]
    for _ in range(number if spots_ else 0):
        quad = spots_[int(dice.choice(len(spots_), p=size_ / size_.sum()))]
        u, v = dice.random(2)
        q, n = surface((quad[0] * (1 - u) + quad[1] * u) * (1 - v) + (quad[3] * (1 - u) + quad[2] * u) * v)
        d_ = density(q)
        if np.linalg.norm(ear_xyz - q, axis=1).min() < {"luca": 0.042, "don": 0.045}.get(PERSO, 0.085):
            continue
        if dice.random() > 0.20 + d_:
            continue
        behind = float(np.clip((azimuth(q) - 1.6) / 0.4, 0, 1))
        front_ = azimuth(q) < 1.62
        if front_ and q[1] < EYE[1] - 0.10:
            continue
        if PERSO == "marco":
            if front_ and q[1] < EYE[1] + 0.08:
                continue
            if q[1] < EYE[1] - 0.50 and azimuth(q) < 2.25:
                continue
            coil(q, n, (0.13 + 0.09 * d_) * dice.uniform(0.8, 1.2), 0.026 + 0.012 * d_, 1.3, 0.058, 2)
            continue
        near_ear = 1.15 < azimuth(q) < 2.0 and q[1] < EYE[1] + 0.34
        long_ = ((0.85 if PERSO == "don" else 0.45) if near_ear else 1.0) * {"luca": 0.16 + 0.26 * behind, "don": 0.13 + 0.12 * behind}[PERSO] * (0.55 + 0.45 * d_) * dice.uniform(0.8, 1.2)
        strand(q, n, long_, (0.040 if PERSO == "don" and near_ear else 0.062) * dice.uniform(0.6, 1.25) * (0.6 + 0.4 * d_), nape_way, 0.03, int(dice.integers(4)), 5, 0.02 + 0.03 * d_)
    print("OREILLES", PERSO, len(spots_), "faces,", (len(hv) - first) // 2, "points")
    dice = old_dice


def nape_way(p, t):
    """Devant l'oreille : vers l'arriere et le bas ; derriere : vers le bas et la nuque."""
    a = azimuth(p)
    if a < 1.50 and p[1] < EYE[1] + 0.20:  # patte
        d = np.array([0.0, -1.0, -0.05])
    elif a < 1.95:  # au-dessus de l'oreille : vers l'arriere
        d = np.array([0.0, -0.18, -1.0])
    else:
        d = np.array([-0.12 * np.sign(p[0]), -0.80, -0.62])
    d[0] += 0.10 * flow_noise(p, 0.0)
    return d / np.linalg.norm(d)


skull_quads = [body_t[f] for f in skull_faces]
