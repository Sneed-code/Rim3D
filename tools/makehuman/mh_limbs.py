# Artificial limbs on the creator's bodies (sneed 2026-12-04, docs/design/artificial-limbs.md).
#
# Codex made each limb once, worn on the CreatorMale reference body's left side (tools/codex_assets/Limb_*.md): one
# object per bone it rides (upperarm_l, lowerarm_l, hand_l, the finger bones; thigh_l, calf_l, foot_l, ball_l), a `cuff`
# that hugs the stump, or for the bionic and archotech tiers one `overlay` a few millimetres off the natural skin.
# fit_limbs puts every limb on this body's own skeleton, left and right:
#   - a part on a bone keeps its place in that bone's frame, scaled to this body's bone length and limb girth, and is
#     weighted wholly to the bone (it is rigid, like the real thing);
#   - the cuff and the overlay keep their spot on the skin and their distance off it (so they fit any build snugly) and
#     take the skin's own weights, so they bend and breathe with it.
# A model may bring sliders of its own as shape keys (the harpy's talon length, docs/design/harpies.md): they are fitted with
# it, and add_own_keys gives them to the finished object as morphs beside the body's.
# The objects come out as garments (G_Limb_<Def>_<L|R>, rim3d_garment Limb_<Def>_<L|R>) that mh_export.py writes like any
# other, morphs and all; limb_cover_bits marks the natural limb's skin in the body's cover texture (bits 27-30), which the
# game hides under a wooden, prosthetic or mechanical limb.
import json
import math
import os

import bpy

# The cover texture's bits for each limb's skin (MakeHumanArt.h MakeHumanLimbCoverBit), after the garments' (0-26).
LIMB_COVER_BITS = {"arm_l": 27, "arm_r": 28, "leg_l": 29, "leg_r": 30}
FIRST_LIMB_BIT = 27

ARM_CHAIN = ["clavicle", "upperarm", "lowerarm", "hand"]
LEG_CHAIN = ["pelvis", "thigh", "calf", "foot", "ball"]
FINGERS = [f"{f}_0{i}" for f in ("index", "middle", "ring", "pinky", "thumb") for i in (1, 2, 3)]
# Bones whose cross-section scales with the body's limb girth; the rest scale evenly with their length (a hand, a foot).
GIRTH_BONES = ("upperarm", "lowerarm", "thigh", "calf")
# The skin of each limb, by its main bone (the cover hides it): the arm from the shoulder joint down, the leg from the hip.
ARM_SKIN = ("upperarm", "lowerarm", "hand", "arm_soft", "index_", "middle_", "ring_", "pinky_", "thumb_")
LEG_SKIN = ("thigh", "calf", "foot", "ball", "thigh_soft")


# The fitted objects' own sliders: {object name: {slider: how far each point moves (object space, metres)}}.
_OWN_KEYS = {}


def _take_keys(obj):
    """The model's own shape keys as {name: world points}, taken off it so the fitting moves its plain points."""
    import numpy as np
    keys = {}
    if not obj.data.shape_keys:
        return keys
    basis = _world_points(obj)
    m = np.array(obj.matrix_world)
    for k in obj.data.shape_keys.key_blocks[1:]:
        co = np.empty(len(obj.data.vertices) * 3, dtype=np.float64)
        k.data.foreach_get("co", co)
        keys[k.name] = co.reshape(-1, 3) @ m[:3, :3].T + m[:3, 3]
    obj.shape_key_clear()
    _set_points(obj, basis)
    return keys


def add_own_keys(limbs, log=print):
    """Gives each fitted limb the model's own sliders as shape keys. Call after add_morphs and before prepare_for_unreal."""
    import numpy as np
    from mh_common import _add_shape_key
    for obj in limbs:
        for name, moved in _OWN_KEYS.get(obj.name, {}).items():
            co = np.empty(len(obj.data.vertices) * 3, dtype=np.float32)
            obj.data.vertices.foreach_get("co", co)
            if len(moved) * 3 != len(co):
                log("limb", obj.name, "slider", name, "left out: its points changed")
                continue
            _add_shape_key(obj, name, (co + moved.reshape(-1)).astype(np.float32))
            log("limb", obj.name, "slider", name, "up to %.1f cm" % (float(np.linalg.norm(moved, axis=1).max(initial=0.0)) * 100))


def _side_name(bone, side):
    """upperarm_l -> upperarm_r for the right side; pelvis stays."""
    if side == "r" and bone.endswith("_l"):
        return bone[:-2] + "_r"
    return bone


