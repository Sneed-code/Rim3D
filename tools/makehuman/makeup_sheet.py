"""Where makeup goes on a face, one sheet for everybody (docs/design/photoreal-people.md "Lips and makeup").

Drawn on MakeHuman's own texture layout (the same for both bases, every slider and race), so the colours, the amounts and the wet
shine are numbers in the skin material: any person can wear any look.

  makeup.png  1024 x 1024, half of the face (the other half reads it mirrored).
              R: eye shadow, full at the lashes and gone under the brow. G: the lash line, a drawn liner that ends where the lids meet.
              B: the cheekbones, for blush. A: the lips, up to the lip line.

Usage: python makeup_sheet.py [out folder]
"""
import os
import sys

import numpy as np

import scalp_sheet
import skin_rules

# u0, v0, u1, v1 of the drawn half of the face (v down); the other half is at scalp_sheet.py's MIRROR - v. SkinRulesCommandlet.cpp has the
# same numbers.
AREA = (0.7800, 0.5166, 0.9300, 0.6666)
SIZE = 1024


# Rings of the base mesh the faces are drawn along, each named by its first two points: every slider, preset and expression moves
# them with the skin, so what is drawn on them stays on each face's own lips and lids.
LID_EDGE = (11465, 11466)            # the outer edge of the lids, where the lashes stand (the left eye)
LIP_RINGS = (455, 466, 467)          # from the middle of the upper lip: just outside the lip line, on its ridge, just inside


class Ring:
    """A ring of the mesh as a round curve on the sheet: how far each texel is from it and beside which part of it."""

    def __init__(self, uv, pos, steps=24):
        n = len(uv)
        k, f = np.divmod(np.arange(n * steps), steps)
        f = (f / steps)[:, None]
        points = np.hstack([uv, pos])
        a, b, c, d = (points[(k + i) % n] for i in (-1, 0, 1, 2))
        curve = 0.5 * (2 * b + (c - a) * f + (2 * a - 5 * b + 4 * c - d) * f * f + (3 * b - a - 3 * c + d) * f ** 3)
        self.uv, self.pos = curve[:, :2], curve[:, 2:]

    def beside(self, sheet, reach):
        """(distance in cm, under 0 inside; the nearest curve point) for the texels within reach cm, and which those are."""
        import cv2
        from scipy.spatial import cKDTree
        u0, v0, u1, v1 = sheet.area
        at = (self.uv - [u0, v0]) / [u1 - u0, v1 - v0] * sheet.size - 0.5
        inside = np.zeros((sheet.size, sheet.size), np.uint8)
        cv2.fillPoly(inside, [np.round(at * 16).astype(np.int32).reshape(-1, 1, 2)], 1, cv2.LINE_8, 4)
        step = np.linalg.norm(np.roll(self.pos, -1, 0) - self.pos, axis=1).sum() / np.linalg.norm(np.roll(at, -1, 0) - at, axis=1).sum()
        texels = np.stack(np.meshgrid(np.arange(sheet.size), np.arange(sheet.size)), -1)
        far, near = cKDTree(at).query(texels.reshape(-1, 2), distance_upper_bound=reach / step)
        far, near = far.reshape(inside.shape), near.reshape(inside.shape)
        found = np.isfinite(far)
        far = np.where(found, far * step, reach)
        return np.where(inside > 0, -far, far), np.where(found, near, 0)


def ring_points(mesh, a, b):
    """The points of the mesh's ring that starts a, b: straight on through every crossing until it closes."""
    beside, faces = {}, {}
    for i, q in enumerate(mesh.quads):
        for k in range(4):
            u, v = int(q[k]), int(q[(k + 1) % 4])
            beside.setdefault(u, set()).add(v)
            beside.setdefault(v, set()).add(u)
            faces.setdefault(frozenset((u, v)), set()).add(i)
    ring = [a, b]
    while True:
        last, here = ring[-2:]
        across = [x for x in beside[here] if x != last and not faces[frozenset((here, x))] & faces[frozenset((last, here))]]
        if len(across) != 1 or len(ring) > 200:
            raise SystemExit(f"makeup_sheet: the mesh has no ring at {a}, {b}")
        if across[0] == a:
            return ring
        ring.append(across[0])


