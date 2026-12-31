"""The two shared pictures of every person's eye (docs/design/eyes.md, "A living eye"), drawn by rule, nobody's own:
    python3 tools/makehuman/eye_sheet.py <out folder>
iris.png    2048 x 512, unrolled: across once round the iris, down from the pupil's edge to the rim.
            R fibres (0.5 the picked colour, lighter and darker round it), G the warmer pigment near the pupil,
            B how high the tissue stands (the hollows between fibres are deep), A spots of brown pigment
sclera.png  1024 x 1024, the ball seen from the front, iris in the middle, 0.47 its edge.
            R larger veins, G the finest ones, B and A the wet surface's small unevenness (normal x, y)
Everybody's eye turns, mirrors and mixes these by the person's own number, so no two are alike."""
import os
import sys

import cv2
import numpy as np

W, H = 2048, 512


def noise(rng, w, h, fx, fy):
    """Smooth noise -1 to 1 that joins up from right to left: fx waves round, fy down."""
    g = rng.normal(size=(int(fy) + 3, int(fx)))
    g = np.concatenate([g, g[:, :3]], 1).astype("f4")
    x = (np.arange(w) + 0.5) / w * fx
    y = (np.arange(h) + 0.5) / h * fy + 0.5
    m = cv2.remap(g, np.tile(x.astype("f4"), (h, 1)), np.tile(y.astype("f4")[:, None], (1, w)), cv2.INTER_CUBIC, borderMode=cv2.BORDER_REPLICATE)
    return m / (m.std() * 2.2)


def step(a, b, x):
    t = np.clip((x - a) / (b - a), 0, 1)
    return t * t * (3 - 2 * t)


def iris(seed=11):
    rng = np.random.default_rng(seed)
    t = (np.arange(H) + 0.5) / H
    ring = 0.30 + 0.045 * noise(rng, W, 1, 9, 1)[0] + 0.022 * noise(rng, W, 1, 34, 1)[0]     # where the two layers meet, never a circle
    at = lambda x: np.interp(np.mod(x, W), np.arange(W), ring)
    T, R = np.meshgrid(t, ring, indexing="ij")
    X0 = np.tile(np.arange(W, dtype="f4"), (H, 1))

    # Fibres: threads round the eye, each layer pulled sideways by its own slow drift so that they wander, part and cross.
    def threads(count, wander, along, sharp):
        n = noise(rng, W, H, count, along).astype("f4")
        drift = (noise(rng, W, H, 17, 3) * 0.6 + noise(rng, W, H, 43, 5) * 0.4) * wander * T
        x = np.mod(X0 + drift.astype("f4"), W).astype("f4")
        wide = np.concatenate([n, n[:, :4]], 1)
        n = cv2.remap(wide, x, np.tile(np.arange(H, dtype="f4")[:, None], (1, W)), cv2.INTER_LINEAR)
        return np.clip(1 - np.abs(n) * sharp, 0, 1) ** 1.4

    outer = np.maximum(threads(95, 34, 2.0, 1.5), 0.9 * threads(120, 46, 2.5, 1.6))
    fine = np.maximum(threads(230, 22, 3.0, 1.4), threads(330, 14, 4.0, 1.3))
    inner = np.maximum(threads(150, 8, 1.5, 1.4), 0.8 * threads(300, 5, 2.0, 1.3))
    out = step(R - 0.015, R + 0.02, T)
    f = (0.68 * outer + 0.42 * fine) * out + (0.60 * inner + 0.30 * fine) * (1 - out)
    f = cv2.GaussianBlur(np.clip(f, 0, 1).astype("f4"), (0, 0), 0.8)
    # Hollows (crypts): leaf-shaped gaps beside the ring where the upper layer is missing, and a few round the rim.
    hole = np.zeros((H, W), "f4")
    X = np.arange(W)[None]
    for i in range(34):
        x0, long, wide = rng.uniform(0, W), rng.uniform(0.05, 0.16), rng.uniform(14, 40)
        y0 = at(x0) + (rng.uniform(0.02, 0.16) if i < 24 else rng.uniform(0.35, 0.5))
        dx = (X - x0 + W / 2) % W - W / 2 + 10 * (T - y0) * rng.uniform(-4, 4)
        e = np.abs(dx) / wide + (np.abs(T - y0) / long) ** 1.8 + 0.35 * (f - 0.45)      # pointed at both ends, frayed by the threads
        hole = np.maximum(hole, step(1.0, 0.35, e) * rng.uniform(0.3, 0.9) * (1 if i < 24 else 0.5))
    seam = np.exp(-((T - R) / 0.028) ** 2) * (0.75 + 0.35 * noise(rng, W, H, 60, 6))        # the ruffled ring itself, raised
    furrow = sum(np.exp(-((T - (y + 0.018 * noise(rng, W, 1, 7, 1)[0][None])) / 0.007) ** 2) * step(-0.2, 0.5, noise(rng, W, 1, 4, 1)[0])[None] for y in (0.66, 0.76, 0.85))
    slow = noise(rng, W, H, 12, 3)
    high = np.clip(0.18 + 0.55 * f * (1 - 0.8 * hole) + 0.25 * seam - 0.20 * hole - 0.14 * furrow + 0.06 * slow, 0, 1)
    light = 0.5 + 0.62 * (f - f.mean()) * (1 - 0.75 * hole) + 0.17 * seam - 0.13 * hole - 0.10 * furrow + 0.07 * slow + 0.03 * noise(rng, W, H, 190, 40)
    warm = step(R + 0.10, R - 0.12, T + 0.05 * slow + 0.10 * (f - 0.4))
    spots = np.zeros((H, W), "f4")
    for _ in range(9):
        x0, y0, s_ = rng.uniform(0, W), rng.uniform(0.3, 0.9), rng.uniform(5, 15)
        dx = ((X - x0 + W / 2) % W - W / 2) / s_
        dy = (T - y0) * H / (s_ * 0.55)
        spots = np.maximum(spots, step(1.3, 0.6, np.hypot(dx, dy) + 0.35 * noise(rng, W, H, 170, 40)) * rng.uniform(0.4, 1))
    return (np.clip(np.dstack([light, warm, high, spots]), 0, 1) * 255 + 0.5).astype("u1")


