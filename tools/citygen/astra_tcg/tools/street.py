import subprocess

paper = mat("Amber paper", "ff953f", 0.55, 0, 2.63)
jade = mat("Jade enamel", "58eaaf", 0.39, 0.1, 2.25)
coral = mat("Ember enamel", "fa562e", 0.42, 0.08, 2.45)


def palm(x, y):
    for n, z, a in [("Pit", 0, 0), ("Trunk", 0.12, 0), ("Palm", 3.77, 0), ("Palm", 4.83, 90)]:
        kit("UR_" + n, x, y, z, a)


def lantern(x, y, z, r=0.19, col=paper):
    for i in range(9):
        r1 = r * sqrt(1 - (i / 5 - 0.9) ** 2)
        r2 = r * sqrt(1 - (i / 5 - 0.7) ** 2)
        cyl(x, y, z + (i - 4.5) * r * 0.28, r1, r * 0.28, col, 24, r2)
        cyl(x, y, z + (i - 4.5) * r * 0.28, r1 + 0.009, 0.014, gold if i else dark, 16)
    for s in [-1, 1]:
        cyl(x, y, z + s * r * 1.27 - 0.032, r * 0.55, 0.064, dark, 16)


def span(x, y, a, d, z, drop, bands=False):
    def point(u):
        return (*place(x, y, a, (u - 0.5) * d, 0), z - 4 * u * (1 - u) * drop)

    for j in range(24):
        beam(point(j / 24), point((j + 1) / 24), 0.018 if bands else 0.027, dark)
    if bands:
        for j in range(10):
            if rnd() < 0.45:
                continue
            X, Y, Z = point(0.05 + j / 10)
            L = 0.17 + 0.62 * rnd()
            beam((X, Y, Z), (X, Y, Z - L), 0.012, dark)
            lantern(X, Y, Z - L - 0.21, 0.18, pick([paper, paper, glow, paper, coral]))


def rain():
    # Wind from the sea, visible in the sign and lamp spill.
    mistcoat = mat("Rain", "c9dbdf", 0.21, 0.37, 0.12)
    for i in range(5500):
        dist = 1 + rnd() * 37
        X = eye.x + dist * (look.x + (rnd() - 0.5) * 1.57)
        Y = eye.y + dist * (look.y + (rnd() - 0.5) * 1.57)
        Z = 0.02 + rnd() * min(13, dist * 0.62)
        L = 0.028 + rnd() * 0.105
        if not market and X < 1836:
            continue
        geom(
            [(X, Y, Z), (X + L * 0.16, Y, Z + L), (X + L * 0.16 + 0.001 + dist * 0.00013, Y, Z + L)],
            [(0, 1, 2)],
            mistcoat,
        )
    for i in range(280):
        dist = 2 + rnd() * 12
        X = eye.x + dist * (look.x + (rnd() - 0.5) * 1.18)
        Y = eye.y + dist * (look.y + (rnd() - 0.5) * 0.6)
        r = 0.023 + rnd() * 0.13
        for k in range(2):
            n = 18
            geom(
                [
                    (X + cos(tau * j / n) * R, Y + sin(tau * j / n) * R, H)
                    for R, H in [(r, 0.003), (r + 0.005, 0.006)]
                    for j in range(n)
                ],
                [(j, (j + 1) % n, n + (j + 1) % n, n + j) for j in range(n)],
                steel,
            )
            r *= 0.68


def post(x, y, a):
    for name, o, z in [("LampPost", 0, 0), ("Arm", -0.71, 5.1), ("Lamp", -1.23, 4.94)]:
        X, Y = place(x, y, a, 0, o)
        kit("UR_" + name, X, Y, z, a)
    block(X, Y, 4.931, 0.3, 0.45, 0.02, white, a)
    lamp("POINT", (X, Y, 4.73), 95, (1, 0.68, 0.32))


