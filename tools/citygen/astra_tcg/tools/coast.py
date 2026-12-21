"""Drowned Coast, viewed across the water from the south or west."""

from random import Random

concrete = []
for colour, source in [
    ("bcb394", "concrete_layers"),
    ("968b73", "chipped_concrete"),
    ("889286", "concrete_moss"),
    ("9c9583", "concrete_panels"),
]:
    finish = mat("Salt concrete", colour, 0.76)
    scan(finish, source, 8, 0.64)
    if shot == "city":
        # Cool light returned by the shallow lagoon onto the concrete edges.
        bs = mats[finish].node_tree.nodes.get("Principled BSDF")
        link(mats[finish].node_tree, bs.inputs[0].links[0].from_socket, bs.inputs["Emission Color"])
        value(bs, "Emission Strength", 0.52)
    concrete.append(finish)
salt = mat("Breaker", "b6dbcf", 0.48, 0, 0.13)
wash = mat("Backwash", "589d96", 0.41, 0, 0.05)


def flooded_hotel(x, y, w, d, h, heading, seed):
    """Lean the complete frame, keeping column ends in the slab planes."""
    rng = Random(seed)
    pick_one = rng.choice
    tilt = rng.uniform(-0.3, 0.3)
    roll = pick_one((-1, 1)) * rng.uniform(0.05, 0.28) * 34 / w
    if illustration and w >= 99:
        roll = -0.245 if w > 140 else 0.195
        tilt = -0.24 if w > 140 else 0.13
    material = pick_one(concrete)
    footing = -3.5 - abs(tilt) * d / 2 - abs(roll) * w / 2
    frame = (
        Matrix.Translation((x, y, footing))
        @ Matrix.Rotation(radians(heading), 4, "Z")
        @ Matrix.Rotation(tilt, 4, "X")
        @ Matrix.Rotation(roll, 4, "Y")
    )
    if illustration and w >= 99:
        frame = frame @ Matrix.Diagonal((1, 1, 1.84, 1))
    offset = frame.to_3x3() @ Vector((0, 0, h * 0.42))
    frame.translation -= Vector((offset.x, offset.y, 0))
    faces = [(0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7), (4, 5, 6, 7), (3, 2, 1, 0)]

    def part(u, v, z, width, depth, height, m):
        vertices = [
            frame @ Vector((u + dx * width * 0.5, v + dy * depth * 0.5, level))
            for level in (z, z + height)
            for dx, dy in ((-1, -1), (1, -1), (1, 1), (-1, 1))
        ]
        geom(vertices, faces, m)

    # The lost balcony bays expose the corridor and stairwell.
    if illustration and w >= 99:
        part(0, 0, 0, w - 12, d * 0.32, h - 6.2, dark)
    else:
        part(0, 0, 0, w - 9, d - 9, h - 0.2, dark)
    nx, ny = (round(w / 8), round(d / 7)) if illustration else (round(w / 5), round(d / 5))
    bx, by = w / nx, d / ny
    for floor in range(h // 3):
        z = floor * 3
        part(0, 0, z, w - 4, d - 4, 0.39, material)
        for axis, count, step, width in ((0, nx, bx, d), (1, ny, by, w)):
            for side in (-1, 1):

                def bay(u, v, base, width, depth, thick, m):
                    if axis:
                        part(v, u, base, depth, width, thick, m)
                    else:
                        part(u, v, base, width, depth, thick, m)

                for i in range(count):
                    along = (i + 0.5 - count * 0.5) * step
                    depth = side * (width / 2 - 1.0)
                    face = side * (width / 2 - 2.36)
                    damage = rng.random()
                    coating = material if rng.random() < 0.74 else pick_one(concrete)
                    # Inner columns continue through missing balconies.
                    bay(
                        along - step * 0.43,
                        face,
                        z + 0.39,
                        1.21 if illustration else 0.55,
                        1.12 if illustration else 0.59,
                        2.61,
                        coating,
                    )
                    if damage < 0.15 + 0.24 * (floor < 5):
                        if damage < 0.09:
                            bay(along, face, z + 0.39, step * 0.67, 0.41, 0.54, shore)
                        continue
                    span = step if axis == 0 else step * (0.59 if i in (0, count - 1) else 1.0)
                    bay(along, depth, z, span, 2.06, 0.38, coating)
                    if damage < (0.34 if illustration else 0.61):
                        bay(along, side * (width / 2 - 0.11), z + 0.38, span * 0.93, 0.19, 0.61, coating)
                    if damage > 0.81:
                        centre = frame @ Vector(
                            (along, depth, z + 0.38) if not axis else (depth, along, z + 0.38)
                        )
                        bush(*centre, rng.uniform(1.0, 2.13), rng.uniform(1.3, 3.8))
    if illustration and w >= 99:
        for j in range(1, nx - 1):
            dx = (j + 0.5 - nx * 0.5) * bx
            if j % 9 not in (0, 1, 7):
                part(dx, 0, h - 0.2, bx, d - 4, 0.39, material)
            if j % 8 in (2, 3, 4):
                part(dx, 0, h + 0.19, bx, 9, 2.3, concrete[3])
                part(dx, 0, h + 2.49, bx, 10, 0.27, concrete[2])
            for side in (-1, 1):
                part(dx, side * (d / 2 - 2.5), h - 0.19, bx, 1.8, 0.38, concrete[1])
                if rng.random() < 0.34:
                    part(dx, side * (d / 2 - 2.5), h + 0.19, 0.79, 0.79, rng.uniform(1, 6), material)
    else:
        part(0, 0, h - 0.2, w - 4, d - 4, 0.39, material)
    if illustration and w > 98:
        for side in (-1, 1):
            for i in range(nx):
                dx = (i + 0.5) * bx - w / 2
                pt = frame @ Vector((dx, side * (d / 2 - 3), h + 0.19))
                kit("TC_Tree", *pt, rng.uniform(0, 360), rng.uniform(1.0, 2.1))
                if i % 2:
                    kit("TC_Vine", *(frame @ Vector((dx, side * (d / 2 - 1.92), h))), heading, 1.62)
                part(dx, side * (d / 2 - 2), h + 0.2, bx, 0.47, 0.49, concrete[2])
                if i % 4 == 0:
                    part(dx, side * (d / 2 - 2), h + 0.69, 0.85, 0.94, rng.uniform(1.6, 5), material)
    part(0, 0, h + 0.19, 7, 8, 3.4, concrete[2])
    part(0, 0, h + 3.59, 7.8, 8.8, 0.49, material)
    for _ in range(19):
        u = rng.uniform(-w * 0.39, w * 0.39)
        v = rng.choice((-1, 1)) * rng.uniform(0.23, 0.39) * d
        pt = frame @ Vector((u, v, h + 0.19))
        bush(*pt, rng.uniform(1.55, 4.6))
    for i in range(nx):
        if rng.random() < 0.44:
            part(
                (i + 0.5 - nx * 0.5) * bx, d * 0.5 - 2.37, h + 0.19, 0.58, 0.58, rng.uniform(1.0, 4.0), material
            )
    if shot == "city":
        # Local surf at the hard edge of the slumped reef.
        for i in range(89):
            phi = rng.uniform(-pi, pi)
            u = (w * 0.52 + rng.uniform(1, 10)) * cos(phi)
            v = (d * 0.54 + rng.uniform(1, 10)) * sin(phi)
            if abs(abs(u) - 34) < 2.5 and y < 1000:
                continue
            xx, yy = place(x, y, heading, u, v)
            cyl(xx, yy, -2.32, rng.uniform(0.85, 2.6), rng.uniform(0.43, 1.58), shore, 6, 0.57)
            if i % 3:
                block(
                    xx + 1.5 * cos(phi),
                    yy + 1.5 * sin(phi),
                    -2.11,
                    2.7,
                    1.2,
                    0.15,
                    salt if i % 5 else wash,
                    heading + degrees(phi) + 90,
                )
        for i in range(46):
            angle = i * tau / 46
            u, v = (w * 0.53 + 6) * cos(angle), (d * 0.56 + 6) * sin(angle)
            xx, yy = place(x, y, heading, u, v)
            if rng.random() < 0.64:
                block(
                    xx,
                    yy,
                    -2.13,
                    1.1 + rng.random() * 3.6,
                    0.4 + rng.random() * 1.4,
                    0.19,
                    pick_one([wash, wash, salt]),
                    heading + degrees(angle) + 90,
                )
            if rng.random() < 0.3:
                cyl(xx, yy, -2.28, rng.uniform(1.25, 3.15), rng.uniform(1.3, 4), shore, 7, 0.78)


def boat_wake(x, y, heading, index):
    if index % 4:
        return
    rng = Random(index + 500)
    for side in (-1, 1):
        for j in range(21):
            dx = -6 - j * 1.73
            dy = (1.3 + 0.47 * j + rng.uniform(-0.6, 0.6)) * side
            xx, yy = place(x, y, heading, dx, dy)
            if rng.random() > 0.38 * j / 20:
                block(
                    xx,
                    yy,
                    -2.1,
                    1.93,
                    rng.uniform(0.4, 1.7),
                    0.13,
                    salt if j < 8 or rng.random() < 0.13 else wash,
                    heading - 15 * side,
                )


if shot == "city":
    t = mats[water].node_tree
    b = t.nodes.get("Principled BSDF")
    pos = node(t, "NewGeometry").outputs["Position"]
    orient = node(t, "VectorMath")
    orient.operation = "MULTIPLY"
    value(orient, 1, (0.064, 0.275, 0.1))
    link(t, pos, orient.inputs[0])
    crest = node(t, "TexNoise")
    value(crest, "Scale", 1)
    value(crest, "Detail", 4.0)
    value(crest, "Distortion", 0.24)
    link(t, orient.outputs[0], crest.inputs[0])
    breeze = crest.outputs["Fac"]
    mixwater = node(t, "MixRGB")
    link(t, b.inputs[0].links[0].from_socket, mixwater.inputs[1])
    value(mixwater, 2, (0.24, 0.49, 0.48, 1))
    link(
        t,
        ramp(t, breeze, [(0.42, (0,) * 3), (0.65, (0.145,) * 3), (0.76, (0.38,) * 3), (0.82, (0.68,) * 3)]),
        mixwater.inputs[0],
    )
    link(t, mixwater.outputs[0], b.inputs[0])
    value(b, "Roughness", 0.32)
    bump(t, b, breeze, 0.76, 1.18)

# Sheet repairs, fishing decks and walkways. The frame remains inside the lot.
sheets = []
for source, colour, metal in [
    ("corrugated_iron", "be997a", 0.42),
    ("box_profile_metal_sheet", "a7b1b3", 0.58),
    ("corrugated_iron_03", "b38561", 0.38),
    ("green_metal_rust", "65928d", 0.45),
    ("corrugated_iron_02", "bac1bc", 0.51),
    ("roof_planks", "957461", 0),
    ("blue_metal_plate", "648093", 0.47),
    ("corrugated_iron", "a7553c", 0.43),
]:
    material = mat("Salvaged sheeting", colour, 0.54, metal)
    scan(material, source, 4, 0.64)
    sheets.append(material)
boards = mat("Landing boards", "967357", 0.67)
scan(boards, "roof_planks", 4, 0.62)
meshnet = mat("Net", "45675b", 0.83, texture="Fibre")


def cluster_decks(x, y, w, d, a, seed):
    rng = Random(seed)

    def xy(u, v):
        return place(x, y, a, u, v)

    # One open cross-alley connects the pier to every shed.
    gap = rng.uniform(1.8, 2.6)
    aisle = rng.uniform(-0.13, 0.13) * d
    block(*xy(0, aisle), -0.24, w, gap, 0.65, boards, a)
    for side in (-1, 1):
        depth = d / 2 - side * aisle - gap / 2
        row = aisle + side * (gap + depth) * 0.5
        n = max(1, round(w / rng.uniform(7.3, 13.1)))
        widths = [rng.uniform(0.74, 1.28) for _ in range(n)]
        left = -w / 2
        for weight in widths:
            bay = weight * w / sum(widths)
            centre = left + bay / 2
            left += bay
            X, Y = xy(centre, row)
            block(X, Y, -0.22, bay - 0.05, depth, 0.63, boards, a)
            for i in (-1, 1):
                u = centre + i * (bay * 0.5 - 0.32)
                for j in (-1, 1):
                    v = row + j * (depth * 0.5 - 0.36)
                    pile = rng.uniform(2.76, 3.81) if side == j else 2.5
                    cyl(*xy(u, v), -2.25, 0.22, pile, steel, 7)
                block(*xy(u, row), -0.49, 0.35, depth, 0.27, dark, a)
            if depth > 6 and rng.random() < 0.13:
                # Split net racks on the open drying platforms.
                for offset in (-0.23, 0.23):
                    xx, yy = xy(centre + bay * offset, row)
                    for end in (-1, 1):
                        cyl(*place(xx, yy, a, 0, end * depth * 0.25), 0.41, 0.11, 1.8, steel, 6)
                    block(xx, yy, 1.67, bay * 0.28, depth * 0.5, 0.06, meshnet, a)
                    block(xx, yy, 2.18, 0.13, depth * 0.51, 0.12, boards, a)
                continue
            # Leave a landing at the outer face and walk space at the front.
            length = depth * rng.uniform(0.63, 0.83)
            half = (bay - 0.74) * 0.5
            centre_y = row - side * (depth - length) * 0.12
            height = 0.41 + rng.uniform(2.73, 4.98)
            if bay > 8 and rng.random() < 0.2:
                height += 2.77
            ridge = rng.uniform(0.59, 1.54)
            roofing = rng.choice(sheets)
            body = rng.choice((boards, concrete[1], sheets[5], sheets[2], concrete[2]))
            front = -side * length / 2

            def pt(u, v, z):
                return (*xy(centre + u, centre_y + v), z)

            block(*pt(0, 0, 0.41), 2 * half, length, height - 0.41, body, a)
            # Gable ends, an open door with a shaded threshold and a work window.
            for sign in (-1, 1):
                edge = sign * length / 2
                geom(
                    [pt(-half, edge, height), pt(half, edge, height), pt(0, edge, height + ridge)],
                    [(0, 1, 2) if sign < 0 else (2, 1, 0)],
                    body,
                )
                block(*pt(-half * 0.43, edge, 0.42), 1.35, 0.12, 2.35, dark, a)
                block(
                    *pt(half * 0.38, edge, 1.51),
                    half * 0.79,
                    0.14,
                    0.84,
                    glow if (night or dusk) and rng.random() < 0.34 else dark,
                    a
                )
            block(*pt(0, front - 0.4 * side, 2.92), half * 1.69, 1.15, 0.12, rng.choice(sheets), a)
            run = half + 0.26
            end = length / 2 + 0.32
            for sign in (-1, 1):

                def skin(r0, r1, l0, l1, z, m):
                    points = [
                        pt(sign * run * r, v, height + ridge * (1 - r) + z)
                        for r, v in ((r0, l0), (r1, l0), (r1, l1), (r0, l1))
                    ]
                    geom(points, [(0, 1, 2, 3) if sign > 0 else (3, 2, 1, 0)], m)

                skin(0, 1, -end, end, 0, roofing)
                if rng.random() < 0.72:
                    start = rng.uniform(-0.92, 0.25) * end
                    skin(0.08, 0.91, start, min(end, start + rng.uniform(1.3, 3.6)), 0.037, rng.choice(sheets))
                block(*pt(sign * run, 0, height - 0.095), 0.125, 2 * end, 0.21, steel, a)
            block(*pt(0, 0, height + ridge - 0.06), 0.24, 2 * end, 0.18, steel, a)
            if rng.random() < 0.48:
                xx, yy = xy(centre + half * 0.4, centre_y + length * 0.22)
                cyl(xx, yy, height, 0.29, ridge + 0.89, steel, 8)
                cyl(xx, yy, height + ridge + 0.89, 0.49, 0.26, roofing, 8, 0.13)
            if rng.random() < 0.48:
                xx, yy = xy(centre, centre_y + side * (length * 0.5 + 0.57))
                block(xx, yy, 0.41, 2.28, 0.74, 0.71, rng.choice((rust, blue, steel)), a)
