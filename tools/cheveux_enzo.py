# Coiffure d'Enzo, executee par make_perso.py : court et texture sur le dessus, cotes en degrade (la coque peinte).
def crop(p, t):
    """Cheveux courts releves vers l'avant et le haut, en petits epis."""
    side, ahead = p[0] - CENTRE[0], p[2] - CENTRE[2]
    d = np.array([0.35 * side + 0.60 * flow_noise(p, 2.0), 0.30, 0.75 + 0.2 * ahead])
    if azimuth(p) > 2.0:
        d = np.array([0.1 * side + 0.3 * flow_noise(p, 5.0), -0.9, -0.15])
    d = d / np.linalg.norm(d) + JITTER
    return d / np.linalg.norm(d)


JITTER = np.zeros(3)
for layer_, number, width_ in (("fond", 900, 0.07), ("dessus", 2100, 0.036), ("fin", 700, 0.020)):
    for _ in range(number):
        q, n = pick_root()
        high_ = q[1] - EYE[1]
        full = float(np.clip((density(q) - 0.80) / 0.20, 0, 1))
        top_ = float(np.clip((high_ - 0.45) / 0.40, 0, 1))
        if full <= 0 or dice.random() > 0.15 + 0.85 * full:
            continue
        front_ = float(np.clip((0.75 - azimuth(q)) / 0.6, 0, 1)) * top_
        long_ = (0.09 + 0.20 * top_ + 0.10 * front_) * (0.5 + 0.5 * full) * dice.uniform(0.75, 1.2)
        if layer_ == "fond":
            long_ *= 0.75
        JITTER = dice.normal(0, 0.20, 3)
        strand(q, n, long_, width_ * dice.uniform(0.7, 1.25), crop, (0.18 + 0.75 * top_ + 0.35 * front_) * dice.uniform(0.7, 1.2),
               int(dice.integers(4)), 4, 0.02 + 0.07 * top_ + 0.05 * front_)
