# The muscles of the big builds (docs/design/body-builds.md), each as a patch of skin between two or more fibre lines that run from
# where it starts to where it ends. A muscle swells between its borders and stops at them, so where two meet there is a
# groove, as on a lean athlete. The lists are laid out on one figure (MakeHuman's own muscular man); a spot of skin is a spot of
# the mesh, so the woman and every other body have the same muscles at the same places. Used by mh_builds.py for the shape and by
# mh_muscle_map.py for the fine lines that are too small for the body's points.
import numpy as np

# How a point of a line is given (left side, centimetres): F/B: x and height, seen from the front/back. S: depth (front is
# minus) and height, seen from the side. T: x and depth, seen from above. P: x, depth, height, the nearest skin. U, L, H, C: along
# the upper arm, forearm, thigh, shin (share of its length) and round it (degrees: 0 front, 90 outward, 180 back).
F, B, S, T, P, U, L, H, C = "FBSTPULHC"
# lines: the borders first and last. h: height in cm at the fullest build. peak: where along it it is thickest. ends: how thick it still
# is at its start and end. at: which slider takes more of it. flat: how much of its width is a
# plate rather than a bulge. block: as steep at its ends as at its sides (the belly).
MUSCLES = {
    # chest
    "PecUpper": dict(lines=[[(F, 2.0, 143.0), (F, 9, 143.6), (F, 18, 142.0)], [(F, 0.9, 136.8), (F, 10, 136.6), (F, 20.5, 137.6)]],
                     h=3.3, peak=0.45, ends=(0.75, 0.45), flat=4.5, at="torso"),
    "PecLower": dict(lines=[[(F, 0.8, 140.6), (F, 10, 140.6), (F, 20.5, 139.2)], [(F, 0.8, 132), (F, 10, 131.5), (F, 20.8, 136.6)],
                            [(F, 1.0, 126.2), (F, 9.0, 123.6), (F, 16.5, 126.8), (F, 21.0, 134.3)]], h=3.0, peak=0.4, ends=(0.80, 0.30), flat=5.0, at="torso"),
    # shoulder
    "DeltFront": dict(lines=[[(F, 16.5, 143.6), (U, 0.14, -12), (U, 0.52, 44)], [(T, 18.5, -4.5), (U, 0.14, 40), (U, 0.56, 62)]],
                      h=3.7, peak=0.48, ends=(0.35, 0.1), at="arms"),
    "DeltSide": dict(lines=[[(T, 18.5, -4.3), (U, 0.14, 42), (U, 0.56, 64)], [(T, 20.5, 2.5), (U, 0.14, 128), (U, 0.56, 96)]],
                     h=4.2, peak=0.50, ends=(0.35, 0.1), at="arms"),
    "DeltBack": dict(lines=[[(T, 20.3, 2.8), (U, 0.14, 131), (U, 0.56, 98)], [(B, 12.5, 143.0), (U, 0.10, 172), (U, 0.50, 118)]],
                     h=3.5, peak=0.50, ends=(0.25, 0.1), at="arms"),
    # neck and back
    "Trapezius": dict(lines=[[(P, 4.6, -2.5, 156), (P, 8.0, -3.5, 149.5), (P, 16.5, -4.0, 146.0)], [(P, 4.8, 0.5, 157), (P, 8.5, 0, 150.5), (P, 17.5, -1, 147)],
                             [(B, 1.0, 157), (B, 6.0, 148.0), (B, 16.0, 144.6)]], h=5.0, peak=0.30, ends=(0.60, 0.15), at="torso"),
    "TrapLower": dict(lines=[[(B, 0.8, 150), (B, 0.8, 134), (B, 0.8, 117)], [(B, 12.5, 144.5), (B, 7.6, 133), (B, 1.8, 117)]],
                      h=2.8, peak=0.38, ends=(0.6, 0.1), at="torso"),
    "Infraspinatus": dict(lines=[[(B, 9.5, 141.5), (B, 15, 142.0), (B, 20.5, 140.6)], [(B, 7.8, 133.2), (B, 14, 134.8), (B, 20.2, 138.2)]],
                          h=2.6, peak=0.45, ends=(0.4, 0.2), at="torso"),
    "TeresMajor": dict(lines=[[(B, 8.6, 132.8), (B, 14.5, 134.2), (B, 20.0, 137.5)], [(B, 9.6, 127.5), (B, 15.5, 129.2), (B, 20.5, 133.8)]],
                       h=3.6, peak=0.5, ends=(0.35, 0.2), at="torso"),
    "Lat": dict(lines=[[(P, 20.0, -2.5, 131.0), (S, -2.0, 123), (S, 0.0, 114.5), (B, 6.5, 108.0)], [(B, 18.5, 130), (B, 14.5, 121), (B, 9, 113.5), (B, 5, 108)],
                       [(B, 17.0, 129.0), (B, 9.5, 125.5), (B, 3.0, 117.0), (B, 2.5, 109)]], h=5.6, peak=0.34, ends=(0.6, 0.25), flat=3.0, at="torso"),
    "Erector": dict(lines=[[(B, 0.9, 119), (B, 0.9, 110), (B, 1.2, 102)], [(B, 5.6, 118), (B, 5.8, 109.5), (B, 5.0, 101)]], h=2.6, peak=0.5, ends=(0.3, 0.2), at="torso"),
    "Sternomastoid": dict(lines=[[(P, 1.0, -8.5, 147), (P, 3.8, -7.5, 152), (P, 6.0, -1.5, 159)], [(P, 4.0, -7.5, 146.6), (P, 6, -4.5, 152), (P, 6.5, 1.5, 158)]],
                          h=1.5, peak=0.35, ends=(0.4, 0.0), at="torso"),
    # belly and ribs
    "Abs1": dict(lines=[[(F, 0.5, 124.6), (F, 0.4, 120.6)], [(F, 6.6, 123.4), (F, 6.4, 120.0)]], h=2.8, at="torso", block=True),
    "Abs2": dict(lines=[[(F, 0.4, 120.0), (F, 0.4, 114.9)], [(F, 6.5, 119.4), (F, 6.3, 114.6)]], h=3.0, at="torso", block=True),
    "Abs3": dict(lines=[[(F, 0.4, 114.3), (F, 0.4, 109.2)], [(F, 6.4, 114.0), (F, 6.2, 109.0)]], h=2.9, at="torso", block=True),
    "Abs4": dict(lines=[[(F, 0.3, 108.6), (F, 0.3, 96.0)], [(F, 6.2, 108.4), (F, 3.6, 96.0)]], h=1.3, at="torso", block=True),
    "Oblique": dict(lines=[[(F, 7.3, 117.5), (F, 7.4, 110), (F, 6.8, 102.5)], [(S, -3.0, 114.5), (S, -1.5, 108.5), (S, -2.5, 103.5)]],
                    h=1.7, peak=0.40, ends=(0.40, 0.25), at="torso"),
    "Serratus1": dict(lines=[[(S, -11.0, 124.6), (S, -4.0, 128.0)], [(S, -10.8, 121.8), (S, -3.6, 124.6)]], h=2.4, peak=0.4, ends=(0.4, 0.2), at="torso"),
    "Serratus2": dict(lines=[[(S, -10.6, 121.4), (S, -3.4, 124.2)], [(S, -10.2, 118.6), (S, -3.0, 121.0)]], h=2.4, peak=0.4, ends=(0.4, 0.2), at="torso"),
    "Serratus3": dict(lines=[[(S, -10.0, 118.2), (S, -2.8, 120.6)], [(S, -9.4, 115.4), (S, -2.4, 117.4)]], h=2.1, peak=0.4, ends=(0.4, 0.2), at="torso"),
    # arms
    "Biceps": dict(lines=[[(U, 0.24, 20), (U, 0.60, 40), (U, 0.99, 8)], [(U, 0.24, -36), (U, 0.60, -56), (U, 0.99, -26)]], h=3.2, peak=0.54, ends=(0.45, 0.20), at="arms"),
    "Brachialis": dict(lines=[[(U, 0.56, 48), (U, 0.76, 44), (U, 0.98, 18)], [(U, 0.56, 78), (U, 0.76, 74), (U, 0.98, 48)]], h=2.0, peak=0.55, ends=(0.2, 0.3), at="arms"),
    "TricepsLateral": dict(lines=[[(U, 0.36, 112), (U, 0.58, 84), (U, 0.86, 100)], [(U, 0.20, 160), (U, 0.55, 158), (U, 0.80, 150)]], h=3.4, peak=0.48, ends=(0.2, 0.1), at="arms"),
    "TricepsLong": dict(lines=[[(U, 0.16, 172), (U, 0.52, 164), (U, 0.78, 172)], [(U, 0.16, 236), (U, 0.52, 262), (U, 0.86, 235)]], h=3.3, peak=0.50, ends=(0.3, 0.1), at="arms"),
    "TricepsMedial": dict(lines=[[(U, 0.62, 262), (U, 0.80, 236), (U, 0.97, 222)], [(U, 0.62, 292), (U, 0.80, 284), (U, 0.97, 262)]], h=2.0, peak=0.5, ends=(0.2, 0.3), at="arms"),
    "Brachioradialis": dict(lines=[[(U, 0.86, 44), (L, 0.18, 12), (L, 0.62, 4)], [(U, 0.82, 88), (L, 0.18, 66), (L, 0.62, 44)]], h=3.4, peak=0.46, ends=(0.2, 0.1), at="arms"),
    "Extensor": dict(lines=[[(U, 0.98, 88), (L, 0.24, 70), (L, 0.76, 62)], [(U, 0.99, 132), (L, 0.24, 118), (L, 0.76, 108)]], h=2.8, peak=0.38, ends=(0.25, 0.1), at="arms"),
    "ExtensorUlnar": dict(lines=[[(L, 0.03, 138), (L, 0.26, 122), (L, 0.74, 114)], [(L, 0.05, 178), (L, 0.26, 172), (L, 0.74, 160)]], h=2.3, peak=0.38, ends=(0.25, 0.1), at="arms"),
    "Flexor": dict(lines=[[(L, 0.03, -10), (L, 0.25, 6), (L, 0.72, -2)], [(L, 0.02, -74), (L, 0.25, -66), (L, 0.72, -46)]], h=2.9, peak=0.38, ends=(0.25, 0.1), at="arms"),
    "FlexorUlnar": dict(lines=[[(L, 0.02, -78), (L, 0.25, -70), (L, 0.72, -52)], [(L, 0.03, -168), (L, 0.26, -150), (L, 0.74, -120)]], h=2.7, peak=0.36, ends=(0.3, 0.1), at="arms"),
    # legs
    "GluteMed": dict(lines=[[(S, -6, 104.5), (S, -5, 98), (S, -2.5, 91)], [(S, 4.5, 105.5), (S, 4, 98), (S, 2.0, 91)]], h=1.4, peak=0.45, ends=(0.3, 0.1), at="legs"),
    "GluteMax": dict(lines=[[(B, 3, 105), (B, 9, 104), (S, 4.4, 95)], [(B, 1.6, 97), (B, 8, 96), (S, 4.4, 90)], [(B, 2.2, 88.2), (B, 7, 86.2), (B, 12.8, 87)]],
                     h=3.6, peak=0.45, ends=(0.6, 0.15), at="legs"),
    "RectusFemoris": dict(lines=[[(H, 0.06, 28), (H, 0.42, 26), (H, 0.84, 12)], [(H, 0.06, -10), (H, 0.42, -20), (H, 0.84, -10)]], h=3.8, peak=0.45, ends=(0.2, 0.1), at="legs"),
    "VastusLateralis": dict(lines=[[(H, 0.10, 32), (H, 0.50, 29), (H, 0.90, 18)], [(H, 0.12, 104), (H, 0.50, 104), (H, 0.88, 78)]], h=5.0, peak=0.55, ends=(0.2, 0.15), at="legs"),
    "VastusMedialis": dict(lines=[[(H, 0.46, -24), (H, 0.74, -14), (H, 0.97, -18)], [(H, 0.52, -66), (H, 0.76, -78), (H, 0.98, -62)]], h=4.4, peak=0.66, ends=(0.1, 0.3), at="legs"),
    "Adductor": dict(lines=[[(H, 0.05, -26), (H, 0.28, -36), (H, 0.52, -62)], [(H, 0.08, -118), (H, 0.32, -112), (H, 0.62, -98)]], h=2.6, peak=0.4, ends=(0.4, 0.1), at="legs"),
    "HamstringOuter": dict(lines=[[(H, 0.20, 120), (H, 0.55, 112), (H, 0.98, 104)], [(H, 0.22, 178), (H, 0.55, 178), (H, 0.92, 150)]], h=3.6, peak=0.5, ends=(0.2, 0.2), at="legs"),
    "HamstringInner": dict(lines=[[(H, 0.22, 182), (H, 0.55, 182), (H, 0.92, 208)], [(H, 0.20, 240), (H, 0.55, 246), (H, 0.98, 256)]], h=3.6, peak=0.5, ends=(0.2, 0.2), at="legs"),
    "CalfInner": dict(lines=[[(C, 0.01, 184), (C, 0.22, 181), (C, 0.45, 180)], [(C, 0.03, 256), (C, 0.22, 276), (C, 0.47, 240)]], h=2.6, peak=0.52, ends=(0.2, 0.25), at="legs"),
    "CalfOuter": dict(lines=[[(C, 0.03, 112), (C, 0.20, 94), (C, 0.40, 122)], [(C, 0.01, 176), (C, 0.22, 178), (C, 0.42, 178)]], h=2.2, peak=0.52, ends=(0.2, 0.25), at="legs"),
    "Soleus": dict(lines=[[(C, 0.28, 84), (C, 0.48, 92), (C, 0.74, 130)], [(C, 0.40, 110), (C, 0.50, 128), (C, 0.76, 165)]], h=1.8, peak=0.45, ends=(0.2, 0.1), at="legs"),
    "Tibialis": dict(lines=[[(C, 0.05, 2), (C, 0.30, 6), (C, 0.72, -10)], [(C, 0.05, 42), (C, 0.30, 46), (C, 0.72, 14)]], h=2.0, peak=0.4, ends=(0.3, 0.1), at="legs"),
    "Peroneus": dict(lines=[[(C, 0.06, 48), (C, 0.30, 50), (C, 0.72, 50)], [(C, 0.06, 84), (C, 0.30, 84), (C, 0.72, 94)]], h=1.8, peak=0.4, ends=(0.3, 0.1), at="legs"),
}
BONES = {U: ("upperarm", "lowerarm"), L: ("lowerarm", "hand"), H: ("thigh", "calf"), C: ("calf", "foot")}
ALONG, ACROSS = 41, 25      # samples of a patch


