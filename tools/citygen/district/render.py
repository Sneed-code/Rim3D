"""Renders a district placement (district_cli output) with real materials, for previews and concept comparisons.

    python3 render.py --place placement.json --highway hw.json --view market --out out.exr [--samples 96] [--width 1672]

Only reads what the rules decided: this file places nothing itself. Needs the piece library (see README.md).
"""
import argparse
import glob
import json
import math
import os
import random
import sys
import time

import bpy
import mathutils

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import kit  # noqa: E402
import materials  # noqa: E402
import signs  # noqa: E402

LIB = os.environ.get("RIM3D_PIECES", "/work/lib")
MARKET = ((2750.0, 3700.0), -30.0)  # the night market plot: views are given along its lane

# (forward along the lane, right of its middle, height) of eye and target, field of view, mood
VIEWS = {
    "market": ((30.6, .7, 1.62), (90, .25, 6.6), 64, "night"),
    "market_side": ((8, -2.4, 1.6), (22, 4.2, 2.3), 58, "night"),
    "bridge": ((119, -6.5, 1.65), (165, -1.5, 13.0), 82, "dusk"),
    "street": ((29.5, 38.0, 1.65), (-8, 112, 7.5), 68, "dusk"),
    "roof": ((-95, 45, 44), (120, 0, 45), 62, "dusk"),
}
MOODS = {
    "night": dict(hdri="overcast_soil_puresky", sky=.028, tint=(.3, .5, 1.0), gamma=2.0, night=1.0, wet=.62, sun=None, haze=(.055, .05, .055)),
    "dusk": dict(hdri="overcast_soil_puresky", sky=.5, tint=(.33, .45, .86), gamma=2.5, night=.95, wet=.62, sun=None, haze=(.07, .1, .17)),
    "day": dict(hdri="kloofendal_overcast_puresky", sky=1.0, tint=(1, 1, 1), night=0, wet=.5, sun=None, haze=(.5, .52, .54)),
    "sun": dict(hdri="kloofendal_48d_partly_cloudy_puresky", sky=1.5, tint=(1, 1, 1), night=0, wet=.1, sun=None, haze=(.5, .56, .62)),
}


def local(f, r, z=0.0):
    (cx, cy), yaw = MARKET
    a = math.radians(yaw)
    ahead, right = (math.sin(a), -math.cos(a)), (-math.cos(a), -math.sin(a))
    return cx + ahead[0] * f + right[0] * r, cy + ahead[1] * f + right[1] * r, z


def commons_view(d, name, eye, at):
    """Eye and target given as (ahead, towards the inner side, height) on the ringway commons."""
    c = next(q for q in d["commons"] if q["ringway"])
    a = math.radians(c["yaw"])

    def world(p):
        x, y = p[0], c["inner"] * p[1]
        return c["x"] + x * math.cos(a) - y * math.sin(a), c["y"] + x * math.sin(a) + y * math.cos(a), p[2]
    return world(eye), world(at)


# The same in the slave market's own metres: right from its front left corner, in from the street, up.
YARD_VIEWS = {
    "slave_gate": ((9.5, -7.6, 1.62), (18.5, 6, 5.0), 72, "dusk"),
    "slave_market": ((15.6, 6.4, 1.62), (17.6, 23, 4.4), 78, "dusk"),
    "slave_cells": ((20.5, 17.0, 1.62), (6.0, 9.0, 2.6), 70, "dusk"),
}


def yard_view(d, eye, at):
    q = d["slaveMarket"]
    a = math.radians(q["yaw"])
    world = lambda p: (q["x"] + p[0] * math.cos(a) - p[1] * math.sin(a), q["y"] + p[0] * math.sin(a) + p[1] * math.cos(a), p[2])
    return world(eye), world(at)


# (eye, target, field of view, mood) on the ringway commons; "commons" is the concept's own camera.
COMMONS_VIEWS = {
    "commons": ((0, 0, 1.62), (60, 1.0, 6.9), 62, "dusk"),
}
PLANTS = os.environ.get("RIM3D_PLANTS", "/mnt/user-data/uploads/Rim3D_Codex/PlantLibrary")


