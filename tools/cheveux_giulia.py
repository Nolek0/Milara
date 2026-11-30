# Coiffure de Giulia Sarti, executee par make_perso.py : cheveux tires en chignon bas, quelques meches folles.
def moust(p, t):  # style sans os de cheveux : tout suit la tete
    return np.array([0.0, -1.0, 0.0])


BUN = surface(EYE + np.array([0, -0.05, -3.0]))
BUN = BUN[0] + BUN[1] * 0.20  # centre du chignon


def pull(q, n, lift, spread):
    """Une meche tiree de la racine au chignon, plaquee sur le crane."""
    goal = BUN + np.array([dice.normal(0, 0.10), dice.normal(0, 0.10), 0.06])
    side = q[0] - CENTRE[0]
    path = [q + n * 0.004]
    for t in np.linspace(0, 1, 13)[1:]:
        bow = math.sin(math.pi * t)
        p = q * (1 - t) + goal * t
        p = p + np.array([np.sign(side) * 0.20 * bow * min(abs(side), 0.6), 0.16 * bow * (q[1] > EYE[1] + 0.35) + 0.05 * bow * spread, 0])
        s_, m_ = surface(p)
        if t < 0.90:
            p = s_ + m_ * (0.012 + lift * bow ** 0.6)
        path.append(p)
    path = np.array(path)
    for _ in range(3):
        path[1:-1] = path[:-2] * 0.25 + path[1:-1] * 0.5 + path[2:] * 0.25
    for k in range(1, len(path) - 2):
        s_, m_ = surface(path[k])
        gap = (path[k] - s_).dot(m_)
        if gap < 0.012:
            path[k] = path[k] + m_ * (0.012 - gap)
    back_ = path[0] - path[1]  # la racine part un peu devant, sous la peau : aucun vide sur la ligne du front
    path[0] = path[0] + back_ / np.linalg.norm(back_) * (0.035 if 1.2 < azimuth(q) < 2.4 and q[1] < EYE[1] + 0.35 else 0.02 + 0.10 * density(q)) - n * 0.012
    return path


def normals_of(path):
    return np.array([surface(p)[1] for p in path])


for layer_, number, width_ in (("fond", 420, 0.13), ("dessus", 900, 0.085), ("fin", 330, 0.035)):
    for _ in range(number):
        q, n = pick_root()
        lift_ = {"fond": dice.uniform(0.01, 0.04), "dessus": dice.uniform(0.03, 0.085), "fin": dice.uniform(0.07, 0.115)}[layer_]
        path = pull(q, n, lift_ * (0.6 + 0.5 * np.clip((q[1] - EYE[1]) / 0.8, 0, 1)), dice.normal(0, 0.6))
        strand(q, n, 1, width_ * dice.uniform(0.75, 1.25), moust, 0, int(dice.integers(4)), 6, 0, (path, normals_of(path)))
# lisiere : des cheveux fins plantes tout au bord du front, des tempes et de la nuque
border = [q_ for q_ in roots if density(q_.mean(0)) < 0.85]
for _ in range(900):
    quad_ = border[int(dice.integers(len(border)))]
    u_, v_ = dice.random(2)
    q, n = surface((quad_[0] * (1 - u_) + quad_[1] * u_) * (1 - v_) + (quad_[3] * (1 - u_) + quad_[2] * u_) * v_)
    if density(q) < 0.15 or dice.random() > 0.25 + density(q):
        continue
    path = pull(q, n, dice.uniform(0.02, 0.07), dice.normal(0, 0.4))
    strand(q, n, 1, (0.030 + 0.030 * density(q)) * dice.uniform(0.6, 1.2), moust, 0, int(dice.integers(4)), 6, 0, (path, normals_of(path)))
