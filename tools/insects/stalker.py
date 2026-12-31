"""Makes the chitinid stalker (our Spelopede) from a real tarantula: Goliath Birdeater by its author on Sketchfab, CC BY (see
assets/animal_art.json). Its own mesh and leg bones; scaled up, faces -Y in metres, and clips keyed here: legs by the game's
foot solver (gait.py), so walking far off looks as it does close by.

blender -b -P tools/insects/stalker.py -- <hi-fi-spider.glb> <out.glb> <legs.json to add to> [remake]
The solver needs a C++ compiler, so the finished movements are kept in stalker_clips.npz and played from there; "remake" works
them out again and rewrites that file (after a change here or in LegGait.cpp)."""
import json
import math
import os
import sys

import bmesh
import bpy
import mathutils
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import gait  # noqa: E402

SRC, OUT, LEGS = map(os.path.abspath, sys.argv[sys.argv.index("--") + 1:][:3])
SPAN = 2.1  # metres across its legs
FPS = 30
NAME = "Chitinid_Stalker"
V, M = mathutils.Vector, mathutils.Matrix
CLIPS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "stalker_clips.npz")
KEPT = {}


def load():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=SRC)
    bpy.context.scene.render.fps = FPS
    arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    for o in [o for o in bpy.data.objects if o.name.startswith("Icosphere")]:
        bpy.data.objects.remove(o)
    arm.animation_data_clear()
    for a in list(bpy.data.actions):
        bpy.data.actions.remove(a)
    arm.data.pose_position = "REST"
    bpy.context.view_layer.update()
    skins = [o for o in bpy.data.objects if o.type == "MESH"]
    # Out of the file's nest of empties, onto one armature at the origin.
    for o in skins + [arm]:
        m = o.matrix_world.copy()
        o.parent = None
        o.matrix_world = m
    for o in [o for o in bpy.data.objects if o.type == "EMPTY"]:
        bpy.data.objects.remove(o)
    pts = [o.matrix_world @ v.co for o in skins for v in o.data.vertices]
    lo = min(p.z for p in pts)
    k = SPAN / (max(p.x for p in pts) - min(p.x for p in pts))
    fit = M.Translation((0, 0, -lo * k)) @ M.Scale(k, 4)
    for o in skins + [arm]:
        o.data.transform(fit @ o.matrix_world)
        o.matrix_world = M.Identity(4)
    bpy.ops.object.select_all(action="DESELECT")
    for o in skins:
        o.select_set(True)
    bpy.context.view_layer.objects.active = skins[0]
    if len(skins) > 1:
        bpy.ops.object.join()
    skin = skins[0]
    skin.parent = arm
    for mod in skin.modifiers:
        mod.object = arm
    # Plain bone names.
    for b in list(arm.data.bones):
        parts = b.name.split("_")
        while parts and parts[-1].isdigit():
            parts.pop()
        b.name = "_".join(parts).replace(".", "_") + ("Root" if b.parent is None else "")
    drop = [b.name for b in arm.data.bones if "IKTarsus" in b.name]
    bpy.context.view_layer.objects.active = arm
    arm.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    for n in drop:
        arm.data.edit_bones.remove(arm.data.edit_bones[n])
    bpy.ops.object.mode_set(mode="OBJECT")
    for i, m in enumerate(skin.data.materials):
        m.name = NAME + ("_Chitin" if i == 0 else f"_Chitin{i}")
    skin.name = NAME
    if skin.data.has_custom_normals:
        bpy.context.view_layer.objects.active = skin
        bpy.ops.mesh.customdata_custom_splitnormals_clear()
    weld = bmesh.new()
    weld.from_mesh(skin.data)
    bmesh.ops.remove_doubles(weld, verts=weld.verts, dist=0.0004)
    # The hind body is coarse at this size: round it.
    soft = [e for e in weld.edges if all(f.material_index == len(skin.data.materials) - 1 for f in e.link_faces)]
    if len(soft) < 4000:
        bmesh.ops.subdivide_edges(weld, edges=soft, cuts=1, use_grid_fill=True, smooth=1.0)
    weld.to_mesh(skin.data)
    weld.free()
    for p in skin.data.polygons:
        p.use_smooth = True
    return arm, skin