def plant(name):
    """A model of the jungle plant library (the game's own plants), detail level 0 or 1."""
    path = next((p for p in (os.path.join(PLANTS, "meshes", "%s_LOD%d.glb" % (name, k)) for k in (0, 1)) if os.path.exists(p)), None)
    if not path:
        return None
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    ob = next(o for o in new if o.type == "MESH")
    ob.parent = None
    ob.data.transform(ob.matrix_basis)
    for i, m in enumerate(ob.data.materials):
        ob.data.materials[i] = materials.plant(m.name.split(".")[0], os.path.join(PLANTS, "textures"))
    for c in list(ob.users_collection):
        c.objects.unlink(ob)
    for o in new:
        if o is not ob:
            bpy.data.objects.remove(o)
    return ob


BORROWED = os.environ.get("RIM3D_BORROWED", "")   # the game's own files of the pieces lent to the city (export_borrowed.py), when there is no blend library
LENT = (BORROWED, os.path.join(os.path.dirname(BORROWED.rstrip("/")), "kit"))  # and the exported kit beside them, for what can't be built here (RD_)


def borrowed(name):
    """A lent piece as the game loads it: slots with a material of ours get that, the others keep their pictures."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=next(p for p in (os.path.join(f, name + "_LOD0.glb") for f in LENT) if os.path.exists(p)))
    new = [o for o in bpy.data.objects if o not in before]
    ob = next(o for o in new if o.type == "MESH")
    ob.data.transform(ob.matrix_world)
    ob.parent = None
    ob.matrix_basis.identity()
    for i, m in enumerate(ob.data.materials):
        ob.data.materials[i] = materials.lent(m.name.split(".")[0], BORROWED) if m else m
    if ob.data.color_attributes:
        ob.data.color_attributes[0].name = "Col"
    else:
        ob.data.color_attributes.new("Col", "BYTE_COLOR", "CORNER").data.foreach_set("color", [1.0] * 4 * len(ob.data.loops))
    for c in list(ob.users_collection):
        c.objects.unlink(ob)
    for o in new:
        if o is not ob:
            bpy.data.objects.remove(o)
    return ob


def index_library():
    where = {}
    for d in ("blend", "ph", "people", "signs"):
        for p in glob.glob(os.path.join(LIB, d, "*.blend")):
            with bpy.data.libraries.load(p) as (src, _):
                for n in src.objects:
                    where.setdefault(n, (p, n))
                stem = os.path.splitext(os.path.basename(p))[0]
                if len(src.objects) == 1:
                    where[stem] = (p, src.objects[0])
    return where


class Library:
    def __init__(self):
        self.where = index_library()
        self.dx = kit.all_pieces()
        self.cache, self.missing = {}, set()

    def get(self, name):
        if name in self.cache:
            return self.cache[name]
        base, _, finish = name.partition("@")
        ob = None
        if base.startswith("SM_"):
            ob = plant(base)
            if not ob:
                self.missing.add(base)
        elif base in self.dx:
            ob = self.dx[base]().build(name)
        elif base in self.where:
            path, real = self.where[base]
            with bpy.data.libraries.load(path) as (src, dst):
                dst.objects = [real]
            ob = dst.objects[0]
            ob.data = ob.data.copy() if finish else ob.data
            ob.parent = None
            if base.startswith("P_"):
                for i, m in enumerate(ob.data.materials):
                    ob.data.materials[i] = bpy.data.materials.get(m.name.split(".")[0], m)
        elif BORROWED and any(os.path.exists(os.path.join(f, base + "_LOD0.glb")) for f in LENT):
            ob = borrowed(base)
        else:
            self.missing.add(base)
        if ob and finish:
            for i, m in enumerate(ob.data.materials):
                if m and m.name.split(".")[0] == "FINISH":
                    ob.data.materials[i] = bpy.data.materials["FINISH@" + finish]
                elif m and m.name.startswith(("SR_Render", "LENT_SR_Render")):
                    ob.data.materials[i] = bpy.data.materials["FINISH@" + finish]
                elif m and m.name.startswith("SR_Glass"):
                    ob.data.materials[i] = bpy.data.materials["LITPANE"]
        self.cache[name] = ob
        return ob


def instancer():
    """One node group for every piece: points in, instances out, with the per-instance numbers the materials read."""
    g = bpy.data.node_groups.new("Instances", "GeometryNodeTree")
    g.interface.new_socket("Geometry", in_out="INPUT", socket_type="NodeSocketGeometry")
    g.interface.new_socket("Piece", in_out="INPUT", socket_type="NodeSocketObject")
    g.interface.new_socket("Geometry", in_out="OUTPUT", socket_type="NodeSocketGeometry")
    i, o = g.nodes.new("NodeGroupInput"), g.nodes.new("NodeGroupOutput")
    inst, info = g.nodes.new("GeometryNodeInstanceOnPoints"), g.nodes.new("GeometryNodeObjectInfo")
    rot, scl = g.nodes.new("GeometryNodeInputNamedAttribute"), g.nodes.new("GeometryNodeInputNamedAttribute")
    for n, name in ((rot, "rot"), (scl, "scl")):
        n.data_type = "FLOAT_VECTOR"
        n.inputs["Name"].default_value = name
    e2r = g.nodes.new("FunctionNodeEulerToRotation")
    info.inputs["As Instance"].default_value = True
    l = g.links.new
    l(i.outputs[0], inst.inputs["Points"])
    l(i.outputs[1], info.inputs[0])
    l(info.outputs["Geometry"], inst.inputs["Instance"])
    l(rot.outputs[0], e2r.inputs[0])
    l(e2r.outputs[0], inst.inputs["Rotation"])
    l(scl.outputs[0], inst.inputs["Scale"])
    l(inst.outputs[0], o.inputs[0])
    return g


def place(name, rows, piece, group, origin, scene, store):
    if piece.name not in store.objects:
        store.objects.link(piece)
    piece.location = (0, 0, 0)
    piece.rotation_euler = (0, 0, 0)
    piece.scale = (1, 1, 1)
    me = bpy.data.meshes.new("pts_" + name)
    me.from_pydata([(r[0] - origin[0], r[1] - origin[1], r[2]) for r in rows], [], [])
    rad = math.radians
    for key, kind, vals in (("rot", "FLOAT_VECTOR", [v for r in rows for v in (rad(r[5]), rad(r[4]), rad(r[3]))]),
                            ("scl", "FLOAT_VECTOR", [v for r in rows for v in (r[6], r[7], r[8])]),
                            ("yaw", "FLOAT", [rad(r[3]) for r in rows]), ("seed", "FLOAT", [r[9] for r in rows]),
                            ("style", "FLOAT", [r[10] for r in rows]), ("tone", "FLOAT", [int(r[9] * 9973) % 7 for r in rows]),
                            ("dye2", "FLOAT", [int(r[9] * 7919) % 6 for r in rows]), ("lit", "FLOAT", [r[11] for r in rows]),
                            ("shade", "FLOAT", [1 + (r[12] if len(r) > 13 else r[9] * 7.31 % 1) for r in rows]),  # 0 is what has none: a street
                            ("wear", "FLOAT", [1 + max(0, r[13]) if len(r) > 13 else 0 for r in rows])):
        me.attributes.new(key, kind, "POINT").data.foreach_set("vector" if kind == "FLOAT_VECTOR" else "value", vals)
    ob = bpy.data.objects.new("i_" + name, me)
    scene.collection.objects.link(ob)
    mod = ob.modifiers.new("i", "NODES")
    mod.node_group = group
    getattr(mod.properties.inputs, next(s.identifier for s in group.interface.items_tree if s.name == "Piece")).value = piece


def highway_rows(path, closed=(), rebuilt=()):
    """The highways module's pieces, without closed ramps and without the piers a commons has its own kind for."""
    out = {}
    if not path:
        return out
    d = json.load(open(path))
    for p in d["pieces"]:
        mesh = p["meshId"]
        if p["routeId"] in closed:
            continue
        if mesh in ("TC_Bent", "TC_Crosshead", "CT_X_Pier", "HW_PortalStraddle") and any(math.hypot(p["x"] - q[0], p["y"] - q[1]) < 5.5 for q in rebuilt):
            continue
        sx, sy, sz = 1.0, p["scaleY"], p["scaleZ"]
        if mesh in ("RD_S_Barrier_Jersey", "MsConcreteBarrier"):
            mesh, sx = "DX_Barrier", p["lengthM"]
        elif mesh.startswith("HW_") and mesh != "HW_NoiseWallPanel":
            sx, sy, sz = p["lengthM"], p["widthM"], p["heightM"]
        elif mesh == "HW_NoiseWallPanel":
            sx = p["lengthM"] / 4.0
        out.setdefault(mesh, []).append([p["x"], p["y"], p["z"] - p.get("groundZ", 0.0), p["yawDeg"], p["pitchDeg"], p["rollDeg"], sx, sy, sz,
                                         (p["index"] * .377) % 1, 0, 1])
    return out