def _frame(head, tail):
    """A bone's frame from its head and tail alone (the reference has no rolls): y along the bone, z its forward side
    (the character faces -Y), x across. Returns (origin, 3x3 rows x, y, z, length)."""
    import numpy as np
    head = np.asarray(head, dtype=np.float64)
    y = np.asarray(tail, dtype=np.float64) - head
    length = float(np.linalg.norm(y))
    y = y / max(length, 1e-9)
    for hint in ((0.0, -1.0, 0.0), (0.0, 0.0, 1.0)):
        f = np.asarray(hint) - y * float(np.dot(y, hint))
        if np.linalg.norm(f) > 0.2:
            break
    z = f / np.linalg.norm(f)
    x = np.cross(y, z)
    return head, np.stack([x, y, z]), length


def _segment_dist(pts, head, tail):
    """Distance from each point to the bone's segment, and where along it (0 head .. 1 tail)."""
    import numpy as np
    d = np.asarray(tail) - np.asarray(head)
    t = np.clip(((pts - head) @ d) / max(float(d @ d), 1e-12), 0.0, 1.0)
    return np.linalg.norm(pts - (head + t[:, None] * d), axis=1), t


def _girth(body_pts, bones, name, chain_names):
    """The median distance from the bone's middle of the skin nearest to it: how thick this body's limb is there."""
    import numpy as np
    head, tail = bones[name]
    dist, t = _segment_dist(body_pts, np.asarray(head), np.asarray(tail))
    nearest = np.ones(len(body_pts), dtype=bool)
    for other in chain_names:
        if other != name and other in bones:
            od, _ = _segment_dist(body_pts, np.asarray(bones[other][0]), np.asarray(bones[other][1]))
            nearest &= dist <= od
    # Only this side's skin (the other thigh lies within reach of a thigh bone).
    side = np.sign(head[0]) if abs(head[0]) > 0.02 else 0.0
    same = body_pts[:, 0] * side > 0.0 if side != 0.0 else np.ones(len(body_pts), dtype=bool)
    pick = nearest & same & (t > 0.25) & (t < 0.75) & (dist < 0.15)
    return float(np.median(dist[pick])) if pick.sum() >= 8 else 0.0


class _BoneMap:
    """Reference bone -> this body's bone, with the scales that fit the part to it."""

    def __init__(self, ref_bones, tgt_bones, ref_pts, tgt_pts, names, hand, log):
        import numpy as np
        self.maps = {}
        chain = [n for n in names if n in ref_bones and n in tgt_bones]
        for n in chain:
            o_r, r_r, l_r = _frame(*ref_bones[n])
            o_t, r_t, l_t = _frame(*tgt_bones[n])
            along = l_t / max(l_r, 1e-9)
            across = along
            base = n.rsplit("_", 1)[0]
            if base in GIRTH_BONES:
                g_r = _girth(ref_pts, ref_bones, n, chain)
                g_t = _girth(tgt_pts, tgt_bones, n, chain)
                across = g_t / g_r if g_r > 0 and g_t > 0 else along
            elif hand is not None and base in [f.rsplit("_", 1)[0] for f in FINGERS]:
                across = self.maps[hand][3] if hand in self.maps else along  # fingers as thick as the hand is big
            self.maps[n] = (o_r, r_r, o_t, r_t, np.array([across, along, across]))
        self.chain = chain
        log("limbs: bone scales", ", ".join(f"{n} {m[4][1]:.3f}/{m[4][0]:.3f}" for n, m in self.maps.items() if n.rsplit('_', 1)[0] in GIRTH_BONES))

    def rigid(self, name, pts):
        o_r, r_r, o_t, r_t, s = self.maps[name]
        return o_t + ((pts - o_r) @ r_r.T * s) @ r_t

    def blended(self, pts, ref_bones):
        """Each point moved by the two bones nearest it, blended by distance: the cuff over the shoulder joint and the
        overlay along the arm move without a seam where one bone hands over to the next."""
        import numpy as np
        names = self.chain
        dists = np.stack([_segment_dist(pts, np.asarray(ref_bones[n][0]), np.asarray(ref_bones[n][1]))[0] for n in names], axis=1)
        order = np.argsort(dists, axis=1)[:, :2]
        rows = np.arange(len(pts))
        d0, d1 = dists[rows, order[:, 0]], dists[rows, order[:, 1]]
        w0 = (1.0 / (d0 + 1e-3) ** 4)
        w1 = (1.0 / (d1 + 1e-3) ** 4)
        w0, w1 = w0 / (w0 + w1), w1 / (w0 + w1)
        moved = np.stack([self.rigid(n, pts) for n in names], axis=1)
        return moved[rows, order[:, 0]] * w0[:, None] + moved[rows, order[:, 1]] * w1[:, None]


