"""Surface growth, fractures and fittings. All dimensions in metres."""

import os

import numpy as np
from stones import K, ball_mesh, noise3, rivet, rock, unit

look = os.getenv("LOOK", "")
R = np.random.default_rng(412)
U = R.uniform
Z = np.array([0.0, 0.0, 1.0])
tau = 2 * np.pi


def lump(k, p, r, b, n=3, T=None):
    a, f = ball_mesh(n)
    v = a * r
    K.put(k, p + (v if T is None else v @ T.T), f, b, {"make": R.random()})


def lens(p, d, r, b, k="eye"):
    x, y, z = K.turn_to(d).T
    for h, w, t, col in [(0, 1, 0.48, k), (0.39, 0.54, 0.15, "pitch"), (0.51, 0.31, 0.08, k)]:
        lump(col, p + r * h * z, r * np.array([w, w * 0.85, t]), b, 7, K.turn_to(d))
    lump("glint", p + r * (0.57 * z - 0.27 * x + 0.26 * y), r * np.array([0.14, 0.1, 0.09]), b, 4)


def sprout(p, b, o):
    from tree_dress import leaf

    x, y, _ = K.turn_to(o).T
    for j in range(11):
        d = unit(o * 0.55 + Z * U(0.3, 1.6) + x * U(-1, 1) + y * U(-0.5, 0.6))
        l = U(0.065, 0.2)
        if j < 3:
            q = p + d * l
            K.cord("straw", [p, q, q + Z * 0.04], [0.002, 0.0015, 0.001], b, 4)
            lump("floss", q + Z * 0.04, (0.008, 0.008, 0.014), b)
        elif j < 6:
            t = np.linspace(0, 1, 11)
            line = p + np.outer(t, d * l) + np.outer(t * (1 - t), Z * 0.16)
            K.cord("frond", line, np.linspace(0.003, 0.0007, 11), b, 4)
            for i, q in enumerate(line[2:]):
                for s in (-1, 1):
                    leaf(q, x * s + d * 0.56, o, 0.05 - i * 0.004, b, R.random(), 0.2, "frond")
        else:
            leaf(p, d, o, l, b, R.random(), 0.034, "frond")