def layout(mesh):
    """Where each point of the mesh lies on the texture (the drawn half's own place for the points on it)."""
    place = np.zeros((len(mesh.p), 2))
    for f, t in zip(mesh.quads, mesh.quad_uvs):
        for k in range(4):
            u, v = mesh.uv[t[k]]
            if AREA[0] - 0.02 < u < AREA[2] and place[f[k], 0] == 0:
                place[f[k]] = u, v
    return place


def draw_eyes(mesh, sheet):
    ids = ring_points(mesh, *LID_EDGE)
    # The sheet shows the other eye: the same ring, mirrored.
    from scipy.spatial import cKDTree
    place, other = layout(mesh), cKDTree(mesh.p)
    if not all(AREA[1] < place[i, 1] < AREA[3] for i in ids):
        ids = [int(other.query(mesh.p[i] * [-1, 1, 1])[1]) for i in ids]
    ring = Ring(place[ids], mesh.p[ids] * [1 if mesh.p[ids[0], 0] > 0 else -1, 1, 1])
    out, near = ring.beside(sheet, 2.4)
    s = skin_rules.step
    d = sheet.pos - mesh.joint["l-eye"]
    # Along the lids: 0 at the corner by the nose, 1 at the outer one.
    x = ring.pos[:, 0]
    along = ((x - x.min()) / (x.max() - x.min()))[near]
    corner = ring.pos[x.argmax()] - mesh.joint["l-eye"]
    inner = ring.pos[x.argmin()] - mesh.joint["l-eye"]
    middle = inner[1] + (corner[1] - inner[1]) * along
    upper = s(-0.06, 0.06, ring.pos[near][..., 1] - mesh.joint["l-eye"][1] - middle)
    skin = sheet.nrm[..., 2] > 0.0
    noise = skin_rules.Noise(31).at(sheet.pos, 0.35, 2)
    # Shadow: over the whole upper lid, darkest at the lashes, a breath of it under the eye. Past the outer corner it is gone within
    # half a centimetre, softly: no smudge.
    past = np.maximum(d[..., 0] - corner[0], 0)
    high = 0.85 + 0.40 * np.clip(along, 0, 1)
    lid = s(-0.10, 0.25, d[..., 1] - corner[1] + 0.25 * np.clip(1 - along, 0, 1))
    shadow = lid * s(1.0, 0.0, np.maximum(out, 0) / high) ** 1.3 * s(0.75, 0.0, past)
    under = (1 - upper) * s(0.32, 0.0, out) * 0.40 * s(0.25, 0.75, along) * s(0.18, 0.0, past)
    shadow = np.clip(np.maximum(shadow, under) * (1 + 0.10 * noise), 0, 1) * skin * (out < 2.3)
    # Liner: on the lash line itself, a hair thin at the nose, widest over the outer third, and tapering to nothing where the lids
    # meet. Below the eye only the outer half, thinner and softer, running into the same point.
    wide = np.interp(along, [0.0, 0.12, 0.75, 0.93, 1.0], [0.0, 0.030, 0.085, 0.060, 0.0])
    line = upper * s(1.15, 0.65, np.maximum(out, 0) / np.maximum(wide, 1e-3)) * s(0.0, 0.012, wide)
    low = np.interp(along, [0.45, 0.80, 0.94, 1.0], [0.0, 0.030, 0.028, 0.0])
    line = np.maximum(line, (1 - upper) * s(1.3, 0.4, np.maximum(out, 0) / np.maximum(low, 1e-3)) * s(0.0, 0.015, low) * 0.7)
    return shadow, np.clip(line, 0, 1) * (out > -0.25)


def draw_blush(mesh, sheet):
    eye, mouth = mesh.joint["l-eye"], mesh.joint["mouth"]
    p = sheet.pos
    middle = np.array([eye[0] + 1.7, eye[1] - 2.9])
    way = np.array([0.80, 0.60])          # up along the cheekbone towards the ear
    q = p[..., :2] - middle
    along, across = q @ way, q @ np.array([-way[1], way[0]])
    edge = np.minimum(np.arange(sheet.size)[::-1] / sheet.size, 0.12) / 0.12          # nothing at the sheet's far edges
    fade = np.minimum(np.minimum(edge[None], edge[::-1][None]), edge[:, None])
    return np.exp(-((along / 2.6) ** 2 + (across / 1.35) ** 2)) * skin_rules.step(mouth[2] + 1.0, mouth[2] + 4.0, p[..., 2]) * fade