def _world_points(obj):
    import numpy as np
    co = np.empty(len(obj.data.vertices) * 3, dtype=np.float64)
    obj.data.vertices.foreach_get("co", co)
    co = co.reshape(-1, 3)
    m = np.array(obj.matrix_world)
    return co @ m[:3, :3].T + m[:3, 3]


def _set_points(obj, pts):
    """World points back into the object's own space."""
    import numpy as np
    m = np.linalg.inv(np.array(obj.matrix_world))
    local = pts @ m[:3, :3].T + m[:3, 3]
    obj.data.vertices.foreach_set("co", local.astype(np.float32).reshape(-1))
    obj.data.update()


def _bvh(pts, tris):
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    return BVHTree.FromPolygons([Vector(p) for p in pts], [list(t) for t in tris], all_triangles=True)


def _triangles(obj):
    import numpy as np
    obj.data.calc_loop_triangles()
    return np.array([lt.vertices[:] for lt in obj.data.loop_triangles], dtype=np.int64)


def _signed_offsets(bvh, pts):
    """Each point's nearest spot on a skin, the skin's normal there and the signed distance off it (out positive)."""
    import numpy as np
    from mathutils import Vector
    spot = np.zeros_like(pts)
    normal = np.zeros_like(pts)
    for i, p in enumerate(pts):
        loc, nor, _, _ = bvh.find_nearest(Vector(p), 1.0)
        if loc is not None:
            spot[i], normal[i] = loc, nor
    dist = ((pts - spot) * normal).sum(1)
    return spot, normal, dist


def _rest_bones(rig):
    """{name: (head, tail)} in world space at rest."""
    m = rig.matrix_world
    return {b.name: (tuple(m @ b.head_local), tuple(m @ b.tail_local)) for b in rig.data.bones}


def _mirror_bones(bones):
    """The reference's left bones as right ones too (the reference body is built symmetric)."""
    out = dict(bones)
    for name, (h, t) in bones.items():
        if name.endswith("_l"):
            out[name[:-2] + "_r"] = ((-h[0], h[1], h[2]), (-t[0], t[1], t[2]))
    return out


def _import_glb(path):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    for o in new:  # glTF can bring empties or a parent node: keep the meshes, at their world place, unparented
        if o.type == "MESH" and o.parent is not None:
            mw = o.matrix_world.copy()
            o.parent = None
            o.matrix_world = mw
    meshes = [o for o in new if o.type == "MESH"]
    for o in new:
        if o.type != "MESH":
            bpy.data.objects.remove(o, do_unlink=True)
    for o in meshes:  # bake the transform: vertices in world space, object at the identity
        o.data.transform(o.matrix_world)
        o.matrix_world.identity()
    return meshes


def _skin_weights(body, pts, max_influences=4):
    """The body's skin weights at each point: those of its nearest skin face's corners, by closeness."""
    import numpy as np
    from mathutils import Vector
    from mathutils.bvhtree import BVHTree
    deps = bpy.context.evaluated_depsgraph_get()
    tree = BVHTree.FromObject(body, deps)
    inv = body.matrix_world.inverted()
    names = {g.index: g.name for g in body.vertex_groups}
    polys = body.data.polygons
    verts = body.data.vertices
    out = []
    for p in pts:
        local = inv @ Vector(p)
        loc, _, idx, _ = tree.find_nearest(local, 1.0)
        acc = {}
        if loc is not None and idx is not None and idx < len(polys):
            corners = polys[idx].vertices
            ws = [1.0 / ((verts[c].co - loc).length + 1e-4) for c in corners]
            total = sum(ws)
            for c, w in zip(corners, ws):
                for e in verts[c].groups:
                    name = names.get(e.group)
                    if name is not None and e.weight > 0.0:
                        acc[name] = acc.get(name, 0.0) + e.weight * w / total
        top = sorted(acc.items(), key=lambda kv: -kv[1])[:max_influences]
        s = sum(w for _, w in top)
        out.append([(n, w / s) for n, w in top] if s > 0 else [])
    return out


def _deform_bones(rig):
    return {b.name for b in rig.data.bones if b.use_deform}


