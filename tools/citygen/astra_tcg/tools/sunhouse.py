"""Dress the signed Sunhouse coordinates. Unit layout, services and hot state belong to the recipe."""

exec(open("tools/vapour.py").read())
apron = mat("Steam apron", "a09a91", 0.73)
scan(apron, "concrete_panels", 2, 0.68, shot in ("rack", "works", "plant"))
jacket = mat("Oxidised header", "c7bca8", 0.37, 0.68)
scan(jacket, "blue_metal_plate", 1.85, 0.34)
safety = mat("Safety oxide", "d87824", 0.45, 0.47)
scan(safety, "rusty_metal_04", 1.85, 0.37)


def works(p, rows):
    x, y, a, z, w, d = [p[q] for q in ("x", "y", "yaw", "z", "w", "d")]

    def pt(u, v, h):
        return (*place(x, y, a, u, v), z + h)

    def pad(u, v, h, b, l, th, mi):
        block(*pt(u, v, h), b, l, th, mi, a)

    pad(0, 0, -3.25, w, d, 3.02, stone)
    pad(0, 0, -0.23, w - 0.46, d - 0.46, 0.23, apron)
    for side in (-1, 1):
        # Segmented retaining wall with abrasion line at tide level.
        for i in range(-15, 16):
            pad(8 * i, 88.91 * side, -2.36, 7.93, 0.35, 2.36, steel)
            pad(8 * i, 88.91 * side, -1.21, 7.96, 0.41, 0.21, safety)
        for u in (-26, 26, 58, -58):
            for v in (-40, 40):
                pad(u + side * 4, v, 0.002, 0.14, 57, 0.005, washed)
        for u in (-84, 0, 84):
            px, py, h = pt(u, 41 * side, 0.01)
            for r in (33, 33.43):
                for k in range(0, 96, 2):
                    t = radians(a) + tau * k / 96
                    block(px + r * cos(t), py + r * sin(t), h, 1.94, 0.19, 0.012, safety, degrees(t) + 90)
            # Spring-line inspection lamps.
            for k in range(12):
                if illustration:
                    continue
                ang = k * pi / 6
                px, py, h = pt(u + 29.12 * cos(ang), 41 * side + 29.12 * sin(ang), 14.85)
                block(px, py, h, 1.48, 0.32, 0.34, glow, a + 90 + k * 30)
            if night or dusk:
                for k in range(4):
                    ang = k * pi / 2 + pi / 4
                    pos = pt(u + 30.6 * cos(ang), 41 * side + 30.6 * sin(ang), 3.4)
                    if transform:
                        pos = stage(*pos)
                    lamp("POINT", pos, 2400 if night else 1100, (1, 0.48, 0.16), 1.2)
    for u, v, h, temp, flux in p["lights"].values():
        # Lamp feet, inspection head and integral overhang.
        px, py, b = pt(u, v, 0)
        cyl(px, py, b, 0.28, 0.54, steel, 12)
        cyl(px, py, b + 0.54, 0.105, h - 0.54, jacket, 12, 0.076)
        pad(u, v, h, 1.4, 0.54, 0.14, steel)
        pad(u, v, h - 0.2, 1.19, 0.49, 0.2, white)
        if dusk or night:
            pos = pt(u, v, h - 0.41)
            if transform:
                pos = stage(*pos)
            lamp("POINT", pos, flux * 0.34, (1, 0.56, 0.22), 0.93)
    for n, U, V, H, A, *extra in rows:
        u, v = U - w / 2, V - d / 2
        m = extra[0] if extra else {}
        scale = tuple(m.get("scale" + k, 1) for k in "XYZ")
        px, py, h = pt(u, v, H)
        near = (
            shot in ("rack", "flue", "plant", "works")
            and (res >= 1200 or n in ("TC_Skirt", "TC_Reactor", "TC_Stack", "TC_Cooling"))
            and (n not in ("TC_Rack", "TC_Condenser", "TC_Turboset") or hypot(eye.x - px, eye.y - py) < 220)
        )
        if n in ("UR_Rail", "SR_WaterTank"):
            near = True
        if illustration and n == "TC_Stack":
            scale = (1.46, 1.46, scale[2])
        if illustration and n in ("TC_Reactor", "TC_Skirt"):
            ratio = 1.225 if u == 0 and v < 0 else 0.74 if u else 0.82
            scale = ratio, ratio, ratio
            h = z + H * ratio
        kit(n, px, py, h, a + A, scale, near=near)
        if m.get("online") == False and n in ("TC_Skirt", "TC_Reactor"):
            key = n if near else n + ".far"
            assets.setdefault(key + ".idle", []).append(assets[key].pop())
        if n in ("TC_Cooling", "TC_Stack") and m.get("steam"):
            fog = n == "TC_Cooling"
            tip = 32.38 if fog else 48 * scale[2]
            pos = (px, py, h + tip - 0.22)
            if transform:
                pos = stage(*pos)
            q = transform[3] if transform else 1
            if shot not in ("rack", "flue") and (illustration or hypot(eye.x - px, eye.y - py) < 3500):
                plume(
                    *pos,
                    q * (21 if fog else 55 + 11 * m["unit"]),
                    q * (5.67 if fog else 1.06),
                    m.get("unit", 5) + 21,
                    fog
                )
        if n == "TC_Stack":
            # Warning cap and an aerial-sized lens over the source point beacon.
            cyl(px, py, h + 48 * scale[2] - 0.12, 0.37, 0.36, red, 12)
        if n == "SR_WaterTank":
            cyl(px, py, h - 0.05, 3.46, 0.21, steel, 32)
    if illustration:
        # The service quay follows the existing southern feed header.
        pad(0, -99, -2.7, 254, 20, 2.72, apron)
        for side in (-1, 1):
            # Insulated district steam mains on transverse steel trestles.
            for k in range(-15, 16):
                u = k * 8
                kit("TC_Rack", *pt(u, -104 + side * 1.45, 9.52), a, near=False)
                pad(u, -104 + side * 3.32, 0.01, 0.46, 0.56, 9.51, steel)
                pad(u, -104 + side * 1.7, 9, 1, 3.6, 0.52, jacket)
                beam(pt(u, -104 + side * 3.32, 3), pt(u + 4, -104 + side * 3.32, 9.5), 0.34, steel, 8)
                beam(pt(u - 4, -104 + side * 1.6, 14.4), pt(u + 4, -104 + side * 1.6, 14.4), 1.04, jacket, 16)
                beam(pt(u, -104 + side * 1.6, 14.4), pt(u + 0.3, -104 + side * 1.6, 14.4), 1.16, safety, 16)
                if k % 2 == 0:
                    pad(u, -104 + side * 3.6, 8.7, 1.8, 0.66, 0.54, railLight)
                if abs(k) == 15:
                    beam(
                        pt(u + 4 * (1 if k > 0 else -1), -104 + side * 1.6, 14.4),
                        pt(u + 4 * (1 if k > 0 else -1), -104 + side * 1.6, 0),
                        1.1,
                        jacket,
                        16,
                    )
        for k in range(-9, 10):
            u = k * 13
            if k % 4 == 1:
                cyl(*pt(u, -95, 0.03), 4.6, 18, steel, 28)
                dome(*pt(u, -95, 18.03), 4.6, 2.1, jacket)
                for Z in (1, 6, 11, 16, 18):
                    cyl(*pt(u, -95, Z), 4.76, 0.37, safety if Z == 16 else jacket, 28)
            else:
                if k % 3 == 0:
                    pad(u, -95, 0, 11, 8, 6, walls[6])
                    pad(u, -95, 6, 11, 8, 0.4, steel)
                    kit("TC_Condenser", *pt(u, -95, 6.4), a, near=False)
                else:
                    kit("TC_Turboset", *pt(u, -95, 0), a, near=False)
        for k in range(-9, 10):
            pad(k * 13, -109, -1.4, 12.92, 0.46, 1.8, steel)
            pad(k * 13, -109, 0.4, 1, 0.65, 0.77, railLight)
        for uu in (-112, -68, -35, 37, 67, 110):
            pos = stage(*pt(uu, -102, 7.9))
            lamp("POINT", pos, 22400, (1, 0.36, 0.105), 1.74)
    # T fittings on the return header and inspection bands on every branch.
    for u in (-42, 42):
        for v in (-80, 0):
            y0 = v + (-1.3 if v == 0 else 1.3)
            beam(pt(u + 0.32, v - 0.32, 3), pt(u + 0.32, y0, 3), 0.574, jacket, 24)
            beam(pt(u + 0.32, y0, 3), pt(u + 0.32, y0 + 0.14, 3), 0.68, safety, 32)


def service_yard(x, y, z, w, d, a, key):
    pad = lambda u, v: place(x, y, a, u, v)
    block(x, y, z - 0.43, w, d, 0.43, apron, a)
    for side in (-1, 1):
        for i in range(4, w - 3, 8):
            kit("TC_Rack", *pad(i - w * 0.5, side * (d * 0.5 - 2)), z, a, near=False)
    for j in range(10, d - 9, 12):
        for i in range(7, w - 6, 12):
            p, q = pad(i - w / 2, j - d / 2)
            if key % 3:
                h = 6 + ((key + i // 22) % 6)
                cyl(p, q, z, 4.22, h, jacket, 32)
                for dz in (1.0, h - 1.26, h - 0.13):
                    cyl(p, q, z + dz, 4.28, 0.14, safety if dz == 1 else steel, 32)
                dome(p, q, z + h, 4.21, 1.22, stone, 24)
                cyl(p, q, z + h + 1.21, 0.47, 0.48, steel)
            else:
                kit("TC_Turboset", p, q, z, a, near=False)
