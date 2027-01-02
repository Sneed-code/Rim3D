"""The lamp kit's fitter (tools/lamps, docs/design/lamps.md): what is a lamp, which way it faces and that nothing else changes."""
import math
import os
import re
import sys
import tempfile
import unittest

try:
    import numpy as np
except ImportError:  # GitHub's plain Python, as in the other model tests
    raise unittest.SkipTest("needs numpy")

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")
sys.path.insert(0, os.path.join(ROOT, "tools", "lamps"))
import find
import fit
import glb
import osl


def box(x, y, z, sx, sy, sz):
    c = np.array([[i, j, k] for i in (-1, 1) for j in (-1, 1) for k in (-1, 1)], float) * (sx / 2, sy / 2, sz / 2) + (x, y, z)
    q = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    return c, np.array([t for a, b, d, e in q for t in ((a, b, d), (a, d, e))])


def cylinder(at, axis, r, length, n=24, caps=True):
    """A closed cylinder, its middle at `at`."""
    axis = np.array(axis, float)
    u = np.cross(axis, (0.3, 0.5, 0.8))
    u /= np.linalg.norm(u)
    v = np.cross(axis, u)
    ring = [np.array(at) + r * (math.cos(a) * u + math.sin(a) * v) for a in np.linspace(0, 2 * math.pi, n + 1)[:-1]]
    p = [q - axis * length / 2 for q in ring] + [q + axis * length / 2 for q in ring] + [at - axis * length / 2, at + axis * length / 2]
    t = []
    for i in range(n):
        j = (i + 1) % n
        t += [(i, j, n + j), (i, n + j, n + i)]
        if caps:
            t += [(2 * n, j, i), (2 * n + 1, n + i, n + j)]
    return np.array(p), np.array(t)


def model(path, lamp, colour=(1, 0.8, 0.5), glowing=True, name="lamp", skin=False):
    """A wall behind the origin (0.4 m deep, its face at z = 0, looking along +z) and a lamp on it."""
    g = glb.Glb.__new__(glb.Glb)
    g.bin = bytearray()
    g.json = {"asset": {"version": "2.0"}, "accessors": [], "scenes": [{"nodes": [0]}], "nodes": [{"mesh": 0, "scale": [1, 1, 1]}],
              "materials": [{"name": "steel"}, {"name": name, "emissiveFactor": list(colour) if glowing else [0, 0, 0]}], "meshes": [{"primitives": []}]}
    for m, (p, t) in enumerate((box(0, 0, -0.2, 2, 2, 0.4), lamp)):
        at = {"POSITION": g.add(p.astype(np.float32)), "NORMAL": g.add(np.tile(np.float32((0, 0, 1)), (len(p), 1)))}
        if skin:
            at["JOINTS_0"] = g.add(np.tile(np.uint16((3, 0, 0, 0)), (len(p), 1)))
            at["WEIGHTS_0"] = g.add(np.tile(np.float32((1, 0, 0, 0)), (len(p), 1)))
        g.json["meshes"][0]["primitives"].append({"attributes": at, "indices": g.add(t.reshape(-1).astype(np.uint16), 34963), "material": m})
    g.write(path)
    return path


