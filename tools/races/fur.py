"""The fur of a furred race (Frostkin: genes Furskin and FurryTail; docs/design/races.md "The looks"). The game draws it with the
kin's own coat (Rim3DEditor/KinMaterials.h, M_KinFur), so this makes only what that needs, by rule from where on the body a bit of
skin lies:

    python tools/races/fur.py <MakeHuman data folder> [out folder]
        T_Race<Race>Fur.png   R, G which way the hairs lie on the sheet (G up), B how bare, A how much of bare skin is skin (all of it)
        T_Race<Race>Coat.png  R dark guard hairs, G the second colour, B pale, A dark marks
        fur_<race>_<f|m>.npz  locks where the coat is long: line (metres, on the plain body), root, uv, mask; and the tail's own"""
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import parts
import skin
from skin import bump, noise, patchy, step

unit = parts.unit
RACES = ("frost",)
LOCKS = {"f": 5200, "m": 8200}
TAIL = dict(radius=0.024, locks=2600, long=(0.030, 0.085, 0.095, 0.055))


def coat(s):
    """By texel: the way the hairs lie (in space), how long (metres), how bare, and the four colour masks."""
    j = s.joint
    n, x, z = s.n, s.x, s.p[:, 2]
    q = s.q
    aside = np.sign(s.p[:, 0])
    # down the trunk and a little back; along each limb; from the brow back over the skull and down the jaw
    lie = np.tile(np.array([0, 0.25, -1.0]), (len(n), 1))
    lie[:, 0] += 0.25 * aside * step(0.2, 0.9, s.front)
    arm = unit(j["hand_l"] - j["upperarm_l"])[None] * np.c_[aside, np.ones((len(n), 2))]
    lie += (arm * 1.0 + np.array([0, 0.35, 0]) - lie) * step(0.02, 0.2, s.arm)[:, None]
    low = step(3.0, -4.0, q[:, 2])
    head = np.c_[0.35 * aside * step(1, 5, np.abs(q[:, 0])) * (1 - low), 0.8 - 0.55 * low, -1.0 * low + 0.1]
    lie += (head - lie) * (s.on_head * step(-13, -8, q[:, 2]))[:, None]
    lie += 0.55 * np.stack([noise(s.p, 0.05, 100 + k, 2) for k in range(3)], 1)
    lie = unit(lie - (lie * n).sum(1, keepdims=True) * n)
    # the face stays a face: bare from the hairline to the chin, whiskers down the jaw's edge
    # its edge an oval, thinning out hair by hair rather than cut
    edge = 4.6 + 1.5 * bump(q[:, 2] + 3.5, 4.5) - 0.9 * step(3.0, 7.0, q[:, 2])
    down = q[:, 2] + 11.6 + 0.3 * noise(s.p, 0.004, 116, 2) + 0.8 * noise(s.p, 0.014, 117, 2)        # and the chin with it, into the throat
    face = step(2.2, -2.2, q[:, 1] - edge - 2.6 * step(-7.5, -9.5, q[:, 2]) + 0.25 * noise(s.p, 0.004, 110, 2) + 0.5 * noise(s.p, 0.016, 114, 2))
    face = face * step(-1.7, 1.7, down) * step(9.4, 6.8, q[:, 2] + 0.5 * noise(s.p, 0.005, 115, 2)) * (x < 0.13) * (s.arm == 0) * (q[:, 2] > -16)
    crotch = bump(x, 0.055) * bump(z - (j["thigh_l"][2] - 0.045), 0.075) * step(-0.1, 0.4, s.front) * (s.arm == 0)
    ear = s.ears * step(-0.2, 0.5, -aside * n[:, 0] + 0.5 * s.front)
    nails = np.maximum(s.fnail, s.tnail)
    bare = np.clip(np.maximum.reduce([face, s.palm * 1.3, s.sole * 1.3, s.lips, ear, nails, step(0.35, 0.8, crotch), step(1.55, 1.85, s.arm), step(0.75, 0.95, s.toes)]), 0, 1)
    thin = bump(s.p[:, 0], 0.16) * step(0.3, 0.9, s.front) * step(j["thigh_l"][2], j["thigh_l"][2] + 0.1, z) * step(j["neck_01"][2] - 0.02, j["neck_01"][2] - 0.16, z)
    nape = step(3.0, 9.0, q[:, 1]) * step(4.0, -3.0, q[:, 2]) * step(-34, -16, q[:, 2]) * (x < 0.2)
    mane = np.clip(nape + step(j["upperarm_l"][2] - 0.07, j["upperarm_l"][2] + 0.03, z) * (1 - s.on_head) * (0.45 + 0.55 * step(0.2, -0.5, s.front)), 0, 1)
    jaw = s.on_head * step(-1.0, -5.0, q[:, 2]) * step(5.0, 7.0, q[:, 1]) * step(11.5, 8.5, q[:, 1])
    fore = bump(s.arm - 0.82, 0.24) * step(-0.6, 0.6, n[:, 1]) + 0.5 * bump(s.arm - 0.30, 0.25)
    shin = bump(s.leg - 0.86, 0.13) * step(-0.8, 0.5, n[:, 1])
    long = 0.010 + 0.034 * mane + 0.024 * np.clip(jaw, 0, 1) + 0.024 * fore + 0.020 * shin
    long = long * (1 - 0.35 * thin) * (1 - bare)
    back = step(0.2, 0.9, -s.front) * (1 - s.on_head)
    guard = 0.26 + 0.34 * back + 0.25 * bump(s.p[:, 0], 0.05) * back + 0.15 * step(0.4, 0.9, s.arm) + 0.12 * noise(s.p, 0.08, 111, 3)
    second = 0.55 * patchy(s, np.full(len(n), 0.42), 0.10, 112, 0.4) + 0.3 * fore
    pale = np.clip(0.9 * thin + 0.75 * np.clip(jaw, 0, 1) + 0.45 * step(0.3, 0.9, s.front) * (1 - s.on_head) + 0.3 * step(0.3, -0.6, aside * n[:, 0]) * s.on_arm, 0, 1)
    pale = pale * (0.6 + 0.4 * patchy(s, np.full(len(n), 0.6), 0.02, 113, 0.3))
    dark = np.clip(0.75 * step(1.05, 1.5, s.arm) + 0.7 * step(0.93, 1.0, s.leg) + 0.3 * nape, 0, 1)
    return lie, long, bare, np.clip(np.stack([guard, second, pale, dark], 1), 0, 1)


