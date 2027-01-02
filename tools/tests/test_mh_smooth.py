"""The body's finer mesh for near the camera (tools/makehuman/mh_smooth.py): plain numpy, no Blender."""
import os
import sys
import unittest

import numpy as np

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "makehuman"))
import mh_smooth as sm  # noqa: E402


def ball(rings=8, around=12, radius=0.07):
    """A ball of quads with a fan of triangles at each end."""
    p = [(0, 0, radius)]
    for i in range(1, rings):
        a = np.pi * i / rings
        p += [(radius * np.sin(a) * np.cos(b), radius * np.sin(a) * np.sin(b), radius * np.cos(a))
              for b in 2 * np.pi * np.arange(around) / around]
    p.append((0, 0, -radius))
    at = lambda i, j: 1 + (i - 1) * around + j % around  # noqa: E731
    faces = [(0, at(1, j), at(1, j + 1)) for j in range(around)]
    faces += [(at(i, j), at(i + 1, j), at(i + 1, j + 1), at(i, j + 1)) for i in range(1, rings - 1) for j in range(around)]
    faces += [(at(rings - 1, j), len(p) - 1, at(rings - 1, j + 1)) for j in range(around)]
    return np.array(p, float), faces


def sheet(n=6, size=0.1):
    x, y = np.meshgrid(np.linspace(0, size, n), np.linspace(0, size, n), indexing="ij")
    q = np.arange(n * n).reshape(n, n)
    faces = [(q[i, j], q[i + 1, j], q[i + 1, j + 1], q[i, j + 1]) for i in range(n - 1) for j in range(n - 1)]
    return np.stack([x, y, 0 * x], -1).reshape(-1, 3), faces


def finer(p, faces, shapes=None, **k):
    return sm.Finer([v for f in faces for v in f], [len(f) for f in faces], len(p), shapes or [p], **k)