# au-dessus et derriere l'oreille : bien garni, jusqu'au bord
around = [q_ for q_ in roots if 1.15 < azimuth(q_.mean(0)) < 2.75 and q_.mean(0)[1] < EYE[1] + 0.55]
print("GIULIA autour de l'oreille :", len(around), "faces")
for k_ in range(1100):
    quad_ = around[int(dice.integers(len(around)))]
    u_, v_ = dice.random(2)
    q, n = surface((quad_[0] * (1 - u_) + quad_[1] * u_) * (1 - v_) + (quad_[3] * (1 - u_) + quad_[2] * u_) * v_)
    if density(q) < 0.10:
        continue
    path = pull(q, n, dice.uniform(0.015, 0.060), dice.normal(0, 0.5))
    strand(q, n, 1, (0.100 if k_ < 350 else 0.060) * dice.uniform(0.6, 1.25) * (0.6 + 0.4 * density(q)), moust, 0, int(dice.integers(4)), 6, 0, (path, normals_of(path)))
# le chignon : des meches enroulees en pelote
for k in range(340):
    tilt, start_, size = dice.normal(0, 0.55), dice.uniform(0, 6.28), dice.uniform(0.08, 0.275)
    ax1 = np.array([math.cos(tilt), math.sin(tilt) * 0.6, 0.35 * dice.normal()])
    ax1 /= np.linalg.norm(ax1)
    ax2 = np.cross(ax1, [0.2 * dice.normal(), 0.1 * dice.normal(), 1.0])
    ax2 /= np.linalg.norm(ax2)
    up_ = np.cross(ax1, ax2)
    ang = start_ + np.linspace(0, dice.uniform(1.8, 4.0), 14)
    wob = 0.10 * np.sin(ang * 2 + start_)
    off = dice.uniform(-0.55, 0.55)
    ringr = size * math.sqrt(max(1 - off * off, 0.3))
    path = BUN + np.outer(np.cos(ang) * ringr * 1.12, ax1) + np.outer(np.sin(ang) * ringr, ax2) + np.outer(size * off * 0.75 + wob * size, up_)
    out_ = path - BUN
    out_ /= np.linalg.norm(out_, axis=1, keepdims=True)
    strand(path[0], out_[0], 1, 0.085 * dice.uniform(0.6, 1.2), moust, 0, int(dice.integers(4)), 6, 0, (path, out_))
# meches folles : tempes, nuque et petits cheveux
temple_ = [q_ for q_ in roots if 0.80 < azimuth(q_.mean(0)) < 1.15 and 0.2 < density(q_.mean(0)) < 0.98]
for side_, count_, drop_ in ((1, 10, 0.95), (-1, 8, 0.72)):
    mine = [q_ for q_ in temple_ if q_.mean(0)[0] * side_ > 0]
    start_q, start_n = surface(mine[int(len(mine) / 2)].mean(0))
    for _ in range(count_):
        q, n = surface(start_q + dice.normal(0, 0.045, 3))
        own_ = drop_ * dice.uniform(0.8, 1.05)
        pts = [q - n * 0.015 + np.array([0, 0.10, -0.04]), q + n * 0.025]
        for t in (0.18, 0.38, 0.60, 0.80, 1.0):
            base_ = q + np.array([side_ * (0.05 * math.sin(t * 3.0) + 0.03 * t), -own_ * t, 0.10 * math.sin(t * 2.2)])
            s_, m_ = surface(base_)
            gap = (base_ - s_).dot(m_)
            pts.append(base_ + m_ * max(0.02 + 0.04 * t - gap, 0))
        path = curve([np.array(p) for p in pts], 16)
        strand(q, n, 1, 0.026 * dice.uniform(0.6, 1.3), moust, 0, int(dice.integers(4)), 6, 0, (path, normals_of(path)))
for _ in range(70):
    q, n = pick_root()
    if density(q) > 0.75:
        continue
    d = np.array([dice.normal(0, 0.4), -0.8 if azimuth(q) > 1.9 else 0.2, -0.5]) + dice.normal(0, 0.25, 3)
    d = d - n * d.dot(n) * 0.7
    d /= np.linalg.norm(d)
    long_ = dice.uniform(0.10, 0.22)
    path = np.array([q + d * long_ * t + n * (0.03 * math.sin(t * 2.5) + 0.01) for t in np.linspace(0, 1, 6)])
    strand(q, n, 1, 0.022, moust, 0, int(dice.integers(4)), 6, 0, (path, np.array([n] * 6)))
