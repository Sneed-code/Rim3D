"""Wider cards for the creator's eyebrows (docs/design/photoreal-people.md "Brows").

MakeHuman's two brow cards (CC0) are cut close round their own painted brow: any other shape, a thicker or a higher one is cut
off at the card's edge. This lays a band 2.4 cm high along the same line, on the skin, with the same texture layout, so the old
picture still fits and BrowHairs.cpp has room for every shape. Written as MakeHuman clothes, tied to the base mesh point by point,
so the bands follow every slider and expression.

    python tools/makehuman/brow_card.py <MakeHuman's eyebrows folder (.npz models)>    writes assets/people_brows/eyebrow00*/
"""
import json
import os
import shutil
import sys

import numpy as np

import skin_rules

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "..", "assets", "people_brows")
CARDS = {"eyebrow001": "CreatorFemale", "eyebrow002": "CreatorMale"}
ALONG, ACROSS = 25, 9
TORN = 0.8             # cm: neighbouring points further apart than this mean a torn band
HALF = 0.142           # the band's half height, in shares of the card (8.4 cm)
OVER = 0.055           # and how much longer than the brow at either end
LIFT = 0.035           # cm off the skin
SMALL = 3              # steps over the skin from one point of the band to the next


def nearest_on(points, p, tri):
    """For each point the closest place on the triangles: (triangle, weights of its corners, the place)."""
    a, b, c = (p[tri[:, i]] for i in range(3))
    index, weights, places = [], [], []
    ab, ac = b - a, c - a
    d00, d01, d11 = (ab * ab).sum(1), (ab * ac).sum(1), (ac * ac).sum(1)
    det = np.maximum(d00 * d11 - d01 * d01, 1e-12)
    for q in points:
        aq = q - a
        d20, d21 = (aq * ab).sum(1), (aq * ac).sum(1)
        w1, w2 = (d11 * d20 - d01 * d21) / det, (d00 * d21 - d01 * d20) / det
        w = np.stack([1 - w1 - w2, w1, w2], 1)
        w = np.clip(w, 0, 1)
        w /= w.sum(1, keepdims=True)
        at = np.einsum("ij,ijk->ik", w, np.stack([a, b, c], 1))
        i = ((at - q) ** 2).sum(1).argmin()
        index.append(i)
        weights.append(w[i])
        places.append(at[i])
    return np.array(index), np.array(weights), np.array(places)


def band(line, side):
    """The band's texture places (ALONG x ACROSS, v down) along one brow's line."""
    x, y, _ = (np.asarray(v, float) for v in line)
    s = np.linspace(0, 1, len(x))
    t = np.linspace(-OVER, 1 + OVER, ALONG)
    kernel = np.array([1, 4, 6, 4, 1]) / 16.0
    smooth = np.convolve(np.r_[y[0], y[0], y, y[-1], y[-1]], kernel, "valid")
    slope = np.polyfit(s[-6:], smooth[-6:], 1)[0], np.polyfit(s[:6], smooth[:6], 1)[0]
    mid = np.interp(t, s, smooth) + np.where(t > 1, (t - 1) * slope[0], 0) + np.where(t < 0, t * slope[1] * 0.3, 0)
    u = x[0] + (x[-1] - x[0]) * t
    w = np.linspace(-HALF, HALF, ACROSS)
    return np.stack([np.repeat(u[:, None], ACROSS, 1), mid[:, None] + w[None]], -1)


def surface(uv, co, want):
    """Where the band's places lie in space: the old card's own layout, carried on smoothly past its edges."""
    n = len(uv)
    far = np.linalg.norm(uv[:, None] - uv[None], axis=2)
    m = np.zeros((n + 6, n + 6))
    poly = lambda q: np.c_[np.ones(len(q)), q, q ** 2, q[:, 0] * q[:, 1]]
    m[:n, :n] = far ** 3 + 1e-5 * np.eye(n)
    m[:n, n:] = poly(uv)
    m[n:, :n] = m[:n, n:].T
    x = np.linalg.solve(m, np.r_[co, np.zeros((6, 3))])
    return np.linalg.norm(want[:, None] - uv[None], axis=2) ** 3 @ x[:n] + poly(want) @ x[n:]