class Smooth(unittest.TestCase):
    def test_no_old_point_moves_and_the_ball_gets_round(self):
        p, faces = ball()
        made = finer(p, faces)
        q = made(p)
        self.assertTrue(np.array_equal(q[:len(p)], p))
        self.assertGreater(len(q), 3 * len(p))
        self.assertLess(np.abs(np.linalg.norm(q, axis=1) - 0.07).max(), 0.0006)     # flat faces were 2.6 mm inside it
        old, _ = sm.fan(made.surface.net)
        new, _ = sm.fan(sm.Net(made.faces, made.sizes, made.points))
        before = sm.corner_sizes(p, old, sm.shared_sides(old))
        after = sm.corner_sizes(q, new, sm.shared_sides(new))
        self.assertGreater(before[1].max(), 0.0006)
        self.assertLess(after[1].max(), 0.0003)
        self.assertLess(np.median(after[0]), np.median(before[0]) / 2)

    def test_the_mesh_stays_closed(self):
        p, faces = ball()
        lump = p * (1 + 0.5 * (p[:, :1] > 0.03))                 # finer on one side only
        for shapes in ([p], [lump], [p * 0.3, lump]):
            made = finer(p, faces, shapes)
            net = sm.Net(made.faces, made.sizes, made.points)
            self.assertTrue((net.uses == 2).all())
            self.assertEqual(net.points - len(net.ends) + len(net.size), 2)        # one closed ball, no gap and no stray point

    def test_a_flat_sheet_stays_as_it_is(self):
        p, faces = sheet()
        self.assertEqual(finer(p, faces).points, len(p))

    def test_a_shape_that_bulges_decides_where(self):
        p, faces = sheet()
        bulge = p.copy()
        bulge[:, 2] = 0.03 * np.exp(-((p[:, 0] - 0.02) ** 2 + (p[:, 1] - 0.02) ** 2) / 0.02 ** 2)
        made = finer(p, faces, [p, bulge])
        new = made(p)[len(p):]
        self.assertGreater(len(new), 10)
        self.assertTrue(np.allclose(new[:, 2], 0, atol=1e-9))                     # flat as long as the bulge is off
        self.assertLess(made.deep.reshape(5, 5)[4, 4], made.deep.reshape(5, 5)[0, 0])

    def test_sliders_still_add_up(self):
        p, faces = ball()
        one, two = p * [0, 0, 0.5], np.abs(p) * [0.3, 0, 0]
        made = finer(p, faces, [p, p + one, p + two])
        both = made(p + 0.7 * one + 0.4 * two)
        self.assertTrue(np.allclose(both, made(p) + 0.7 * made(one) + 0.4 * made(two), atol=1e-12))
        self.assertTrue(np.allclose(made(np.ones((len(p), 1))), 1.0, atol=1e-5))      # weights that add up to one still do

    def test_an_open_rim_keeps_its_line(self):
        p, faces = sheet()
        bulge = p.copy()
        bulge[:, 2] = 0.03 * np.sin(p[:, 0] / 0.1 * np.pi) * np.sin(p[:, 1] / 0.1 * np.pi)
        q = finer(p, faces, [bulge])(bulge)
        self.assertGreaterEqual(q[:, :2].min(), -1e-9)
        self.assertLessEqual(q[:, :2].max(), 0.1 + 1e-9)

    def test_a_tight_fold_never_turns_a_face_over(self):
        p, faces = sheet(n=9)
        fold = p.copy()
        fold[:, 2] = np.where(np.arange(len(p)) // 9 == 4, 0.03, 0.0)
        fold[:, 0] = np.where(np.arange(len(p)) // 9 == 4, fold[:, 0], 0.05 + (fold[:, 0] - 0.05) * 0.1)
        made = finer(p, faces, [p, fold])
        left, _ = made.lay_folds([p, fold])
        self.assertEqual(left, 0)
        self.assertTrue(np.array_equal(made(fold)[:len(p)], fold))

    def test_texture_places_lie_between_the_old_ones(self):
        p, faces = ball()
        made = finer(p, faces)
        uv = np.array([p[v][:2] for f in faces for v in f])
        new = made.corners(uv)
        self.assertEqual(len(new), len(made.faces))
        old = made.faces < len(p)
        self.assertTrue(np.allclose(new[old], p[made.faces[old]][:, :2]))
        self.assertLess(np.abs(new - made(p)[made.faces][:, :2]).max(), 0.004)

    def test_a_garments_rim_gets_round_but_keeps_its_corners_and_its_points(self):
        # A tube of cloth (a cuff): its two open rims are polygons of 12, and become circles.
        a = 2 * np.pi * np.arange(12) / 12
        ring = np.stack([0.05 * np.cos(a), 0.05 * np.sin(a), 0 * a], 1)
        p = np.concatenate([ring + [0, 0, 0.03 * i] for i in range(4)])
        faces = [(12 * i + j, 12 * i + (j + 1) % 12, 12 * (i + 1) + (j + 1) % 12, 12 * (i + 1) + j) for i in range(3) for j in range(12)]
        plain, cloth = finer(p, faces), finer(p, faces, cloth=True)
        self.assertTrue(np.array_equal(cloth(p)[:len(p)], p))

        def rim(made):
            q = made(p)[len(p):]
            q = q[np.abs(q[:, 2]) < 1e-9]
            self.assertGreaterEqual(len(q), 12)
            return np.linalg.norm(q[:, :2], axis=1).min()
        self.assertLess(rim(plain), 0.0485)                # a body's rim keeps its straight line
        self.assertGreater(rim(cloth), 0.0495)
        # A square patch keeps its four corners and its straight sides.
        p, faces = sheet()
        q = finer(p, faces, [p, p + np.array([0, 0, 9.0]) * (p[:, :1] - 0.05) ** 2], cloth=True)(p)
        self.assertGreater(len(q), len(p))
        self.assertGreaterEqual(q[:, :2].min(), -1e-9)
        self.assertLessEqual(q[:, :2].max(), 0.1 + 1e-9)

    def test_a_garments_sharp_edge_stays_sharp_and_a_seam_shut(self):
        # A gutter with a right angle along its middle: a brim, a sole.
        p, faces = sheet(n=7)
        bent = p.copy()
        far = p[:, 0] > 0.05 + 1e-9
        bent[far, 2], bent[far, 0] = p[far, 0] - 0.05, 0.05
        corner, size = [v for f in faces for v in f], [len(f) for f in faces]
        hard, tips = sm.sharp_edges(corner, size, bent)
        self.assertEqual(len(hard), 6)
        self.assertTrue((np.abs(bent[hard.ravel()][:, 0] - 0.05) < 1e-9).all())
        bow = bent + np.array([0, 0.3, 0]) * (bent[:, :1] - 0.02) * (bent[:, 1:2] - 0.05)
        q = finer(bent, faces, [bent, bow], cloth=True)(bent)
        self.assertLess(np.minimum(np.abs(q[:, 0] - 0.05), np.abs(q[:, 2])).max(), 1e-9)      # both halves stay flat
        # Two pieces sewn together (the same places twice): the rim points there are corners in both.
        n = len(p)
        twice = np.concatenate([p, p + [0.1, 0, 0]])
        _, tips = sm.sharp_edges(corner + [v + n for v in corner], size * 2, twice)
        self.assertEqual(int(tips.sum()), 14 + 4)

    def test_skin_between_the_legs_is_hidden_under_everything_worn_on_the_legs(self):
        import mh_build_poses as poses
        bits = np.array([1 << 31, 1], np.uint32)
        for name in ("Leggings", "ShortsDenim", "SkirtPleated", "CargoPants"):
            self.assertEqual(poses.crotch_hidden(name, bits).tolist(), [1, 0], name)
        self.assertEqual(poses.crotch_hidden("CropTee", bits).tolist(), [0, 0])


class NearestOnAFace(unittest.TestCase):
    def test_against_many_spots(self):
        """The nearest spot on a face: none of a fine grid of its spots is nearer, and it lies on the face."""
        import mh_smooth
        rng = np.random.default_rng(1)
        u, v = np.meshgrid(np.linspace(0, 1, 60), np.linspace(0, 1, 60))
        u, v = u[u + v <= 1], v[u + v <= 1]
        for _ in range(60):
            a, b, c = face = rng.normal(size=(3, 3))
            p = rng.normal(size=3) * 2
            got = mh_smooth.nearest_on(p, face)
            grid = a + u[:, None] * (b - a) + v[:, None] * (c - a)
            self.assertLessEqual(np.linalg.norm(p - got), np.linalg.norm(p - grid, axis=1).min() + 1e-9)
            self.assertLess(np.linalg.norm(grid - got, axis=1).min(), 0.15)

    def test_the_same_from_either_side(self):
        """A spot over the line two faces share is the same place from both."""
        import mh_smooth
        a, b = np.array([0.0, 0, 0]), np.array([1.0, 0, 0])
        p = np.array([0.3, 0, 1.0])
        one = mh_smooth.nearest_on(p, np.array([a, b, [0, 1, -1]]))
        two = mh_smooth.nearest_on(p, np.array([b, a, [0, -1, -1]]))
        np.testing.assert_allclose(one, two, atol=1e-15)
        np.testing.assert_allclose(one, [0.3, 0, 0], atol=1e-15)


if __name__ == "__main__":
    unittest.main()
