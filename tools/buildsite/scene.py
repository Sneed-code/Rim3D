"""Building site kit: the picture of the stages (docs/design/build-stages.md), one strip for each of: wood wall, steel wall, roof, machine.

    python3 -I tools/buildsite/scene.py <all textures> <robotics sources> <stages.json of stages_dump> <out folder> <width> <samples> [row ...]

Where everything stands comes from the game's own rules (stages_dump.cpp). The wall kits' boards and sheets are plain stand-ins of
the same sizes here, because their models are not in Git.
"""
import json
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "..", "robotics"))
import kit  # noqa: E402
import scene as robotics  # noqa: E402
import shell  # noqa: E402

rflib = kit.rflib
GAP = {"wood": 5.3, "steel": 5.3, "roof": 5.6, "machine": 4.6}
TURN = {"wood": 28, "steel": 28, "roof": 24, "machine": 24}
COVER = 0.52


def cut(material, code, site):
    """A copy of a material that shows only what is on yet: the same rule as BuildLookCommandlet.cpp."""
    m = material.copy()
    nt = m.node_tree
    out = next(n for n in nt.nodes if n.type == "OUTPUT_MATERIAL")
    shader = out.inputs[0].links[0].from_socket

    def math_(op, a, b=0.0):
        n = nt.nodes.new("ShaderNodeMath")
        n.operation = op
        for i, v in enumerate((a, b)):
            if isinstance(v, (int, float)):
                n.inputs[i].default_value = v
            else:
                nt.links.new(v, n.inputs[i])
        return n.outputs[0]
    sep = nt.nodes.new("ShaderNodeSeparateXYZ")
    where = nt.nodes.new("ShaderNodeTexCoord")
    where.object = site      # each site is turned to the camera; the cut follows the map's axes
    nt.links.new(where.outputs["Object"], sep.inputs[0])
    x, y, z = sep.outputs
    if code[0] == "across":
        # boards along the roof's slope, 25 cm wide and half a metre long
        at = math_("ADD", math_("ADD", math_("MULTIPLY", math_("FLOOR", math_("MULTIPLY", math_("FRACT", math_("ADD", x, 50.5)), 4)), 2),
                                math_("FLOOR", math_("MULTIPLY", math_("FRACT", math_("ADD", y, 50.5)), 2))), 1)
        on = math_("LESS_THAN", at, code[1] * 8 + 0.06)
    else:
        course = math_("FLOOR", math_("DIVIDE", z, 0.3))
        along = math_("FLOOR", math_("ADD", math_("DIVIDE", math_("ADD", x, y), 0.6), math_("FRACT", math_("ADD", math_("MULTIPLY", course, 0.5), 10))))
        comb = nt.nodes.new("ShaderNodeCombineXYZ")
        nt.links.new(course, comb.inputs[0])
        nt.links.new(along, comb.inputs[1])
        noise = nt.nodes.new("ShaderNodeTexWhiteNoise")
        nt.links.new(comb.outputs[0], noise.inputs[0])
        on = math_("LESS_THAN", math_("MULTIPLY", math_("ADD", course, noise.outputs["Value"]), 0.3), code[1] - 0.3)
    mix = nt.nodes.new("ShaderNodeMixShader")
    nt.links.new(on, mix.inputs[0])
    nt.links.new(nt.nodes.new("ShaderNodeBsdfTransparent").outputs[0], mix.inputs[1])
    nt.links.new(shader, mix.inputs[2])
    nt.links.new(mix.outputs[0], out.inputs[0])
    return m


def wall_piece(p, kind, size):
    """The wall kits' own models stand here in the game."""
    x, y, z = size
    if kind.startswith("Sheet"):
        p.box((0, 0, 0), size, "RF_Galv", 0.002)
        n = max(2, round(x / 0.2))
        for i in range(n):
            for s in (-1, 1):
                p.box((-x / 2 + x * (i + .5) / n, s * (y / 2 + .006), 0), (0.055, 0.014, z - 0.02), "RF_Galv", 0.006)
        for h in (-z / 2 + .06, -z / 6, z / 6, z / 2 - .06):
            for s in (-1, 1):
                p.box((0, s * (y / 2 + .001), h), (x - .01, .004, .035), "RF_Steel", 0.001)
                p.bolts([(-x / 2 + x * i / n + .001, s * (y / 2 + .003), h) for i in range(1, n)], (0, s, 0), 0.006, "RF_Dark")
    elif kind in ("Post", "Rail", "CornerAngle"):
        p.box((0, 0, 0), size, "RF_Steel", 0.003)
    else:
        p.box((0, 0, 0), size, "BS_Timber", 0.005)


