"""Makes Thalassa's children: one closed, clothed, rigged GLB each (docs/design/town-children.md).

    blender -b --factory-startup -P tools/children/make_children.py -- <mpfb data> <scans> <clips> <out> [names] [--show]

<scans> holds Poly Haven's 1k <name>_col.jpg and <name>_nor.jpg, <clips> the CMU takes by number (39_01.glb).
Under the clothes there is nothing: see child_shape.py. Clothes, shoes, skin and hair are one mesh on one skeleton."""
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE]
import child_hair as ch  # noqa: E402
import child_moves as cm  # noqa: E402
import child_shape as cs  # noqa: E402
import join_parts  # noqa: E402


def srgb(c):
    return [x ** 2.2 for x in c]


def new_object(name, points, faces, uvs=None):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(p) for p in points], [], faces)
    if uvs is not None:
        layer = mesh.uv_layers.new(name="mh")
        layer.data.foreach_set("uv", np.asarray(uvs, float).ravel())
    ob = bpy.data.objects.new(name, mesh)
    bpy.context.collection.objects.link(ob)
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    return ob


def part(points, uv, faces, name):
    used = sorted({i for f in faces for i in f[0]})
    new = {i: k for k, i in enumerate(used)}
    ob = new_object(name, points[used], [[new[i] for i in f[0]] for f in faces], [uv[i] for f in faces for i in f[1]])
    return ob, used


def weigh(ob, used, weights):
    new = {i: k for k, i in enumerate(used)}
    for bone, rows in weights.items():
        rows = [(new[i], w) for i, w in rows if i in new and w > 0]
        if rows:
            g = ob.vertex_groups.new(name=bone)
            for i, w in rows:
                g.add([i], w, "REPLACE")


