"""Art-directed A1 staging. The surveyed layout, tile views and close lenses stay in world metres."""

# Camera-relative blocking, kept separate from the gameplay coordinates.
marks = {
    "Steps": (1677, 2751),
    "Sail": (1717, 2494),
    "Halo": (2125, 2906),
    "Lantern": (2133, 2648),
    "Fork": (2146, 2301),
    "Needle": (2517, 2546),
    "Helix": (2356, 2003),
}
for key, p in lots.items():
    if p["type"] == "SuperTower":
        p["x"], p["y"] = marks[p["roof"]]
    elif p["type"] == "Sunhouse":
        p.update(x=1482, y=974, yaw=-10)
    elif p["type"] == "Palace":
        p.update(x=953, y=1961)
    elif "reef1." in key:
        p.update(x=747, y=858, yaw=4, w=188, d=36, storeys=19)
    elif "reef6." in key:
        p.update(x=1060, y=838, yaw=-61, w=129, d=37, storeys=15)
    elif "reef7." in key:
        p.update(x=859, y=983, yaw=8, w=102, d=30, storeys=12)


def stage(x, y, z):
    if not transform:
        return x, y, z
    u, v, f, g, dz = transform
    return u + (x - u) * f, v + (y - v) * f, z * g + dz


def headland(x, y):
    # Broken basalt ledges, retaining steps and tree line.
    for i in range(156):
        a = tau * i / 156
        r = 255 + 18 * sin(11 * a) + 42 * rnd()
        for j in range(2):
            X = x + (r - 29 * j) * cos(a)
            Y = y + (r - 29 * j) * 0.77 * sin(a)
            z = 7 + 19 * j + rnd() * 17
            cyl(X, Y, -2.1, 24 + rnd() * 12, z, shore, 9, 14 + 4 * rnd())
            for k in range(3):
                R = 3 + 9 * rnd()
                kit(
                    "TC_Tree",
                    X - 8 + 16 * rnd(),
                    Y - 8 + 16 * rnd(),
                    z - 3.4,
                    360 * rnd(),
                    (R * 0.57, R * 0.57, R * 0.34),
                )
    cyl(x, y, -2, 237, 77, shore, 80, 195)
    cyl(x, y, 74, 201, 9, stone, 80, 200)
    cyl(x, y, 83, 201, 1.1, gold, 80)
    for i in range(412):
        a = tau * i / 412
        dist = 202 + 32 * rnd()
        xx = x + dist * cos(a)
        yy = y + dist * sin(a)
        top = 85 - 1.57 * (dist - 202) + rnd() * 6
        cyl(xx, yy, -2.5, 10 + 14 * rnd(), top + 2.5, concrete[i % 3], 7, 3.5 + 9 * rnd())
        kit("TC_Tree", xx, yy, top - 2, rnd() * 360, 1 + rnd() * 2.3)
        for j in range(2):
            kit(
                "TC_Vine",
                xx + 7 * cos(a),
                yy + 7 * sin(a),
                top - 0.12,
                degrees(a) + 90 + j * 17,
                (4, 3, 3 + 3 * rnd()),
            )


def stage_plot(p):
    global transform
    transform = None
    if not illustration:
        return
    t = p["type"]
    x = p["x"]
    y = p["y"]
    if t == "SuperTower":
        transform = (x, y, 1.43, 1.01 if p["roof"] != "Helix" else 1.23, 0)
    if t == "Palace":
        headland(x, y)
        transform = (x, y, 1.13, 1.31, 84)
    if t == "Sunhouse":
        transform = (x, y, 1.53, 1.65, 0)


def bypass(p):
    if not illustration:
        return False
    x, y = p["x"], p["y"]
    if p["type"] in ("SuperTower", "Palace", "Sunhouse"):
        return False
    if min(hypot(x - u, y - v) for u, v in marks.values()) < 125:
        return True
    if hypot(x - 953, y - 1961) < 259:
        return True
    u, v = place(0, 0, 10, x - 1482, y - 974)
    if abs(u) < 227 and abs(v) < 178:
        return True
    if p["type"] == "Resort" and p["w"] < 98 and x < 1360:
        return True
    return False