def crag(c, r, b, turn, seed, **kw):
    c, r = np.array(c), np.array(r)
    T = np.eye(3) if turn is None else turn
    fist = b == "ArmL_Hand"
    if fist:
        kw.update(n=58, planes=10, rough=0.009, flat=[((0.5, -1, 0.2), 0.79), ((0, -0.5, -1), 0.8)])
    kw["n"] = max(9, int(kw.get("n", 26) * (0.98 if max(r) > 0.29 else 0.8)))
    rock("rock", c, r, b, seed, turn, round_=0.027, **kw)
    p = K.PIECES[-1][1]  # rock returns a separate copy
    a = (p - c) @ T / r
    if look == "basalt" and b != "Head" and (not b.endswith("_Hand") or fist):
        g = np.arange(6) * tau / 6 + U(0, 1)
        width = np.max(a[:, :2] @ np.array([np.cos(g), np.sin(g)]), axis=1)
        cap = abs(a[:, 2] + a[:, 0] * U(-0.19, 0.19) + 0.055 * noise3(a * 2, seed))
        a *= ((0.86 + noise3(a * 5, seed + 5) * 0.016) / np.maximum(width, cap))[:, None]
    if look == "sandstone" and max(r) > 0.155:
        from scipy.spatial import cKDTree

        sites = a[R.integers(len(a), size=95)]
        dist = cKDTree(sites).query(a)[0]
        a *= (
            1
            - 0.157 * np.exp(-((dist / 0.113) ** 2)) * np.clip(noise3(a, seed) + 0.55, 0, 1)
            + 0.026 * np.sin(a[:, 2] * 27 + a[:, 0] * 4)
        )[:, None]
    if fist or max(r) > 0.31:
        for q in a[R.integers(len(a), size=26)]:
            a *= (1 - 0.09 * np.maximum(0, 1 - np.linalg.norm(a - q, axis=1) / U(0.08, 0.22)))[:, None]
    if fist and look != "basalt":
        for d in [[0.65, -1, 0.63], [-0.75, -1, -0.45], [0.12, -1, -0.74], [1, -0.16, 0.42]]:
            a /= np.maximum(1, (a @ unit(d) / 0.80))[:, None]
    if seed == 142 and look != "basalt":  # hollow under the left chest stone
        dist = np.linalg.norm((a - [0.12, -0.96, -0.22]) * [1, 1, 0.8], axis=1)
        a *= (1 - 0.49 * np.clip((0.45 - dist) * 5, 0, 1))[:, None]
    p[:] = c + (a * r) @ T.T
    if max(r) < 0.155 or b == "Head":
        return
    for j in range(4):
        ray = unit([U(-1, 1), U(-1, 0.12), U(0.23, 1)])
        dots = (p - c) @ ray / np.maximum(1e-6, np.linalg.norm(p - c, axis=1))
        q = p[np.argmax(dots)]
        o = unit(q - c)
        x, y, _z = K.turn_to(o).T
        if j == 0 and look in ("", "field"):
            for i in range(15):
                h = q + x * U(-0.064, 0.064) + y * U(-0.045, 0.045)
                h = p[np.argmin(np.linalg.norm(p - h, axis=1))]
                lump("moss", h, (U(0.021, 0.049), U(0.016, 0.038), U(0.012, 0.026)), b, 3, K.turn_to(o))
                patch = K.PIECES[-1][1]
                patch += (patch - h) * R.normal(0, 0.115, (len(patch), 1))
            if seed % 3 == 0 or b in ("Body", "Chest"):
                sprout(q, b, o)
            if seed % 2:
                for i in range(6):
                    h = q + x * U(-0.021, 0.021)
                    K.cord(
                        "earth",
                        [h, h + o * 0.044, h + o * 0.06 - Z * 0.051 + x * U(-0.02, 0.02), h + o * 0.055 - Z * U(0.082, 0.174)],
                        [0.009, 0.006, 0.003, 0.001],
                        b,
                        4,
                    )
        else:
            nearby = p[np.argsort(np.linalg.norm(p - q, axis=1))[:10]]
            normal = np.linalg.svd(nearby - q, full_matrices=False)[2][-1]
            x, y, _ = K.turn_to(normal).T
            for g in np.arange(8) * tau / 8 + U(0, 1):
                v = x * np.cos(g) + y * np.sin(g)
                w = U(0.006, 0.015)
                lump("lichen", q + v * w, (U(0.004, 0.009), 0.003, w * 1.18), b, 2, K.turn_to(v, normal))
    return p