class Figure:
    """The figure the lists are laid out on: skin points (metres, standing on 0), quads, joints, and which skin is an arm."""

    def __init__(self, points, quads, joints, arm):
        self.p, self.joints = points, joints
        self.tris = np.concatenate([quads[:, [0, 1, 2]], quads[:, [0, 2, 3]]])
        a, b, c = (points[self.tris[:, i]] for i in range(3))
        self.a, self.ab, self.ac = a, b - a, c - a
        n = np.cross(self.ab, self.ac)
        self.n = n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
        self.arm = arm[self.tris].mean(1) > 0.5
        self.mid = points[self.tris].mean(1)
        self.patches = {name: self._patch(m) for name, m in MUSCLES.items()}

    def save(self, path):
        """What the map needs again later, small: the points and the laid-out patches (no time stamp in it)."""
        np.savez_compressed(path, points=self.p.astype(np.float32), **{"at_" + k: v.astype(np.float32) for k, v in self.patches.items()})

    @classmethod
    def load(cls, path):
        out, data = cls.__new__(cls), np.load(path)
        out.p = data["points"].astype(np.float64)
        out.patches = {k[3:]: data[k].astype(np.float64) for k in data.files if k.startswith("at_")}
        return out

    def _ray(self, start, way, skip=None):
        """The first skin the ray meets, or None."""
        h = np.cross(way, self.ac)
        det = (self.ab * h).sum(1)
        ok = np.abs(det) > 1e-12
        f = np.where(ok, 1.0 / np.where(ok, det, 1), 0)
        s = start - self.a
        u = f * (s * h).sum(1)
        q = np.cross(s, self.ab)
        v = f * (q @ way)
        t = f * (self.ac * q).sum(1)
        hit = ok & (u >= -1e-6) & (v >= -1e-6) & (u + v <= 1 + 1e-6) & (t > 0)
        if skip is not None:
            hit &= ~skip
        return None if not hit.any() else start + way * t[hit].min()

    def spot(self, spec):
        kind, *v = spec
        if kind in BONES:
            first, last = (self.joints[b + "_l"] for b in BONES[kind])
            t, angle = v
            axis = (last - first) / np.linalg.norm(last - first)
            front = np.array([0.0, -1.0, 0.0])
            front -= axis * (front @ axis)
            front /= np.linalg.norm(front)
            out = np.cross(axis, front)
            out *= np.sign(out @ np.array([1.0, 0.0, 0.3 if kind in (U, L) else 0.0]))
            way = front * np.cos(np.radians(angle)) + out * np.sin(np.radians(angle))
            start = first + (last - first) * t
            # From outside inward would meet other parts first; from the bone outward the first skin is its own.
            hit = self._ray(start, way)
            return start + way * 0.05 if hit is None else hit
        v = np.array(v) / 100.0
        if kind == P:
            return self.p[((self.p - v) ** 2).sum(1).argmin()]
        start, way = {F: ((v[0], -1, v[1]), (0, 1, 0)), B: ((v[0], 1, v[1]), (0, -1, 0)), S: ((1, v[0], v[1]), (-1, 0, 0)),
                      T: ((v[0], v[1], 2.5), (0, 0, -1))}[kind] if len(v) == 2 else None
        hit = self._ray(np.array(start, float), np.array(way, float), self.arm if kind == S else None)
        if hit is None:
            raise ValueError("no skin at %s" % (spec,))
        return hit

    def _patch(self, m):
        """The patch as a grid of points: along the fibres, across from the first line to the last."""
        def curve(pts, count):
            pts = np.array(pts)
            if len(pts) == 2:
                w = np.linspace(0, 1, count)[:, None]
                return pts[0] * (1 - w) + pts[1] * w
            # through every point, smoothly (Catmull-Rom, even in length)
            q = np.concatenate([[2 * pts[0] - pts[1]], pts, [2 * pts[-1] - pts[-2]]])
            fine = []
            for i in range(1, len(q) - 2):
                for u in np.linspace(0, 1, 24, endpoint=i == len(q) - 3):
                    a, b, c, d = q[i - 1:i + 3]
                    fine.append(0.5 * (2 * b + (c - a) * u + (2 * a - 5 * b + 4 * c - d) * u * u + (3 * b - a - 3 * c + d) * u ** 3))
            fine = np.array(fine)
            run = np.r_[0, np.cumsum(np.linalg.norm(np.diff(fine, axis=0), axis=1))]
            return np.stack([np.interp(np.linspace(0, run[-1], count), run, fine[:, i]) for i in range(3)], -1)
        rails = [curve([self.spot(s) for s in line], ALONG) for line in m["lines"]]
        grid = np.stack([curve([r[i] for r in rails], ACROSS) for i in range(ALONG)])
        # Straight lines between the borders cut through the flesh: every sample back out onto the skin.
        for i in range(ALONG):
            for j in range(ACROSS):
                q = grid[i, j]
                near = np.argpartition(((self.mid - q) ** 2).sum(1), 12)[:12]
                grid[i, j] = min((self._closest(q, k) for k in near), key=lambda c: ((c - q) ** 2).sum())
        for _ in range(2):
            grid[1:-1, 1:-1] = 0.5 * grid[1:-1, 1:-1] + 0.125 * (grid[2:, 1:-1] + grid[:-2, 1:-1] + grid[1:-1, 2:] + grid[1:-1, :-2])
        return grid

    def _closest(self, q, k):
        a, ab, ac = self.a[k], self.ab[k], self.ac[k]
        ap = q - a
        d = np.array([[ab @ ab, ab @ ac], [ab @ ac, ac @ ac]])
        det = d[0, 0] * d[1, 1] - d[0, 1] ** 2
        if det < 1e-16:
            return a
        r = np.array([ab @ ap, ac @ ap])
        u, v = (d[1, 1] * r[0] - d[0, 1] * r[1]) / det, (d[0, 0] * r[1] - d[0, 1] * r[0]) / det
        u, v = max(u, 0), max(v, 0)
        if u + v > 1:
            u, v = u / (u + v), v / (u + v)
        return a + ab * u + ac * v

    def one(self, name, points):
        """Muscle `name` at these points of the figure: its height (0 .. 1), where along it (0 .. 1) and where across, in metres."""
        m, grid = MUSCLES[name], self.patches[name]
        flat = grid.reshape(-1, 3)
        best, at = np.full(len(points), 9.0), np.zeros(len(points), dtype=int)
        for lo in range(0, len(points), 4000):
            d = ((points[lo:lo + 4000, None] - flat[None]) ** 2).sum(-1)
            at[lo:lo + 4000] = d.argmin(1)
            best[lo:lo + 4000] = np.sqrt(d.min(1))
        i, j = at // ACROSS, at % ACROSS
        # From the nearest sample on, along the grid's own directions there.
        gi = np.gradient(grid, axis=0)[i, j]
        gj = np.gradient(grid, axis=1)[i, j]
        off = points - flat[at]
        a, b, c = (gi * gi).sum(1), (gi * gj).sum(1), (gj * gj).sum(1)
        x, y = (off * gi).sum(1), (off * gj).sum(1)
        det = np.maximum(a * c - b * b, 1e-14)
        s = np.clip((i + np.clip((c * x - b * y) / det, -1.5, 1.5)) / (ALONG - 1), 0, 1)
        t = np.clip((j + np.clip((a * y - b * x) / det, -1.5, 1.5)) / (ACROSS - 1), 0, 1)
        inside = best < 0.03
        steep = lambda u, k: np.clip(1 - np.abs(2 * u - 1) ** k, 0, 1) ** 0.62
        if m.get("block"):
            high = steep(t, 3.0) * steep(s, 3.0)
        else:
            e0, e1 = m["ends"]
            up = np.clip(s / m["peak"], 0, 1)
            dn = np.clip((1 - s) / (1 - m["peak"]), 0, 1)
            bell = lambda u: np.sin(u * np.pi / 2) ** 1.1
            high = steep(t, m.get("flat", 2.4)) * np.where(s < m["peak"], e0 + (1 - e0) * bell(up), e1 + (1 - e1) * bell(dn))
            high = high * np.clip(np.minimum(s, 1 - s) / 0.05, 0, 1) ** 0.5
        width = np.linalg.norm(gj, axis=1) * (ACROSS - 1)
        return np.where(inside, high, 0.0), s, (t - 0.5) * width