def fit_limbs(rig, body, limbs, ref_json, ref_glb, weights=True, log=print):
    """Fits each limb ({"name": "Limb_MechanicalArm", "glb": ".../Limb_MechanicalArm_Worn.glb", "slot": "arm"}) to this
    body, both sides. `ref_json` / `ref_glb`: the reference the Codex models were made on (limb_reference.json: bone
    heads and tails; limb_reference.glb: its body, Ref_body_CreatorMale). `weights`: skin them (the base build; a variant
    build only needs the points for its morphs). Returns the new objects, named G_<name>_<L|R>."""
    import numpy as np
    if not limbs:
        return []
    if not os.path.isfile(ref_json) or not os.path.isfile(ref_glb):
        log("limbs: no reference", ref_json, ref_glb, "- no artificial limbs")
        return []
    ref_bones = _mirror_bones({k: (tuple(v["head"]), tuple(v["tail"])) for k, v in json.load(open(ref_json, encoding="utf-8"))["bones"].items()})
    ref_objs = _import_glb(ref_glb)
    ref_body = next((o for o in ref_objs if o.name.startswith("Ref_body")), None)
    if ref_body is None:
        log("limbs: the reference has no body - no artificial limbs")
        for o in ref_objs:
            bpy.data.objects.remove(o, do_unlink=True)
        return []
    ref_pts = _world_points(ref_body)
    ref_tree = _bvh(ref_pts, _triangles(ref_body))
    for o in ref_objs:
        bpy.data.objects.remove(o, do_unlink=True)
    tgt_bones = _rest_bones(rig)
    tgt_pts = _world_points(body)
    tgt_tree = _bvh(tgt_pts, _triangles(body))
    head = tgt_bones.get("upperarm_l", ((0, 0, 0), (0, 0, 0)))[0]
    log(f"limbs: body {body.name}, upperarm_l at {tuple(round(c, 3) for c in head)} (reference {ref_bones['upperarm_l'][0]})")
    deform = _deform_bones(rig)
    maps = {}
    out = []
    for limb in limbs:
        if not os.path.isfile(limb["glb"]):
            log("limbs: missing", limb["name"], limb["glb"])
            continue
        for side in ("l", "r"):
            chain = ARM_CHAIN if limb["slot"] == "arm" else LEG_CHAIN
            names = [_side_name(f"{c}_l" if c != "pelvis" else c, side) for c in chain]
            hand = None
            if limb["slot"] == "arm":
                hand = _side_name("hand_l", side)
                names += [_side_name(f"{f}_l", side) for f in FINGERS]
            key = (limb["slot"], side)
            if key not in maps:
                maps[key] = _BoneMap(ref_bones, tgt_bones, ref_pts, tgt_pts, names, hand, log)
            bmap = maps[key]
            parts = _import_glb(limb["glb"])
            groups = []  # (object, [per-vertex [(bone, weight)]])
            own = {}
            for o in parts:
                keys = _take_keys(o)
                pts = _world_points(o)
                if side == "r":
                    pts[:, 0] *= -1.0
                    for q in keys.values():
                        q[:, 0] *= -1.0
                bone = _side_name(o.name.split(".")[0], side)
                if bone in bmap.maps:
                    moved = bmap.rigid(bone, pts)
                    _set_points(o, moved)
                    groups.append((o, [[(bone, 1.0)]] * len(moved)))
                    continue
                # The cuff or the overlay: the same spot on this body's skin, the same distance off it.
                spot_r, _, dist = _signed_offsets(ref_tree, pts)
                mapped = bmap.blended(pts, ref_bones)
                if len(parts) == 1:  # (joined parts would shift the numbering)
                    own = {k: bmap.blended(q, ref_bones) - mapped for k, q in keys.items()}
                spot_t, normal_t, _ = _signed_offsets(tgt_tree, bmap.blended(spot_r, ref_bones))
                snug = spot_t + normal_t * dist[:, None]
                t = np.clip((0.06 - np.abs(dist)) / 0.03, 0.0, 1.0)  # within 3 cm fully on the skin, 6 cm and out as mapped
                w = t * t * (3.0 - 2.0 * t)
                moved = snug * w[:, None] + mapped * (1.0 - w[:, None])
                _set_points(o, moved)
                groups.append((o, _skin_weights(body, moved) if weights else [[] for _ in range(len(moved))]))
            if side == "r":
                for o, _ in groups:  # mirrored: the faces would point inwards
                    o.data.flip_normals()
            # One object for the side.
            bpy.ops.object.select_all(action="DESELECT")
            for o, _ in groups:
                o.select_set(True)
            main = groups[0][0]
            # Weights go on each part before the join (the join keeps vertex groups by name).
            for o, per_vertex in groups:
                if not weights:
                    continue
                for v, entries in enumerate(per_vertex):
                    for bone, wt in entries:
                        if bone not in deform:
                            continue
                        g = o.vertex_groups.get(bone) or o.vertex_groups.new(name=bone)
                        g.add([v], wt, "REPLACE")
            if len(groups) > 1:
                bpy.context.view_layer.objects.active = main
                with bpy.context.temp_override(active_object=main, selected_editable_objects=[g[0] for g in groups], selected_objects=[g[0] for g in groups]):
                    bpy.ops.object.join()
            name = f"{limb['name']}_{side.upper()}"
            main.name = "G_" + name
            main.data.name = "G_" + name
            main["rim3d_garment"] = name
            main["rim3d_limb"] = limb["name"]
            _OWN_KEYS[main.name] = own
            main.parent = rig
            main.matrix_parent_inverse = rig.matrix_world.inverted()
            if weights:
                mod = main.modifiers.new("Armature", "ARMATURE")
                mod.object = rig
            out.append(main)
            log("limb", name, len(main.data.vertices), "vertices")
    return out