fruit = [mat("Goods", k, 0.3) for k in ["dd4623", "db9a2e", "688432", "913518", "bcd765"]]
herb = mat("Herb", "688234", 0.61)
brass = mat("Worn copper", "b98156", 0.34, 0.78)
enamel = mat("Enamel", "97b7ac", 0.22, 0.32)
for ix in fruit + [brass]:
    t = mats[ix].node_tree
    b = t.nodes.get("Principled BSDF")
    bump(t, b, noise(t, 280), 0.22, 0.0009)


def turned(x, y, base, profile, m, n=32, flute=0):
    def point(z, r, i):
        a = i * tau / n
        rad = r * (1 + flute * cos(a * 6))
        return x + cos(a) * rad, y + sin(a) * rad, z + base

    geom(
        [point(z, r, i) for z, r in profile for i in range(n)],
        [
            (j * n + i, j * n + (i + 1) % n, (j + 1) * n + (i + 1) % n, (j + 1) * n + i)
            for j in range(len(profile) - 1)
            for i in range(n)
        ],
        m,
    )


def steam(x, y, z):
    m = D.materials.get("Steam")
    if m is None:
        m = D.materials.new("Steam")
        m.use_nodes = True
        t = m.node_tree
        outmat = t.nodes.get("Material Output")
        t.nodes.remove(t.nodes.get("Principled BSDF"))
        density = node(t, "TexNoise")
        value(density, "Scale", 3.3)
        value(density, "Detail", 5)
        value(density, "Roughness", 0.67)
        value(density, "Distortion", 0.53)
        tex = node(t, "TexCoord").outputs["Generated"]
        link(t, tex, density.inputs[0])
        dist = node(t, "VectorMath")
        dist.operation = "DISTANCE"
        value(dist, 1, (0.5, 0.5, 0.5))
        link(t, tex, dist.inputs[0])
        field = mathnode(t, "MULTIPLY", dist.outputs["Value"], -2.15)
        field = mathnode(t, "ADD", field, 1)
        field.node.use_clamp = True
        swirl = mathnode(t, "SUBTRACT", density.outputs[0], 0.4)
        swirl.node.use_clamp = True
        product = node(t, "Math")
        product.operation = "MULTIPLY"
        link(t, swirl, product.inputs[0])
        link(t, field, product.inputs[1])
        # Integrate a softly backlit plume. No pinpoint specular light in the steam.
        vapor = node(t, "VolumePrincipled")
        value(vapor, "Density", 0)
        value(vapor, "Emission Color", (0.93, 0.74, 0.52, 1))
        link(t, mathnode(t, "MULTIPLY", product.outputs[0], 3.9), vapor.inputs["Emission Strength"])
        link(t, vapor.outputs[0], outmat.inputs["Volume"])
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2, radius=1, location=(x, y, z + 0.49))
    o = bpy.context.object
    o.scale = (0.36, 0.31, 0.67)
    o.rotation_euler.y = 0.14
    o.data.materials.append(m)


