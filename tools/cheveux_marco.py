# Coiffure de Marco, executee par make_perso.py : boucles brunes epaisses, quelques-unes sur le front, cotes plus courts.
def fall_way(q):
    """Vers ou retombe une boucle."""
    side, ahead, a = q[0] - CENTRE[0], q[2] - CENTRE[2], azimuth(q)
    if a < 0.9 and q[1] - EYE[1] > 0.45:
        d = np.array([0.30 * side + 0.35 * flow_noise(q, 1.0), -0.80, 0.45])
    elif a > 2.0:
        d = np.array([0.25 * side, -0.85, -0.35])
    else:
        d = np.array([0.55 * np.sign(side), -0.75, 0.10])
    d = d + dice.normal(0, 0.25, 3)
    return d / np.linalg.norm(d)


def coil(q, n, length, radius, turns, width, ribbons):
    """Un ressort de cheveux : monte du crane, puis retombe en tournant sur lui-meme."""
    way = fall_way(q)
    p0, p1, p2 = q + n * 0.01, q + n * length * 0.50 + way * length * 0.15, q + n * length * 0.26 + way * length * 0.90
    t = np.linspace(0, 1, 17)[:, None]
    line = p0 * (1 - t) ** 2 + p1 * 2 * t * (1 - t) + p2 * t ** 2
    along = np.gradient(line, axis=0)
    along /= np.linalg.norm(along, axis=1, keepdims=True)
    e1 = np.cross(along, n)
    e1 /= np.linalg.norm(e1, axis=1, keepdims=True) + 1e-9
    e2 = np.cross(along, e1)
    start_, hand = dice.uniform(0, 6.28), 1 if dice.random() < 0.5 else -1
    size = radius * np.clip(t * 4, 0, 1) * (1 - 0.35 * t)
    variant = int(dice.integers(4))
    for k in range(ribbons):
        angle = start_ + hand * turns * 2 * math.pi * t + (k - (ribbons - 1) / 2) * 0.55 + dice.normal(0, 0.10)
        wobble = size * dice.uniform(0.85, 1.15)
        path = line + (e1 * np.cos(angle) + e2 * np.sin(angle)) * wobble
        outer = (path - line) / (np.linalg.norm(path - line, axis=1, keepdims=True) + 1e-6)
        for i in range(1, len(path)):
            s_, m_ = surface(path[i])
            gap = (path[i] - s_).dot(m_)
            if gap < 0.02:
                path[i] = path[i] + m_ * (0.02 - gap)
        strand(q, n, 1, width * dice.uniform(0.8, 1.25), swept, 0, (variant + (k % 2)) % 4, 6, 0, (path, outer * 0.75 + n * 0.5))


for layer_, number in (("fond", 520), ("dessus", 520), ("fin", 140)):
    for _ in range(number):
        q, n = pick_root()
        high_, a_ = q[1] - EYE[1], azimuth(q)
        top_ = float(np.clip((high_ - 0.30) / 0.45, 0, 1))
        front_ = float(np.clip((0.95 - a_) / 0.6, 0, 1)) * top_
        size_ = (0.19 + 0.22 * top_ + 0.10 * front_) * dice.uniform(0.8, 1.2)
        if layer_ == "fond":
            coil(q, n, size_ * 0.65, 0.030 + 0.020 * top_, 1.2 + 0.8 * top_, 0.075, 2)
        elif layer_ == "dessus":
            coil(q, n, size_, 0.038 + 0.024 * top_, 1.5 + 0.8 * top_, 0.062, 3)
        else:
            coil(q, n, size_ * 1.12, 0.040 + 0.030 * top_, 1.4 + 1.2 * top_, 0.026, 1)
