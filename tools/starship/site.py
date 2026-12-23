"""The starship on its pad beside a colony building, with people for size (previews only).

    python3 tools/starship/site.py <sheets> <base.blend> <people.blend> <scan folder of tools/robotics> build <out.blend>
    python3 tools/starship/site.py - - - - shot <in.blend> <out folder> <width> <samples> <view> [...]

base.blend comes from tools/robotics/scene.py build; people.blend holds collections P_man, P_tall, P_woman, P_small.
"""
import math
import random
import sys

import bpy
from mathutils import Matrix, Vector, noise

ARGS = sys.argv[1:]
sys.argv = sys.argv[:1]
import scene as S  # noqa: E402

AT = S.T(-35, -30, 0) @ S.R(0, 0, -90)                                                   # bow to the west, port side to the south
VIEWS = {  # eye, target, lens angle
    "quarter": ((-68, -66, 5.5), (-8.5, -30, 6.0), 47), "side": ((1.5, -178, 9), (1.5, -30, 7.0), 30), "person": ((-37.5, -52, 1.65), (-20, -32, 5.6), 64),
    "base": ((44, 27, 19), (0, -20, 1.5), 62), "rear": ((61, -56, 5), (12, -31, 6), 50)}


def pad(src):
    """Worn concrete slabs the ship stands on."""
    rnd = random.Random(3)
    v, f, uv, col = [], [], [], []
    for i in range(17):
        for j in range(7):
            x, y, w = -42 + i * 5, -47.5 + j * 5, 5
            z = rnd.uniform(-.012, .012)
            q, c = .02, .05
            b = len(v)
            for d, h in ((q, -.25), (q, z - .02), (c, z)):
                v += [(x + d, y + d, h), (x + w - d, y + d, h), (x + w - d, y + w - d, h), (x + d, y + w - d, h)]
            f += [(b + k + r * 4, b + (k + 1) % 4 + r * 4, b + (k + 1) % 4 + r * 4 + 4, b + k + r * 4 + 4) for r in range(2) for k in range(4)] + [(b + 8, b + 9, b + 10, b + 11)]
            o, t = (rnd.random(), rnd.random()), rnd.uniform(.72, 1.05)
            uv.append(o)
            col.append(t)
    me = bpy.data.meshes.new("Pad")
    me.from_pydata(v, [], f)
    u, c = me.uv_layers.new(name="UVMap"), me.color_attributes.new("Tone", "FLOAT_COLOR", "CORNER")
    for p in me.polygons:
        s = p.vertices[0] // 12
        for li in p.loop_indices:
            q = me.vertices[me.loops[li].vertex_index].co
            u.data[li].uv = (q.x / 3 + uv[s][0], q.y / 3 + uv[s][1])
            c.data[li].color = (col[s],) * 3 + (1,)
    m = bpy.data.materials.new("PadConcrete")
    m.use_nodes = True
    t = m.node_tree
    N, K = t.nodes.new, t.links.new
    b = t.nodes["Principled BSDF"]

    def img(k):
        n = N("ShaderNodeTexImage")
        n.image = bpy.data.images.load(f"{src}/ph/concrete_floor_worn_02/{k}.jpg", check_existing=True)
        if k != "diff":
            n.image.colorspace_settings.name = "Non-Color"
        return n.outputs[0]

    def mul(a, b_, f_=1.0):
        n = N("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", "MULTIPLY"
        for i, q in ((0, f_), (6, a), (7, b_)):
            if isinstance(q, (float, tuple)):
                n.inputs[i].default_value = q
            else:
                K(q, n.inputs[i])
        return n.outputs[2]

    a = N("ShaderNodeVertexColor")
    a.layer_name = "Tone"
    g, nz, r = N("ShaderNodeNewGeometry"), N("ShaderNodeTexNoise"), N("ShaderNodeValToRGB")
    nz.inputs["Scale"].default_value, nz.inputs["Detail"].default_value, nz.inputs["Roughness"].default_value = .16, 9, .66
    K(g.outputs["Position"], nz.inputs["Vector"])
    K(nz.outputs[0], r.inputs[0])
    r.color_ramp.elements[0].position, r.color_ramp.elements[1].position = .40, .60
    K(mul(mul(img("diff"), a.outputs[0]), (.36, .33, .30, 1.0), r.outputs[0]), b.inputs["Base Color"])
    K(img("rough"), b.inputs["Roughness"])
    nm = N("ShaderNodeNormalMap")
    K(img("nor"), nm.inputs["Color"])
    K(nm.outputs[0], b.inputs["Normal"])
    me.materials.append(m)
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Pad", me))


def off(x, y):
    """Metres outside the pad and outside the house (0 on them)."""
    a = max(abs(x - .5) - 42.5, abs(y + 30) - 17.5, 0)
    b = max(abs(x) - 12, abs(y) - 9.5, 0)
    return a, b


def ground():
    old = bpy.data.objects["Ground"]
    n, w = 220, 440.0
    v = []
    for i in range(n + 1):
        for j in range(n + 1):
            x, y = -w / 2 + w * i / n, -w / 2 - 20 + w * j / n
            d = min(off(x, y))
            z = -.03 + min(1, d / 16) * (.22 * noise.noise(Vector((x * .09, y * .09, 1))) + .10 * noise.noise(Vector((x * .3, y * .3, 5)))) + max(0, d - 50) * .03 * (1 + noise.noise(Vector((x * .02, y * .02, 8))))
            v.append((x, y, z))
    f = [(i * (n + 1) + j, (i + 1) * (n + 1) + j, (i + 1) * (n + 1) + j + 1, i * (n + 1) + j + 1) for i in range(n) for j in range(n)]
    me = bpy.data.meshes.new("Land")
    me.from_pydata(v, [], f)
    u = me.uv_layers.new()
    for l in me.loops:
        q = me.vertices[l.vertex_index].co
        u.data[l.index].uv = (q.x / 2.5, q.y / 2.5)
    me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
    me.materials.append(old.data.materials[0])
    bpy.context.scene.collection.objects.link(bpy.data.objects.new("Land", me))
    bpy.data.objects.remove(old)

    def height(x, y):
        i, j = min(n - 1, int((x + w / 2) / w * n)), min(n - 1, int((y + 20 + w / 2) / w * n))
        return v[i * (n + 1) + j][2]
    return height


def plants(height):
    """Keeps the robotics scene's plants that are not in the way and grows more of the same round the pad."""
    rnd = random.Random(11)
    c = bpy.data.collections["World"]
    kinds = {}
    for o in list(c.objects):
        k = o.name.split(".")[0]
        a, b = off(*o.location[:2])
        kinds.setdefault(k, []).append((o.data, o.matrix_world.copy()))
        if a < (.4 if "grass" in k else 1.5 if "tree" not in k else 7) or ("tree" in k and (o.location.y < -8 or (o.location.x > 6 and o.location.y < 46))) or (o.location.x > 12 and o.location.y > 9 and "grass" not in k):
            bpy.data.objects.remove(o)
        else:
            o.location.z = height(*o.location[:2]) - .03

    seedy = (290, 310, 340, 1257, 2287)                                                   # these kinds' seed heads have no picture and render black
    kinds["grass_medium_01"] = [q for q in kinds["grass_medium_01"] if len(q[0].polygons) not in seedy]
    for o in [o for o in c.objects if "grass_medium" in o.name and len(o.data.polygons) in seedy]:
        bpy.data.objects.remove(o)

    def grow(k, count, where, size=1.0):
        done = 0
        for _ in range(count * 30):
            x, y = rnd.uniform(-190, 190), rnd.uniform(-200, 150)
            if not where(x, y):
                continue
            me, m = rnd.choice(kinds[k])
            q = bpy.data.objects.new(k, me)
            m = m.copy()
            m.translation = (0, 0, 0)
            q.matrix_world = Matrix.Translation((x, y, height(x, y) - .04)) @ Matrix.Rotation(rnd.uniform(0, 6.28), 4, "Z") @ Matrix.Scale(size * rnd.uniform(.8, 1.3), 4) @ m
            c.objects.link(q)
            done += 1
            if done >= count:
                break

    clump = lambda x, y, s, t: noise.noise(Vector((x * s, y * s, 4))) > t                  # noqa: E731
    sight = lambda x, y: y > -52 or abs(x) > 95                                          # noqa: E731  open ground to the south, where the cameras stand
    far = lambda x, y, d: off(x, y)[0] > d and off(x, y)[1] > d + 2                      # noqa: E731
    over = lambda x, y: not (15 < x < 62 and -14 < y < 42)                               # noqa: E731  the look down from the north-east
    for k, n in (("island_tree_01", 430), ("island_tree_02", 430)):
        grow(k, n, lambda x, y: far(x, y, 13) and sight(x, y) and over(x, y) and abs(x) < 185 and y < 145, 1.25)
    grow("shrub_02", 700, lambda x, y: far(x, y, 7) and sight(x, y) and over(x, y) and clump(x, y, .06, -.1) and max(off(x, y)) < 130, 1.1)
    grow("fern_02", 700, lambda x, y: far(x, y, 3) and max(off(x, y)) < 90 and sight(x, y) and clump(x, y, .1, .0), 1.1)
    near = lambda x, y: far(x, y, .3) and off(x, y)[0] < 26 and clump(x, y, .16, -.12)   # noqa: E731
    grow("grass_medium_01", 9000, near, 1.5)
    grow("grass_medium_01", 5000, lambda x, y: -66 < y < -49 and abs(x + 40) < 34 and clump(x, y, .2, -.2), 1.3)
    grow("grass_medium_01", 26000, lambda x, y: -112 < y < -49 and abs(x) < 62 and clump(x, y, .12, -.05), 1.6)
    grow("fern_02", 160, lambda x, y: -100 < y < -50 and abs(x) < 60 and clump(x, y, .1, .15), 1.0)


def people(blend):
    with bpy.data.libraries.load(blend) as (a, b):
        b.collections = [n for n in a.collections if n.startswith("P_")]
    col = {c.name: c for c in b.collections}
    # beside the front leg, at the ramp, under the engine, in front of the building
    for who, x, y, turn in (("P_man", -23.0, -36.8, 60), ("P_woman", -21.8, -37.5, -120), ("P_small", 34.6, -34.4, 80), ("P_tall", 36.0, -34.9, -100), ("P_woman", 2.5, -14.2, 30), ("P_tall", 3.6, -14.0, 200),
                            ("P_tall", -34.5, -35.5, 150), ("P_small", 7.5, -39.0, 200)):
        e = bpy.data.objects.new(who, None)
        e.instance_type, e.instance_collection = "COLLECTION", col[who]
        e.matrix_world = S.T(x, y, .0) @ S.R(0, 0, turn)
        bpy.context.scene.collection.objects.link(e)


def lamps():
    for p, w, size, col in (((0, 60.4, 7.8), 420, (5, 5), (1, .78, .55)), ((0, 9.0, 9.95), 260, (4.5, 5), (1, .82, .6)), ((0, 6.0, 9.6), 60, (3, .6), (.5, .8, 1))):
        l = bpy.data.lights.new("L", "AREA")
        l.shape, l.size, l.size_y, l.energy, l.color = "RECTANGLE", *size, w, col
        o = bpy.data.objects.new("L", l)
        o.matrix_world = AT @ S.T(*p)
        o.visible_camera = False
        bpy.context.scene.collection.objects.link(o)


def build(tex, base, folk, src, out):
    bpy.ops.wm.open_mainfile(filepath=base)
    before = set(bpy.data.materials)
    S.ship(AT)
    keep = {m.name for m in before}
    mine = [m for m in bpy.data.materials if m.name not in keep]
    # the imperial material maker does every material of the file: hide the others from it
    names = {}
    for i, m in enumerate(before):
        names[m] = m.name
        m.name = f"FLAME_{i}"
    S.sheets(tex)
    for m, n in names.items():
        m.name = n
    S.glass(tex)
    print("ship materials", len(mine), flush=True)
    pad(src)
    h = ground()
    plants(h)
    people(folk)
    lamps()
    s = bpy.data.objects["Sun"]
    s.rotation_euler = Vector((-.62, -.70, .62)).to_track_quat("Z", "Y").to_euler()
    s.data.energy, s.data.angle = 5.6, .012
    bpy.ops.wm.save_as_mainfile(filepath=out)


def shots(blend, out, width, samples, views):
    bpy.ops.wm.open_mainfile(filepath=blend)
    sc = bpy.context.scene
    r, c = sc.render, sc.cycles
    r.engine = "CYCLES"
    c.device, c.samples, c.use_denoising, c.denoiser = "CPU", samples, True, "OPENIMAGEDENOISE"
    c.use_adaptive_sampling, c.adaptive_threshold = True, .04
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transparent_max_bounces = 5, 2, 2, 12
    c.sample_clamp_indirect = 4
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = .35
    r.image_settings.file_format, r.image_settings.quality = "JPEG", 93
    r.use_persistent_data = True
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    cam.data.clip_end = 2000
    for v in views:
        p, q, fov = VIEWS[v]
        cam.location = p
        cam.rotation_euler = (Vector(p) - Vector(q)).to_track_quat("Z", "Y").to_euler()
        cam.data.angle = math.radians(fov)
        r.resolution_x, r.resolution_y = width, width * (7 if v == "side" else 9) // 16
        r.filepath = f"{out}/{v}.jpg"
        bpy.ops.render.render(write_still=True)
        print("SHOT", v, flush=True)


if __name__ == "__main__":
    if ARGS[4] == "build":
        build(*ARGS[:4], ARGS[5])
    else:
        shots(ARGS[5], ARGS[6], int(ARGS[7]), int(ARGS[8]), ARGS[9:])