def find_chains(arm, skin):
    groups = {g.index: g.name for g in skin.vertex_groups}
    low = {}
    for v in skin.data.vertices:
        g = max(v.groups, key=lambda x: x.weight, default=None)
        if g is not None and (groups[g.group] not in low or v.co.z < low[groups[g.group]].z):
            low[groups[g.group]] = v.co.copy()
    chains = []
    for leg in ("I", "II", "III", "IV"):
        for side in "LR":
            bones = [f"Leg{leg}_{p}_{side}" for p in ("coxa", "trochanter", "femur", "patella", "tibia", "metatarsus", "tarsus")]
            head = arm.data.bones[bones[-1]].head_local
            hip = arm.data.bones[bones[0]].head_local
            tip = low[bones[-1]]
            away = V((head.x - hip.x, head.y - hip.y)).normalized()
            chains.append({"bones": bones, "tip": [round(V((tip.x - head.x, tip.y - head.y)).dot(away), 4), round(tip.z - head.z, 4)],
                           "foot": [round(c, 4) for c in tip], "hip": [round(c, 4) for c in hip]})
    return chains


def curve(keys, t):
    """Eased between [time, value] keys."""
    if t <= keys[0][0]:
        return keys[0][1]
    for (a, x), (b, y) in zip(keys, keys[1:]):
        if t <= b:
            s = (t - a) / max(b - a, 1e-6)
            return x + (y - x) * s * s * (3 - 2 * s)
    return keys[-1][1]


def turn_bone(arm, name, axis, degrees):
    """Turns a posed bone about an axis of the model's space, at its head."""
    b = arm.pose.bones[name]
    m = b.matrix.copy()
    r = M.Rotation(math.radians(degrees), 4, axis)
    n = (r.to_3x3() @ m.to_3x3()).to_4x4()
    n.translation = m.translation
    b.matrix = n
    bpy.context.view_layer.update()


def new_action(arm, name):
    action = bpy.data.actions.new(name)
    arm.animation_data_create()
    arm.animation_data.action = action
    if arm.animation_data.action_slot is None and hasattr(action, "slots"):
        arm.animation_data.action_slot = action.slots.new("OBJECT", arm.name)
    return action


def store(arm, action):
    action.use_fake_user = True
    track = arm.animation_data.nla_tracks.new()
    track.name = action.name
    track.strips.new(action.name, 0, action)
    arm.animation_data.action = None


def replay(arm):
    """The movements as they were worked out before."""
    data = np.load(CLIPS)
    bones = [arm.pose.bones[str(n)] for n in data["bones"]]
    for name in [str(n) for n in data["clips"]]:
        action = new_action(arm, name)
        for f, pose in enumerate(data[name]):
            for b, v in zip(bones, pose):
                b.rotation_mode = "QUATERNION"
                b.rotation_quaternion = [float(x) for x in v[:4]]
                b.keyframe_insert("rotation_quaternion", frame=f)
                if b.name == "cephalothorax_M" or b.name in LOCS:
                    b.location = [float(x) for x in v[4:]]
                    b.keyframe_insert("location", frame=f)
        store(arm, action)