def sclera(seed=5, n=1024, over=2):
    """Veins grow in from the corners and the lids, part like twigs, thin out and stop short of the iris."""
    rng = np.random.default_rng(seed)
    N = n * over
    pic = [np.zeros((N, N), "f4"), np.zeros((N, N), "f4")]
    rim = 0.111 / 0.28 * 0.47                       # the iris's edge on this picture

    def grow(p, way, width, value, level, left):
        path = [p.copy()]
        k = 0
        turn = 0.0
        while k < left:
            turn = np.clip(0.55 * turn + rng.normal(0, 0.11), -0.35, 0.35) + 0.05 * np.sin(k * 0.55 + p[0] * 90)
            c, s = np.cos(turn), np.sin(turn)
            way = np.array([way[0] * c - way[1] * s, way[0] * s + way[1] * c])
            inward = -p / max(np.hypot(*p), 1e-6)
            way = way + 0.16 * inward
            way /= np.hypot(*way)
            p = p + way * 0.0045
            path.append(p.copy())
            r = np.hypot(*p)
            if r < rim * 1.06 or r > 0.5:
                break
            k += 1
            if level < 3 and rng.random() < (0.055, 0.075, 0.07)[level]:
                a = rng.choice([-1, 1]) * rng.uniform(0.4, 1.0)
                grow(p.copy(), np.array([way[0] * np.cos(a) - way[1] * np.sin(a), way[0] * np.sin(a) + way[1] * np.cos(a)]), width * 0.62, value * 0.8, level + 1, int((left - k) * 0.8))
        path = np.array(path)
        m = len(path)
        for i in range(m - 1):
            w_ = width * (1 - 0.75 * i / m)
            v = value * (1 - 0.6 * i / m)
            a, b = ((path[j] + 0.5) * N * 16 for j in (i, i + 1))
            cv2.line(pic[0 if w_ >= 1.5 else 1], tuple(int(x) for x in a), tuple(int(x) for x in b), float(v), max(1, int(round(w_ * over / 2))), cv2.LINE_AA, 4)

    for i in range(92):
        side = rng.random() < 0.72                  # most from the two corners, the rest from above and below
        a = (rng.choice([0, np.pi]) + rng.normal(0, 0.42)) if side else rng.uniform(0, 2 * np.pi)
        p = 0.495 * np.array([np.cos(a), np.sin(a)])
        big = i % 5 == 0
        grow(p, -p / np.hypot(*p), 4.2 if big else rng.uniform(1.4, 2.6), rng.uniform(0.6, 1.0) if big else rng.uniform(0.35, 0.8), 0, int(rng.uniform(25, 70)))
    out = [cv2.resize(cv2.GaussianBlur(p, (0, 0), s_ * over), (n, n), interpolation=cv2.INTER_AREA) for p, s_ in zip(pic, (0.9, 0.6))]
    bump = sum(k * cv2.GaussianBlur(rng.normal(size=(n, n)).astype("f4"), (0, 0), s_) * s_ for s_, k in ((3, 0.5), (8, 0.8), (22, 1.0)))
    bump = bump - 1.6 * cv2.GaussianBlur(out[0], (0, 0), 2)
    gx, gy = np.gradient(bump, axis=1), np.gradient(bump, axis=0)
    k = 0.22 / max(gx.std(), gy.std())
    return (np.clip(np.dstack([out[0] * 1.25, out[1] * 1.5, 0.5 + gx * k * 0.5, 0.5 + gy * k * 0.5]), 0, 1) * 255 + 0.5).astype("u1")


if __name__ == "__main__":
    os.makedirs(sys.argv[1], exist_ok=True)
    for name, pic in (("iris", iris()), ("sclera", sclera())):
        cv2.imwrite(os.path.join(sys.argv[1], name + ".png"), pic[..., [2, 1, 0, 3]])
        print(name, pic.shape, [round(float(pic[..., c].mean()) / 255, 3) for c in range(4)])
