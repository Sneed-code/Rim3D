"""Oil works: quick looks at single pieces and previews of a whole works (Blender / bpy; previews only).

    python3 -I tools/oil/look.py <textures> <sources> sheet <out.jpg> <width> <samples> <piece> <az> <el> <dist> <aim z> [...]
    python3 -I tools/oil/look.py <textures> <sources> scene <out folder> <width> <samples> <view> [...]
"""
import math
import os
import random
import sys

import bpy

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import kit  # noqa: E402
import pipes  # noqa: E402,F401
import machines  # noqa: E402
import refinery  # noqa: E402,F401
from mathutils import Matrix, Vector, noise  # noqa: E402

rflib = kit.rflib


def new(name, col=None):
    c = bpy.data.collections.new(name)
    (col or bpy.context.scene.collection).children.link(c)
    return c


def setup(tex, src, width, height, samples, sun=(48, 0, -40), strength=5.5, exposure=-.25):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    rflib.TEX = tex
    sc = bpy.context.scene
    sc.render.engine = "CYCLES"
    c = sc.cycles
    c.device, c.samples, c.use_denoising, c.denoiser = "CPU", samples, True, "OPENIMAGEDENOISE"
    c.use_adaptive_sampling, c.adaptive_threshold = True, 0.03
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transmission_bounces = 6, 3, 3, 4
    c.caustics_reflective = c.caustics_refractive = False
    c.sample_clamp_indirect = 4
    sc.render.resolution_x, sc.render.resolution_y = width, height
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - Medium High Contrast"
    sc.view_settings.exposure = exposure
    sc.render.image_settings.file_format = "JPEG"
    sc.render.image_settings.quality = 92
    sc.render.use_persistent_data = True
    w = sc.world = bpy.data.worlds.new("Sky")
    w.use_nodes = True
    nt = w.node_tree
    e = nt.nodes.new("ShaderNodeTexEnvironment")
    e.image = bpy.data.images.load(f"{src}/hdr/citrus_orchard_road_puresky.hdr")
    nt.links.new(e.outputs[0], nt.nodes["Background"].inputs[0])
    nt.nodes["Background"].inputs[1].default_value = .9
    s = bpy.data.lights.new("Sun", "SUN")
    s.energy, s.angle, s.color = strength, math.radians(.9), (1, .88, .72)
    o = bpy.data.objects.new("Sun", s)
    o.rotation_euler = [math.radians(v) for v in sun]
    sc.collection.objects.link(o)
    cam = bpy.data.objects.new("Cam", bpy.data.cameras.new("Cam"))
    sc.collection.objects.link(cam)
    sc.camera = cam
    return sc, cam


def aim(cam, at, to, lens):
    cam.location = at
    cam.rotation_euler = (Vector(to) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    cam.data.lens = lens
    cam.data.clip_start = .03


LIB = {}


def lib(name):
    if name not in LIB:
        hid = bpy.data.collections.get("Lib") or bpy.data.collections.new("Lib")
        p = kit.PIECES[name][0]()
        LIB[name] = (p, p.build(hid))
    return LIB[name]


def place(name, x, y, yaw=0.0, z=0.0, coll=None, pose=None, skip=()):
    """yaw in degrees; pose: part -> extra matrix about its pivot."""
    p, obs = lib(name)
    M = Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(yaw), 4, "Z")
    for key, ob in obs.items():
        if key in skip:
            continue
        q = bpy.data.objects.new(f"{name}.{key}", ob.data)
        q.matrix_world = M @ Matrix.Translation(p.objs[key].pivot) @ ((pose or {}).get(key) or Matrix.Identity(4))
        (coll or bpy.context.scene.collection).objects.link(q)


def jack_pose(phase):
    """Where the pump jack's parts stand at a crank angle (radians): the same four bars UOilSubsystem works out."""
    J = machines.JACK
    py, pz = J["pivot"][1], J["pivot"][2]
    sy, sz = J["shaft"][1], J["shaft"][2]
    L = machines.jack_pitman()
    wy, wz = sy - J["crank"] * math.sin(phase), sz + J["crank"] * math.cos(phase)
    ty0, tz0 = J["tail"], -.24
    best = min((abs(math.hypot(py + ty0 * math.cos(b) - tz0 * math.sin(b) - wy, pz + ty0 * math.sin(b) + tz0 * math.cos(b) - wz) - L), b)
               for b in (-.45 + .9 * i / 900 for i in range(901)))
    b = best[1]                                             # beam's turn about X
    ey, ez = py + ty0 * math.cos(b) - tz0 * math.sin(b), pz + ty0 * math.sin(b) + tz0 * math.cos(b)
    lean = math.atan2(wy - ey, ez - wz)
    head = J["reach"] * -b                                  # the head falls when the tail rises
    carrier = 2.35 + head
    return {"Beam": Matrix.Rotation(b, 4, "X"), "Crank": Matrix.Rotation(phase, 4, "X"),
            "Pitman": Matrix.Translation((0, ey - (py + ty0), ez - (pz + tz0))) @ Matrix.Rotation(lean, 4, "X"),
            "Rod": Matrix.Translation((0, 0, head)),
            "Cable": Matrix.Translation((0, 0, carrier)) @ Matrix.Diagonal((1, 1, max(.05, pz - carrier), 1))}, b, best[0]


def rest_pose(rest, part):
    """How the jack stands in a plan and while it is off: a little into its stroke."""
    return rest @ jack_pose(1.0)[0][part]


def sheet(sc, cam, out, items):
    """One row of pictures: every item is (piece, azimuth, elevation, distance, height aimed at)."""
    import tempfile
    d = tempfile.mkdtemp()
    ground = rflib.Piece("G")
    ground.box((0, 0, -.05), (40, 40, .1), "RF_Concrete", 0)
    ground.build()
    stage = new("Stage")
    for i, (name, az, el, dist, z) in enumerate(items):
        for o in list(stage.objects):
            bpy.data.objects.remove(o)
        pose = jack_pose(1.0)[0] if name == "PumpJack" else None
        if name.startswith("OI_P_") and name != "OI_P_Post":
            place(name, 0, 0, coll=stage)
        else:
            place(name, 0, 0, coll=stage, pose=pose)
        a, e = math.radians(az), math.radians(el)
        t = Vector((0, 0, z))
        aim(cam, t + Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e))) * dist, t, 42)
        sc.render.filepath = f"{d}/{i}.jpg"
        bpy.ops.render.render(write_still=True)
    print("SHEET", d, flush=True)


if __name__ == "__main__":
    tex, src, mode, out, width, samples = sys.argv[1:5] + [int(v) for v in sys.argv[5:7]]
    rest = sys.argv[7:]
    if mode == "sheet":
        sc, cam = setup(tex, src, width, int(width * .8), samples)
        sheet(sc, cam, out, [(rest[i], *map(float, rest[i + 1:i + 5])) for i in range(0, len(rest), 5)])