def record(arm, walker, name, seconds, body, loop=False, speed=0.0, act=None, legs=True, lead=0.0):
    """One clip. `body(t)`: (forward, up, pitch) of the body in metres and degrees; `act(t)` poses more bones after."""
    action = new_action(arm, name)
    vl = bpy.context.view_layer
    frames = round(seconds * FPS)
    walker.reset((0, 0, 0), 0.0)
    travel = 0.0
    for _ in range(round(lead * FPS)):
        travel += speed / FPS
        walker.step(1 / FPS, (travel, 0, 0), 0.0)
    keyed = [b for b in arm.pose.bones]
    KEPT[name] = []
    for f in range(frames + 1):
        t = f / FPS
        for b in arm.pose.bones:
            b.matrix_basis = M.Identity(4)
        if f:
            travel += speed / FPS
            walker.step(1 / FPS, (travel, 0, 0), 0.0, hold=speed == 0.0)
        else:
            walker.step(0.0001, (travel, 0, 0), 0.0)
        ahead, up, pitch = body(t)
        arm.matrix_world = M.Identity(4)
        vl.update()
        root = arm.pose.bones["cephalothorax_M"]
        # The body moves by its own bone, not the object, so the clip plays in place.
        d = walker.drawn.copy()
        d.translation -= V((travel, 0, 0))
        turned = M.Rotation(math.radians(90), 4, "Z")  # the solver walks along +x; the model faces -Y
        d = turned.inverted() @ d
        pivot = root.matrix.translation.copy()
        extra = M.Translation((0, -ahead, up)) @ M.Translation(pivot) @ M.Rotation(math.radians(-pitch), 4, "X") @ M.Translation(-pivot)
        root.matrix = d @ extra @ root.matrix
        vl.update()
        if act:
            act(t)
        if legs:
            hold = walker.drawn
            keep = walker.base
            place = M.Translation((travel, 0, 0)) @ turned
            walker.drawn, walker.base = place, M.Identity(4)
            walker.pose(vl)
            walker.drawn, walker.base = hold, keep
            arm.matrix_world = M.Identity(4)
        for b in keyed:
            b.rotation_mode = "QUATERNION"
            b.keyframe_insert("rotation_quaternion", frame=f)
            if b.name == "cephalothorax_M" or b.name in LOCS:
                b.keyframe_insert("location", frame=f)
        KEPT[name].append([[*b.rotation_quaternion, *b.location] for b in keyed])
    store(arm, action)


LOCS = set()


def main():
    arm, skin = load()
    chains = find_chains(arm, skin)
    data = json.load(open(LEGS)) if os.path.exists(LEGS) else {}
    data[NAME] = chains
    json.dump(data, open(LEGS, "w"), indent=1)
    if os.path.isfile(CLIPS) and "remake" not in sys.argv:
        replay(arm)
    else:
        make_clips(arm, chains)
        np.savez_compressed(CLIPS, bones=[b.name for b in arm.pose.bones], clips=list(KEPT), **{k: np.array(v, np.float16) for k, v in KEPT.items()})
    save(arm, skin)