def arm(line, name):
    """Bark scales and spiral cambium ridges follow the bough centreline."""
    from sculpt import ball, chain, cut, mark
    from tree_dress import leaf

    for j, b in enumerate([name + "_Upper", name + "_Fore"]):
        mid = line[7 + j * 7 : 15 + j * 7]
        t = np.linspace(0, 1, 25)
        path = np.stack([np.interp(t, np.linspace(0, 1, len(mid)), v) for v in mid.T], 1)
        frames = np.array([K.turn_to(d, (0, -1, 0)) for d in np.gradient(path, axis=0)])
        r = np.interp(t, [0, 0.5, 1], [0.266, 0.238, 0.217] if not j else [0.217, 0.19, 0.167])
        for i in range(12):
            g = i * tau / 12 + t * 1.3 + 0.12 * np.sin(8 * t + i)
            out = frames[:, :, 0] * np.cos(g[:, None]) + frames[:, :, 1] * np.sin(g[:, None])
            spine = path + out * (r - 0.018)[:, None]
            chain(spine[::2], 0.039 + 0.009 * np.sin(t[::2] * 15 + i), 0.018)
            for start in range(R.integers(3), 21, 5):
                q = spine[start : start + 5] + out[start : start + 5] * 0.038
                rad = U(0.032, 0.057)
                x = np.cross(out[start], frames[start, :, 2])
                K.cord(
                    "rind",
                    q + [x * U(-0.015, 0.015) for _ in q],
                    rad * np.array([0.28, 0.84, 1, 0.81, 0.15]),
                    b,
                    6,
                    {"make": R.random()},
                )
                pts = K.PIECES[-1][1]
                pts -= np.outer((pts - np.repeat(q, 6, axis=0)) @ out[start], out[start]) * 0.49
            if i in (2, 6):
                k = R.integers(7, 19)
                p, d = spine[k], unit(out[k] + Z * 0.38)
                ball(p, (0.113, 0.109, 0.127), 0.037)
                if i == 2:
                    ball(p + d * 0.091, (0.048,) * 3, 0.019, op=cut)
                    mark("hollow", p + d * 0.091, 0.064)
                else:
                    tip = p + d * U(0.17, 0.25)
                    K.cord("rind", [p, p + d * 0.11, tip], [0.112, 0.069, 0.045], b, 9)
                    lump("heartwood", tip, (0.043, 0.042, 0.011), b, 4, K.turn_to(d))
                    for u in np.arange(8) * tau / 8:
                        h = tip + K.turn_to(d) @ np.array([np.cos(u), np.sin(u), 0]) * 0.039
                        K.cord("rind", [h - d * 0.09, h, h + d * U(0.012, 0.064)], [0.023, 0.012, 0.001], b, 5)
        for i in range(2):
            g = i * 3.4 + 1.1 + t * 4.9
            out = frames[:, :, 0] * np.cos(g[:, None]) + frames[:, :, 1] * np.sin(g[:, None])
            vine = path + out * (r + 0.039)[:, None]
            K.cord("rind", vine, np.linspace(0.03, 0.009, len(t)), b, 6)
            if look != "burnt":
                for k in range(3, 23):
                    leaf(
                        vine[k],
                        out[k] * 0.45 + frames[k, :, 2] * (-1) ** k - Z * 0.65,
                        out[k],
                        U(0.077, 0.15),
                        b,
                        R.random(),
                        0.39,
                    )


def digit(line, name, i):
    for j in range(2):
        b = f"{name}_F{i}{'ab'[j]}"
        for g in np.arange(4) * tau / 4:
            o = np.array([np.cos(g), np.sin(g), 0])
            q = line[8 * j : 8 * j + 9] + np.outer(np.linspace(0.058, 0.021, 17)[8 * j : 8 * j + 9], o)
            K.cord("rind", q, np.linspace(0.018, 0.007, 9), b, 5)
            h = q[4]
            K.cord("heartwood", [h, h + o * 0.023 - Z * 0.042, h + o * 0.039 - Z * U(0.07, 0.12)], [0.014, 0.009, 0.001], b, 4)


