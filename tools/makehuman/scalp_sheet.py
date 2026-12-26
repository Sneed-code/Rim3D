"""Hair roots on the scalp, one sheet for every hairstyle (docs/design/photoreal-people.md "No bare scalp").

A groom's strands leave the skin bare between them: partings read as wide pale stripes and the hairline as a wig's edge. Real
hair is denser at the root than any game can draw, so the skin itself carries the rest: this draws the roots on MakeHuman's
own texture layout (the same for both bases, every slider and race), tinted in the game with the person's hair colour.

  scalp.png  2048 x 2048, half of the head (the other half reads it mirrored).  R: the shade of dense roots, soft at the
             hairline. G: single hairs combed the way hair grows, down over the hairline as fine baby hairs. B: where a
             man's beard grows, for the shadow a shaved one leaves.

Usage: python scalp_sheet.py [out folder]
"""
import os
import sys

import numpy as np

import skin_rules

# u0, v0, u1, v1 of the drawn half (v down); the other half is at MIRROR - v. SkinRulesCommandlet.cpp has the same numbers.
AREA = (0.6000, 0.5166, 1.0000, 0.9166)
MIRROR = 1.0332
SIZE = 2048
SUPER = 2
# Where hair starts: the lowest elevation (degrees from the skull's middle) by the angle from the face's middle. This is
# grow_hair.py's HAIRLINE lowered until the grooms' own roots all stand on the shade on both bases (their skulls are not
# this mesh's): 97% of the woman's and 91% of the man's do, and every one at the forehead.
HAIRLINE = ((0, 8), (30, 6), (55, 1), (75, -4), (90, -1), (105, -10), (125, -28), (150, -41), (180, -46))


def skull(mesh):
    """Middle and radius of the sphere through the crown, as grow_hair.py fits it."""
    top = mesh.p[:, 1].max()
    head = mesh.joint["head"][1]
    crown = mesh.p[(mesh.p[:, 1] > head + 0.55 * (top - head)) & (np.abs(mesh.p[:, 0]) < 12)]
    a = np.c_[2 * crown, np.ones(len(crown))]
    x = np.linalg.lstsq(a, (crown ** 2).sum(1), rcond=None)[0]
    return x[:3], float(np.sqrt(x[3] + x[:3] @ x[:3]))


def above_hairline(p, middle, radius):
    """How far above the hairline a place on the head is, in cm (below: negative)."""
    d = p - middle
    d = d / np.maximum(np.linalg.norm(d, axis=-1, keepdims=True), 1e-6)
    around = np.degrees(np.arctan2(np.abs(d[..., 0]), d[..., 2]))
    up = np.degrees(np.arcsin(np.clip(d[..., 1], -1, 1)))
    return np.radians(up - np.interp(around, *zip(*HAIRLINE))) * radius