def make_clips(arm, chains):
    walker = gait.Walker(arm, chains, lambda x, y, z: 0.0)
    still = lambda t: (0.0, 0.0, 0.0)

    def jaws(open_deg):
        for s, k in (("L", 1), ("R", -1)):
            turn_bone(arm, f"chelicera_{s}", "X", open_deg)
            turn_bone(arm, f"chelicera_{s}", "Z", k * open_deg * 0.35)

    def palps(t, much=1.0):
        for s, k in (("L", 0.0), ("R", 1.7)):
            turn_bone(arm, f"palp01_{s}", "X", 9 * much * math.sin(t * 5.1 + k) + 4 * much * math.sin(t * 11 + k * 2))

    def breathe(t):
        s = 1.0 + 0.012 * math.sin(t * 2 * math.pi / 2.0)
        turn_bone(arm, "abdomen_M", "X", 1.6 * math.sin(t * 2 * math.pi / 4.0) + (s - 1) * 20)

    def raise_front(deg, spread=0.0):
        for s, k in (("L", 1), ("R", -1)):
            turn_bone(arm, f"LegI_coxa_{s}", "X", -deg)
            turn_bone(arm, f"LegI_coxa_{s}", "Z", k * spread)
            turn_bone(arm, f"LegI_patella_{s}", "X", -deg * 0.55)

    def idle(t):
        breathe(t)
        palps(t, 0.6)

    record(arm, walker, "Idle", 4.0, lambda t: (0, 0.012 * math.sin(t * math.pi / 2), 0.7 * math.sin(t * math.pi / 2)), act=idle)
    record(arm, walker, "Walk", 1.6, still, speed=1.05, act=lambda t: palps(t * 1.0), lead=2.4)
    record(arm, walker, "Run", 0.8, still, speed=3.6, act=lambda t: jaws(-8), lead=1.6)

    # A strike: it draws back and up, the front legs open, then it drops on what is before it with its fangs. The other six
    # feet hold, so the weight goes through them.
    solver_legs = walker.chains

    def strike(name, seconds, hit, rear, reach):
        ahead = [[0, 0], [hit * 0.72, -0.17], [hit, reach], [hit + 0.10, reach * 0.93], [seconds, 0]]
        up = [[0, 0], [hit * 0.72, 0.10], [hit, -0.05], [hit + 0.08, -0.075], [seconds, 0]]
        pitch = [[0, 0], [hit * 0.72, rear], [hit, -13], [hit + 0.12, -9], [seconds, 0]]
        legs = [[0, 0], [hit * 0.66, 46], [hit * 0.86, 50], [hit, -6], [hit + 0.15, -4], [seconds, 0]]
        jaw = [[0, 0], [hit * 0.7, -52], [hit * 0.95, -58], [hit + 0.03, 14], [hit + 0.2, 10], [seconds, 0]]

        def act(t):
            raise_front(curve(legs, t), curve(legs, t) * 0.30)
            jaws(curve(jaw, t))
            turn_bone(arm, "abdomen_M", "X", -curve(pitch, t) * 0.5)
        free(True)
        record(arm, walker, name, seconds, lambda t: (curve(ahead, t), curve(up, t), curve(pitch, t)), act=act)
        free(False)

    def free(on):
        """The front pair is the clip's own while it strikes with it: the solver leaves it alone."""
        walker.skip = {0, 1} if on else set()

    strike("Attack", 1.05, 0.42, 24, 0.30)
    strike("AttackSlam", 1.5, 0.70, 38, 0.42)
    threat = [[0, 0], [0.35, 1], [1.9, 1], [2.4, 0]]

    def menace(t):
        k = curve(threat, t)
        raise_front(58 * k, 16 * k + 3 * k * math.sin(t * 17))
        jaws(-50 * k - 8 * k * math.sin(t * 21))
        turn_bone(arm, "abdomen_M", "X", -22 * k)
    free(True)
    record(arm, walker, "Threat", 2.4, lambda t: (-0.10 * curve(threat, t), 0.07 * curve(threat, t), 27 * curve(threat, t)), act=menace)
    free(False)
    flinch = [[0, 0], [0.08, 1], [0.2, 0.75], [0.6, 0]]
    record(arm, walker, "Hit", 0.6, lambda t: (-0.12 * curve(flinch, t), -0.06 * curve(flinch, t), 8 * curve(flinch, t)), act=lambda t: jaws(-20 * curve(flinch, t)))

    # Dying as spiders do: it staggers, sinks, and every leg curls in under it.
    sink = [[0, 0], [0.25, 0.03], [0.9, -0.12], [1.5, -0.20]]
    curl = [[0.5, 0], [1.1, 0.35], [2.0, 0.86], [3.0, 1.0]]

    def die(t):
        k = curve(curl, t)
        for c in solver_legs:
            side = 1 if c[0].endswith("L") else -1
            root = arm.pose.bones[c[0]].matrix.translation
            foot = V(next(x for x in chains if x["bones"] == c)["foot"])
            out = V((foot.x - root.x, foot.y - root.y, 0)).normalized()
            axis = V((0, 0, 1)).cross(out)
            for part, deg in ((2, -34), (3, 46), (4, 52), (5, 48), (6, 40)):
                wobble = 1 + 0.16 * math.sin(part * 2.1 + side + foot.y * 5)
                turn_bone(arm, c[part], axis, deg * k * wobble)
        jaws(-14 * k)
        turn_bone(arm, "abdomen_M", "X", -7 * k)
    # First the feet give, by the solver; then the clip's own curl.
    record(arm, walker, "Death", 3.0, lambda t: (0.0, curve(sink, t), 5 * math.sin(min(t, 1.2) * 7) * (1 - min(t, 1.2) / 1.2)), act=die, legs=False)


def save(arm, skin):
    for tr in arm.animation_data.nla_tracks:
        tr.mute = False
    for b in arm.pose.bones:
        b.matrix_basis = M.Identity(4)
    arm.data.pose_position = "POSE"
    bpy.ops.export_scene.gltf(filepath=OUT, export_format="GLB", export_animation_mode="NLA_TRACKS", export_yup=True)
    print("STALKER", os.path.getsize(OUT) // 1024, "KB", len(skin.data.polygons), [t.name for t in arm.animation_data.nla_tracks])


main()