def stall(x, y, a):
    def P(u, v):
        return place(x, y, a, u, v)

    kit("UR_Counter", x, y, 0, a)
    for s in [-1, 1]:
        for t in [-1, 1]:
            kit("UR_Tent", *P(1.34 * s, 0.615 * t), 0.92, a)
    kit("UR_Fly", x, y, 2.3, a)
    if shot != "stall":
        for s in [-1, 1]:
            L = 0.14 + 0.12 * abs(sin(y * s))
            beam((*P(s * 0.73, 0.16), 2.33), (*P(s * 0.73, 0.16), 2.13), 0.011, dark)
            cyl(*P(s * 0.73, 0.16), 2.06, L, 0.07, steel, 20, 0.07)
            cyl(*P(s * 0.73, 0.16), 2.03, L * 0.68, 0.03, white, 20)
        lamp("POINT", (*P(0.58, 0.18), 1.94), 62, (1, 0.7, 0.47), 0.18)
        if abs(sin(y * 31)) > 0.52:
            X, Y = P(1.11, -0.99)
            cyl(X, Y, 0.026, 0.132, 0.45, rust, 16, 0.163)
            cyl(X, Y, 0.476, 0.211, 0.048, brass, 24)
            for k in [-1, 1]:
                cyl(*P(1.11 + 0.16 * k, -0.99), 0.02, 0.025, 0.46, steel, 8)

    kit("UR_Crates", *P(1.67, 0.27), 0, a)
    kit("UR_Lantern", *P(0.85, -0.52), 1.99, a)
    beam((*P(-0.95, -0.58), 2.23), (*P(-0.95, -0.58), 2.37), 0.008, dark)
    lantern(*P(-0.95, -0.58), 2.02, 0.16)
    lamp("POINT", (*P(-0.9, -0.68), 1.8), 47, (1, 0.49, 0.21), 0.23)
    near = hypot(x - eye.x, y - eye.y) < 7
    if near:
        beam((*P(-1.33, 0.59), 2.04), (*P(1.33, 0.59), 2.04), 0.016, brass, 16)
        for k in range(7):
            u = 0.81 + 0.073 * k
            beam((*P(u, 0.59), 2.04), (*P(u, 0.59), 1.71 + 0.025 * (k % 2)), 0.007, steel, 12)
            end = 1.71 + 0.025 * (k % 2)
            beam((*P(u, 0.59), end), (*P(u, 0.59), end - 0.11), 0.014, brass, 16)
            beam((*P(u, 0.58), end - 0.11), (*P(u, 0.603), end - 0.11), 0.035, steel, 24)
        for k in range(3):
            for j in range(5):
                turned(
                    *P(0.1 + 0.21 * k, 0.53),
                    0.921 + 0.032 * j,
                    [
                        (0, 0.001),
                        (0, 0.056),
                        (0.015, 0.061),
                        (0.065, 0.089),
                        (0.072, 0.093),
                        (0.077, 0.093),
                        (0.077, 0.087),
                        (0.064, 0.082),
                        (0.009, 0.052),
                        (0.009, 0.001),
                    ],
                    enamel
                )
        lamp(
            "POINT",
            (
                *P(
                    0.5,
                    0.38,
                ),
                1.98,
            ),
            18,
            (1, 0.64, 0.38),
            0.32,
        )
    kit("TC_Catch", *P(-0.68, 0), 0.92, a)
    kit("TC_Produce", *P(0.33, 0), 0.92, a)
    kit("TC_Stockpot", *P(1.05, 0), 0.92, a)
    if near and square:
        steam(*P(1.05, 0), 1.32)


def pave(x, y, a, w, d):
    block(x, y, -0.18, w + 9, d + 130, 0.17, plaza, a)
    # Rain catches the honed edge of the dressed stone. Seams stay below grade.
    for i in range(-15, 16):
        for j in range(-15, 16):
            X, Y = place(eye.x, eye.y, a, i, j)
            if (X - eye.x) * look.x + (Y - eye.y) * look.y < -0.7:
                continue
            if market and abs(i) > 7:
                continue
            if abs(i) % 2 == 0:
                block(X, Y, -0.0105, 0.011, 1.01, 0.002, dark, a)
            block(*place(X, Y, a, 0.5, 0.5), -0.0105, 1, 0.009, 0.002, dark, a)
    if market:
        for v in range(-69, 68):
            for u in [-2.42, 2.42]:
                kit("UR_Inlet" if v % 8 == 0 else "UR_Channel", *place(x, y, a, u, v), -0.175, a + 90)