def finer(points, quads):
    """Every quad cut in four; the old points come first."""
    count = len(quads)
    edge = np.sort(np.concatenate([quads[:, [i, (i + 1) % 4]] for i in range(4)]), axis=1)
    pairs, where = np.unique(edge, axis=0, return_inverse=True)
    where = where.reshape(-1)
    first, mid = len(points), np.arange(count) + len(points) + len(pairs)
    side = [where[i * count:(i + 1) * count] + first for i in range(4)]
    return (np.concatenate([points, points[pairs].mean(1), points[quads].mean(1)]),
            np.concatenate([np.stack([quads[:, i], side[i], mid, side[(i - 1) % 4]], axis=1) for i in range(4)]))


def eased(values, quads, rounds):
    """Averaged with the neighbours, `rounds` times."""
    pairs = np.concatenate([quads[:, [i, (i + 1) % 4]] for i in range(4)])
    pairs = np.concatenate([pairs, pairs[:, ::-1]])
    many = np.maximum(np.bincount(pairs[:, 0], minlength=len(values)), 1)
    x = np.array(values, dtype=np.float64)
    for _ in range(rounds):
        x = np.bincount(pairs[:, 0], x[pairs[:, 1]], minlength=len(x)) / many
    return x


SOFT, CUT = 0.50, 0.55     # how much of a muscle lifts everything round it, and how much stands out by itself
CORE = 0.015               # metres: how much thicker a big arm is all along, also where no muscle has its belly