def coords(ob):
    v = np.empty(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get("co", v)
    return v.reshape(-1, 3)


def put(ob, v):
    ob.data.vertices.foreach_set("co", v.ravel())
    ob.data.update()


def normals(ob):
    n = np.empty(len(ob.data.vertices) * 3)
    ob.data.vertices.foreach_get("normal", n)
    return n.reshape(-1, 3)


def edges(ob):
    e = np.empty(len(ob.data.edges) * 2, int)
    ob.data.edges.foreach_get("vertices", e)
    return e.reshape(-1, 2)


def rim(ob):
    count = {}
    for p in ob.data.polygons:
        for k in p.edge_keys:
            count[k] = count.get(k, 0) + 1
    out = np.zeros(len(ob.data.vertices), bool)
    for (a, b), c in count.items():
        if c == 1:
            out[[a, b]] = True
    return out


def smooth(ob, v, rounds, hold=None, share=0.5):
    e = edges(ob)
    n = np.zeros(len(v))
    np.add.at(n, e.ravel(), 1)
    for _ in range(rounds):
        s = np.zeros_like(v)
        np.add.at(s, e[:, 0], v[e[:, 1]])
        np.add.at(s, e[:, 1], v[e[:, 0]])
        moved = v + (s / np.maximum(n, 1)[:, None] - v) * share
        v = moved if hold is None else np.where(hold[:, None], v, moved)
    return v


def even_rim(ob, rounds=25):
    """Irons the open edges: each of their points between its two neighbours on the edge."""
    count = {}
    for p in ob.data.polygons:
        for k in p.edge_keys:
            count[k] = count.get(k, 0) + 1
    near = {}
    for (a, b), c in count.items():
        if c == 1:
            near.setdefault(a, []).append(b)
            near.setdefault(b, []).append(a)
    ids = [i for i, n in near.items() if len(n) == 2]
    pairs = np.array([near[i] for i in ids])
    v = coords(ob)
    for _ in range(rounds):
        v[ids] = 0.4 * v[ids] + 0.3 * (v[pairs[:, 0]] + v[pairs[:, 1]])
    put(ob, smooth(ob, v, 2, rim(ob)))


def apply(ob, kind, **settings):
    bpy.context.view_layer.objects.active = ob
    m = ob.modifiers.new("m", kind)
    for k, x in settings.items():
        setattr(m, k, x)
    bpy.ops.object.modifier_apply(modifier=m.name)


def barrel(v, trunk, low, high, H, straight=False):
    """The trunk between `low` and `high` as a plain rounded box: at every height one width, one depth to the front and one to the
    back, each changing evenly from hip to shoulder. By construction it has no chest, no belly and no seat. `straight`: a loose shirt's
    fall, upright in front and behind and nowhere narrower than higher up."""
    on = (trunk > 0) & (v[:, 2] > low - 0.03 * H) & (v[:, 2] < high + 0.03 * H)
    levels = np.array([z for z in np.linspace(low, high, 12) if (on & (np.abs(v[:, 2] - z) < 0.02 * H)).sum() > 8])
    middle, sizes = [], []
    for z in levels:
        band = v[on & (np.abs(v[:, 2] - z) < 0.02 * H)]
        y = 0.5 * (np.percentile(band[:, 1], 2) + np.percentile(band[:, 1], 98))
        middle.append(y)
        sizes.append([np.percentile(np.abs(band[:, 0]), 97), y - np.percentile(band[:, 1], 2)])
    middle = np.polyval(np.polyfit(levels, middle, 0 if straight else 2), v[:, 2])
    fits = [np.polyfit(levels, [q[k] for q in sizes], 1) for k in (0, 1)]
    if straight:
        # One line from the collar bone to the hem, widest at the hem: nothing in between can stand out.
        least, falls = (-0.05, -0.16), []
        for f, slope in zip(fits, least):
            falls.append(np.array([min(f[0], slope), np.polyval(f, levels.mean()) - min(f[0], slope) * levels.mean() + 0.008]))
        fits = falls
    wide, deep = (np.polyval(f, v[:, 2]) for f in fits)
    x, y = v[:, 0] / wide, (v[:, 1] - middle) / deep
    far = (np.abs(x) ** 2.5 + np.abs(y) ** 2.5) ** (1 / 2.5)
    even = np.stack([v[:, 0] / np.maximum(far, 1e-6), middle + (v[:, 1] - middle) / np.maximum(far, 1e-6), v[:, 2]], 1)
    share = np.where(on, np.clip((v[:, 2] - low) / (0.04 * H) + 0.5, 0, 1) * np.clip((high - v[:, 2]) / (0.05 * H) + 0.5, 0, 1), 0)
    return v + (even - v) * share[:, None]


def dummy(points, uv, faces, weights, H, is_arm, legs_from, shoulder_z):
    """What the clothes are cut from: a shop-window dummy with no features at all. The helper suit is closed, made anew as an even
    skin and smoothed until only trunk, arms and legs are left; the trunk by far the most."""
    import bmesh
    suit, used = part(points, uv, faces, "suit")
    weigh(suit, used, weights)
    ob = suit.copy()
    ob.data = suit.data.copy()
    ob.vertex_groups.clear()
    bpy.context.collection.objects.link(ob)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.holes_fill(bm, edges=[e for e in bm.edges if e.is_boundary], sides=0)
    bm.to_mesh(ob.data)
    bm.free()
    apply(ob, "REMESH", mode="VOXEL", voxel_size=0.0085 * H)
    v = coords(ob)
    trunk = np.array([0.0 if is_arm(p) or p[2] < legs_from else 1.0 for p in v])
    even = smooth(ob, np.repeat(trunk[:, None], 3, 1), 14)[:, :1]
    v = smooth(ob, v, 10)
    v = v * (1 - even) + smooth(ob, v, 70) * even
    put(ob, barrel(v, trunk, legs_from + 0.05 * H, shoulder_z - 0.035 * H, H))
    carry_weights(suit, ob)
    bpy.data.objects.remove(suit)
    return ob


def carry_weights(source, ob):
    """Each point takes the weights of the nearest spot of `source`'s skin."""
    bvh = tree(source)
    names = [g.name for g in source.vertex_groups]
    own = [{g.group: g.weight for g in p.groups} for p in source.data.vertices]
    groups = {}
    for p in ob.data.vertices:
        at, _, face, _ = bvh.find_nearest(p.co)
        ids = source.data.polygons[face].vertices
        near = np.array([1.0 / ((source.data.vertices[i].co - at).length + 1e-5) for i in ids])
        near /= near.sum()
        for i, n in zip(ids, near):
            for g, w in own[i].items():
                groups.setdefault(g, {}).setdefault(p.index, 0.0)
                groups[g][p.index] += n * w
    for g, rows in groups.items():
        made = ob.vertex_groups.new(name=names[g])
        for i, w in rows.items():
            made.add([i], w, "REPLACE")


def even_weights(ob, at, arm, shoulder_x, H):
    """How a loose shirt follows the body: its trunk bends evenly from hip to neck, at one height the same all round, so that no
    pose folds a shelf or a hollow into its front; the arms pull only at the shoulders; the hem goes with both legs, the change
    from left to right spread over the whole width."""
    v = coords(ob)
    names = [g.name for g in ob.vertex_groups]
    old = np.zeros((len(v), len(names)))
    for p in ob.data.vertices:
        for g in p.groups:
            old[p.index, g.group] = g.weight
    of_arm = [i for i, n in enumerate(names) if n.startswith(("clavicle", "upperarm", "lowerarm", "hand"))]
    new = np.zeros_like(old)
    side = np.clip((np.abs(v[:, 0]) / shoulder_x - 0.55) / 0.4, 0, 1)
    pull = np.where(arm >= 0, 1.0, side)[:, None]
    new[:, of_arm] = old[:, of_arm] * pull
    rest = 1 - np.clip(new.sum(1), 0, 1)
    spine = ["pelvis", "spine_01", "spine_02", "spine_03"]
    steps = np.linspace(at["pelvis"][2], at["neck"][2] - 0.08 * H, 4)
    place = np.interp(v[:, 2], steps, np.arange(4.0))
    leg = 0.85 * np.clip((at["pelvis"][2] + 0.03 * H - v[:, 2]) / (0.07 * H), 0, 1)
    left = np.clip(0.5 + v[:, 0] / (0.13 * H), 0, 1)
    for i, bone in enumerate(spine):
        new[:, names.index(bone)] += rest * (1 - leg) * np.clip(1 - np.abs(place - i), 0, 1)
    new[:, names.index("thigh_l")] += rest * leg * left
    new[:, names.index("thigh_r")] += rest * leg * (1 - left)
    for k in range(0, len(names), 3):
        three = np.zeros((len(v), 3))
        some = new[:, k:k + 3]
        three[:, :some.shape[1]] = some
        new[:, k:k + 3] = smooth(ob, three, 14)[:, :some.shape[1]]
    new /= np.maximum(new.sum(1, keepdims=True), 1e-9)
    for i, name in enumerate(names):
        g = ob.vertex_groups[name]
        g.remove(list(range(len(v))))
        for j in np.flatnonzero(new[:, i] > 0.004):
            g.add([int(j)], float(new[j, i]), "REPLACE")


def cut(form, name, keep):
    """A copy of the part of the dummy whose faces' middles `keep` says yes to, weights and all."""
    import bmesh
    ob = form.copy()
    ob.data = form.data.copy()
    ob.name = name
    bpy.context.collection.objects.link(ob)
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bmesh.ops.delete(bm, geom=[f for f in bm.faces if not keep(f.calc_center_median())], context="FACES")
    bm.to_mesh(ob.data)
    bm.free()
    return ob


def slice_off(ob, *planes):
    """Cuts a part clean along planes (a point, the way to what goes, and whom it is for: a test on a face's middle)."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    for point, way, whom in planes:
        faces = [f for f in bm.faces if whom(f.calc_center_median())]
        geom = list({e for f in faces for e in f.edges} | {v for f in faces for v in f.verts}) + faces
        bmesh.ops.bisect_plane(bm, geom=geom, plane_co=point, plane_no=way, dist=1e-5)
        gone = [f for f in bm.faces if whom(f.calc_center_median()) and (f.calc_center_median() - Vector(point)).dot(Vector(way)) > 0]
        bmesh.ops.delete(bm, geom=gone, context="FACES")
    bmesh.ops.dissolve_degenerate(bm, dist=2e-4, edges=bm.edges)
    bm.to_mesh(ob.data)
    bm.free()


def tree(*obs):
    v, f = [], []
    for ob in obs:
        start = len(v)
        v += [ob.matrix_world @ p.co for p in ob.data.vertices]
        f += [[start + i for i in p.vertices] for p in ob.data.polygons]
    return BVHTree.FromPolygons(v, f)


def clear_of(v, bvh, room, reach=0.022):
    """Moves points that are nearer than `room` to a surface, or behind it, out in front of it."""
    out = v.copy()
    for i, p in enumerate(v):
        at, n, _, _ = bvh.find_nearest(Vector(p), reach)  # further off, an open part's rim says nothing about sides
        if at is not None:
            side = (Vector(p) - at).dot(n)
            need = room if np.isscalar(room) else room[i]
            if side < need:
                out[i] = p + np.array(n) * (need - side)
    return out


def drape(ob, colliders, pinned, frames, stiff):
    if os.environ.get("NODRAPE"):
        return
    """Lets cloth hang: Blender's cloth, over what is under it."""
    scene = bpy.context.scene
    scene.frame_start, scene.frame_end = 1, frames
    made = []
    for c in colliders:
        m = c.modifiers.new("hit", "COLLISION")
        c.collision.thickness_outer = 0.004
        made.append((c, m))
    g = ob.vertex_groups.new(name="_pin")
    for i in np.flatnonzero(pinned):
        g.add([int(i)], 1.0, "REPLACE")
    m = ob.modifiers.new("cloth", "CLOTH")
    s = m.settings
    s.quality, s.mass, s.air_damping = 8, 0.2, 2.0
    s.tension_stiffness = s.compression_stiffness = 30
    s.shear_stiffness, s.bending_stiffness = 12, stiff
    s.vertex_group_mass = "_pin"
    m.collision_settings.distance_min = 0.004
    m.collision_settings.use_self_collision = True
    m.collision_settings.self_distance_min = 0.003
    for f in range(1, frames + 1):
        scene.frame_set(f)
    v = coords(ob.evaluated_get(bpy.context.evaluated_depsgraph_get()))
    ob.modifiers.remove(m)
    ob.vertex_groups.remove(ob.vertex_groups["_pin"])
    for c, x in made:
        c.modifiers.remove(x)
    scene.frame_set(1)
    put(ob, v)


def hem(ob, deep=0.016, thick=0.0028):
    """Turns every open edge in, so cloth has a thickness where one can see it."""
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(ob.data)
    bm.normal_update()
    ring = [e for e in bm.edges if e.is_boundary]
    way = {}  # by place: the cloth's own direction outward and back into it
    for e in ring:
        f = e.link_faces[0]
        side = (f.calc_center_median() - e.verts[0].co)
        line = (e.verts[1].co - e.verts[0].co).normalized()
        into = (side - line * side.dot(line)).normalized()
        for v in e.verts:
            n, i = way.get(tuple(v.co), (Vector(), Vector()))
            way[tuple(v.co)] = (n + f.normal, i + into)
    for step in range(2):
        new = bmesh.ops.extrude_edge_only(bm, edges=ring)["geom"]
        moved = {}
        for v in [g for g in new if isinstance(g, bmesh.types.BMVert)]:
            n, i = way[tuple(v.co)]
            v.co = v.co + (-n.normalized() * thick if step == 0 else i.normalized() * deep - n.normalized() * thick * 0.4)
            moved[tuple(v.co)] = (n, i)
        way = moved
        ring = [g for g in new if isinstance(g, bmesh.types.BMEdge)]
    bm.normal_update()
    bm.to_mesh(ob.data)
    bm.free()
    ob.data.polygons.foreach_set("use_smooth", [True] * len(ob.data.polygons))


def attribute(ob, name, values):
    a = ob.data.attributes.new(name, "FLOAT", "POINT")
    a.data.foreach_set("value", np.asarray(values, float))


def build(who, data, scans):
    raw, uv, parts, joints, weights, kept = cs.load(data)
    v = cs.turn(cs.shape(data, raw, kept, who))
    skin_ids = sorted({i for f in parts["body"] for i in f[0]})
    top_of_head = v[skin_ids][:, 2].max()
    suit_ids = np.arange(*cs.SUIT)
    floor = v[suit_ids][:, 2].min()
    scale = (who["heightM"] - 0.012) / (top_of_head - floor)
    v = (v - [0, 0, floor]) * scale + [0, 0, 0.012]  # on the soles of the shoes
    v[~kept] = 0.0
    at = {n: v[i].mean(0) for n, i in joints.items()}
    H = who["heightM"]

    suit = parts["helper-tights"]
    lie = at["pelvis"][2]
    knee, ankle = at["l-knee"], at["l-ankle"]
    neck, shoulder, elbow, wrist = at["neck"], at["l-shoulder"], at["l-elbow"], at["l-hand"]

    def along_arm(p):
        """0 at the shoulder, 1 at the elbow, 2 at the wrist."""
        p = np.array([abs(p[0]), p[1], p[2]])
        a = np.dot(p - shoulder, elbow - shoulder) / np.dot(elbow - shoulder, elbow - shoulder)
        b = np.dot(p - elbow, wrist - elbow) / np.dot(wrist - elbow, wrist - elbow)
        return 1 + b if a > 1 else a

    def is_arm(p):
        """By how near the line from shoulder to wrist: a hip as wide as the shoulders is none."""
        q = np.array([abs(p[0]), p[1], p[2]])
        near = 9.0
        for a, b in ((shoulder, elbow), (elbow, wrist)):
            t = np.clip(np.dot(q - a, b - a) / np.dot(b - a, b - a), 0, 1)
            near = min(near, np.linalg.norm(q - a - t * (b - a)))
        return q[0] > abs(shoulder[0]) * 0.95 and near < 0.06 * H

    form = dummy(v, uv, suit, weights, H, is_arm, at["l-upper-leg"][2] - 0.05 * H, shoulder[2])

    # ---- Trousers
    legs_to = ankle[2] + 0.012 * H if who["legs"]["length"] == "long" else knee[2] - 0.022 * H
    waist = lie + 0.075 * H
    trousers = cut(form, "trousers", lambda p: legs_to - 0.06 * H < p[2] < waist + 0.05 * H and not is_arm(p))
    slice_off(trousers, ((0, 0, legs_to), (0, 0, -1), lambda p: True), ((0, 0, waist), (0, 0, 1), lambda p: True))
    c = coords(trousers)
    t = np.clip((waist - c[:, 2]) / (waist - legs_to), 0, 1)
    ease = 0.006 + 0.018 * np.clip(t * 3, 0, 1) + 0.006 * t
    c = smooth(trousers, c + normals(trousers) * ease[:, None], 5, None, 0.5)
    c = clear_of(c, tree(form), 0.006)
    put(trousers, c)
    drape(trousers, [form], t < 0.06, 22, 4.0)
    even_rim(trousers)

    # ---- Shirt: hangs outside the trousers
    sleeve = 0.72 if who["top"]["sleeve"] == "short" else 1.93
    hem_at = lie - 0.045 * H  # low and wide: it hangs from the shoulders and covers the seat
    collar = Vector((0, neck[1], neck[2] + 0.018 * H))
    tilt = Vector((0, -0.35, 1)).normalized()
    cuff = shoulder + (elbow - shoulder) * sleeve if sleeve < 1 else elbow + (wrist - elbow) * (sleeve - 1)
    way = elbow - shoulder if sleeve < 1 else wrist - elbow
    way = way / np.linalg.norm(way)

    def shirt_part(p):
        if is_arm(p):
            return along_arm(p) < sleeve + 0.35
        return hem_at - 0.05 * H < p[2] and p[2] < collar[2] + 0.07 * H
    shirt = cut(form, "shirt", shirt_part)
    sides = [((cuff[0] * k, cuff[1], cuff[2]), (way[0] * k, way[1], way[2]), lambda p, k=k: p.x * k > 0 and is_arm(p)) for k in (1, -1)]
    slice_off(shirt, ((0, 0, hem_at), (0, 0, -1), lambda p: not is_arm(p)), (collar, tilt, lambda p: abs(p.x) < abs(shoulder[0])), *sides)
    c = coords(shirt)
    arm = np.array([along_arm(p) if is_arm(p) else -1 for p in c])
    down = np.clip((shoulder[2] - c[:, 2]) / (shoulder[2] - hem_at), 0, 1)
    ease = np.where(arm >= 0, 0.008 + 0.012 * np.clip(arm / 0.5, 0, 1), 0.007 + 0.034 * np.clip(down * 1.8, 0, 1))
    c = smooth(shirt, c + normals(shirt) * ease[:, None], 8, None, 0.5)
    trunk = (arm < 0).astype(float)
    c = barrel(c, trunk, hem_at - 0.06 * H, shoulder[2] - 0.05 * H, H, True)
    round_it = np.arctan2(c[:, 0], -(c[:, 1] - at["pelvis"][1]))  # a few soft folds, from nothing at the ribs to the hem
    fold = np.sin(round_it * 7 + who["seed"]) * 0.6 + np.sin(round_it * 12 + who["seed"] * 2.3) * 0.4
    out = np.stack([np.sin(round_it), -np.cos(round_it), 0 * round_it], 1)
    c = c + out * (trunk * 0.0045 * np.clip((down - 0.45) / 0.55, 0, 1) ** 1.5 * fold)[:, None]
    c = smooth(shirt, c, 3, rim(shirt), 0.5)
    c = clear_of(c, tree(form), 0.007)
    c = clear_of(c, tree(trousers), np.where(down > 0.7, 0.008, -1.0))
    put(shirt, c)
    even_weights(shirt, at, arm, abs(shoulder[0]), H)
    even_rim(shirt)

    # ---- Shoes: the suit's foot, without toes, on a sole
    shoes = []
    for side in (1, -1):
        ob = cut(form, "shoe", lambda p: p[2] < ankle[2] + 0.08 * H and p[0] * side > 0)
        slice_off(ob, ((0, 0, ankle[2] + 0.020 * H), (0, 0, 1), lambda p: True))
        c = smooth(ob, coords(ob), 3, rim(ob), 0.5)
        put(ob, c)
        c = c + normals(ob) * 0.0095
        low = c[:, 2] < 0.030
        c[:, 2] = np.where(c[:, 2] < 0.016, 0.0, c[:, 2])
        out = normals(ob) * [1, 1, 0]
        c += np.where(low[:, None], out * 0.005, 0)
        put(ob, c)
        shoes.append(ob)

    skin, used = part(v, uv, parts["body"], "skin")
    weigh(skin, used, weights)
    eyes = []
    for name in cs.EYES:
        ob, used = part(v, uv, parts[name], "eye")
        weigh(ob, used, weights)
        eyes.append(ob)
    lashes = [(v[f[0]]) for name in cs.LASHES for f in parts[name]]

    shirt_rim = coords(shirt)[rim(shirt)]

    def under(place, edge):
        """Well inside the garment's own edge."""
        return np.sqrt(((edge - np.array(place)) ** 2).sum(1)).min() > 0.010

    # Skin goes under cloth by a few centimetres and no more; where it is near, the cloth stays off it.
    for ob in (shirt, trousers):
        put(ob, clear_of(coords(ob), tree(skin), 0.004))
    # What of the neck and arms is already under cloth sinks away from it, so that no movement can bring it through.
    sv, sn, cloth = coords(skin), normals(skin), tree(shirt)
    for i, p in enumerate(sv):
        near, n, _, _ = cloth.find_nearest(Vector(p), 0.03)
        if near is not None and (Vector(p) - near).dot(n) < 0 and under(near, shirt_rim):
            sv[i] = p - sn[i] * 0.005
    put(skin, sv)
    for ob in (shirt, trousers, *shoes):
        edge = coords(ob)[rim(ob)]
        hem(ob)
        c = coords(ob)
        near = np.concatenate([np.sqrt(((chunk[:, None] - edge[None]) ** 2).sum(-1)).min(1) for chunk in np.array_split(c, 40)])
        attribute(ob, "edge", near)
    bpy.data.objects.remove(form)
    return dict(skin=skin, eyes=eyes, shirt=shirt, trousers=trousers, shoes=shoes, lashes=lashes, at=at, H=H, weights=weights)


# ---- Colour: worked out by nodes, then baked into two pictures a child -------------------------------------------------

class Nodes:
    def __init__(self, ob, name):
        self.m = bpy.data.materials.new(name)
        self.m.use_nodes = True
        self.t = self.m.node_tree
        self.t.nodes.clear()
        ob.data.materials.clear()
        ob.data.materials.append(self.m)
        self.name = name

    def n(self, kind, _out=0, _set=None, **inputs):
        node = self.t.nodes.new("ShaderNode" + kind)
        for k, v in (_set or {}).items():
            setattr(node, k, v)
        for k, v in inputs.items():
            sock = node.inputs[int(k[1:])] if k[0] == "i" and k[1:].isdigit() else node.inputs[k.replace("_", " ")]
            if hasattr(v, "node"):
                self.t.links.new(v, sock)
            else:
                sock.default_value = v
        return node.outputs[_out]

    def math(self, op, a, b=0.0, clamp=False):
        return self.n("Math", 0, {"operation": op, "use_clamp": clamp}, i0=a, i1=b)

    def mix(self, f, a, b, how="MIX"):
        full = lambda c: c if hasattr(c, "node") else (*c, 1)
        return self.n("MixRGB", 0, {"blend_type": how}, Fac=f, Color1=full(a), Color2=full(b))

    def attr(self, name):
        return self.n("Attribute", 2, {"attribute_name": name})

    def noise(self, scale, detail=4):
        return self.n("TexNoise", 0, None, Vector=self.n("TexCoord", 3), Scale=scale, Detail=detail)

    def band(self, x, low, high):
        """0 under `low`, 1 over `high`."""
        return self.n("MapRange", 0, {"interpolation_type": "SMOOTHSTEP"}, i0=x, i1=low, i2=high)

    def done(self, colour, rough, bump, deep):
        """Two outputs in one: what is shown while baking is chosen by `phase`."""
        t = self.t
        self.colour, self.rough = colour, rough
        self.out = t.nodes.new("ShaderNodeOutputMaterial")
        self.glow = t.nodes.new("ShaderNodeEmission")
        self.skin = t.nodes.new("ShaderNodeBsdfDiffuse")
        b = t.nodes.new("ShaderNodeBump")
        b.inputs["Distance"].default_value = deep
        t.links.new(bump, b.inputs["Height"])
        t.links.new(b.outputs[0], self.skin.inputs["Normal"])

    def phase(self, what, image):
        t = self.t
        if what == "normal":
            t.links.new(self.skin.outputs[0], self.out.inputs[0])
        else:
            source = self.colour if what == "colour" else self.rough
            for l in list(self.glow.inputs[0].links):
                t.links.remove(l)
            t.links.new(source, self.glow.inputs[0])
            t.links.new(self.glow.outputs[0], self.out.inputs[0])
        node = t.nodes.new("ShaderNodeTexImage")
        node.image = image
        t.nodes.active = node


def cloth_nodes(ob, name, scans, scan, tint, H, kind, stripe=None):
    k = Nodes(ob, name)
    where = k.n("Mapping", 0, None, Vector=k.n("TexCoord", 3), Scale=(5.0, 5.0, 5.0))
    picture = bpy.data.images.load(os.path.join(scans, scan + "_col.jpg"), check_existing=True)
    px = np.empty(len(picture.pixels), np.float32)
    picture.pixels.foreach_get(px)
    mean = float(px.reshape(-1, 4)[:, :3].mean())
    weave = k.n("TexImage", 0, {"image": picture, "projection": "BOX", "projection_blend": 0.2}, Vector=where)
    grey = k.math("DIVIDE", k.n("RGBToBW", 0, None, Color=weave), max(mean ** 2.2, 0.01))
    grey = k.math("ADD", k.math("MULTIPLY", k.math("SUBTRACT", grey, 1.0), 0.55), 1.0)
    base = tuple(srgb(tint))
    z = k.n("SeparateXYZ", 2, None, Vector=k.n("TexCoord", 3))
    if stripe:
        inside = k.math("LESS_THAN", k.math("ABSOLUTE", k.math("SUBTRACT", z, stripe[0] * H)), stripe[1] * H)
        base = k.mix(inside, base, srgb(stripe[2]))
    colour = k.mix(1.0, base, k.n("CombineColor", 0, None, i0=grey, i1=grey, i2=grey), "MULTIPLY")
    # Washed paler where it rubs, a little darker in the folds, stitched along the hems.
    ao = k.n("AmbientOcclusion", 1, {"samples": 8}, Distance=0.05)
    colour = k.mix(k.math("MULTIPLY", k.math("SUBTRACT", 1.0, ao, True), 0.45), colour, (0.02, 0.018, 0.016))
    colour = k.mix(k.math("MULTIPLY", k.band(k.noise(7), 0.45, 0.75), 0.13 if kind == "trousers" else 0.04), colour, (0.75, 0.73, 0.68))
    edge = k.attr("edge")
    fold = k.math("MULTIPLY", k.band(edge, 0.013, 0.0145), k.math("SUBTRACT", 1.0, k.band(edge, 0.0155, 0.017)))
    colour = k.mix(k.math("MULTIPLY", fold, 0.45), colour, (0.03, 0.028, 0.025))
    if kind == "trousers":  # knees one kneels on, dust off the street round the ankles
        knee = k.math("SUBTRACT", 1.0, k.band(k.math("ABSOLUTE", k.math("SUBTRACT", z, 0.27 * H)), 0.012 * H, 0.05 * H))
        front = k.band(k.n("SeparateXYZ", 1, None, Vector=k.n("TexCoord", 1)), 0.2, -0.6)
        dust = k.math("MULTIPLY", k.math("MULTIPLY", knee, front), k.band(k.noise(28, 6), 0.42, 0.62))
        low = k.math("MULTIPLY", k.math("SUBTRACT", 1.0, k.band(z, 0.05 * H, 0.12 * H)), k.band(k.noise(35, 6), 0.4, 0.7))
        colour = k.mix(k.math("MULTIPLY", k.math("MAXIMUM", dust, low), 0.3), colour, (0.24, 0.19, 0.13))
    bump = k.math("ADD", k.math("MULTIPLY", grey, 0.5), k.math("MULTIPLY", fold, -0.8))
    k.done(colour, k.n("CombineColor", 0, None, i0=ao, i1=0.86, i2=0.0), bump, 0.0016)
    return k


def shoe_nodes(ob, colour, scans):
    k = Nodes(ob, "shoe")
    z = k.n("SeparateXYZ", 2, None, Vector=k.n("TexCoord", 3))
    y = k.n("SeparateXYZ", 1, None, Vector=k.n("TexCoord", 3))
    where = k.n("Mapping", 0, None, Vector=k.n("TexCoord", 3), Scale=(7.0, 7.0, 7.0))
    picture = bpy.data.images.load(os.path.join(scans, "fabric_leather_01_col.jpg"), check_existing=True)
    grain = k.n("RGBToBW", 0, None, Color=k.n("TexImage", 0, {"image": picture, "projection": "BOX", "projection_blend": 0.2}, Vector=where))
    upper = k.mix(k.math("MULTIPLY", grain, 0.8), srgb(colour), [0.35 * c for c in srgb(colour)])
    sole = k.math("SUBTRACT", 1.0, k.band(z, 0.0215, 0.0225))
    ridge = k.math("MULTIPLY", sole, k.band(k.math("SINE", k.math("MULTIPLY", z, 1400.0)), 0.2, 0.6))
    scuff = k.math("MULTIPLY", k.band(k.noise(45, 6), 0.45, 0.68), k.math("SUBTRACT", 1.0, k.band(z, 0.02, 0.05)))
    c = k.mix(sole, upper, (0.62, 0.59, 0.52))
    # Laces: bars across the top of the foot.
    top = k.band(k.n("SeparateXYZ", 2, None, Vector=k.n("TexCoord", 1)), 0.45, 0.62)
    lace = k.math("MULTIPLY", k.math("MULTIPLY", top, k.band(k.math("SINE", k.math("MULTIPLY", y, 620.0)), 0.35, 0.6)), k.band(z, 0.038, 0.042))
    c = k.mix(lace, c, (0.66, 0.64, 0.58))
    c = k.mix(k.math("MULTIPLY", scuff, 0.55), c, (0.23, 0.18, 0.13))
    ao = k.n("AmbientOcclusion", 1, {"samples": 8}, Distance=0.03)
    bump = k.math("ADD", k.math("ADD", k.math("MULTIPLY", grain, 0.5), k.math("MULTIPLY", ridge, -0.6)), k.math("ADD", lace, k.math("MULTIPLY", sole, 1.2)))
    k.done(c, k.n("CombineColor", 0, None, i0=ao, i1=0.68, i2=0.0), bump, 0.0014)


def eye_nodes(ob, iris):
    """White, iris, pupil: by how far a spot is from where the eye looks."""
    v = coords(ob)
    c, r = 0.5 * (v.min(0) + v.max(0)), 0.5 * np.ptp(v[:, 0])
    k = Nodes(ob, "eye")
    flat = k.n("VectorMath", 0, {"operation": "MULTIPLY"}, i0=k.n("VectorMath", 0, {"operation": "SUBTRACT"}, i0=k.n("TexCoord", 3), i1=tuple(c)), i1=(1 / r, 0, 1 / r))
    far = k.n("VectorMath", 1, {"operation": "LENGTH"}, i0=flat)
    streak = k.n("TexNoise", 0, None, Vector=k.n("VectorMath", 0, {"operation": "NORMALIZE"}, i0=flat), Scale=9.0, Detail=5.0)
    inner = k.mix(k.band(streak, 0.35, 0.65), [0.55 * x for x in srgb([y ** 0.45 for y in iris])], [1.7 * x for x in srgb([y ** 0.45 for y in iris])])
    inner = k.mix(k.band(far, 0.40, 0.50), inner, [0.18 * x for x in iris])
    inner = k.mix(k.band(far, 0.19, 0.165), inner, (0.002, 0.002, 0.002))
    c2 = k.mix(k.band(far, 0.50, 0.545), inner, k.mix(k.band(far, 0.7, 1.05), (0.70, 0.67, 0.64), (0.60, 0.42, 0.37)))
    k.done(c2, k.n("CombineColor", 0, None, i0=1.0, i1=0.12, i2=0.0), far, 0.0)


def skin_nodes(ob, tone, data, at, H, head, eyes, hair):
    v = coords(ob)
    warm = np.zeros(len(v))

    def spot(p, reach, much):
        nonlocal warm
        warm = np.maximum(warm, much * np.exp(-((v - p) ** 2).sum(1) / (2 * reach ** 2)))
    skin = tree(ob)
    for e in eyes:
        c, r = 0.5 * (e.min(0) + e.max(0)), 0.5 * np.ptp(e[:, 0])
        hit, *_ = skin.ray_cast(Vector((c[0] * 1.18, c[1] - 0.08, c[2] - 2.35 * r)), Vector((0, 1, 0)))
        spot(np.array(hit), 1.05 * r, 0.75)
    nose = v[np.argmin(np.where(np.abs(v[:, 0]) < 0.01, v[:, 1], 9))]
    spot(nose, 0.007, 0.55)
    ears = np.abs(v[:, 0]) > 0.93 * np.abs(v[v[:, 2] > head.c[2] - 0.3 * head.r][:, 0]).max()
    warm = np.maximum(warm, np.where(ears & (v[:, 2] > at["neck"][2] + 0.03 * H), 0.45, 0))
    for s in "lr":
        spot(at[s + "-elbow"] + [0, 0.02, 0], 0.016, 0.5)
        spot(at[s + "-knee"] + [0, -0.03, 0], 0.020, 0.5)
        for f in range(1, 6):
            for j in (1, 2, 3):
                spot(at[f"{s}-finger-{f}-{j}"] + [0, 0, 0.004], 0.006, 0.4)
    attribute(ob, "warm", warm)
    attribute(ob, "scalp", head.scalp(v) * (v[:, 2] > head.c[2] - head.r))
    k = Nodes(ob, "skin")
    base = srgb(tone)
    red = [base[0] * 0.98, base[1] * 0.62, base[2] * 0.58]
    c = k.mix(k.band(k.noise(26, 5), 0.3, 0.7), [x * 0.93 for x in base], [min(1, x * 1.06) for x in base])
    c = k.mix(k.math("MULTIPLY", k.band(k.noise(90, 3), 0.55, 0.75), 0.22), c, red)
    c = k.mix(k.math("MULTIPLY", k.attr("warm"), 0.75), c, red)
    uv = k.n("UVMap", 0, {"uv_map": "mh"})

    def mask(name):
        image = bpy.data.images.load(os.path.join(data, "textures", f"mpfb_{name}.jpg"), check_existing=True)
        image.colorspace_settings.name = "Non-Color"
        return k.n("RGBToBW", 0, None, Color=k.n("TexImage", 0, {"image": image}, Vector=uv))
    c = k.mix(k.math("MULTIPLY", mask("lips"), 0.62), c, [base[0] * 0.80, base[1] * 0.42, base[2] * 0.42])
    c = k.mix(k.math("MULTIPLY", mask("fingernails"), 0.4), c, [min(1, x * 1.15 + 0.03) for x in base])
    c = k.mix(k.math("MULTIPLY", mask("eyelids"), 0.18), c, red)
    ao = k.n("AmbientOcclusion", 1, {"samples": 8}, Distance=0.02)
    c = k.mix(k.math("MULTIPLY", k.math("SUBTRACT", 1.0, ao, True), 0.5), c, [x * 0.25 for x in red])
    c = k.mix(k.math("MULTIPLY", k.attr("scalp"), 0.9), c, [x * 0.8 for x in hair])
    pores = k.math("ADD", k.noise(900, 2), k.math("MULTIPLY", k.n("TexVoronoi", 0, {"feature": "F1"}, Vector=k.n("TexCoord", 3), Scale=700.0), 0.7))
    gloss = k.math("SUBTRACT", 0.56, k.math("MULTIPLY", mask("lips"), 0.16))
    k.done(c, k.n("CombineColor", 0, None, i0=ao, i1=gloss, i2=0.0), pores, 0.00022)


def join(obs, name):
    bpy.ops.object.select_all(action="DESELECT")
    for ob in obs:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = obs[0]
    bpy.ops.object.join()
    obs[0].name = name
    return obs[0]


def bake(ob, name, size, folder, uv):
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 6
    scene.render.bake.margin = 6
    ob.data.uv_layers.active = ob.data.uv_layers[uv]
    ob.data.uv_layers[uv].active_render = True
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    made = {}
    for what in ("colour", "orm", "normal"):
        image = bpy.data.images.new(f"T_{name}_{what}", size, size, alpha=False)
        if what != "colour":
            image.colorspace_settings.name = "Non-Color"
        for slot in ob.material_slots:
            KEEP[slot.material.name].phase(what, image)
        bpy.ops.object.bake(type="NORMAL" if what == "normal" else "EMIT")
        path = os.path.join(folder, image.name + ".png")
        image.filepath_raw, image.file_format = path, "PNG"
        image.save()
        made[what] = image
    finish(ob, name, made)


KEEP = {}
_done = Nodes.done


def _remember(self, *a):
    _done(self, *a)
    KEEP[self.m.name] = self


Nodes.done = _remember


def finish(ob, name, images, both=False):
    m = bpy.data.materials.new("M_" + name)
    m.use_nodes = True
    m.use_backface_culling = not both
    t = m.node_tree
    p = t.nodes["Principled BSDF"]

    def tex(image):
        n = t.nodes.new("ShaderNodeTexImage")
        n.image = image
        return n.outputs[0]
    t.links.new(tex(images["colour"]), p.inputs["Base Color"])
    split = t.nodes.new("ShaderNodeSeparateColor")
    t.links.new(tex(images["orm"]), split.inputs[0])
    t.links.new(split.outputs[1], p.inputs["Roughness"])
    t.links.new(split.outputs[2], p.inputs["Metallic"])
    bump = t.nodes.new("ShaderNodeNormalMap")
    t.links.new(tex(images["normal"]), bump.inputs["Color"])
    t.links.new(bump.outputs[0], p.inputs["Normal"])
    ob.data.materials.clear()
    ob.data.materials.append(m)
    for f in ob.data.polygons:
        f.material_index = 0


def picture(name, array, folder, data):
    image = bpy.data.images.new(name, array.shape[1], array.shape[0], alpha=False)
    if data:
        image.colorspace_settings.name = "Non-Color"
    full = np.ones((*array.shape[:2], 4), np.float32)
    full[..., :3] = array
    image.pixels.foreach_set(full.ravel())
    image.filepath_raw, image.file_format = os.path.join(folder, name + ".png"), "PNG"
    image.save()
    return image


def hair_pictures(name, colour, tie, brow, rng, folder):
    """Streaks for the ribbons: across the picture one hair after another, up it from root to tip. The right eighth is the tie's cloth."""
    n = 1024
    fine = rng.normal(0, 1, (1, n))
    thin = 0.75 * np.repeat(rng.normal(0, 1, (1, n // 4)), 4, 1) + 0.6 * fine
    slow = np.interp(np.arange(n), np.arange(0, n + 64, 64), rng.normal(0, 1, n // 64 + 1))[None]
    along = np.interp(np.arange(n), np.arange(0, n + 128, 128), rng.normal(0, 1, n // 128 + 1))[:, None]
    tone = np.exp(0.26 * thin + 0.24 * slow + 0.08 * along) * np.interp(np.arange(n) / n, [0, 0.25, 1], [0.55, 0.95, 1.25])[:, None]
    c = np.clip(np.array(colour) * tone[..., None], 0, 1)
    c[:, 896:] = np.array(srgb(tie)) * (0.8 + 0.3 * (np.arange(n)[:, None, None] // 12 % 2))
    c[:, 848:896] = 0.5 * c[:, 848:896] + 0.5 * np.array(srgb(brow)) * 0.6  # brows: finer and paler than the hair
    c = c ** (1 / 2.2)
    rough = np.clip(0.46 + 0.06 * thin + 0 * along, 0.3, 0.7)
    slope = np.gradient(np.broadcast_to(thin * 0.5 + slow, (n, n)), axis=1) * 0.35
    normal = np.stack([-slope, 0 * slope, 1 + 0 * slope], -1)
    normal = normal / np.linalg.norm(normal, axis=-1, keepdims=True) * 0.5 + 0.5
    orm = np.stack([np.interp(np.arange(n) / n, [0, 0.3], [0.45, 1.0])[:, None] * np.ones((n, n)), rough, 0 * rough], -1)
    return {"colour": picture(f"T_{name}_colour", c, folder, False), "orm": picture(f"T_{name}_orm", orm, folder, True), "normal": picture(f"T_{name}_normal", normal, folder, True)}


def hair_mesh(groups, brow, name, rng):
    points, faces, uvs, out, start = [], [], [], [], 0
    for g, (paths, away, wide) in enumerate(groups):
        tie = len(paths) == 1
        p, f, share = ch.ribbons(paths, away, wide, 1.0 if tie else 0.2)
        n, k = paths.shape[:2]
        left = np.full(n, 0.90) if tie else rng.random(n) * 0.78
        if g == brow:
            left = np.full(n, 0.832)
        u = np.stack([left, left + (0.03 if tie or g == brow else 0.035)], 1)
        uv = np.stack([np.repeat(u[:, None], k, 1), np.broadcast_to(share[None, :, None], (n, k, 2))], -1).reshape(-1, 2)
        points.append(p)
        faces.append(f + start)
        uvs.append(uv)
        out.append(np.repeat(away.reshape(-1, 3), 2, 0))
        start += len(p)
    points, faces, uvs, out = np.concatenate(points), np.concatenate(faces), np.concatenate(uvs), np.concatenate(out)
    ob = new_object(name, points, faces.tolist(), uvs[faces.ravel()])
    ob.data.uv_layers[0].name = "UV"
    ob.data.normals_split_custom_set_from_vertices([tuple(x) for x in ch.unit(out)])
    ob.vertex_groups.new(name="head").add(list(range(len(points))), 1.0, "REPLACE")
    return ob


def dress(who, made, data, scans, folder):
    rng = np.random.default_rng(who["seed"])
    name, H, at = who["name"], made["H"], made["at"]
    skin, eyes = made["skin"], made["eyes"]
    eye_points = [coords(e) for e in eyes]
    v = coords(skin)
    head = ch.Head(v, eye_points, at["neck"][2] + 0.05 * H)
    bvh = tree(skin)
    style, colour = who["hair"]["style"], who["hair"]["colour"]
    count = {"short": 4200, "curly": 5200, "bob": 3400, "ponytail": 3000}[style]
    root, n = ch.roots(v, [list(p.vertices) for p in skin.data.polygons], normals(skin), head, count, rng, 2.5 if style == "bob" else 0.0)
    groups = ch.grow(root, n, head, bvh, style, rng)
    groups.append(ch.brows(eye_points, bvh, rng))
    groups.append(ch.lashes(made["lashes"], eye_points, rng))
    hair = hair_mesh(groups, len(groups) - 2, name + "_Hair", rng)
    finish(hair, name + "_Hair", hair_pictures(name + "_Hair", colour, who["hair"].get("tie", [0.7, 0.2, 0.2]), who["skin"], rng, folder), True)

    skin_nodes(skin, who["skin"], data, at, H, head, eye_points, colour)
    bake(skin, name + "_Skin", 2048, folder, "mh")
    skin.data.uv_layers["mh"].name = "UV"
    cloth_nodes(made["shirt"], "shirt", scans, who["top"]["scan"], who["top"]["tint"], H, "shirt", who["top"].get("stripe"))
    cloth_nodes(made["trousers"], "trousers", scans, who["legs"]["scan"], who["legs"]["tint"], H, "trousers")
    for s in made["shoes"]:
        shoe_nodes(s, who["shoes"], scans)
    for e in eyes:
        eye_nodes(e, who["iris"])
    for ob in (made["shirt"], made["trousers"], *made["shoes"], *eyes):
        while ob.data.uv_layers:
            ob.data.uv_layers.remove(ob.data.uv_layers[0])
        ob.data.uv_layers.new(name="UV")
    worn = join([made["shirt"], made["trousers"], *made["shoes"], *eyes], name + "_Worn")
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.uv.smart_project(angle_limit=math.radians(66), island_margin=0.002)
    bpy.ops.object.mode_set(mode="OBJECT")
    bake(worn, name + "_Worn", 2048, folder, "UV")
    return [skin, worn, hair]


# ---- Bones and movement ------------------------------------------------------------------------------------------------

def rig(who, made, data, meshes, clips):
    spec = json.load(open(os.path.join(data, "rigs/standard/rig.game_engine.json")))
    at, H = made["at"], made["H"]
    heads = {b: np.array(at[r["head"]["cube_name"][6:]]) if b != "Root" else np.zeros(3) for b, r in spec.items()}
    parents = {b: r["parent"] for b, r in spec.items()}
    order = ["Root"]
    while len(order) < len(spec):
        order += [b for b in spec if parents[b] in order and b not in order]
    arm_data = bpy.data.armatures.new(who["name"])
    arm = bpy.data.objects.new(who["name"], arm_data)
    bpy.context.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    kids = {b: [c for c in spec if parents[c] == b] for b in spec}
    first = {"pelvis": "spine_01", "hand_l": "middle_01_l", "hand_r": "middle_01_r", "spine_03": "neck_01"}
    for b in order:
        e = arm_data.edit_bones.new(b)
        e.head = heads[b]
        if b == "Root":
            e.tail = (0, 0.1, 0)
            continue
        e.parent = arm_data.edit_bones[parents[b]]
        end = heads[first.get(b, kids[b][0])] if kids[b] else heads[b] + ch.unit(heads[b] - heads[parents[b]]) * 0.03 * H
        e.tail = end if np.linalg.norm(end - heads[b]) > 0.004 else heads[b] + np.array([0, 0, 0.02])
    bpy.ops.object.mode_set(mode="OBJECT")
    for ob in meshes:
        ob.parent = arm
        ob.modifiers.new("Armature", "ARMATURE").object = arm
        bpy.context.view_layer.objects.active = ob
        bpy.ops.object.vertex_group_limit_total(group_select_mode="ALL", limit=4)
        bpy.ops.object.vertex_group_normalize_all(group_select_mode="ALL", lock_active=False)
    rest = {b: np.array(arm_data.bones[b].matrix_local) for b in order}
    arm.animation_data_create()
    scene = bpy.context.scene
    scene.render.fps = 30
    pace = {}
    seat = 0.075 * H
    for clip in cm.MOVES:
        aim, hips, speed = cm.loop(clip, clips, at, parents, heads)
        turn, place = cm.placed(aim, hips, parents, heads, order)
        cm.grounded(clip, turn, place, heads, seat)
        frames = len(hips)
        action = bpy.data.actions.new(clip)
        action.use_fake_user = True
        arm.animation_data.action = action
        world = {}
        for b in order:
            m = np.repeat(np.eye(4)[None], frames, 0)
            m[:, :3, :3] = turn[b] @ rest[b][:3, :3]
            m[:, :3, 3] = place[b]
            world[b] = m
        for b in order:
            if b not in aim and b != "pelvis":
                continue
            p = parents[b]
            own = np.linalg.inv(np.linalg.inv(rest[p]) @ rest[b]) @ np.linalg.inv(world[p]) @ world[b]
            bone = arm.pose.bones[b]
            bone.rotation_mode = "QUATERNION"
            last = None
            for f in range(frames + 1):
                q = Matrix(own[f % frames][:3, :3].tolist()).to_quaternion()
                if last is not None and q.dot(last) < 0:
                    q.negate()
                last = q
                bone.rotation_quaternion = q
                bone.keyframe_insert("rotation_quaternion", frame=f)
                if b == "pelvis":
                    bone.location = own[f % frames][:3, 3]
                    bone.keyframe_insert("location", frame=f)
        pace[clip] = [round(frames / 30, 2), round(speed, 2)]
    return arm, pace


def show(out, H, name, arm):
    """A look at it from afar and close by, resting and in each movement."""
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = int(os.environ.get("SAMPLES", "48"))
    scene.cycles.use_denoising = True
    size = float(os.environ.get("SIZE", "1"))
    scene.view_settings.view_transform = "AgX"
    world = scene.world or bpy.data.worlds.new("w")
    scene.world = world
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.62, 0.70, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = 0.8
    sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN"))
    sun.data.energy, sun.data.angle = 3.2, 0.1
    sun.rotation_euler = (0.8, 0.2, 0.6)
    scene.collection.objects.link(sun)
    cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam"))
    scene.collection.objects.link(cam)
    scene.camera = cam
    cam.data.lens = 70
    cam.data.clip_start = 0.01
    ground = new_object("ground", [(-9, -9, 0), (9, -9, 0), (9, 9, 0), (-9, 9, 0)], [[0, 1, 2, 3]])
    m = bpy.data.materials.new("g")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (0.20, 0.19, 0.18, 1)
    ground.data.materials.append(m)
    shots = {"face": ("Idle", 0, 0.40, H * 0.90, H * 0.62), "walk": ("Walk", 8, 0.7, H * 0.5, H * 2.7), "back": ("Idle", 0, 2.6, H * 0.52, H * 2.7),
             "run": ("Run", 6, 1.1, H * 0.5, H * 2.7), "play": ("Play", 30, 0.5, H * 0.55, H * 2.9), "sit": ("Sit", 40, 0.6, H * 0.3, H * 2.3)}
    for shot in os.environ.get("SHOTS", "face walk back run play sit").split():
        clip, at, yaw, aim, far = shots[shot]
        arm.animation_data.action = bpy.data.actions[clip]
        scene.frame_set(at)
        scene.render.resolution_x, scene.render.resolution_y = int(520 * size), int(700 * size)
        cam.location = (math.sin(yaw) * far, -math.cos(yaw) * far, aim + 0.12)
        cam.rotation_euler = (Vector((0, 0, aim)) - cam.location).to_track_quat("-Z", "Y").to_euler()
        scene.render.filepath = os.path.join(out, f"{name}_{shot}.png")
        bpy.ops.render.render(write_still=True)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    look = "--show" in args
    data, scans, clips, out, *names = [a for a in args if a != "--show"]
    os.makedirs(out, exist_ok=True)
    for who in json.load(open(os.path.join(HERE, "children.json")))["children"]:
        if names and who["name"] not in names:
            continue
        bpy.ops.wm.read_factory_settings(use_empty=True)
        KEEP.clear()
        folder = os.path.join(out, "textures")
        os.makedirs(folder, exist_ok=True)
        made = build(who, data, scans)
        meshes = dress(who, made, data, scans, folder)
        arm, pace = rig(who, made, data, meshes, clips)
        faces = {ob.name: sum(len(p.vertices) - 2 for p in ob.data.polygons) for ob in meshes}
        print("CHILD", who["name"], json.dumps({"triangles": faces, "clips": pace}))
        with open(os.path.join(out, f"{who['name']}.json"), "w") as f:  # the paces go to assets/town_children.json
            json.dump({"name": who["name"], "heightM": who["heightM"], "walk": pace["Walk"][1], "run": pace["Run"][1]}, f)
        bpy.ops.object.select_all(action="DESELECT")
        for ob in (arm, *meshes):
            ob.select_set(True)
        bpy.ops.export_scene.gltf(filepath=os.path.join(out, f"Child_{who['name']}.glb"), use_selection=True, export_animation_mode="ACTIONS",
                                  export_force_sampling=True, export_image_format="JPEG", export_jpeg_quality=92)
        join_parts.join(join_parts.Path(out) / f"Child_{who['name']}.glb")  # one mesh, or Unreal imports three
        if look:
            show(out, made["H"], who["name"], arm)


main()