# ASSEMBLE
if market:
    shutter = mat("Brushed and oxidised shutter", "665e56", 0.57, 0.57, texture="Trim")
    p = lots["C4.HA.L15.p0"]
    x, y, a = p["x"], p["y"], p["yaw"]

    def P(u, v):
        return place(x, y, a, u, v)

    pave(x, y, a, 14, 104)
    for sign in (-1, 1):
        lamp("POINT", (*P(2.9 * sign, -51), 3.3), 430, (0.42, 0.65, 1), 1.3)
    for s in [-1, 1]:
        for j in range(-48, 32, 8):
            # Side ties at the first drip line, clear of the hanging blades.
            X, Y = P(3.59 * s, j + 0.82)
            beam((X, Y, 3.15), (X, Y, 2.39), 0.012, steel)
            lantern(X, Y, 2.19, 0.195, paper if j % 16 else glow)
            lamp("POINT", (X, Y, 1.88), 36, (1, 0.37, 0.12), 0.21)
        block(*P(13 * s, 0), 0, 8, 104, 23, walls[2 if s > 0 else 4], a)
        for j in range(-50, 51, 4):
            if j > 41:
                continue
            if j + 15 > 7 if shot != "C4_street" else j > 30:
                continue
            if shot == "stall" and abs(j + 18) > 8:
                continue
            for k in range(3):
                z = 2.9 + 3 * k
                if rnd() < 0.63:
                    kit("UR_Balcony", *P(s * 5.98, j), z, a - 90 * s)
                    kit("UR_Rail", *P(s * 5.49, j), z + 0.18, a - 90 * s)
                    if rnd() < 0.7:
                        kit("UR_Laundry", *P(s * 5.9, j), z + 0.18, a - 90 * s)
                if rnd() < 0.86:
                    kit("UR_AC", *P(s * 6.09, j + 1), z + 1.68, a - 90 * s)
                if rnd() < 0.33:
                    kit("UR_Weed", *P(s * 5.57, j), z - 0.75, a - 90 * s)
                for off in (0, 0.15):
                    beam((*P(6.15 * s, j - 2), z + off), (*P(6.15 * s, j + 2), z + off), 0.048, steel)
            for k in range(4):
                kit("UR_Pipe", *P(s * 6.06, j + 1.62), k * 2.8, a - 90 * s)

            if (j + (4 if s == 1 else 0)) % 12 == 2:
                X, Y = P(4.16 * s, j + 0.5)
                col = pick([paper, coral, jade])
                col = jade if s == -1 and j >= -26 else col
                rise = 0.47 * sin(j * 1.3 + s)
                kit("CT_P_BladeSign", X, Y, 3.25 + rise, a - 90 * s)
                for h in [3.46 + rise, 6.04 + rise]:
                    beam((*P(4.58 * s, j + 0.5), h), (*P(6.4 * s, j + 0.5), h), 0.044, brass, 12)
                lamp("POINT", (X, Y, 4), 36, (1, 0.31, 0.06) if col != jade else (0.12, 0.85, 1))
            if j % 8 == 2:
                kit("UR_Laundry", *P(s * 5.56, j), 6.29, a - 90 * s)
                kit("UR_AC", *P(s * 6, j + 2), 6.3, a - 90 * s)
    for key, (u, v, z, k, f) in p["lights"].items():
        if ".string" in key and (v < 31 if shot == "C4_street" else v < -7):

            lamp("POINT", (*P(0, v), z - 0.82), 97, (1, 0.48, 0.18), 0.55)
            for i in range(1 + int(rnd() * 4)):
                span(*P(0, v + 2 * rnd()), a + rnd() * 46 - 23, 14, 6.4 + rnd() * 4, 0.54 + 1.27 * rnd())
    if shot != "stall":
        for j in range(-48, 41, 6):
            for side in [-1, 1]:
                if rnd() < 0.41:
                    continue
                X, Y = P(5.28 * side, j)
                lamp("POINT", (X, Y, 2.76), 88, (1, 0.38, 0.15) if side > 0 else (0.38, 0.71, 1), 0.42)
                for u in range(3):
                    kit("UR_Weed", *P(5.64 * side, j + u * 0.47), 2.31 + 0.58 * rnd(), a - 90 * side)
                if rnd() < 0.6:
                    kit("UR_Pots", *P(4.92 * side, j), 0, a)
        for side in [-1, 1]:
            for j in range(-48, 39, 3):
                X, Y = P(5.76 * side, j)
                if (X - eye.x) * look.x + (Y - eye.y) * look.y < 0:
                    continue
                face = a - 90 * side
                if abs(sin(3 * j + side)) > 0.47:
                    for k in range(11):
                        block(
                            *P(5.75 * side, j),
                            0.21 + k * 0.19,
                            2.84,
                            0.09,
                            0.145,
                            shutter if k % 4 else dark,
                            face
                        )
                    for k in range(2):
                        block(*P(5.68 * side, j + (k - 0.5) * 2.8), 0, 0.089, 0.13, 2.66, brass, face)
                else:
                    block(X, Y, 0.92, 2.82, 0.51, 0.088, brass, face)
                    for k in [-1, 0, 1]:
                        block(*P(5.78 * side, j + 0.88 * k), 1.1, 0.79, 0.087, 0.91, halllit, face)
                        for m in [-0.19, 0, 0.19]:
                            block(*P(5.67 * side, j + 0.88 * k + m), 1.1, 0.04, 0.12, 0.96, steel, face)
                    block(*P(5.58 * side, j), 2.19, 2.7, 0.17, 0.06, white, face)
                if abs(j + 15) < 18:
                    for k in range(5):
                        beam(
                            (*P(side * 5.51, j + k * 0.17), 2.24),
                            (*P(side * 5.51, j + k * 0.17), 1.72 + 0.055 * (k % 3)),
                            0.013,
                            brass,
                            10,
                        )
                        cyl(*P(side * 5.51, j + k * 0.17), 1.68 + 0.055 * (k % 3), 0.062, 0.074, steel, 16)
        # Delivery pockets begin beyond the last 4 m market bay.
        for side, j, n in [(-1, -54, 2), (-1, -62, 1), (1, -57, 3)]:
            X, Y = P(4.42 * side, j)
            for i in range(n):
                kit(
                    "SR_Crates" if i == 0 else "UR_Crates",
                    *P((4.1 + 0.23 * i) * side, j + 0.93 * i),
                    0,
                    a + 17 * i
                )
            post(*P(5.3 * side, j - 0.8), a - 90 * side)
            lamp("POINT", (X, Y, 3.7), 1240, (1, 0.48, 0.23) if side > 0 else (0.45, 0.73, 1), 1.12)
        for s in [-1, 1]:
            lamp("POINT", (*P(3 * s, -68), 4.3), 1950, (0.44, 0.65, 1), 1.5)