def traffic(path, rows, closed=()):
    """Head and tail lights on the raised road."""
    r = random.Random(4)
    for p in json.load(open(path))["pieces"]:
        if p["meshId"] not in ("CT_X_Deck", "CT_X_Ramp") or p["routeId"] in closed:
            continue
        a = math.radians(p["yawDeg"])
        side = r.choice((-1, 1))
        off = side * r.uniform(2.2, 6.4) * p["widthM"] / 18
        x, y = p["x"] - math.sin(a) * off, p["y"] + math.cos(a) * off
        if p["meshId"] == "CT_X_Deck":  # the traffic reads as streaks of light
            rows.setdefault("DX_LightTrail", []).append([p["x"], p["y"], p["z"] - p.get("groundZ", 0.0), p["yawDeg"], 0, 0, p.get("lengthM", 8.0) / 8.0, 1, 1, r.random(), 0, 1])
        if r.random() > .62:
            continue
        rows.setdefault("TR_Car", []).append([x, y, p["z"] - p.get("groundZ", 0.0) + .02, p["yawDeg"] + (0 if side < 0 else 180), 0, 0, 1, 1, 1, r.random(), r.randrange(5), 1])


def ribbons(d, origin, scene):
    def flat(name, pts, z, mat):
        me = bpy.data.meshes.new(name)
        me.from_pydata([(x - origin[0], y - origin[1], z) for x, y in pts], [], [tuple(range(len(pts)))])
        me.materials.append(bpy.data.materials[mat])
        ob = bpy.data.objects.new(name, me)
        scene.collection.objects.link(ob)
    s = 3500
    names = {"paving": "LANE", "commons": "LANE"}
    flat("ground", [(origin[0] - s, origin[1] - s), (origin[0] + s, origin[1] - s), (origin[0] + s, origin[1] + s), (origin[0] - s, origin[1] + s)], -.02, d.get("base", "YARD"))
    for w in d.get("water", []):
        flat("water", w, -.012, "WATER")
    for r in d["ribbons"]:
        for k, (a, b) in enumerate(zip(r["points"], r["points"][1:])):
            dx, dy = b[0] - a[0], b[1] - a[1]
            l = math.hypot(dx, dy) or 1
            nx, ny = -dy / l * r["width"] / 2, dx / l * r["width"] / 2
            ex, ey = dx / l * r["width"] / 2, dy / l * r["width"] / 2
            if r["material"] in names or r["material"] == "WATER":
                ex = ey = 0
            flat("road", [(a[0] - ex - nx, a[1] - ey - ny), (b[0] + ex - nx, b[1] + ey - ny), (b[0] + ex + nx, b[1] + ey + ny), (a[0] - ex + nx, a[1] - ey + ny)],
                 .001 + .00012 * r["order"] + (.0012 * (k % 4) if len(r["points"]) > 2 else 0) + (.03 if r["material"] in names else 0), names.get(r["material"], r["material"] if r["material"] in bpy.data.materials else "ASPHALT"))