def _image_role(mat, image_node):
    """What a glTF material's image feeds: color, normal, orm (metal/rough, glTF packs roughness in G and metal in B,
    occlusion in R) or emissive."""
    seen = set()
    stack = [image_node]
    while stack:
        node = stack.pop()
        if node in seen:
            continue
        seen.add(node)
        for out in node.outputs:
            for link in out.links:
                to = link.to_socket.name
                if link.to_node.type == "BSDF_PRINCIPLED":
                    if to == "Base Color":
                        return "color"
                    if to in ("Roughness", "Metallic"):
                        return "orm"
                    if to.startswith("Emission"):
                        return "emissive"
                if link.to_node.type == "NORMAL_MAP":
                    return "normal"
                if link.to_node.type == "GROUP" and "occlusion" in link.to_node.node_tree.name.lower():
                    return "occlusion"
                stack.append(link.to_node)
    return None


def write_limb_materials(obj, folder, log=print):
    """The limb's textures as PNG files in its garment folder and its materials.json (slot -> color, normal, orm, emissive,
    "limb": true: the MakeHumanArt commandlet gives a limb its own metal-and-rough material). Call after export_garments."""
    os.makedirs(folder, exist_ok=True)
    manifest = {}
    for mat in [s.material for s in obj.material_slots]:
        if mat is None:
            continue
        name = mat.name  # the slot's name in the FBX (export_garments named it)
        entry = {"blender": mat.name, "limb": True}
        if mat.use_nodes:
            for node in mat.node_tree.nodes:
                if node.type != "TEX_IMAGE" or node.image is None:
                    continue
                role = _image_role(mat, node)
                if role is None or role in entry:
                    continue
                path = os.path.join(folder, f"{obj.get('rim3d_limb', obj.name)}_{role}.png")
                image = node.image
                image.filepath_raw = path
                image.file_format = "PNG"
                image.save()
                entry[role] = path
        manifest[name] = entry
    with open(os.path.join(folder, "materials.json"), "w", encoding="utf-8") as f:
        json.dump(manifest, f, indent=1)
    log("limb materials", obj.name, json.dumps(manifest))
    return manifest


def limb_cover_bits(rig, body, bits, size, uv, tris, log=print):
    """Sets each limb's skin in `bits` (the cover texture, size x size on the body's UVs): faces whose corners' weights on
    that limb's bones are at least half (arm_l -> bit 27 ...). `uv`: per loop; `tris`: [(vertex ids, loop ids)]."""
    import numpy as np
    from mh_common import _cover_raster
    names = {g.index: g.name.lower() for g in body.vertex_groups}
    for slot, bit in LIMB_COVER_BITS.items():
        kind, side = slot.split("_")
        prefixes = ARM_SKIN if kind == "arm" else LEG_SKIN
        share = np.zeros(len(body.data.vertices))
        for v in body.data.vertices:
            for e in v.groups:
                n = names.get(e.group, "")
                if n.endswith("_" + side) and n.startswith(prefixes):
                    share[v.index] += e.weight
        on = share >= 0.5
        faces = [(v, l) for v, l in tris if on[v[0]] and on[v[1]] and on[v[2]]]
        _cover_raster(bits, uv, size, faces, np.uint32(1 << bit))
        log(f"limb cover: {slot} bit {bit}, {len(faces)} body faces")