else:
    square = shot == "B3_street"
    x, y = (1850, 2332) if square else (2060, 2726)
    pave(x, y, 0, 56, 54)
    for s in [-1, 1]:
        for i in range(4):
            X = x + s * (13.5 if square else 9)
            Y = y + i * 9 - 21
            if not (square and s < 0 and i < 3):
                palm(X, Y)
            post(X + 2 * s, Y + 3, -s * 90)
            kit("UR_Pots", X, Y + 1, 0)
            kit("UR_Bollard", X - s, Y + 2, 0)
        for i in range(6):
            if square and s < 0 and i >= 3:
                continue
            stall(x + ((14.15 if s < 0 else 16) if square else 12) * s, y + i * 4 - 17, -90 * s)
    if square:
        for Y in (2310, 2316, 2322):
            kit("TC_Arcade", 1831, Y, 0, 90)
        for i in (-1, 1):
            lamp("POINT", (1850 + 8 * i, 2354, 4), 420, (1, 0.52, 0.23), 1.1)
            lamp("POINT", (1850 + 5 * i, 2355, 10.4), 350, (1, 0.69, 0.36), 0.8)
        lamp("POINT", (1836, 2315, 4.8), 450, (0.32, 0.61, 1), 1.1)
        lamp("POINT", (1855, 2338, 6.3), 780, (0.45, 0.67, 1), 2)
        for Y in range(2312, 2344, 7):
            for X in [1833.7, 1834.1, 1834.44]:
                beam((X, Y - 3.5, 7.77), (X, Y + 3.5, 7.77), 0.123, steel, 16)
                cyl(X, Y, 7.75, 0.152, 0.42, dark, 12)
            for k in range(6):
                kit("UR_Weed", 1834.93, Y + k * 0.24, 7.74 - 0.23 * rnd(), 90, 1.8)
            for sgn in [-1, 1]:
                Z = 6.95
                beam((1834.52, Y + sgn * 0.52, 7.82), (1834.52, Y + sgn * 0.52, Z + 0.13), 0.028, dark)
                beam((1834.52, Y + sgn * 0.52, Z + 0.13), (1834.52, Y + sgn * 0.52, Z - 0.14), 0.034, gold)
            beam((1834.52, Y - 0.52, Z), (1834.52, Y + 0.52, Z), 0.13, white, 16)
            lamp("POINT", (1834.56, Y, Z - 0.2), 160, (1, 0.64, 0.3), 0.49)
        # Close rain rail in the pedestrian verge, stepping toward the arcade.
        lamp("POINT", (1847, 2315, 3.81), 250, (0.27, 0.5, 1), 1.04)
        for i in range(7):
            X, Y = 1845.83, 2309 + i * 1.16
            cyl(X, Y, 0, 0.067, 1.08, steel, 16)
            for z in [0.08, 0.84, 1.035]:
                cyl(X, Y, z, 0.089, 0.041, gold, 18)
            if i % 3 == 0:
                lantern(X, Y, 1.29, 0.16, glow)
                lamp("POINT", (X, Y, 1.46), 28, (1, 0.57, 0.29), 0.14)
            if i:
                for z in [0.29, 0.68, 1.06]:
                    beam((X, Y - 1.16, z), (X, Y, z), 0.041, steel, 12)
                for j in [-0.78, -0.39]:
                    cyl(X, Y + j, 0.28, 0.018, 0.78, gold, 10)
        # Covered western walk and shear pier at the stepped edge of the square.
        for s in [-1, 1]:
            for i in range(5):
                X = x + s * (5.5 + i * 1.28)
                Y = 2325
                kit("UR_Bollard", X, Y, 0)
                if i < 4:
                    beam((X, Y, 0.81), (X + 1.28 * s, Y, 0.81), 0.04, gold, 10)
                if i in [0, 4]:
                    lantern(X, Y, 1.18, 0.165, glow)
                    lamp("POINT", (X, Y, 1.39), 23, (1, 0.58, 0.19))
            for Y in [2322, 2334]:
                kit("UR_Pots", x + s * 9, Y, 0)
                palm(x + s * 9, Y + 1)
        for s in [-1, 1]:
            for j in range(2):
                X = x + s * (7 + 5 * j)
                Y = 2346
                kit("UR_Banner", X, Y, 3.8)
                cyl(X, Y, 0, 0.06, 6.3, gold)
                lamp("POINT", (X, 2347, 3.5), 160, (1, 0.48, 0.19))
        for j in [-2, 2]:
            lamp("POINT", (x + j, 2346, 4.8), 180, (1, 0.58, 0.22))
    else:
        for i in range(-11, 12):
            a = i * 5
            X, Y = place(x, 2800, a, 0, -46.15)
            for j in range(1, 4):
                kit("UR_Spire" if j < 3 else "UR_Stripped", X, Y, 3 * j, a)
                for side in (-1, 1):
                    kit("UR_Fin", *place(X, Y, a, 1.39 * side, -0.84), 3 * j, a)
            for j in range(4):
                kit("UR_Entry" if j == 1 else "UR_Shop", *place(X, Y, a, j - 1.5, -0.18), 0, a)
            kit("UR_Shade", *place(X, Y, a, 0, -0.62), 2.41, a)
            lamp("POINT", (*place(X, Y, a, 0, -2), 1.93), 117, (1, 0.46, 0.2), 0.47)
            if i % 2 == 0:
                lamp("POINT", (*place(X, Y, a, 0, -5.8), 9.2), 530, (1, 0.64, 0.35), 1.1)
if shot in ("B3_street", "market", "C4_street"):
    rain()
for X, Y, Z, A, F in closeplants:
    kit("UR_Weed", X, Y, Z - 1, A, F)