def cables(d, origin, scene):
    cu = bpy.data.curves.new("cables", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = 1.0
    cu.bevel_resolution = 1
    for ax, ay, az, bx, by, bz, sag, r in d.get("cables", []):
        s = cu.splines.new("POLY")
        n = 14
        s.points.add(n - 1)
        for i in range(n):
            t = i / (n - 1)
            s.points[i].co = (ax + (bx - ax) * t - origin[0], ay + (by - ay) * t - origin[1], az + (bz - az) * t - 4 * sag * t * (1 - t), 1)
            s.points[i].radius = r
    cu.materials.append(bpy.data.materials["CABLE"])
    scene.collection.objects.link(bpy.data.objects.new("cables", cu))


def kelvin(k):
    return {True: (1, .64, .35), False: (1, .69, .43)}[k < 2300] if k < 2600 else (1, .68, .4) if k < 3000 else (1, .8, .59) if k < 3500 else (.85, .93, 1)


def lights(d, origin, scene, eye, reach, night):
    cache = {}
    n = 0
    for x, y, z, k, w, kind in d.get("lights", []):
        if math.hypot(x - eye[0], y - eye[1]) > reach:
            continue
        key = (kind, k)
        if key not in cache:
            la = bpy.data.lights.new("%s%d" % (kind, k), "POINT")
            la.energy = w * (1 if kind == "indoor" else night) * {"lantern": 4.2, "bulb": 2.4, "lamp": 2.6, "under": 3.6, "fire": 4.0}.get(kind, 4.4)  # a thousand add up: more washes all pale
            la.color = kelvin(k)
            la.shadow_soft_size = .3 if kind == "lamp" else .16 if kind == "lantern" else .05
            if kind == "tube":
                la.shadow_soft_size = .25
            cache[key] = la
        ob = bpy.data.objects.new("l", cache[key])
        ob.location = (x - origin[0], y - origin[1], z)
        ob.visible_camera = False
        ob.visible_glossy = kind in ("lamp", "lantern", "bulb", "under", "fire")  # their golden streaks on the wet stones
        scene.collection.objects.link(ob)
        n += 1
    return n


def people_rows(d, lib, eye):
    """Turns "somebody browses here" into one of the posed bodies for that action."""
    names = sorted(n for n in lib.where if n.startswith("P_"))
    alias = {"browse": ["browse", "stand"], "vendor": ["vendor", "stand"], "cook": ["cook", "vendor"], "lean": ["lean", "stand"], "chat": ["chat", "stand"], "stand": ["stand"],
             "walk": ["walk"], "sit": ["sit"], "captive": ["stand"], "dealer": ["vendor", "stand"], "warden": ["guard", "stand"]}
    out, turn = {}, {}
    for x, y, z, yaw, action, seed in d.get("people", []):
        if math.hypot(x - eye[0], y - eye[1]) < 6.5 and abs(z - eye[2]) < 2.5:
            continue  # nobody stands in front of the lens
        for a in alias.get(action, [action]):
            pool = [n for n in names if n.startswith("P_%s_" % a)]
            if pool:
                r = random.Random(seed)
                s = r.uniform(.94, 1.05)
                who = r.choice(pool)
                if a in ("fight", "second"):  # few and seen together: never the same person twice
                    who = pool[turn.get(a, 0) * 2 % len(pool)]
                    turn[a] = turn.get(a, 0) + 1
                out.setdefault(who, []).append([x, y, z, yaw, 0, 0, s, s, s, r.random(), r.randrange(10), 1])
                break
    return out


# The stands' cheap figures and the full bodies they were made from (venue_crowd.py: fans), for the seats next to the lens. The game does the same
# with its own pawns (ArenaShowSubsystem.cpp).
SEATED = ["P_sit_F10", "P_clapsit_F07", "P_cheersit_F00", "P_sit_F12", "P_clapsit_F09", "P_cheersit_F02", "P_sit_M11", "P_clapsit_M06", "P_cheersit_F04", "P_sit_M13", "P_clapsit_M08", "P_cheersit_M01"]


def seat_people(rows, lib, eye, reach=11.0):
    for i, full in enumerate(SEATED):
        near = [r for r in rows.get("VN_Fan%d" % i, []) if math.dist(r[:3], eye) < reach]
        if near and full in lib.where:
            rows["VN_Fan%d" % i] = [r for r in rows["VN_Fan%d" % i] if r not in near]
            deal = random.Random(i)  # their own dyes and skin: the cheap figure's colours are in its corners, not in these numbers
            rows[full] = rows.get(full, []) + [r[:9] + [deal.random(), deal.randrange(10), 1] for r in near]


def world(mood, scene):
    w = scene.world = bpy.data.worlds.new("w")
    w.use_nodes = True
    t = w.node_tree
    bg = t.nodes["Background"]
    path = glob.glob(os.path.join(materials.SCANS, "hdri", mood["hdri"].rsplit("_2k", 1)[0] + "*"))
    img = t.nodes.new("ShaderNodeTexEnvironment")
    img.image = bpy.data.images.load(path[0])
    mix = t.nodes.new("ShaderNodeMix")
    mix.data_type = "RGBA"
    mix.blend_type = "MULTIPLY"
    mix.inputs[0].default_value = 1
    mix.inputs[7].default_value = (*mood["tint"], 1)
    gam = t.nodes.new("ShaderNodeGamma")  # above 1 the clouds stand out more
    gam.inputs[1].default_value = mood.get("gamma", 1)
    t.links.new(img.outputs[0], gam.inputs[0])
    t.links.new(gam.outputs[0], mix.inputs[6])
    t.links.new(mix.outputs[2], bg.inputs[0])
    bg.inputs[1].default_value = mood["sky"]
    if "rot" in mood:
        m, c = t.nodes.new("ShaderNodeMapping"), t.nodes.new("ShaderNodeTexCoord")
        m.inputs["Rotation"].default_value[2] = math.radians(mood["rot"])
        t.links.new(c.outputs["Generated"], m.inputs[0])
        t.links.new(m.outputs[0], img.inputs[0])


def camera_and_engine(scene, eye, at, fov, samples, width, height):
    cam = bpy.data.cameras.new("cam")
    cam.angle = math.radians(fov)
    cam.clip_end = 6000
    co = bpy.data.objects.new("cam", cam)
    co.location = eye
    co.rotation_euler = mathutils.Vector(tuple(q - p for p, q in zip(eye, at))).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(co)
    scene.camera = co
    scene.render.engine = "CYCLES"
    c = scene.cycles
    c.device = "CPU"
    c.samples = samples
    c.use_adaptive_sampling = True
    c.adaptive_threshold = .05
    c.use_denoising = True
    c.denoiser = "OPENIMAGEDENOISE"
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.transparent_max_bounces = 5, 2, 3, 32
    c.sample_clamp_indirect = 6
    c.caustics_reflective = c.caustics_refractive = False
    scene.render.use_persistent_data = False
    scene.render.resolution_x, scene.render.resolution_y = width, height
    vl = scene.view_layers[0]
    vl.use_pass_z = True
    scene.render.image_settings.media_type = "MULTI_LAYER_IMAGE"
    scene.render.image_settings.file_format = "OPEN_EXR_MULTILAYER"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--place", required=True)
    ap.add_argument("--highway")
    ap.add_argument("--signs", help="simrun --shopfronts output for the district's frontages")
    ap.add_argument("--bakes", help="glob of tools/signs/bake.py output folders")
    ap.add_argument("--bodies", help="folder with CreatorFemale/ and CreatorMale/ (skin, hair, garment textures)")
    ap.add_argument("--view", default="market")
    ap.add_argument("--eye", help="forward,right,height along the market lane")
    ap.add_argument("--world", action="store_true", help="--eye and --at are world x,y,z")
    ap.add_argument("--at")
    ap.add_argument("--fov", type=float)
    ap.add_argument("--mood")
    ap.add_argument("--out", required=True)
    ap.add_argument("--samples", type=int, default=64)
    ap.add_argument("--width", type=int, default=1672)
    ap.add_argument("--height", type=int, default=941)
    ap.add_argument("--border", help="x0,y0,x1,y1 from 0 to 1, from the top left: only this part, for quick trials")
    ap.add_argument("--reach", type=float, default=320.0)
    ap.add_argument("--save")
    a = ap.parse_args([x for x in sys.argv[1:] if x != "--"])
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    d = json.load(open(a.place))
    view = VIEWS.get(a.view) or ((0, 0, 1.6), (40, 0, 3), 60, "night")
    eye, at, fov, mood = view
    vec = lambda s: tuple(float(v) for v in s.split(","))
    frame = (lambda *p: p) if a.world else local
    if a.view in YARD_VIEWS:
        eye, at, fov, mood = YARD_VIEWS[a.view]
        eye, at = yard_view(d, vec(a.eye) if a.eye else eye, vec(a.at) if a.at else at)
    elif a.view in COMMONS_VIEWS:
        eye, at, fov, mood = COMMONS_VIEWS[a.view]
        eye, at = commons_view(d, a.view, vec(a.eye) if a.eye else eye, vec(a.at) if a.at else at)
    else:
        eye = frame(*(vec(a.eye) if a.eye else eye))
        at = frame(*(vec(a.at) if a.at else at))
    fov, mood = a.fov or fov, MOODS[a.mood or mood]
    origin = (d["focus"][0], d["focus"][1])
    materials.build_all(mood["night"], mood["wet"])
    if a.bodies:
        materials.people(a.bodies)
    lib = Library()
    store = bpy.data.collections.new("pieces")  # never linked to the scene: sources stay hidden
    group = instancer()
    rows = dict(d["pieces"])
    for src in (highway_rows(a.highway, d.get("closedRoutes", ()), d["pieces"].get("DX_RingPier", ())), people_rows(d, lib, eye)):
        for k, v in src.items():
            rows.setdefault(k, [])
            rows[k] = rows[k] + v
    seat_people(rows, lib, eye)
    if a.highway:
        traffic(a.highway, rows, d.get("closedRoutes", ()))
    look = mathutils.Vector((at[0] - eye[0], at[1] - eye[1])).normalized()
    count = 0
    for name, rr in sorted(rows.items()):
        keep = []
        far = name.startswith(("DX_Tower", "DX_House", "DX_Slab", "DX_Mist", "CC_Far", "ST_Far"))
        for r in rr:
            dx, dy = r[0] - eye[0], r[1] - eye[1]
            dist = math.hypot(dx, dy)
            ahead = dx * look.x + dy * look.y
            if far or name.startswith(("CT_X", "TC_", "HW_")) or (dist < a.reach and (ahead > -25 or dist < 30)):
                keep.append(r)
        if not keep:
            continue
        piece = lib.get(name)
        if not piece:
            continue
        place(name, keep, piece, group, origin, scene, store)
        count += len(keep)
    ribbons(d, origin, scene)
    cables(d, origin, scene)
    nl = lights(d, origin, scene, eye, 150, mood["night"])
    if a.signs:
        signs.hang(a.signs, a.bakes, origin, scene, eye, 170, mood["night"])
    world(mood, scene)
    here = lambda p: (p[0] - origin[0], p[1] - origin[1], p[2])
    camera_and_engine(scene, here(eye), here(at), fov, a.samples, a.width, a.height)
    if a.border:
        x0, y0, x1, y1 = (float(v) for v in a.border.split(","))
        r = scene.render
        r.use_border = r.use_crop_to_border = True
        r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = x0, x1, 1 - y1, 1 - y0
    scene.render.filepath = a.out
    print("scene: %d pieces, %d lights, missing %s, %.0f s" % (count, nl, sorted(lib.missing), time.time() - t0), flush=True)
    if a.save:
        bpy.ops.wm.save_as_mainfile(filepath=a.save)
    bpy.ops.render.render(write_still=True)
    print("rendered in %.0f s" % (time.time() - t0), flush=True)


if __name__ == "__main__":
    main()