def on_sheet(s, lie):
    """A way along the skin as a way on the sheet, u and up."""
    u, v = s.way[:, 0], s.way[:, 1]
    a, b, c = (u * u).sum(1), (u * v).sum(1), (v * v).sum(1)
    p, q = (lie * u).sum(1), (lie * v).sum(1)
    d = np.stack([p * c - q * b, q * a - p * b], 1) * np.sign(a * c - b * b + 1e-30)[:, None]
    return unit(d)


def curve(root, lie, out, long, rng, steps=6):
    """Hairs' middle lines: up out of the coat, over and down along it, each lock its own bend."""
    t = np.linspace(0, 1, steps)[None, :, None]
    own = unit(lie + rng.normal(0, 0.12, lie.shape))
    droop = np.array([0, 0, -0.42])[None, None] * t ** 2
    lift = out[:, None] * (0.30 * t * (1 - 0.6 * t))
    return root[:, None] + long[:, None, None] * (own[:, None] * t * 0.92 + lift + droop)


def locks(s, fields, body, count, seed=3):
    """Where the coat is long, on this race's own skin."""
    lie, long, bare, mask = fields
    rng = np.random.default_rng(seed)
    area = np.linalg.norm(np.cross(s.way[:, 0], s.way[:, 1]), axis=1)
    want = area * np.clip((long - 0.0125) / 0.02, 0, 1) ** 0.8
    pick = rng.choice(len(want), count, p=want / want.sum())
    corner, share = s.corner[pick], s.share[pick].astype(float)
    p, n = body.p[corner], body.n[corner]
    root, out = (p * share[..., None]).sum(1), unit((n * share[..., None]).sum(1))
    way = lie[pick] - (lie[pick] * out).sum(1, keepdims=True) * out
    size = long[pick] * rng.uniform(0.7, 1.25, count)
    return curve(root, unit(way), out, size, rng), corner, share, s.at[pick], mask[pick], size