def eastern_slope():
    # Cut the coastal ridge down to the harbour and let it rise to the east.
    from random import Random

    rng = Random(6621)
    for j in range(44):
        linepts = []
        for i in range(179):
            u = (i - 89) * 65
            d = 5750 + j * 46
            v = (
                0.5
                + 0.12 * cos(0.006 * u + 0.009 * d)
                + 0.11 * cos(0.012 * u - 0.015 * d)
                + 0.065 * sin(0.019 * u)
                + 0.123 * rng.random()
            )
            alt = 844 * max(0, min(1, (u - 460) / 1700)) * sin(j / 44 * pi) * v - 9
            q = eye + right * u + Vector((sin(radians(34)), cos(radians(34)), 0)) * d
            linepts.append((q.x, q.y, alt))
            if alt > 32 and i > 90 and j < 24:
                for l in range(5):
                    X = q.x + rng.uniform(-24, 24)
                    Y = q.y + rng.uniform(-24, 24)
                    bush(X, Y, alt - 16, rng.uniform(16, 35), rng.uniform(23, 45))
        if j:
            geom(prev + linepts, [(i, i + 1, 180 + i, 179 + i) for i in range(178)], hill)
        prev = linepts
    # The drowned railway cuts behind a forested headland.
    for i in range(290):
        f = i / 290
        x = 542 + 524 * f
        y = 1078 + 805 * f
        R = 11 + rng.random() * 15
        x += rng.uniform(-55, 37)
        y += rng.uniform(-52, 78)
        h = 2 + 47 * f**2 + 24 * rng.random()
        cyl(x, y, -2.4, R * 1.3, h, shore, 9, R * 0.65)
        for side in (-1, 1):
            for k in range(6):
                top = 0.5 + h * rng.uniform(0.21, 1.13)
                xx = x + R * side * rng.uniform(0.59, 1.25)
                yy = y + rng.uniform(-R, R)
                cyl(
                    xx,
                    yy,
                    -2.25,
                    4 + rng.random() * 8,
                    top,
                    concrete[(i + k) % 4] if k % 3 else shore,
                    5,
                    rng.uniform(1.9, 5),
                )
                if k % 3 == 1:
                    kit("TC_Tree", xx, yy, top - 3, rng.uniform(0, 360), rng.uniform(0.85, 2.37))
                if k % 3 == 0:
                    block(xx + 8 * side, yy, -2.07, 7, rng.uniform(2, 6), 0.12, salt, rng.randint(15, 80))
        for j in range(2):
            kit(
                "TC_Tree",
                x + rng.uniform(-8, 8),
                y + rng.uniform(-8, 8),
                h - 4,
                rng.uniform(0, 360),
                rng.uniform(1.6, 3.6),
            )
    # These pack the lower right of the illustration at the same scale as
    # the surveyed floating market construction.
    for i in range(8):
        for j in range(9):
            x = 1050 + 44 * i + 4 * j
            y = 514 + 32 * j - 7 * i
            if j > 4 and i < 4 or (i + j * 3) % 11 == 0:
                continue
            cluster_decks(x, y, 42, 29, -10, 101 * i + j)

    # Outlying landing piles, occupied bays and scattered water taxis.
    for i in range(175):
        x = rng.uniform(742, 1540)
        y = rng.uniform(600, 1190)
        if (x - 1260) ** 2 + (y - 804) ** 2 < 95**2 or x + y > 2310:
            continue
        if any(hypot(x - p["x"], y - p["y"]) < p["w"] * 0.57 for p in lots.values() if p["type"] == "Resort"):
            continue
        a = rng.uniform(-15, 38)
        block(x, y, -2, 10, 3, 1.66, rng.choice([rust, stone, steel]), a)
        block(x, y, -0.34, 5, 2.3, 1.34, ivory, a)
        if i % 4 == 0:
            boat_wake(x, y, a, i)

    # Keep the service link on the quay. The high gallery lands at the south gate.
    def crossing(points, width):
        span = 0
        for p, q in zip(points, points[1:]):
            x, y, z = p
            X, Y, Z = q
            length = hypot(X - x, Y - y)
            yaw = degrees(atan2(Y - y, X - x))
            bays = ceil(length / 32)
            for j in range(bays):
                u = j / bays
                v = (j + 1) / bays

                def point(t, lift):
                    return x + t * (X - x), y + t * (Y - y), z + t * (Z - z) + lift

                A = point(u, 0)
                B = point(v, 0)
                cyl(A[0], A[1], -2.25, 2.34, A[2] + 1.89, stone, 14)
                cyl(A[0], A[1], A[2] - 6.4, 2.36, 6.4, stone, 14, 5.21)
                for lateral in [-1, 1]:

                    def edge(t, h):
                        xx, yy, zz = point(t, h)
                        return (*place(xx, yy, yaw, 0, lateral * (width * 0.5 - 0.32)), zz)

                    beam(edge(u, 1.79), edge(v, 1.79), 0.55, ivory, 8)
                    beam(edge(u, 2.3), edge(v, 2.3), 0.22, railLight, 6)
                    beam(edge(u, 0.4), edge(v, 0.4), 0.67, steel, 10)
                    if j % 3:
                        for step in range(6):
                            kit(
                                "TC_Vine",
                                *edge(u + (v - u) * (step + 0.5) / 6, 1.43),
                                yaw,
                                1.21 + 1.33 * rng.random()
                            )
                for k in range(5):
                    block(
                        *point(u + (v - u) * (k + 0.5) / 5, 0),
                        length / bays / 5 + 0.22,
                        width,
                        1.57,
                        steel,
                        yaw
                    )
                if span % 11 == 2:
                    for kk in (-1, 0, 1):
                        block(*place(A[0], A[1], yaw, kk * 10, 0), A[2] + 1.59, 9.77, 3.61, 3.4, ivory, yaw)
                        block(*place(A[0], A[1], yaw, kk * 10, 0), A[2] + 2.97, 9.2, 3.66, 1.17, dark, yaw)
                span += 1

    crossing(
        [
            (1010, 1801, 85),
            (1121, 1660, 79),
            (1226, 1550, 73),
            (1326, 1476, 68),
            (1468, 1410, 65),
            (1660, 1410, 68),
            (2068, 1598, 79),
        ],
        15,
    )
    crossing(
        [(1198, 1104, 9), (1238, 992, 12), (1325, 844, 15), (1527, 803, 18), (1680, 777, 16), (2143, 763, 14)],
        12,
    )
    # Port gantries, on the sheltered side of the inlet.
    for i in range(8):
        x, y = 3040 + 75 * i, 2660 + 18 * i
        block(x, y, -3, 79, 116, 6, stone)
        for side in (-1, 1):
            beam((x + side * 15, y - 16, 3), (x + side * 9, y, 78), 2, rust)
            beam((x + side * 15, y + 16, 3), (x + side * 9, y, 78), 2, rust)
            beam((x + side * 9, y, 78), (x + side * 9, y - 86, 48), 0.96, steel)
            beam((x + side * 9, y, 78), (x + side * 9, y + 32, 48), 0.96, steel)
            block(x + side * 9, y - 25, 47, 2.62, 130, 4.2, rust)
        block(x, y, 77, 21, 5, 1.34, glow)
        block(x, y - 37, 43, 21, 12, 4.6, washed)
