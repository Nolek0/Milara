# Insigne de Giulia, execute par make_perso.py.
coat = parts["costume"]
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