def tail(line, seed=5, rows=60, around=14):
    """A brush on the tail's bones (`line`: their joints): its skin, and the locks on it with how far along each is."""
    rng = np.random.default_rng(seed)
    n = len(line)
    at = np.linspace(0, n - 1, rows)
    i = np.minimum(at.astype(int), n - 2)
    path = line[i] * (1 - (at - i))[:, None] + line[i + 1] * (at - i)[:, None]
    for _ in range(12):
        path[1:-1] = (path[:-2] + 2 * path[1:-1] + path[2:]) / 4
    t = np.linspace(0, 1, rows)
    r = TAIL["radius"] * (1 - 0.72 * t ** 1.6)
    p, faces, uv, _ = parts.tube(path, np.tile([1.0, 0, 0], (rows, 1)), r, r, around)
    tone = lambda t: np.clip(np.stack([0.45 + 0.2 * np.sin(t * 9), 0.35 + 0 * t, 0.15 * (1 - t), 0.8 * step(0.78, 0.95, t)], 1), 0, 1)  # noqa: E731
    solid = parts.piece(p, faces, uv, 1.0, 0, "tail", "tail", along=np.r_[np.repeat(t, around), 1.0])
    solid["mask"] = tone(solid["along"])
    k = TAIL["locks"]
    where = np.sort(rng.uniform(0.015, 0.995, k))
    f = where * (rows - 1)
    a = np.minimum(f.astype(int), rows - 2)
    w = (f - a)[:, None]
    mid = path[a] * (1 - w) + path[a + 1] * w
    along = unit(np.gradient(path, axis=0))[a]
    side = unit(np.cross(along, [1.0, 0, 0]))
    round_ = rng.uniform(0, 2 * np.pi, k)[:, None]
    out = side * np.cos(round_) + np.cross(along, side) * np.sin(round_)
    long = np.interp(where, [0, 0.3, 0.8, 1.0], TAIL["long"]) * rng.uniform(0.7, 1.2, k)
    lines = curve(mid + out * np.interp(where, t, r)[:, None] * 0.9, along, out, long, rng)
    return solid, lines, where, tone(np.clip(where + rng.normal(0, 0.03, k), 0, 1)), long, out


def main(data, folder):
    from PIL import Image
    human = parts.mh_builds.Human(data)
    s = skin.Sheet(human)
    for race in RACES:
        fields = coat(s)
        lie, long, bare, mask = fields
        way = on_sheet(s, lie)
        fur = np.c_[way * 0.5 + 0.5, bare, np.ones(len(way))]
        for name, v in (("Fur", fur), ("Coat", mask)):
            im = (np.clip(s.paint(v.astype("f4")), 0, 1) * 255 + 0.5).astype("u1")
            Image.fromarray(im, "RGBA").save(os.path.join(folder, f"T_Race{race.capitalize()}{name}.png"))
        for sex in "fm":
            body = parts.Skin(human, race, sex)
            lines, corner, share, uv, tone, size = locks(s, fields, body, LOCKS[sex])
            moved = ((body.p - body.plain)[corner] * share[..., None]).sum(1)
            np.savez_compressed(os.path.join(folder, f"fur_{race}_{sex}.npz"), line=(lines - moved[:, None]).astype("f4"), root=(body.plain[corner] * share[..., None]).sum(1).astype("f4"),
                                uv=uv.astype("f4"), mask=tone.astype("f2"), long=size.astype("f2"))
            print(race, sex, len(lines), "locks")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2] if len(sys.argv) > 2 else parts.mh_races.OUT)