def walk(at, step, p, normals, tri, times):
    """Walks over the skin from `at` along `step`, a little at a time, always back onto it: every stop on the way.
    What lies past the old card is only known this way: carrying its layout on in a straight line dives into the head."""
    stops = []
    long = np.linalg.norm(step, axis=1, keepdims=True)
    way = step / long
    for _ in range(times):
        for _ in range(SMALL):
            index, weights, there = nearest_on(at + way * long / SMALL, p, tri)
            up = np.einsum("ij,ijk->ik", weights, normals[tri[index]])
            up /= np.linalg.norm(up, axis=1, keepdims=True)
            way = way - up * (way * up).sum(1, keepdims=True)
            way /= np.linalg.norm(way, axis=1, keepdims=True)
            at = there
        stops.append(at)
    return stops


def widen(line, card_uv, card_co, p, normals, tri):
    """One brow's band on the skin p, tri: (texture places, triangle, weights, offset off the skin)."""
    want = band(line, 0)
    middle = want[:, ACROSS // 2]
    t = np.linspace(-OVER, 1 + OVER, ALONG)
    inside = np.flatnonzero((t >= 0) & (t <= 1))
    first, last = inside[0], inside[-1]
    # The brow's own line lies on the old card; its ends go on over the skin.
    spine = np.zeros((ALONG, 3))
    spine[inside] = nearest_on(surface(card_uv, card_co, middle[inside]), p, tri)[2]
    before = walk(spine[[first]], spine[[first]] - spine[[first + 1]], p, normals, tri, first)
    after = walk(spine[[last]], spine[[last]] - spine[[last - 1]], p, normals, tri, ALONG - 1 - last)
    for i, at in enumerate(before):
        spine[first - 1 - i] = at[0]
    for i, at in enumerate(after):
        spine[last + 1 + i] = at[0]
    # Up and down from it: square to the line, as far as the picture is wide in proportion.
    along = np.gradient(spine, axis=0)
    size = np.linalg.norm(along, axis=1).mean() / np.linalg.norm(np.gradient(middle, axis=0), axis=1).mean()
    index, weights, _ = nearest_on(spine, p, tri)
    up = np.einsum("ij,ijk->ik", weights, normals[tri[index]])
    # Down the picture is down the face, whichever way this brow runs.
    down = np.cross(along, up)
    down *= -np.sign(down[:, 1:2])
    for _ in range(3):
        down[1:-1] = (down[:-2] + 2 * down[1:-1] + down[2:]) / 4
    down *= size * (2 * HALF / (ACROSS - 1)) / np.linalg.norm(down, axis=1, keepdims=True)
    rows = walk(spine, -down, p, normals, tri, ACROSS // 2)[::-1] + [spine] + walk(spine, down, p, normals, tri, ACROSS // 2)
    index, weights, at = nearest_on(np.stack(rows, 1).reshape(-1, 3), p, tri)
    up = np.einsum("ij,ijk->ik", weights, normals[tri[index]])
    up /= np.linalg.norm(up, axis=1, keepdims=True)
    return want.reshape(-1, 2), index, weights, up * LIFT


def card_points(npz, p):
    """The old card as it lies on the base mesh: (texture places v down, places in cm) of its corners."""
    folder, name = os.path.split(npz)
    name = name[:-4]
    z = np.load(npz, allow_pickle=True)
    refs, scale = [], {}
    for text in open(os.path.join(folder, name + ".mhclo"), encoding="utf-8"):
        part = text.split()
        if part and part[0] in ("x_scale", "y_scale", "z_scale"):
            axis = "xyz".index(part[0][0])
            scale[axis] = abs(p[int(part[1]), axis] - p[int(part[2]), axis]) / float(part[3])
        if len(part) == 9 and part[0].isdigit():
            refs.append([float(v) for v in part])
    refs = np.array(refs)
    co = np.einsum("ij,ijk->ik", refs[:, 3:6], p[refs[:, :3].astype(int)]) + refs[:, 6:] * [scale[0], scale[1], scale[2]]
    corners, places = z["fvert"].ravel().astype(int), z["fuvs"].ravel().astype(int)
    uv = z["texco"][places].astype(float)
    uv[:, 1] = 1 - uv[:, 1]
    both, first = np.unique(np.c_[corners, places], axis=0, return_index=True)
    return uv[first], co[corners[first]]


def quads():
    out = []
    for i in range(ALONG - 1):
        for j in range(ACROSS - 1):
            a = i * ACROSS + j
            out.append((a, a + 1, a + 1 + ACROSS, a + ACROSS))
    return np.array(out)


def main():
    source = os.path.abspath(sys.argv[1])
    mesh = skin_rules.Mesh()
    lines = json.load(open(os.path.join(HERE, "brow_lines.json"), encoding="utf-8"))
    front = mesh.p[mesh.tri].mean(1)
    tri = mesh.tri[(front[:, 1] > 71.5) & (front[:, 1] < 79) & (front[:, 2] > 8)]
    for name, base in CARDS.items():
        uv, co = card_points(os.path.join(source, name, name + ".npz"), mesh.p)
        folder = os.path.join(OUT, name)
        os.makedirs(folder, exist_ok=True)
        places, ties, faces = [], [], []
        for line in lines[base]:
            y = np.interp(uv[:, 0], *(lambda x, v: (x, v) if x[0] < x[-1] else (x[::-1], v[::-1]))(*line[:2]))
            mine = np.abs(uv[:, 1] - y) < 0.12
            want, index, weights, off = widen(line, uv[mine], co[mine], mesh.p, mesh.n, tri)
            at = np.einsum("ij,ijk->ik", weights, mesh.p[tri[index]]) + off
            q = quads() + len(places) * ALONG * ACROSS
            a, b, c = at[quads()[0][:3]]
            if np.cross(b - a, c - a)[2] < 0:
                q = q[:, ::-1]
            places.append(want)
            ties.append(np.c_[tri[index], weights, off])
            faces.append(q)
        places, ties, faces = (np.concatenate(v) for v in (places, ties, faces))
        at = np.einsum("ij,ijk->ik", ties[:, 3:6], mesh.p[ties[:, :3].astype(int)]) + ties[:, 6:]
        for one in at.reshape(-1, ALONG, ACROSS, 3):
            torn = max(np.linalg.norm(np.diff(one, axis=k), axis=2).max() for k in (0, 1))
            if torn > TORN:
                raise SystemExit(f"{name}: two neighbouring points lie {torn:.1f} cm apart, the band has jumped off the brow")
        with open(os.path.join(folder, name + ".obj"), "w", encoding="utf-8", newline="\n") as f:
            f.write(f"# tools/makehuman/brow_card.py, after MakeHuman's {name} (CC0)\n")
            f.writelines("v %.5f %.5f %.5f\n" % tuple(v / 10) for v in at)
            f.writelines("vt %.5f %.5f\n" % (u, 1 - v) for u, v in places)
            f.writelines("f " + " ".join(f"{i + 1}/{i + 1}" for i in q) + "\n" for q in faces)
        with open(os.path.join(folder, name + ".mhclo"), "w", encoding="utf-8", newline="\n") as f:
            f.write(f"# tools/makehuman/brow_card.py, after MakeHuman's {name} (CC0)\nbasemesh hm08\nmaterial {name}.mhmat\nname {name}\nobj_file {name}.obj\n")
            f.write("x_scale 5399 11998 1.4800\nz_scale 962 5320 1.9221\ny_scale 791 881 2.3298\nz_depth 5\n\nverts 0\n")
            f.writelines("%5d %5d %5d %.5f %.5f %.5f %.5f %.5f %.5f\n" % (*t[:3].astype(int), *t[3:6], *(t[6:] / 10)) for t in ties)
        for extra in (".mhmat", ".png"):
            shutil.copyfile(os.path.join(source, name, name + extra), os.path.join(folder, name + extra))
        print(name, len(places), "points", len(faces), "faces")


if __name__ == "__main__":
    main()