def crown(ends):
    from tree_dress import leaf

    for i, (p, d, b) in enumerate(ends[6::7]):
        for s in (-1, 1):
            v = unit(d + R.normal(0, 0.52, 3))
            q = p + v * U(0.08, 0.165)
            h = q + unit(v + R.normal(0, 0.56, 3)) * U(0.06, 0.135)
            K.cord("rind", [p, q, h], [0.011, 0.007, 0.002], b, 4)
            if look == "burnt" or (i // 3) % 5 == 1:
                continue
            for _ in range(5 if look != "blossom" else 3):
                leaf(
                    q if R.random() < 0.4 else h,
                    v * 0.47 + R.normal(size=3),
                    Z + R.normal(0, 0.39, 3),
                    U(0.105, 0.195),
                    b,
                    R.random(),
                    0.25,
                )
            if look == "blossom":
                for a in (q, h, (q + h) / 2, h + v * 0.043):
                    if np.linalg.norm(a - h) < 0.05 and np.linalg.norm(a - h) > 0.001:
                        K.cord("rind", [h, a], [0.003, 0.001], b, 4)
                    x, y, o = K.turn_to(R.normal(size=3)).T
                    for g in np.arange(5) * tau / 5:
                        leaf(a, x * np.cos(g) + y * np.sin(g) + o * 0.35, o, U(0.035, 0.061), b, R.random(), 0.46, "petal")
                    lump("pollen", a, 0.009, b, 1)
    # Curl the topmost shoots back into the original crown envelope.
    for _, points, _, bone, _ in K.PIECES:
        if bone.startswith("Bough"):
            points[:, 2] -= 0.78 * np.maximum(points[:, 2] - 6, 0)
    if look == "burnt":
        return
    p, d, b = ends[7 * 8 + 2]
    for j in range(40):
        g = U(0, tau) + np.linspace(0, U(2, 5), 11)
        h = U(0, 0.11)
        r = 0.08 + h * 0.62 + U(-0.012, 0.012)
        q = p + np.stack([r * np.cos(g), r * np.sin(g), h + 0.015 * np.sin(4 * g + j)], 1)
        K.cord("straw", q, np.linspace(0.006, 0.002, 11), b, 4)
    for p, d, b in ends[::19]:
        leaf(p, d + R.normal(size=3), Z, 0.073, b, R.random(), 0.33, "petal" if look == "blossom" else "straw")


def split_lip(line, width):
    for i in range(6, len(line) - 5):
        s = (-1) ** i
        p = line[i] + [s * width[i], 0.047, 0]
        b = "Trunk2" if p[2] > 3.25 else "Trunk1"
        for _ in range(3):
            q = p + [-s * U(0.015, 0.09), U(-0.028, 0.047), -U(0.032, 0.17)]
            K.cord("heartwood", [p, (q + p) / 2 + [0, -0.01, 0], q], [0.013, 0.008, 0.0006], b, 4)
        if look == "burnt":
            lump("ember", line[i] + [0, 0.19 + width[i], 0], (0.036, 0.021, 0.047), b)


def brand(p, o, axis, b, r, curve=0.95):
    """A scorched rosette, bent to the stave."""
    x = unit(np.cross(axis, o))
    y = np.cross(o, x)
    t = np.linspace(0, tau, 57)
    for rr in (r, r * 0.83, r * (0.47 + 0.24 * np.cos(6 * t)), r * 0.17):
        u, v = rr * np.cos(t), rr * np.sin(t)
        loop = p + np.outer(u, x) + np.outer(v, y) - np.outer(u * u + v * v * 0.32, o) * curve
        K.cord("brand", loop, 0.0023, b, 4)
    for g in np.arange(6) * tau / 6:
        lump("brand", p + 0.023 * (np.cos(g) * x + np.sin(g) * y), 0.003, b, 2)


def plug(p, d, b, r):
    K.turned_piece("pitch", p - d * 0.009, p + d * 0.006, [(0, r * 1.1), (0.86, r * 1.1), (1, r * 0.91), (1, 0)], b, 18)
    K.turned_piece("peg", p, p + d * 0.014, [(0, r), (0.75, r), (0.98, r * 0.87), (1, 0)], b, 17, U(0, 1))
    if r > 0.025:
        x, _y, z = K.turn_to(d).T
        for s in (-1, 1):
            rivet("stud", p + d * 0.014 + x * s * r * 0.57, z, 0.004, b)


def stave(spot, b, i, axis, left):
    def frame(u, v):
        p, q, h = spot(np.array([u, u + 0.002, u]), np.array([v, v, v + 0.002]))
        return p, unit(np.cross(q - p, h - p))

    for end in (0, 1):
        p, o = frame(U(0.34, 0.66), 0.036 if end == 0 else 0.963)
        if i % 3 == 0:
            plug(p, o, b, 0.009)
        u = U(0.24, 0.76)
        v = np.linspace(0, U(0.055, 0.145), 6)
        K.cord("brand", spot(u + R.normal(0, 0.008, 6), v if not end else 1 - v), np.linspace(0.0024, 0.00025, 6), b, 4)
    if look == "hulk":
        v = np.linspace(0.01, 0.99, 20)
        K.cord("oakum", spot(0.018 + R.normal(0, 0.005, 20), v), 0.004, b, 5)
    if left < 1:
        return
    if b == "Chest" and i in (15, 17):
        p, o = frame(0.5, 0.485 if i == 15 else 0.54)
        if i == 15:
            plug(p, o, b, 0.043)
        else:
            brand(p + o * 0.001, o, axis, b, 0.046)
    if look == "hulk" and b not in ("Head", "Chest") and i % 3 == 1:
        from tree_dress import leaf

        for _ in range(12):
            p, o = frame(U(0.15, 0.86), U(0.25, 0.49))
            r = U(0.009, 0.021)
            K.turned_piece(
                "shell",
                p - o * 0.006,
                p + o * r,
                [(0, r * 1.23), (0.62, r), (1, r * 0.67), (0.9, r * 0.44), (0.42, r * 0.28)],
                b,
                8,
                U(0, 1),
            )
            lump("pitch", p + o * r * 0.52, r * 0.39, b, 2)
            if R.random() < 0.22:
                leaf(p, o * 0.65 - Z + R.normal(0, 0.24, 3), o, U(0.09, 0.22), b, R.random(), 0.092, "weed")


def lash(kind, a, b, r0, r1, turns, thick, bone_, seed=0):
    a, b = np.array(a), np.array(b)
    x, y, z = K.turn_to(b - a, (0, 1, 0.01)).T
    t = np.linspace(0, 1, turns * 72)
    g = t * turns * tau + seed
    ray = np.outer(np.cos(g), x) + np.outer(np.sin(g), y)
    spine = a + np.outer(t, b - a) + ray * (r0 + (r1 - r0) * t + 0.0017 * np.sin(3.1 * g))[:, None]
    for j in range(3):
        angle = g * 9 + tau * j / 3
        q = spine + thick * 0.51 * (ray * np.cos(angle[:, None]) + np.outer(np.sin(angle), z))
        end = q[-1]
        rest = [end + ray[-1] * 0.025 - Z * 0.02, end + ray[-1] * 0.031 - Z * U(0.057, 0.095)]
        K.cord(kind, np.vstack([q, rest]), thick * 0.56, bone_, 5)
        for _ in range(5):
            K.cord(kind, [rest[0], rest[1], rest[1] + R.normal(0, 0.011, 3) - Z * 0.04], [0.002, 0.0015, 0.0003], bone_, 4)


def bunghole(f, T):
    x, y, d = T.T
    p = f + y * 0.01
    K.turned_piece(
        "pitch",
        p - d * 0.076,
        p + d * 0.014,
        [(0, 0), (0, 0.05), (1, 0.05), (1, 0.087), (0.92, 0.091), (0.74, 0.082)],
        "Head",
        36,
    )
    K.turned_piece(
        "brass",
        p,
        p + d * 0.023,
        [(0, 0.075), (0.78, 0.075), (1, 0.067), (0.89, 0.061), (1, 0.055), (0.8, 0.049), (-1, 0.048)],
        "Head",
        40,
    )
    for g in np.arange(8) * tau / 8:
        rivet("stud", p + d * 0.021 + 0.062 * (np.cos(g) * x + np.sin(g) * y), d, 0.004, "Head")
    # The liquid catches the lower rim of the bung. A black seed sits just under its surface.
    c = p - d * 0.044 + x * 0.004 - y * 0.004
    lump("eye", c, (0.038, 0.034, 0.023), "Head", 10, T)
    lump("pitch", c + d * 0.018 - x * 0.007 + y * 0.005, (0.022, 0.022, 0.008), "Head", 9, T)
    for u, v, r in [(-0.014, 0.014, 0.0034), (-0.007, 0.016, 0.0016), (0.016, -0.014, 0.0013)]:
        lump("glint", c + x * u + y * v + d * (0.024 if u < 0 else 0.018), r, "Head", 4)
    # Narrow bead around the recessed bore
    g = np.linspace(0, tau, 41)
    K.cord("stud", p + 0.022 * d + 0.052 * (np.outer(np.cos(g), x) + np.outer(np.sin(g), y)), 0.0016, "Head", 5)