def build(rows, data, tex, src):
    rflib.TEX = tex
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    lib = bpy.data.collections.new("Lib")
    robotics.surroundings(src)
    colls = {}
    made = {}
    spots = {}

    def mesh(key, make):
        if key not in made:
            made[key] = make().build(lib)
        return made[key]

    def spot(row, col):
        k = f"{row}{col}"
        if k not in spots:
            e = bpy.data.objects.new("Site_" + k, None)
            e.matrix_world = Matrix.Translation(((col - 1.5) * GAP[row], 0, 0)) @ Matrix.Rotation(math.radians(TURN[row]), 4, "Z")
            sc.collection.objects.link(e)
            spots[k] = e
        return spots[k]

    def put(row, obs, M, code=None, site=None):
        for ob in obs.values():
            me = ob.data
            if code:
                me = me.copy()
                for i, m in enumerate(me.materials):
                    if not m.name.startswith("RF_Glass"):
                        me.materials[i] = cut(m, code, site)
            q = bpy.data.objects.new(ob.name, me)
            q.matrix_world = M @ ob.matrix_world.copy() if not code else M @ ob.matrix_basis.copy()
            colls[row].objects.link(q)
    for row in rows:
        colls[row] = bpy.data.collections.new(row)
        sc.collection.children.link(colls[row])
    turns = 3
    for row, col, name, x, y, z, yaw, sx, sy, sz in data:
        if row not in rows:
            continue
        base = spot(row, col).matrix_basis.copy()
        if name[0] == "#":
            size = (round(sx, 3), round(sy, 3), round(sz, 3))
            turns = turns * 7 % 11 or 1
            k = f"{name}{size}{turns % 6}"

            def make(kind=name[1:], s=size, key=k):
                p = rflib.Piece(key, seed=key)
                p.u0, p.v0 = p.rng.uniform(0, 9), p.rng.uniform(0, 9)
                wall_piece(p, kind, s)
                return p
            put(row, mesh(k, make), base @ Matrix.Translation((x, y, z)) @ Matrix.Rotation(yaw, 4, "Z"))
        else:
            M = base @ Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z") @ Matrix.Diagonal((sx, sy, sz, 1))
            put(row, mesh(name, kit.KIT[name]), M)
    pieces = []
    if "machine" in rows:
        pieces += [("machine", "RF_P_Mill", 0, 0, 0, ("up", COVER * 3.2))]
    if "roof" in rows:
        pieces += [("roof", f"RF_R_S{j}_{('EndL', 'Mid', 'EndR')[i]}", i - 1, j - 1, 3.0, ("across", COVER)) for i in range(3) for j in range(3)]
    for row, name, x, y, z, code in pieces:
        whole = mesh(name, shell.PIECES[name][0])
        frame = mesh(name + "/frame", lambda: Framed(name))
        for col in range(1, 4):
            site = spot(row, col)
            M = site.matrix_basis @ Matrix.Translation((x, y, z))
            # roof cells are built one after the other: at the third look one column is done, one half way, one bare
            bare, half = (x > 0, x == 0) if row == "roof" else (False, True)
            if col < 3:
                put(row, frame, M)
            if col == 3 or (col == 2 and not bare):
                put(row, whole, M, code if col == 2 and half else None, site)
    if "roof" in rows:
        # what the roof stands on: the finished wood wall's boards round three sides
        for col in range(4):
            base = spot("roof", col).matrix_basis
            for ax, ay, w, turn, top in ((0, -1.45, 3.0, 0, 3.0), (-1.45, 0, 2.8, 90, 3.0), (1.45, 0, 2.8, 90, 3.0), (0, 1.45, 3.0, 0, 3.6)):
                for i in range(round(top / .2)):
                    k = f"board{w}{(i * 3 + round(ax)) % 7}"

                    def make(w=w, k=k):
                        p = rflib.Piece(k, seed=k)
                        p.u0, p.v0 = p.rng.uniform(0, 9), p.rng.uniform(0, 9)
                        p.box((0, 0, 0), (w, .12, .196), "BS_Timber", .006)
                        return p
                    put("roof", mesh(k, make), base @ Matrix.Translation((ax, ay, .1 + .2 * i)) @ Matrix.Rotation(math.radians(turn), 4, "Z"))
    w = bpy.data.worlds.new("Sky")
    sc.world = w
    w.use_nodes = True
    nt = w.node_tree
    env = nt.nodes.new("ShaderNodeTexEnvironment")
    env.image = bpy.data.images.load(f"{src}/hdr/citrus_orchard_road_puresky.hdr")
    nt.links.new(env.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = 1.0
    su = bpy.data.lights.new("Sun", "SUN")
    su.energy, su.angle, su.color = 5.0, math.radians(0.9), (1.0, 0.88, 0.72)
    q = bpy.data.objects.new("Sun", su)
    q.rotation_euler = (math.radians(48), 0, math.radians(-32))
    sc.collection.objects.link(q)
    return colls


class Framed:
    """A robotics piece's bare frame."""
    def __init__(self, name):
        self.name = name

    def build(self, coll):
        return {"": shell.PIECES[self.name][0]().build(coll, frame_only=True)[""]}


def main():
    tex, src, stages, out, width, samples = sys.argv[1:7]
    rows = sys.argv[7:] or list(GAP)
    with open(stages) as f:
        data = json.load(f)
    colls = build(rows, data, tex, src)
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    c = sc.cycles
    c.device, c.samples, c.use_denoising, c.denoiser = "CPU", int(samples), True, "OPENIMAGEDENOISE"
    c.use_adaptive_sampling, c.adaptive_threshold = True, 0.03
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transparent_max_bounces = 6, 3, 3, 24
    sc.render.resolution_x, sc.render.resolution_y = int(width), int(int(width) * 0.27)
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = -0.3
    sc.render.image_settings.file_format = "PNG"
    sc.render.use_persistent_data = True
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    for row in rows:
        for k, coll in colls.items():
            coll.hide_render = k != row
        up, look, wide = {"wood": (4.6, 1.35, 21.6), "steel": (4.6, 1.35, 21.6), "roof": (9.0, 1.95, 23.0), "machine": (5.2, 1.15, 18.6)}[row]
        cam.location = (0, -27, up)
        cam.rotation_euler = (Vector((0, 0, look)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        cam.data.lens = 36 * 27 / wide
        sc.render.filepath = f"{out}/{row}.png"
        bpy.ops.render.render(write_still=True)
        print("SHOT", row, flush=True)


if __name__ == "__main__":
    main()