def swelling(figure, quads, at=None, gains=None):
    """How far the muscles push out each point of the figure (metres at the fullest build)."""
    p, q = finer(*finer(figure.p, quads))
    r = eased(relief(figure, p, at, gains), q, 2)
    out = (SOFT * eased(r, q, 60) + CUT * r)[:len(figure.p)]
    if at is None:
        # A thick arm has a thick elbow: without this the muscles sit on it like balls on a string.
        for side in ("_l", "_r"):
            a, b, c = (figure.joints[j + side] for j in ("upperarm", "lowerarm", "hand"))
            line = np.stack([a + (b - a) * 0.4, b, b + (c - b) * 0.35])
            away = np.full(len(figure.p), 9.0)
            for i in range(2):
                way = line[i + 1] - line[i]
                t = np.clip((figure.p - line[i]) @ way / (way @ way), 0, 1)
                away = np.minimum(away, np.linalg.norm(figure.p - line[i] - way * t[:, None], axis=1))
            out += CORE * np.clip((0.18 - away) / 0.10, 0, 1)
    return out


def reach(figure, name, points, margin=0.03):
    g = figure.patches[name].reshape(-1, 3)
    return np.where(((points > g.min(0) - margin) & (points < g.max(0) + margin)).all(1))[0]


def relief(figure, points, at=None, gains=None, fibres=False):
    """The highest muscle at each point of the figure (metres at the fullest build), both sides; with `fibres` also which way
    they run: (height, share along, metres across, block)."""
    best, along, across, block = np.zeros(len(points)), np.zeros(len(points)), np.zeros(len(points)), np.zeros(len(points), bool)
    for flip in (1.0, -1.0):
        side = points * [flip, 1.0, 1.0]
        own = side[:, 0] > -0.004
        for name, m in MUSCLES.items():
            if at and m["at"] not in at:
                continue
            i = reach(figure, name, side)
            i = i[own[i]]
            if not len(i):
                continue
            k, s, w = figure.one(name, side[i])
            h = k * m["h"] * 0.01 * (gains or {}).get(name, 1.0)
            up = h > best[i]
            j = i[up]
            best[j], along[j], across[j], block[j] = h[up], s[up], w[up], bool(m.get("block"))
    return (best, along, across, block) if fibres else best
