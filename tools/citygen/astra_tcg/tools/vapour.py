"""Flue-space advection with a noisy expanding jet inside a closed volume mesh."""


def plume(x, y, z, height, bore, seed, fog=False):
    # Generate only the domain. There is no surface shader or camera-facing geometry.
    if not in_frame(x, y, z, height * 2):
        return
    m = D.materials.new("Water vapour")
    m.use_nodes = True
    t = m.node_tree
    outnode = t.nodes.get("Material Output")
    for lk in list(outnode.inputs[0].links):
        t.links.remove(lk)

    def op(kind, a, b, clamp=False):
        n = node(t, "Math")
        n.operation = kind
        for idx, pin in enumerate((a, b)):
            if isinstance(pin, (float, int)):
                value(n, idx, pin)
            else:
                link(t, pin, n.inputs[idx])
        n.use_clamp = clamp
        return n.outputs[0]

    def mul(a, b):
        return op("MULTIPLY", a, b)

    def add(a, b):
        return op("ADD", a, b)

    def diff(a, b):
        return op("SUBTRACT", a, b)

    def div(a, b):
        return op("DIVIDE", a, b)

    local = node(t, "TexCoord").outputs["Object"]
    normalized = node(t, "VectorMath")
    normalized.operation = "MULTIPLY_ADD"
    link(t, local, normalized.inputs[0])
    value(normalized, 1, (1 / (height * 2.4), 1 / (height * 1.7), 1 / height))
    value(normalized, 2, (0.83 / 2.4, 0.5, 0))
    coord = normalized.outputs[0]
    split = node(t, "SeparateXYZ")
    link(t, coord, split.inputs[0])
    u, v, w = split.outputs
    # Crosswind builds as the jet entrains ambient air. Drift and width are
    # evaluated in plume-height units, so any flue scale preserves the exit.
    drift = 0.94 if not fog else 0.56
    width = add(bore / height, mul(w, 0.32 if not fog else 0.46))
    entrain = op("MULTIPLY", w, 5, True)
    x0 = diff(diff(mul(u, 2.4), 0.83), mul(drift, op("POWER", w, 1.42)))
    y0 = diff(mul(v, 1.7), 0.85)
    warp = node(t, "TexNoise")
    warp.noise_dimensions = "4D"
    for key, val in [("Scale", 9.6), ("Detail", 3.0), ("Roughness", 0.63), ("W", float(seed))]:
        value(warp, key, val)
    link(t, coord, warp.inputs[0])
    sep = node(t, "SeparateColor")
    link(t, warp.outputs[1], sep.inputs[0])

    def perturb(d, k):
        return add(d, mul(mul(width, entrain), mul(2.5, diff(sep.outputs[k], 0.5))))

    dx = perturb(x0, 0)
    dy = perturb(y0, 1)
    dist = op("SQRT", add(mul(dx, dx), mul(dy, dy)), 0)
    fall = op("SUBTRACT", 1, div(dist, width), True)
    texture = op("MULTIPLY", diff(warp.outputs[0], 0.32), 4.0, True)
    texture = add(diff(1, entrain), mul(texture, entrain))
    fade = op("POWER", diff(1, w), 1.9)
    density = mul(mul(mul(fall, texture), fade), 0.093 if fog else add(0.415, mul(0.57, diff(1, entrain))))
    vol = node(t, "VolumePrincipled")
    value(vol, "Color", (0.48, 0.51, 0.54, 1) if fog else (0.4, 0.44, 0.5, 1))
    value(vol, "Anisotropy", 0.17)
    link(t, density, vol.inputs["Density"])
    # Airlight in shadow under the sunset cloud bank.
    value(vol, "Emission Color", (0.37, 0.48, 0.72, 1) if night else (0.8, 0.81, 0.85, 1))
    link(t, mul(density, 0.079 if night else 0.31 if dusk else 0.39), vol.inputs["Emission Strength"])
    link(t, vol.outputs[0], outnode.inputs["Volume"])
    domain = D.meshes.new("Flue volume")
    # A tapered, swept integration boundary outside the noisy envelope.
    vertices = []
    faces = []
    N = 24
    for level in range(13):
        t = level / 12
        r = (bore + height * t * (0.46 if fog else 0.32)) * 1.65
        vertices.extend(
            [
                (height * drift * t**1.42 + r * cos(i * tau / N), r * sin(i * tau / N), height * t)
                for i in range(N)
            ]
        )
        if level:
            for i in range(N):
                a = (level - 1) * N + i
                b = (level - 1) * N + (i + 1) % N
                faces.append((a, b, b + N, a + N))
    faces.extend([tuple(reversed(range(N))), tuple(range(N * 12, N * 13))])
    domain.from_pydata(vertices, [], faces)
    domain.materials.append(m)
    ob = D.objects.new("Mist" if fog else "Exhaust", domain)
    C.link(ob)
    ob.location = (x, y, z)
    ob.rotation_euler.z = radians(-15)
    ob.visible_shadow = False