def draw_scalp(mesh, size, seed=11):
    import cv2
    rng = np.random.default_rng(seed)
    sheet = skin_rules.Sheet(mesh, AREA, size)
    middle, radius = skull(mesh)
    noise = skin_rules.Noise(seed)
    above = above_hairline(sheet.pos, middle, radius)
    # Never on the ears.
    from scipy.spatial import cKDTree
    ears = mesh.p[mesh.groups["ears"]]
    ear = cKDTree(ears).query(sheet.pos.reshape(-1, 3), workers=-1)[0].reshape(size, size)
    clear = skin_rules.step(0.15, 0.7, ear)
    ragged = above + 0.45 * noise.at(sheet.pos, 1.6, 2)
    shade = skin_rules.step(-0.35, 1.5, ragged) * clear
    # How texture coordinates move over the skin: a step along the skin (cm) as texels.
    smooth = np.stack([cv2.GaussianBlur(sheet.pos[..., i], (0, 0), 6.0) for i in range(3)], 2)
    across, down = np.gradient(smooth, axis=1), np.gradient(smooth, axis=0)
    big = np.zeros((size * SUPER,) * 2, np.float32)
    ys, xs = np.nonzero(sheet.hit & (above > -1.1) & (clear > 0.3))
    # As many hairs a square cm all over, whatever the layout stretches; at the hairline and just past it fewer and finer.
    cell = np.linalg.norm(np.cross(across[ys, xs], down[ys, xs]), axis=1)
    share = cell * np.interp(above[ys, xs], [-1.1, -0.5, 0.0, 0.8], [0.04, 0.22, 0.8, 1.0])
    count = int(110 * share.sum())
    for k in rng.choice(len(xs), size=count, p=share / share.sum()):
        x, y = xs[k] + rng.random(), ys[k] + rng.random()
        up = above[ys[k], xs[k]]
        baby = np.interp(up, [-0.8, 0.6], [1.0, 0.0])
        d = sheet.pos[ys[k], xs[k]] - middle
        front = np.clip(d[2] / radius, 0, 1)
        side = np.sign(d[0]) if abs(d[0]) > 0.3 else rng.choice([-1, 1])
        way = np.array([0.35 * side * front, -0.75 * (1 - front) - 0.15, -1.0]) + rng.normal(0, 0.22 + 0.35 * baby, 3)
        length = rng.uniform(0.35, 0.8) * (1 - 0.25 * baby)
        dark = rng.uniform(0.55, 1.0) * (1 - 0.45 * baby)
        points = [(x, y)]
        curl = rng.normal(0, 0.25 * baby + 0.05, 3)
        for step in range(6):
            i, j = int(np.clip(points[-1][1], 0, size - 1)), int(np.clip(points[-1][0], 0, size - 1))
            a, b, n = across[i, j], down[i, j], sheet.nrm[i, j]
            t = way - n * (way @ n)
            t *= length / 6 / max(np.linalg.norm(t), 1e-6)
            aa, ab, bb = a @ a, a @ b, b @ b
            det = aa * bb - ab * ab
            if det < 1e-12:
                break
            ta, tb = t @ a, t @ b
            move = np.array([(ta * bb - tb * ab) / det, (tb * aa - ta * ab) / det])
            far = np.hypot(*move)
            if far > size * 0.02:
                break
            points.append((points[-1][0] + move[0], points[-1][1] + move[1]))
            way = way + curl
        for s in range(len(points) - 1):
            p, q = (tuple(int(round(v * SUPER * 16)) for v in points[s + e]) for e in (0, 1))
            cv2.line(big, p, q, float(dark * (1 - 0.6 * s / 6)), 1, cv2.LINE_AA, 4)
    hairs = cv2.resize(big, (size, size), interpolation=cv2.INTER_AREA)
    fill = lambda a: np.asarray(a)[sheet.near[0], sheet.near[1]]
    return fill(shade), np.clip(np.where(sheet.outside < 3, hairs, 0) * 1.6, 0, 1)


def draw_beard(mesh, size):
    """Lip, cheeks up to a line from the mouth's corner to the ear, chin, jaw and the throat's top; never the lips."""
    from scipy.spatial import cKDTree
    sheet = skin_rules.Sheet(mesh, AREA, size)
    p = sheet.pos
    x, y = np.abs(p[..., 0]), p[..., 1]
    eye, mouth = mesh.joint["l-eye"], mesh.joint["mouth"]
    lips = mesh.p[mesh.groups["lips"]]
    middle = lips[np.abs(lips[:, 0]) < 0.4]
    top, bottom = middle[:, 1].max(), middle[:, 1].min()
    corner = lips[lips[:, 0].argmax()]
    noise = skin_rules.Noise(23).at(p, 1.3, 2)
    line = np.interp(x, [0, 1.6, corner[0] + 0.4, corner[0] + 2.0, 6.2, 7.2], [top + 1.1, top + 0.9, corner[1] + 0.6, corner[1] + 1.3, eye[1] - 2.2, eye[1]])
    under = skin_rules.step(0.5, -0.9, y - line + 0.5 * noise)
    throat = skin_rules.step(bottom - 8.0, bottom - 4.5, y + 0.6 * noise)
    ears = mesh.p[mesh.groups["ears"]]
    ahead = skin_rules.step(ears[:, 2].max() - 1.2, ears[:, 2].max() + 0.6, p[..., 2])
    off_lips = skin_rules.step(0.10, 0.45, cKDTree(lips).query(p.reshape(-1, 3), workers=-1)[0].reshape(size, size))
    # Densest on the chin and the lip, thin on the cheeks.
    dense = 0.62 + 0.38 * skin_rules.step(4.6, 2.0, x)
    # Nothing inside the mouth.
    outside = p[..., 2] > mouth[2] - 6.0
    mask = under * throat * ahead * off_lips * dense * outside
    return np.asarray(mask)[sheet.near[0], sheet.near[1]]


def main():
    skin_rules.ensure_modules()
    out = sys.argv[1] if len(sys.argv) > 1 else skin_rules.OUT
    os.makedirs(out, exist_ok=True)
    mesh = skin_rules.Mesh()
    shade, hairs = draw_scalp(mesh, SIZE)
    skin_rules.save(os.path.join(out, "scalp.png"), shade, hairs, draw_beard(mesh, SIZE), np.ones_like(shade))


if __name__ == "__main__":
    main()
