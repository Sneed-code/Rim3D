"""Makes the harpy's game-ready leg from the sculpt (docs/design/harpies.md): run in Blender, in the cloud.

    blender -b --python tools/harpy/build_leg.py -- <CreatorMale.fbx or .blend> <out folder>

The sculpt (legs.py) is made on the CreatorMale body, the body artificial limbs are made on (limb_reference.json), so the
leg goes through the same fitting as any limb (tools/makehuman/mh_limbs.py) and follows every body and every body slider.
Writes HarpyLeg_Worn.glb (one object, slots HarpyScale and HarpyTalon, its own sliders as shape keys) and the two maps:
T_HarpyLeg_N.png (normals) and T_HarpyLeg_D.png (R a tone per scale, G the relief, B the sole).
"""
import os
import sys

import bpy
import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import legs  # noqa: E402

SIZE = 2048
TRIANGLES = 14000
# Sculpted to just under the knee; the game shows it up to the pawn's own scale line.
SETTINGS = {"scaleLine": 0.92, "footSize": 1.12, "toeSpread": 0.80, "toeThick": 0.94, "toeLength": 1.10}


def mesh(name, p, tri, attrs=()):
    me = bpy.data.meshes.new(name)
    me.from_pydata(p.tolist(), [], tri.tolist())
    me.polygons.foreach_set("use_smooth", np.ones(len(tri), bool))
    for k, a in dict(attrs).items():
        me.attributes.new(k, "FLOAT_COLOR", "POINT").data.foreach_set("color", np.asarray(a, "f4").ravel())
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def points(o):
    p = np.empty(len(o.data.vertices) * 3, "f4")
    o.data.vertices.foreach_get("co", p)
    return p.reshape(-1, 3).astype(float)


def only(*objs):
    bpy.ops.object.select_all(action="DESELECT")
    for o in objs:
        o.select_set(True)
    bpy.context.view_layer.objects.active = objs[-1]


def reference(path):
    """The reference body's skin and leg joints at rest, in metres."""
    if path.endswith(".blend"):
        bpy.ops.wm.open_mainfile(filepath=path)
    else:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=path)
    body = max((o for o in bpy.data.objects if o.type == "MESH" and "body" in o.name.lower()), key=lambda o: len(o.data.vertices))
    rig = next(o for o in bpy.data.objects if o.type == "ARMATURE")
    m = np.array(body.matrix_world)
    p = np.empty(len(body.data.vertices) * 3, "f4")
    (body.data.shape_keys.key_blocks[0].data if body.data.shape_keys else body.data.vertices).foreach_get("co", p)
    p = p.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]
    joint = {n: np.array(rig.matrix_world @ rig.data.bones[n].head_local) for n in ("calf_l", "foot_l")}
    return p[p[:, 0] > 0], joint["calf_l"], joint["foot_l"]


