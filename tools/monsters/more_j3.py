"""Rigid fittings and fused mineral growths, in metres."""

import os
from stones import K, V, np, unit, bend, ball_mesh, sheet, rivet, beam, math

look = os.getenv("LOOK", "")
tau = 2 * math.pi
rng = np.random.default_rng(51)
X, Y, Z = np.eye(3)


def nugget(kind, p, r, b, detail=2):
    v, f = ball_mesh(detail)
    K.put(kind, p + v * r * rng.uniform(0.81, 1.16, (len(v), 1)), f, b, {"make": rng.random()})


def strip(kind, rings, b, marks=None):
    m, n, _ = np.shape(rings)
    a = np.arange((m - 1) * n)
    j = a + 1 - (a % n == n - 1) * n
    K.put(kind, np.reshape(rings, (-1, 3)), np.stack((a, j, j + n, a + n), 1).tolist(), b, marks)


def fused(line, r, b, broken=False):
    """Creased exterior and returning lip. Transport the cross section around bends."""
    line = np.array(line)
    m = len(line)
    n = 18 if broken else 12
    d = np.gradient(line, axis=0)
    d /= np.linalg.norm(d, axis=1)[:, None]
    x = K.turn_to(d[0])[:, 0]
    frames = []
    for v in d:
        x = unit(x - (x @ v) * v)
        frames.append([x, np.cross(v, x)])
    g = np.arange(n) * tau / n + np.linspace(0, rng.uniform(-2, 2), m)[:, None] + rng.random() * tau
    spoke = np.stack((np.cos(g), np.sin(g)), 2) @ frames
    folds = rng.uniform(0.75, 1.12, n)
    folds[:: n // 3] *= rng.uniform(1.38, 1.94, 3)
    radius = np.asarray(r)[:, None, None]
    axis = line[:, None, :].copy()
    end = line[-1] + rng.uniform(-0.31, 0.37, (n, 1)) * d[-1] * r[-1]
    outside = axis + spoke * radius * (folds * rng.uniform(0.84, 1.15, g.shape))[:, :, None]
    outside[-1] += end - line[-1]
    lip = end + spoke[-1] * r[-1] * rng.uniform(0.615, 0.75, (n, 1))
    strip("crust", [*outside, lip], b, {"make": rng.random()})
    # Mirror the path into the bore, leaving a glass pool well below the rim.
    k = min(m - 1, max(3, int(2.3 * r[-1] / max(0.001, np.linalg.norm(line[-1] - line[-2])))))
    bore = [lip]
    for t in (0.24, 0.55, 0.93, 1.43):
        p = line[-1] - d[-1] * t * r[-1] if broken else line[-1 - min(k, math.ceil(t))]
        bore.append(p + spoke[-1] * r[-1] * (0.59 - 0.07 * t))
    bore.append(bore[-1].mean(0) + spoke[-1] * r[-1] * 0.018)
    strip("vitreous", bore, b, {"depth": np.repeat([0, 0, 0.008, 0.048, 0.42, 0.78], n)})
    for _ in range(m // 2 if m > 6 else 1):
        i = rng.integers(m - 1)
        size = r[i] * rng.uniform(0.09, 0.29)
        nugget("grit", outside[i, rng.integers(n)], size * rng.uniform(0.7, 1.3, 3), b, 1)
    if m >= 16 and not broken:
        # Slender subsidiary roots wind around the larger tubes and split near the tips.
        t = np.linspace(0, 1, m)
        for j in range(2 if "_" in b else 1):
            a = t * (6.4 + 1.4 * j) + rng.random() * tau
            off = np.stack([np.cos(a), np.sin(a)], 1)
            offset = np.einsum("ij,ijk->ik", off, frames) * radius[:, 0]
            path = line + offset * (0.74 + 0.52 * np.sin(t * math.pi))[:, None]
            K.cord("crust", path, r * rng.uniform(0.23, 0.43, m), b, 7)
            for i in range(2, m - 1, 2):
                nugget("grit", path[i] + offset[i] * 0.25, r[i] * rng.uniform(0.06, 0.20, 3), b, 2)
    if broken:
        for i in range(6):
            nugget("vitreous", bore[1][rng.integers(n)], r[-1] * rng.uniform(0.035, 0.119), b)


def fracture(p, way, r, b):
    v = unit(way)
    x = K.turn_to(v)[:, 0]
    t = np.linspace(0, 1, 8)
    fused(
        p + np.outer(t, v) * r * 3.4 + np.outer(np.sin(t * math.pi), x) * r * 0.28,
        r * np.array([1.25, 1.1, 1.19, 0.93, 0.91, 1.04, 0.98, 1.0]),
        b,
        True,
    )


def beach():
    for s in [-1, 1]:
        # Paired sockets and cheek arches
        fracture(V((s * 0.046, -0.371, 2.36)), (s * 0.17, -1, -0.13), 0.029, "Head")
        fracture(V((s * 0.047, -0.328, 2.43)), (s * 0.47, -0.65, 0.8), 0.021, "Head")
        for i in range(3):
            fracture(V((s * (0.011 + 0.018 * i), -0.38, 2.306)), (s * 0.08, -0.4, -1), 0.011, "Head")
        for i in range(4):
            fracture(
                V((s * (0.138 + 0.025 * (i % 2)), -0.196 + 0.012 * i, 1.91 - 0.075 * i)),
                (s * 0.58, -1, 0.36 - i * 0.26),
                rng.uniform(0.013, 0.021),
                "Chest",
            )
        for p, b, r in [
            ((0.36 * s, -0.02, 2.03), "Arm", "Upper"),
            ((0.58 * s, 0.1, 1.52), "Arm", "Fore"),
            ((0.55 * s, -0.22, 1.05), "Arm", "Hand"),
            ((0.27 * s, -0.16, 0.76), "", "Mid"),
            ((0.25 * s, 0.2, 0.4), "", "Fore"),
        ]:
            bone = b + ("L" if s == 1 else "R") + "_" + r
            p = V(p)
            nugget("crust", p, [0.052, 0.048, 0.066], bone, 5)
            for _ in range(17):
                nugget("grit", p + unit(rng.normal(size=3)) * 0.047, rng.uniform(0.005, 0.019, 3), bone)
            fracture(p, (s * 0.5, -1, -0.5), 0.021, bone)
    for x, z in [(0.11, 1.84), (-0.17, 1.76), (0.055, 1.69)]:
        p = V((x, -0.209, z))
        v = unit((0.55, -0.35, 0.45))
        K.turned_piece(
            "relic",
            p - 0.066 * v,
            p + 0.048 * v,
            [(0, 0.001), (0.33, 0.006), (0.89, 0.005), (0.91, 0.013), (0.99, 0.012), (1, 0)],
            "Chest",
            8,
        )
    p = V((0.525, -0.304, 0.93))
    g = np.linspace(0, tau, 26)
    K.cord("alloy", p + np.outer(np.cos(g), X) * 0.032 + np.outer(np.sin(g), Y + 0.45 * Z) * 0.032, 0.005, "ArmL_F1a", 8)

    # Ribbed scallop embedded at the collar
    def fan(u, v):
        a = (u - 0.5) * 1.96
        return (
            V((0.216, -0.11, 1.95))
            + np.outer(np.sin(a) * v * 0.09, X)
            + np.outer(np.cos(a) * v * 0.09, Z)
            + np.outer(0.022 * v * np.cos(a) + 0.003 * v * np.cos(a * 46), -Y)
        )

    sheet("shellchip", fan, 56, 6, 0.004, "Chest")


def bush(p, v, r, b):
    v = unit(v)
    for kind, offset, height, rad, n in [
        ("grease", -0.24, 0.31, 1.17, 20),
        ("alloy", 0, 0.31, 1.0, 24),
        ("iron", 0.16, 0.27, 0.75, 6),
        ("steel", 0.4, 0.09, 0.42, 12),
    ]:
        a = p + offset * r * v
        K.turned_piece(kind, a, a + v * r * height, [(0, r * rad), (0.76, r * rad), (1, 0.91 * r * rad), (1, 0)], b, n)


def plate(p, x, z, w, h, thick, b, kind="iron", bolts=True):
    x, z = unit(x), unit(z)
    sheet(kind, lambda u, v: p + np.outer(2 * u - 1, x * w) + np.outer(2 * v - 1, z * h), 5, 3, thick, b)
    if bolts:
        for i in (-1, 1):
            for j in (-1, 1):
                rivet("alloy", p + x * i * w * 0.8 + z * j * h * 0.72, np.cross(x, z), min(0.009, min(w, h) * 0.21), b)


def seams(spot, b, nu, nv, rows):
    kind, p, faces, b, m = K.PIECES[-1]
    if look == "wreck" and nv >= 8:
        # Eat through matching front/back quads and join their boundaries.
        count = nu * nv
        a = np.arange(count)
        gone = np.zeros(count, bool)
        for _ in range(4):
            i, j = rng.uniform(0.12, 0.88, 2) * [nu, nv]
            gone |= (a // nv - i) ** 2 + (a % nv - j) ** 2 < rng.uniform(0.45, 1.5, count) * rng.uniform(2, 8)
        rim = set()
        for i in np.where(gone)[0]:
            f = faces[i]
            for x, y in zip(f, f[1:] + f[:1]):
                if (y, x) in rim:
                    rim.remove((y, x))
                else:
                    rim.add((x, y))
        size = (nu + 1) * (nv + 1)
        faces[:] = [f for i, f in enumerate(faces) if i >= count * 2 or not gone[i % count]]
        for x, y in sorted(rim):
            faces.append((x, y, y + size, x + size))
            p[[x, x + size]] += rng.normal(0, 0.003, 3)
    t = np.linspace(0, 1, nu + 1)
    for end in (0, 1):
        K.cord("iron" if rows else "steel", spot(t, np.full_like(t, end), 0.001), 0.0065, b, 7)
    if nv >= 18 and rows:
        for u0 in (0.23, 0.74):
            sheet("iron", lambda u, v: spot(u0 + 0.037 * u, v, 0.008), 4, 10, 0.012, b)
            for v in np.linspace(0.14, 0.86, 5):
                a = spot([u0 + 0.018], [v], 0.009)[0]
                rivet("steel", a, spot([u0 + 0.018], [v], 0.05)[0] - a, 0.009, b)
        # Scab patch follows the plate curvature.
        sheet("iron", lambda u, v: spot(0.32 + 0.125 * u, 0.32 + 0.33 * v, 0.012), 9, 5, 0.016, b)
        for u in (0.33, 0.38, 0.435):
            for v in (0.36, 0.61):
                a = spot([u], [v], 0.012)[0]
                rivet("alloy", a, spot([u], [v], 0.05)[0] - a, 0.009, b)


def furnace(front, hc):
    b = "Chest"
    for i in range(7):
        for j in range(10):
            a = -0.65 + j * 0.455 - (i % 2) * 0.18
            sheet(
                "brick" if look != "still" else "steel",
                lambda u, v: np.stack(
                    [0.398 * np.cos(a + 0.438 * u), 0.316 * np.sin(a + 0.438 * u), 1.665 + 0.094 * i + 0.082 * v], 1
                ),
                5,
                2,
                0.043,
                b,
                {"make": rng.random()},
            )
    # Clinker in the cooler parts of the fuel bed and gussets at the door feet
    for i in range(42):
        x = rng.uniform(-0.31, 0.31)
        nugget("cinder", V((x, -0.23 + 0.68 * x * x, 1.85 + rng.uniform(-0.036, 0.054))), rng.uniform(0.009, 0.033, 3), b)
    for sign in (-1, 1):
        a = V((sign * 0.289, -0.36, 1.643))
        beam("iron", [a, a + V((0.106 * sign, 0.061, 0.138))], 0.031, 0.025, b, 39, up=Y, taper=0.55, chew=0.0009)
        bush(a - Y * 0.025, -Y, 0.018, b)
    for i in range(92):
        p = V((rng.uniform(-0.32, 0.32), rng.uniform(-0.265, 0.09), rng.uniform(1.78, 1.886)))
        nugget("cinder" if i % 4 else "coal", p, rng.uniform(0.012, 0.044, 3), b)
    for s in (-1, 1):
        # Door knuckles, dogs and return pipe
        x = 0.433 * s
        for z in (1.812, 2.128):
            p = V((x, -0.326, z))
            plate(p, X, Z, 0.07, 0.046, 0.048, b)
            if s < 0:
                for j in [-1, 0, 1]:
                    a = p + Z * (0.039 * j - 0.018) - Y * 0.012
                    K.turned_piece(
                        "alloy" if j == 0 else "iron",
                        a,
                        a + 0.036 * Z,
                        [(0, 0.025), (0.1, 0.029), (0.9, 0.029), (1, 0.025), (1, 0)],
                        b,
                    )
                rivet("steel", p + 0.058 * Z - 0.012 * Y, Z, 0.017, b)
            else:
                bush(p, -Y, 0.032, b)
                K.cord(
                    "steel",
                    [p - Y * 0.018, p - Y * 0.063 + 0.045 * X, p - Y * 0.069 + 0.061 * X - 0.091 * Z],
                    [0.015, 0.012, 0.019],
                    b,
                    9,
                )
        for i in (0, 1):
            path = bend(
                [
                    (s * 0.278, 0.255, 2.49 - i * 0.054),
                    (s * 0.413, 0.20, 2.477 - i * 0.055),
                    (s * 0.518, 0.03, 2.46 - i * 0.054),
                    (s * 0.545, -0.158, 2.348 - i * 0.06),
                    (s * 0.433, -0.263, 2.225 - i * 0.059),
                ],
                6,
            )
            K.cord("alloy" if i == 0 else "iron", path, 0.023, b, 12)
            for j in (4, 12, 21):
                q = path[j]
                v = unit(path[j + 1] - path[j - 1])
                K.turned_piece(
                    "steel",
                    q - 0.029 * v,
                    q + 0.029 * v,
                    [
                        (0, 0.023),
                        (0.08, 0.035),
                        (0.22, 0.035),
                        (0.25, 0.031),
                        (0.73, 0.031),
                        (0.77, 0.035),
                        (0.95, 0.035),
                        (1, 0.023),
                    ],
                    b,
                    8,
                )
                if j == 12:
                    beam("iron", [q, q - X * 0.103 * s - Z * 0.115], 0.018, 0.015, b, j, chew=0.0006)
        for j in range(4):
            q = V((s * 0.274, 0.231 + j * 0.007, 2.383 + j * 0.046))
            K.turned_piece("iron", q, q + 0.012 * Z, [(0, 0.08), (0.2, 0.094), (0.8, 0.094), (1, 0.08)], b)
    # Stay heads on the hips and sides of the water jacket
    for angle in np.linspace(0.06, math.pi - 0.06, 11):
        axis = unit((math.cos(angle), math.sin(angle) * 1.25, 0))
        for z in (0.014, 0.133):
            a = front(angle, z, 0.002)
            bush(a, axis, 0.023, b)
    # Ash drawer, slotted air slide and pull
    p = V((0, -0.432, 1.643))
    plate(p, X, Z, 0.29, 0.061, 0.127, b)
    plate(p - 0.009 * Y, X, Z, 0.208, 0.041, 0.014, b, "steel")
    for i in range(-5, 6):
        plate(p + X * i * 0.031 - 0.013 * Y, X, Z, 0.009, 0.027, 0.006, b, "grease", False)
    K.cord(
        "alloy",
        bend([p - X * 0.108, p - X * 0.097 - Y * 0.065, p + X * 0.097 - Y * 0.065, p + X * 0.108], 5),
        0.011,
        b,
        10,
    )
    # Curved foundry seal, double beaded rim and relief of interlaced petals
    p = V((0, -0.497, 2.302))
    plate(p, X, Z, 0.177, 0.054, 0.102, b)
    for scale in (1, 0.9):
        t = np.linspace(0, tau, 57)
        K.cord(
            "alloy",
            p + np.outer(np.cos(t), X * 0.144 * scale) + np.outer(np.sin(t), Z * 0.049 * scale) - Y * 0.003,
            0.003,
            b,
            6,
        )
    for s in (-1, 1):
        for j in range(3):
            t = np.linspace(0, tau, 31)
            K.cord(
                "alloy",
                p
                - 0.004 * Y
                + np.outer(s * (0.029 * j + 0.04 * (1 - np.cos(t))), X)
                + np.outer(0.026 * np.sin(t) + 0.009 * np.sin(2 * t + j), Z),
                0.0034,
                b,
                7,
            )
    bush(p, -Y, 0.017, b)
    if look == "still":
        t = np.linspace(0, tau * 5, 210)
        K.cord("alloy", np.stack([0.34 * np.cos(t), 0.296 * np.sin(t), 1.826 + t * 0.012], 1), 0.015, b, 10)
    b = "Head"
    T = K.turn_to((0, 0.18, 1), (0, 1, 0.01))
    for s in (-1, 1):
        bush(hc + s * 0.207 * X, s * X, 0.052, b)
        for j in range(4):
            a = s * (0.105 + j * 0.252)
            v = T @ V((math.sin(a), -1.12 * math.cos(a), 0))
            p = hc + 0.214 * v
            K.cord("iron", [p + 0.049 * T[:, 2], p + 0.097 * T[:, 2]], [0.008, 0.012], b, 8)
            if s == -1 and look == "wreck":
                nugget("silt", p + 0.07 * T[:, 2], [0.047, 0.031, 0.033], b, 4)
    for i in range(-3, 4):
        p = hc + T @ V((i * 0.032, -0.245 + 0.0025 * i * i, -0.047))
        plate(p, X, T[:, 2], 0.013, 0.043 - 0.004 * abs(i), 0.038, b, "grease", False)
        K.cord("steel", [p - 0.036 * T[:, 2], p + 0.036 * T[:, 2]], 0.004, b, 6)


def anvil(d, w):
    b = "ArmL_Hand"
    x = -K.turn_to(w, (0, 1, 0))[:, 0]
    y = np.cross(w, x)
    p = d + w * 0.227
    # Narrow waist, flared foot and stepped cheek
    for a, c, u, v, scale in [
        (-0.161, -0.094, 0.193, 0.16, 0.92),
        (-0.105, 0.02, 0.141, 0.145, 0.65),
        (0.01, 0.112, 0.093, 0.099, 1.48),
    ]:
        beam("iron", [p + a * y, p + c * y], u, v, b, 41, up=w, taper=scale, chew=0.0015)
    # Worn table rolled over the edges. Continuous annulus from square hardy to outer border.
    center = p - 0.137 * x
    edge = np.array([[-1, -0.90], [-0.96, -1], [0.96, -1], [1, -0.9], [1, 0.9], [0.96, 1], [-0.96, 1], [-1, 0.9]])
    rings = []
    for depth, width, length, shift in [
        (0.11, 0.035, 0.035, 0),
        (0.155, 0.035, 0.035, 0),
        (0.162, 0.04, 0.04, 0),
        (0.162, 0.189, 0.14, 0.061),
        (0.156, 0.198, 0.147, 0.061),
        (0.143, 0.2, 0.147, 0.061),
        (0.09, 0.186, 0.132, 0.061),
        (0.09, 0.035, 0.035, 0),
        (0.11, 0.035, 0.035, 0),
    ]:
        rings.append(center + y * depth + x * shift + np.outer(edge[:, 0], x * width) + np.outer(edge[:, 1], w * length))
    strip("steel", rings, b)
    a = p + 0.107 * x + 0.085 * y
    K.turned_piece(
        "steel", a, a + 0.178 * x, [(0, 0.075), (0.18, 0.077), (0.45, 0.058), (0.94, 0.014), (1, 0.006), (1, 0)], b, 22
    )
    for s in (-1, 1):
        bush(p - 0.135 * y + x * s * 0.184, s * x, 0.038, b)


def tread(p, e, b):
    for j in range(4):
        q = p + (e - p) * (0.18 + j * 0.23)
        q[2] = 0.016
        plate(q, X, Y, 0.061 - j * 0.003, 0.017, 0.015, b, "steel", False)
    plate(p + 0.51 * (e - p) + 0.044 * Z, X, Y, 0.048, 0.061, 0.015, b)


def jaws(p, m, e, x, o, b1, b2):
    for q, v, b in [(p, 0.042, b1), (m, 0.036, b2)]:
        for s in (-1, 1):
            bush(q + s * x * v, s * x, 0.022, b)
    v = unit(e - m)
    for i in range(4):
        a = e - v * (0.013 + 0.019 * i) - 0.022 * o
        beam("steel", [a - x * 0.023, a + x * 0.023], 0.007, 0.012, b2, i, up=o, chew=0.0006)
    beam("steel", [e - v * 0.03, e - o * 0.029 + v * 0.01], 0.024, 0.018, b2, 33, up=x, taper=0.65, chew=0.001)
