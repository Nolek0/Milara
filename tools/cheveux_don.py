# Moustache du Don Aurelio, executee par make_perso.py apres la coiffure : poils courts, peignes vers les coins de la bouche.
def moust(p, t):
    return np.array([0.0, -1.0, 0.0])


NOSE_Y, LIP_Y = 0.575, 0.715  # sous le nez, bord de la levre, sous la ligne des yeux


def face_at(x, y):
    hit, n_, _, _ = tree.ray_cast(Vector((x, EYE[1] - y, EYE[2] + 4)), Vector((0, 0, -1)))
    n_ = np.array(n_)
    return np.array(hit), n_ if n_[2] > 0 else -n_


MOUSTACHE_AT = len(hv)  # chaque poil (12 points) suit sa racine quand la bouche bouge
for layer_, number in (("fond", 260), ("dessus", 330), ("fin", 150)):
    for _ in range(number):
        x_ = dice.uniform(-0.28, 0.28)
        far_ = abs(x_) / 0.28
        high_ = NOSE_Y - 0.01 + (LIP_Y - NOSE_Y - 0.035) * dice.uniform(0.15 + 0.35 * far_, 1.0) + 0.05 * far_ ** 2
        q, n = face_at(x_, high_)
        out_ = math.copysign(0.25 + 0.95 * far_, x_) + dice.normal(0, 0.28)
        d_ = np.array([out_, -0.75, 0.05])
        d_ /= np.linalg.norm(d_)
        size_ = {"fond": 0.062, "dessus": 0.076, "fin": 0.080}[layer_] * dice.uniform(0.6, 1.35) * (1 - 0.30 * far_)
        pts_ = []
        for t_ in (0, 0.35, 0.7, 1.0):
            p_ = q + d_ * size_ * t_
            s_, m_ = face_at(p_[0], EYE[1] - p_[1])
            pts_.append(s_ + m_ * (0.004 + {"fond": 0.008, "dessus": 0.018, "fin": 0.026}[layer_] * math.sin(math.pi * min(0.15 + 0.8 * t_, 1))))
        path = curve(pts_, 6)
        strand(q, n, 1, (0.016 if layer_ == "fin" else 0.032) * dice.uniform(0.7, 1.3), moust, 0, int(dice.integers(4)), 5, 0, (path, np.array([n] * 6)))