class Lamps(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def run_on(self, lamp, model_name="Thing", **how):
        src = model(os.path.join(self.dir.name, model_name + ".glb"), lamp, **how)
        out = os.path.join(self.dir.name, "out", model_name + ".glb")
        return src, out, find.find(src), fit.fit(src, out)

    def lens(self, out):
        """The fitted lens: (corners, normals, uv) of the RimLamp primitive outside the kit's sheet, and of the metal."""
        g = glb.Glb(out)
        slot = [m["name"] for m in g.json["materials"]].index("RimLamp")
        prim = [p for p in g.json["meshes"][0]["primitives"] if p["material"] == slot][0]
        v, n, uv = [g.read(prim["attributes"][a]) for a in ("POSITION", "NORMAL", "TEXCOORD_0")]
        glass = uv[:, 0] > 1.5
        return (v[glass], n[glass], uv[glass]), (v[~glass], n[~glass], uv[~glass]), g

    def kinds(self, uv):
        return set(np.floor((uv[:, 0] - 1.5) / 3).astype(int))

    def test_flat_disc_becomes_a_headlight_that_looks_out(self):
        for caps in (cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02), cylinder((0, 0, 0.01), (0, 0, -1), 0.12, 0.02)):
            _, out, found, n = self.run_on(caps)
            self.assertEqual([(f["shape"], f["why"], f["action"]) for f in found], [("disc", "headlight", "fit")])
            self.assertEqual(n, 1)
            (v, normals, uv), (metal, _, sheet), _ = self.lens(out)
            self.assertTrue((normals[:, 2] > 0.99).all(), "the lens faces away from the wall")
            self.assertTrue((v[:, 2] > 0).all() and (v[:, 2] < 0.05).all())
            self.assertEqual(self.kinds(uv), {fit.KINDS["headlight"]})
            self.assertGreater(len(metal), 100, "it has a rim")
            self.assertTrue((sheet >= 0).all() and (sheet <= 1).all())
            self.assertLess(np.abs(metal[:, :2]).max(), 0.12 * 1.3)

    def test_the_rest_of_the_model_stays(self):
        src, out, _, _ = self.run_on(cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02))
        a, b = glb.Glb(src), glb.Glb(out)
        for g in (a, b):
            self.assertEqual(g.json["meshes"][0]["primitives"][0]["material"], 0)
        old, new = [g.json["meshes"][0]["primitives"][0] for g in (a, b)]
        self.assertTrue((a.read(old["indices"]) == b.read(new["indices"])).all())
        self.assertTrue((a.read(old["attributes"]["POSITION"]) == b.read(new["attributes"]["POSITION"])).all())
        self.assertNotIn(1, [p["material"] for p in b.json["meshes"][0]["primitives"]], "the glowing disc is gone")

    def test_pictures_beside_the_file_come_along(self):
        """The cruise missile launcher: its ten pictures lie beside the .glb, the fitted one is written to another folder (PC, 2027-01-02)."""
        src = model(os.path.join(self.dir.name, "Thing.glb"), cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02))
        g = glb.Glb(src)
        g.json["images"] = [{"uri": "Mat%20Base.png"}]
        g.write(src)
        out = os.path.join(self.dir.name, "out", "Thing.glb")
        with self.assertRaises(ValueError):
            fit.fit(src, out)
        with open(os.path.join(self.dir.name, "Mat Base.png"), "wb") as f:
            f.write(b"a picture")
        self.assertEqual(fit.fit(src, out), 1)
        new = glb.Glb(out)
        self.assertEqual((new.image(0), new.json["images"][0]["name"], "uri" in new.json["images"][0]), (b"a picture", "Mat Base", False))

    def test_twice_changes_nothing(self):
        _, out, _, _ = self.run_on(cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02))
        self.assertEqual(fit.fit(out, out + ".again"), 0)
        self.assertFalse(os.path.exists(out + ".again"))

    def test_kinds(self):
        for lamp, how, want in ((box(0, 0, 0.01, 0.5, 0.3, 0.02), {}, "cells"), (box(0, 0, 0.02, 0.9, 0.06, 0.03), {}, "cells"),
                                (cylinder((0, 0.2, 0.1), (1, 0, 0), 0.02, 1.0), {}, "tube"),
                                (cylinder((0, 0, 0.01), (0, 0, 1), 0.015, 0.01), {"colour": (1, 0.02, 0.01)}, "signal"),
                                (cylinder((0, 0, 0.01), (0, 0, 1), 0.1, 0.01), {"name": "TAILLAMP", "glowing": False}, "tail"),
                                (cylinder((0, 0, 0.12), (0, 0, 1), 0.1, 0.15), {"name": "VN_FLOOD", "glowing": False}, "flood")):
            with self.subTest(want=want):
                _, out, found, n = self.run_on(lamp, **how)
                self.assertEqual(n, 1, found)
                self.assertEqual(self.kinds(self.lens(out)[0][2]), {fit.KINDS[want]})

    def test_what_is_no_lamp_stays(self):
        disc = cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02)
        for how, model_name in (({"name": "Screen_A"}, "Thing"), ({"name": "molten"}, "Thing"), ({}, "Gun_Test"), ({"glowing": False}, "Thing")):
            with self.subTest(how=how, model_name=model_name):
                self.assertEqual(self.run_on(disc, model_name, **how)[3], 0)

    def test_a_sunken_lamp_comes_out_of_its_plate(self):
        _, out, found, n = self.run_on(cylinder((0, 0, -0.04), (0, 0, 1), 0.12, 0.05))
        self.assertEqual(n, 1)
        self.assertGreater(found[0]["out"], 0.01)
        self.assertGreater(self.lens(out)[0][0][:, 2].min(), 0, "the glass stands before the wall")

    def test_a_lamp_behind_a_bar_stays_put(self):
        p, t = cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02)
        s = find.shape_of(p, t)
        s["w"] = [0, 0, 1]
        bar, faces = box(0, 0, 0.06, 0.02, 1, 0.02)
        c = bar[faces]
        self.assertEqual(find.buried(s, [(c[:, 0], c[:, 1] - c[:, 0], c[:, 2] - c[:, 0])]), 0)

    def test_a_ball_half_in_a_plate_looks_off_it(self):
        for z in (-0.02, 0.05):
            v, _, t = fit.globe(np.array((0.3, 0.2, z)), np.eye(3), np.full(3, 0.1))
            _, _, found, n = self.run_on((v, t))
            self.assertEqual((n, found[0]["shape"]), (1, "ball"))
            self.assertLess(found[0]["mount"][2], -0.99)

    def test_lamps_built_elsewhere(self):
        ball = fit.globe(np.array((0.3, 0.2, 0.3)), np.eye(3), np.full(3, 0.05))[::2]
        for slot in ("VN_BULB", "VN_MIRROR", "VN_LENS"):  # the stadium's own lamps stay as they are
            self.assertEqual(self.run_on(ball, name=slot)[3], 0)

    def test_a_modelled_lamp_gets_the_kits_glass(self):
        src = model(os.path.join(self.dir.name, "Ship.glb"), fit.globe(np.array((0.0, 0, 0.03)), np.eye(3), np.full(3, 0.02))[::2], name="IS_Lit", glowing=False)
        g = glb.Glb(src)
        p, t = cylinder((0, 0, 0.1), (0, 0, 1), 0.1, 0.004)
        g.json["materials"].append({"name": "IS_GlassClear"})
        g.json["meshes"][0]["primitives"].append({"attributes": {"POSITION": g.add(p.astype(np.float32))}, "indices": g.add(t.reshape(-1).astype(np.uint16), 34963), "material": 2})
        g.write(src)
        out = src + ".out.glb"
        self.assertEqual(fit.fit(src, out, "Ship"), 1)
        (v, normals, uv), metal, h = self.lens(out)
        self.assertEqual(self.kinds(uv), {fit.KINDS["headlight"]})
        self.assertTrue((normals[:, 2] > 0.99).all())
        self.assertEqual(len(metal[0]), 0, "the model's own ring holds it")
        self.assertEqual(sorted(p["material"] for p in h.json["meshes"][0]["primitives"]), [0, 3], "bulb and old glass are gone")

    def test_vehicles(self):
        for z, colour, want in ((0.05, (1, 0.8, 0.5), "headlight"), (0.05, (1, 0.04, 0.0), "tail"), (0.05, (1, 0.2, 0.0), "cells")):
            with self.subTest(want=want):
                _, out, found, n = self.run_on(box(0, 0, z, 0.22, 0.14, 0.02), "Vehicle_Test", colour=colour)
                self.assertEqual(n, 1, found)
                self.assertEqual(self.kinds(self.lens(out)[0][2]), {fit.KINDS[want]})
        self.assertEqual(self.run_on(box(0, 0, 0.05, 0.3, 0.09, 0.0002), "Vehicle_Test", colour=(0.05, 0.43, 0.1))[3], 0, "a dashboard")
        self.assertEqual(find.tone_of((4.9, 0.99, 0.007)), "amber")

    def test_moving_models_keep_their_bones(self):
        _, out, _, _ = self.run_on(cylinder((0, 0, 0.01), (0, 0, 1), 0.12, 0.02), "Mech_Test", skin=True)
        g = self.lens(out)[2]
        prim = g.json["meshes"][0]["primitives"][-1]
        self.assertTrue((g.read(prim["attributes"]["JOINTS_0"])[:, 0] == 3).all())
        self.assertTrue((g.read(prim["attributes"]["WEIGHTS_0"])[:, 0] == 1).all())

    def test_styles_have_their_pieces(self):
        for name, kit in find.RULES["kits"].items():
            for piece in kit.values():
                if piece:
                    for lite in (False, True):
                        v, n, uv, t = fit.piece(piece, lite)
                        self.assertEqual(len(v), len(uv), name)
                        self.assertLess(t.max(), len(v))

    def test_the_shader_stays_plain_enough_to_preview(self):
        code = re.sub(r"//.*", "", osl.SOURCE.read_text())
        self.assertNotRegex(code, r"\b(for|while|float2|float4|half|int)\b")
        self.assertEqual(code.count("{"), code.count("}"))
        self.assertIn("shader RimLamp", osl.osl())
        # the same kinds in the fitter and the shader
        self.assertEqual(sorted(fit.KINDS.values()), list(range(9)))


if __name__ == "__main__":
    unittest.main()