def lip_line(mesh):
    """The lip line of the drawn half: the ridge round the mouth, with the bow's two peaks and the dip between them."""
    place = layout(mesh)
    outer, ridge, inner = (np.array(ring_points(mesh, a, next(ring_start(mesh, a)))) for a in LIP_RINGS)
    p = mesh.p[ridge]
    side = np.abs(p[:, 0]) / np.abs(p[:, 0]).max()
    corner = p[np.abs(p[:, 0]).argmax(), 1]
    # On the ridge above; below, a little over it in the middle, where the lower lip is fullest; inside it at the thin corners.
    share = np.where(p[:, 1] >= corner, np.interp(side, [0, 0.55, 1], [0.0, 0.0, 0.9]),
                     np.interp(side, [0, 0.35, 0.75, 1], [-0.65, -0.65, -0.35, 0.9]))[:, None]

    def between(v):
        return np.where(share > 0, v[ridge] + (v[inner] - v[ridge]) * share, v[ridge] + (v[outer] - v[ridge]) * -share)
    uv, pos = between(place), between(mesh.p)
    # The other half of the ring lies on the texture's other side, a mirror image about the face's middle.
    twin = -np.arange(len(ridge)) % len(ridge)
    mirrored = np.stack([uv[twin][:, 0], scalp_sheet.MIRROR - uv[twin][:, 1]], 1)
    return Ring(np.where(place[ridge][:, 1:] >= AREA[1] - 1e-6, uv, mirrored), pos)


def draw_lips(mesh, sheet):
    import cv2
    out, _ = lip_line(mesh).beside(sheet, 1.2)
    out = cv2.GaussianBlur(out.astype(np.float32), (0, 0), sheet.size / 500)
    # Skin runs into lip over a millimetre, a little uneven: nobody's lips end on a ruled line.
    noise = skin_rules.Noise(5).at(sheet.pos, 0.16, 2)
    return skin_rules.step(0.045, -0.055, out + 0.016 * noise)


def lip_creases(mesh, sheet):
    """(the lips, their creases as a height: 0 to about -1): fine folds that run from the lip line to the mouth, each its own
    length, depth and bend, shallow at the edge. They break the shine up."""
    line = lip_line(mesh)
    out, near = line.beside(sheet, 1.2)
    along = np.cumsum(np.r_[0, np.linalg.norm(np.diff(line.pos, axis=0), axis=1)])[near]
    deep = np.maximum(-out, 0)
    height = np.zeros(out.shape)
    for seed, wide, bend, much in ((71, 0.085, 0.05, 1.0), (72, 0.045, 0.03, 0.5)):
        noise = skin_rules.Noise(seed)
        sway = noise.at(np.stack([along * 0.4, deep, along * 0 + 3.0], -1), 0.30, 2) * bend
        fold = noise.at(np.stack([along + sway, deep * 0.16, along * 0], -1), wide, 1)
        height -= np.clip(np.abs(fold) * -2.2 + 1.0, 0, 1) ** 2 * much * np.clip(0.6 + 0.8 * noise.at(np.stack([along, deep, along * 0 + 7.0], -1), 0.35, 1), 0.1, 1.3)
    return draw_lips(mesh, sheet), height * skin_rules.step(0.0, 0.14, deep)


def ring_start(mesh, a):
    """The next point of a lip ring from its middle point, on the body's left."""
    for q in mesh.quads:
        q = [int(i) for i in q]
        if a in q:
            k = q.index(a)
            for b in (q[(k + 1) % 4], q[k - 1]):
                if mesh.p[b, 0] > 1e-3:
                    yield b


def main():
    skin_rules.ensure_modules()
    out = sys.argv[1] if len(sys.argv) > 1 else skin_rules.OUT
    os.makedirs(out, exist_ok=True)
    mesh = skin_rules.Mesh()
    sheet = skin_rules.Sheet(mesh, AREA, SIZE)
    if np.median(sheet.pos[sheet.hit][:, 0]) < 0:       # the drawn half is the right one: worked out as if it were the left
        sheet.pos[..., 0] *= -1
        sheet.nrm[..., 0] *= -1
    fill = lambda a: np.asarray(a)[sheet.near[0], sheet.near[1]]
    shadow, line = draw_eyes(mesh, sheet)
    skin_rules.save(os.path.join(out, "makeup.png"), fill(shadow), fill(line), fill(draw_blush(mesh, sheet)), fill(draw_lips(mesh, sheet)))


if __name__ == "__main__":
    main()