def bake(high, low, kind, path):
    """The sculpt's normals, or its vertex data, onto the light mesh's own sheet."""
    image = bpy.data.images.new(kind, SIZE, SIZE, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "Non-Color"
    m = low.data.materials[0]
    node = m.node_tree.nodes.new("ShaderNodeTexImage")
    node.image = image
    m.node_tree.nodes.active = node
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 4 if kind == "EMIT" else 8
    b = scene.render.bake
    b.use_selected_to_active, b.cage_extrusion, b.max_ray_distance, b.margin = True, 0.004, 0.010, 12
    only(high, low)
    bpy.ops.object.bake(type=kind)
    image.filepath_raw, image.file_format = path, "PNG"
    image.save()
    m.node_tree.nodes.remove(node)


def emission(attr):
    m = bpy.data.materials.new("Data")
    m.use_nodes = True
    n = m.node_tree
    n.nodes.clear()
    a, e, o = n.nodes.new("ShaderNodeAttribute"), n.nodes.new("ShaderNodeEmission"), n.nodes.new("ShaderNodeOutputMaterial")
    a.attribute_name = attr
    n.links.new(a.outputs["Color"], e.inputs[0])
    n.links.new(e.outputs[0], o.inputs[0])
    return m


def plain(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    return m


def main(body, out):
    os.makedirs(out, exist_ok=True)
    skin, knee, ankle = reference(body)
    leg, _, top = legs.build(skin, knee, ankle, SETTINGS)
    bpy.ops.wm.read_factory_settings(use_empty=True)
    data = np.stack([leg["tone"], leg["relief"], leg["sole"], np.ones(len(leg["p"]))], 1)
    high = mesh("sculpt", leg["p"], leg["tri"], {"data": data})
    high.data.materials.append(emission("data"))
    low = mesh("harpy", leg["p"], leg["tri"])
    only(low)
    # Only the big closed shell: a stray bit would waste the sheet.
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.separate(type="LOOSE")
    bpy.ops.object.mode_set(mode="OBJECT")
    parts = sorted([o for o in bpy.context.selected_objects], key=lambda o: -len(o.data.vertices))
    for o in parts[1:]:
        bpy.data.objects.remove(o)
    low = parts[0]
    only(low)
    d = low.modifiers.new("d", "DECIMATE")
    d.ratio = TRIANGLES / len(low.data.polygons)
    bpy.ops.object.modifier_apply(modifier="d")
    low.data.materials.clear()
    low.data.materials.append(plain("HarpyScale"))
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=np.radians(62), island_margin=0.004)
    bpy.ops.object.mode_set(mode="OBJECT")
    bake(high, low, "NORMAL", os.path.join(out, "T_HarpyLeg_N.png"))
    bake(high, low, "EMIT", os.path.join(out, "T_HarpyLeg_D.png"))

    # The talons: plain curved horn, painted by the material along their length (their sheet's V).
    s = {**legs.DEFAULTS, **SETTINGS}
    ropes, ends, _ = legs.ropes_for(legs.Shin(skin, knee, ankle), s, np.random.default_rng(s["seed"]))
    rows, around = 20, 14
    c = legs.talons(ends, s, rows=rows, around=around)
    claw = mesh("claw", c["p"], c["tri"])
    claw.data.materials.append(plain("HarpyTalon"))
    uv = claw.data.uv_layers.new(name=low.data.uv_layers[0].name)
    loops = c["tri"].ravel()
    turn = (loops % around) / around
    turn = turn.reshape(-1, 3)
    turn[(turn.max(1) - turn.min(1)) > 0.5] += (turn[(turn.max(1) - turn.min(1)) > 0.5] < 0.5)      # round the seam
    uv.data.foreach_set("uv", np.stack([turn.ravel(), 1 - c["along"][loops]], 1).astype("f4").ravel())
    roots = np.repeat(c["p"].reshape(len(ends), rows, around, 3)[:, 3].mean(1), rows * around, 0)
    n_low = len(low.data.vertices)
    only(claw, low)
    bpy.ops.object.join()
    low.name = low.data.name = "overlay"        # mh_limbs.py: hugs the skin and takes its weights

    # Its own sliders. They come through the fitting with it (mh_limbs.py own_keys).
    p = points(low)
    talon = np.zeros(len(p), bool)
    talon[n_low:] = True
    root = np.zeros_like(p)
    root[n_low:] = roots
    foot = np.array([ankle[0], ankle[1] - 0.024, 0.0])
    under = legs.smoothstep(ankle[2] + 0.035, ankle[2] - 0.030, p[:, 2])[:, None]
    low.shape_key_add(name="Basis", from_mix=False)

    def key(name, q):
        k = low.shape_key_add(name=name, from_mix=False)
        k.data.foreach_set("co", q.astype("f4").ravel())
        print("key", name, "moves up to", round(float(np.linalg.norm(q - p, axis=1).max()) * 100, 1), "cm")

    for name, f in (("HarpyTalonLong", 1.45), ("HarpyTalonShort", 0.55)):
        q = p.copy()
        q[talon] = root[talon] + (p[talon] - root[talon]) * f
        q[:, 2] = np.maximum(q[:, 2], np.minimum(p[:, 2], 0.0015))
        key(name, q)
    for name, f in (("HarpyFootBig", 1.22), ("HarpyFootSmall", 0.80)):
        grown = foot + (p - foot) * f
        key(name, p + (grown - p) * under)
    # Each toe at work: flat and spread, half closed, closed. Two steps to closed, as a slider only moves in straight lines.
    for toe, which in (("Middle", "middle"), ("Inner", "inner"), ("Outer", "outer"), ("Hind", "back")):
        for name, curl, fan in (("Open", -11, 7), ("Grip", 20, -2), ("Curl", 40, -5)):
            key("HarpyToe" + toe + name, legs.pose_toes(p, ankle, SETTINGS, curl, fan, which))
    key("HarpyAnkleRaised", legs.raise_ankle(p, ankle, SETTINGS))
    key("HarpyClawHeel", legs.prop_heel(p, ankle, SETTINGS))
    only(low)
    bpy.ops.export_scene.gltf(filepath=os.path.join(out, "HarpyLeg_Worn.glb"), use_selection=True, export_format="GLB", export_morph=True,
                              export_morph_normal=False, export_materials="EXPORT", export_image_format="NONE", export_animations=False)
    print("harpy leg:", len(low.data.vertices), "points,", sum(len(f.vertices) - 2 for f in low.data.polygons), "triangles; sculpt", len(leg["tri"]),
          "triangles; reaches", round(float(top), 3), "m")


if __name__ == "__main__":
    main(*sys.argv[sys.argv.index("--") + 1:][:2])
