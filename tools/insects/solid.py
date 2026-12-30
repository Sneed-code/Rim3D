"""Makes hollow shell read as solid shell, after the painting: used by eyes.py.

Two things looked like paper close up. A plate was a thin sheet, so its edge and the dark under it showed: its inner side is
pushed in, which gives it a thick rounded edge. The end of a limb was an open cup: the bottom of the cup rises until it
closes the mouth. Every point keeps its place in the picture and its bone, so nothing is painted again."""

import bmesh
import bpy
import numpy as np
from mathutils import Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

PLATE = 0.4  # a piece that fills less than this of its hull is a bent plate, not a body


def ways(count=48):
    """Directions spread evenly over a ball."""
    i = np.arange(count) + 0.5
    up, turn = 1 - 2 * i / count, i * 2.399963
    r = np.sqrt(1 - up * up)
    return [Vector(q) for q in np.stack([r * np.cos(turn), r * np.sin(turn), up], 1)]


def pieces(bm, slot):
    """The separate pieces of shell, each a list of faces."""
    seen, out = set(), []
    for first in bm.faces:
        if first.index in seen or first.material_index != slot:
            continue
        seen.add(first.index)
        todo, mine = [first], []
        while todo:
            f = todo.pop()
            mine.append(f)
            for e in f.edges:
                for g in e.link_faces:
                    if g.index not in seen:
                        seen.add(g.index)
                        todo.append(g)
        out.append(mine)
    return out


def floors(mesh):
    """The faces of flesh that are the bottom of a cup of shell: part of the same skin, not a lump of its own."""
    me = mesh.data
    slot = next(i for i, m in enumerate(me.materials) if m.name.endswith("_Chitin"))
    bm = bmesh.new()
    bm.from_mesh(me)
    first = bm.faces.layers.int.new("first")
    for f in bm.faces:
        f[first] = f.index
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)
    bm.faces.index_update()
    out = {f[first] for mine in pieces(bm, slot) if len(mine) >= 100 for f in mine if f.material_index != slot}
    bm.free()
    return out


def hull(points):
    """The hull of some points as a tree, and its volume."""
    h = bmesh.new()
    for p in points:
        h.verts.new(p)
    made = bmesh.ops.convex_hull(h, input=h.verts)
    inner = [g for g in made["geom_interior"] if isinstance(g, bmesh.types.BMVert)]
    bmesh.ops.delete(h, geom=inner, context="VERTS")
    bmesh.ops.recalc_face_normals(h, faces=h.faces)
    out = BVHTree.FromBMesh(h), abs(h.calc_volume())
    h.free()
    return out


def moving(mesh, arm, slot, frames=5):
    """Head and limbs in every movement, as the breast sees them: one tree for each of a few frames of every action."""
    names = {g.index: g.name for g in mesh.vertex_groups}
    own = [names[max(v.groups, key=lambda g: g.weight).group] if v.groups else "" for v in mesh.data.vertices]
    faces = [p.vertices[:] for p in mesh.data.polygons if p.material_index == slot
             and own[p.vertices[0]].startswith(("Head", "Shoulder", "UpperArm", "Coxa", "Femur"))]
    data, scene, out = arm.animation_data, bpy.context.scene, []
    was, frame, held = data.action, scene.frame_current, arm.data.pose_position
    muted = [t.mute for t in data.nla_tracks]
    for t in data.nla_tracks:
        t.mute = True
    arm.data.pose_position = "POSE"
    for action in bpy.data.actions:
        data.action = action
        start, end = action.frame_range
        for k in range(frames):
            scene.frame_set(int(start + (end - start) * k / frames))
            posed = mesh.evaluated_get(bpy.context.evaluated_depsgraph_get())
            breast = arm.matrix_world @ arm.pose.bones["Thorax"].matrix @ arm.data.bones["Thorax"].matrix_local.inverted() @ arm.matrix_world.inverted()
            back = breast.inverted() @ posed.matrix_world
            out.append(BVHTree.FromPolygons([back @ v.co for v in posed.data.vertices], faces))
    data.action, arm.data.pose_position = was, held
    for t, m in zip(data.nla_tracks, muted):
        t.mute = m
    scene.frame_set(frame)
    return out


def plate(verts, others, limbs, axis, thick):
    """Moves the inner side of a bent plate inwards, never more than half way to what lies under it, nor into a limb that passes."""
    middle = sum((v.co for v in verts), Vector()) / len(verts)
    inside = middle.lerp(Vector((axis.x, middle.y, axis.z)), 0.5)
    alone = abs(middle.x - axis.x) > thick * 3  # a shoulder's shield lies free: it grows outwards too, away from the limb
    moves = {}
    for v in verts:
        faces_in = v.normal.dot((inside - v.co).normalized())
        w = min(1.0, max(0.0, (faces_in + 0.05) / 0.3))
        if w < 1 and alone:
            moves[v] = v.normal * thick * 0.7 * (1 - w)
        if w <= 0:
            continue
        hit = others.ray_cast(v.co + v.normal * 1e-4, v.normal, thick * 3)
        room = thick if hit[0] is None else min(thick, hit[3] * 0.5)
        for tree in limbs:
            hit = tree.ray_cast(v.co + v.normal * 1e-4, v.normal, thick * 3)
            if hit[0] is not None:
                room = 0.0 if hit[1].dot(v.normal) > 0 else min(room, hit[3] * 0.8)
        moves[v] = moves.get(v, Vector()) + v.normal * room * w
    for _ in range(3):  # neighbours move alike, or the inner side gets steps
        eased = {}
        for v, m in moves.items():
            near = [moves[q] for q in (e.other_vert(v) for e in v.link_edges) if q in moves]
            eased[v] = m.lerp(sum(near, Vector()) / len(near), 0.5) if near else m
        moves = eased
    return moves


def cups(verts, faces, shell, sink, dome=0.05):
    """Raises the bottom of each open cup to just under its mouth."""
    index = {v: i for i, v in enumerate(verts)}
    own = BVHTree.FromPolygons([v.co for v in verts], [[index[v] for v in f.verts] for f in faces])
    around, size = ways(), max(max(v.co[k] for v in verts) - min(v.co[k] for v in verts) for k in range(3))
    deep = set()
    for v in verts:
        if (shell.find_nearest(v.co)[3] or 0.0) < size * 0.025:
            continue
        open_side = [w for w in around if w.dot(v.normal) > 0.1]
        shut = sum(own.ray_cast(v.co + v.normal * size * 1e-3, w, size * 2)[0] is not None for w in open_side)
        if shut > len(open_side) * 0.4:
            deep.add(v)
    moves, lids = {}, []
    while deep:
        todo = [deep.pop()]
        cup = []
        while todo:
            v = todo.pop()
            cup.append(v)
            for e in v.link_edges:
                q = e.other_vert(v)
                if q in deep:
                    deep.discard(q)
                    todo.append(q)
        if len(cup) < 12:
            continue
        # The mouth is where most free rays leave.
        out = Vector()
        for v in cup:
            for w in around:
                if w.dot(v.normal) > 0.1 and own.ray_cast(v.co + v.normal * size * 1e-3, w, size * 2)[0] is None:
                    out += w
        if out.length < 1e-6:
            continue
        out.normalize()
        lids.append((set(cup), out))
        middle = sum((v.co for v in cup), Vector()) / len(cup)
        off = {v: ((v.co - middle) - out * (v.co - middle).dot(out)).length for v in cup}
        wide = max(off.values()) or 1.0
        for v in cup:
            hit = shell.ray_cast(v.co, out)
            if hit[0] is not None:  # a little domed, like a joint under tight skin
                moves[v] = out * max(0.0, hit[3] - size * sink + size * dome * (1 - (off[v] / wide) ** 2))
    return moves, lids


def clear_spot(corners, cells=768):
    """The widest round spot of the picture that a piece of shell covers: its middle and how wide. corners: triangles in the picture."""
    seen = np.zeros((cells, cells), bool)
    for t in corners:
        t = np.array(t) * cells
        lo, hi = np.floor(t.min(0)).astype(int), np.ceil(t.max(0)).astype(int)
        lo, hi = np.maximum(lo, 0), np.minimum(hi, cells - 1)
        if (hi < lo).any():
            continue
        x, y = np.meshgrid(np.arange(lo[0], hi[0] + 1) + 0.5, np.arange(lo[1], hi[1] + 1) + 0.5)
        side = [(t[(i + 1) % 3][0] - t[i][0]) * (y - t[i][1]) - (t[(i + 1) % 3][1] - t[i][1]) * (x - t[i][0]) for i in range(3)]
        into = np.all([q >= 0 for q in side], 0) | np.all([q <= 0 for q in side], 0)
        seen[lo[1]:hi[1] + 1, lo[0]:hi[0] + 1] |= into
    last, r = seen, 0
    while seen.any():
        last, r = seen, r + 1
        inner = np.zeros_like(seen)
        inner[1:-1, 1:-1] = seen[1:-1, 1:-1] & seen[:-2, 1:-1] & seen[2:, 1:-1] & seen[1:-1, :-2] & seen[1:-1, 2:]
        if r % 2:  # every other time the corners too, which keeps the spot round
            inner[1:-1, 1:-1] &= seen[:-2, :-2] & seen[2:, 2:] & seen[:-2, 2:] & seen[2:, :-2]
        seen = inner
    y, x = np.argwhere(last)[0]
    return Vector(((x + 0.5) / cells, (y + 0.5) / cells)), r * 0.85 / cells


def dress(bm, faces, lids, slot, first, was):
    """A closed cup wears the shell of its own limb: a round spot of that limb's picture. For every such
    face of the uncut skin: where its corners were, and their places in the picture."""
    layer = bm.loops.layers.uv.active
    shell = [f for f in faces if f.material_index == slot]
    corners = [[tuple(f.loops[k][layer].uv) for k in (0, i, i + 1)] for f in shell for i in range(1, len(f.loops) - 1)]
    place, room = clear_spot(corners)
    flat = sum(abs((Vector(b) - Vector(a)).cross(Vector(c) - Vector(a))) for a, b, c in corners) / 2
    scale = (flat / sum(f.calc_area() for f in shell)) ** 0.5  # picture per metre
    out = {}
    for cup, way in lids:
        lid = [f for f in faces if f.material_index != slot and any(v in cup for v in f.verts)]
        if not lid:
            continue
        a = way.orthogonal().normalized()
        b = way.cross(a)
        spots = {v: Vector((v.co.dot(a), v.co.dot(b))) for f in lid for v in f.verts}
        middle = sum(spots.values(), Vector((0, 0))) / len(spots)
        wide = max((q - middle).length for q in spots.values()) or 1.0
        size = min(scale, room / wide)
        for f in lid:
            out[f[first]] = [(was.get(v, v.co), place + (spots[v] - middle) * size) for v in f.verts]
    return out


def solid(mesh, arm, thick=0.035, sink=0.012):
    """thick: how much a plate gains, as a share of the breast's length. sink: how far under its mouth a cup is closed."""
    me = mesh.data
    slot = next(i for i, m in enumerate(me.materials) if m.name.endswith("_Chitin"))
    limbs = moving(mesh, arm, slot)
    bm = bmesh.new()
    bm.from_mesh(me)
    bm.transform(mesh.matrix_world)
    before = [v.co.copy() for v in bm.verts]
    first = bm.faces.layers.int.new("first")
    for f in bm.faces:
        f[first] = f.index
    bmesh.ops.remove_doubles(bm, verts=bm.verts, dist=1e-5)  # the seams of the picture cut the skin
    bm.normal_update()
    bm.verts.index_update()
    bm.faces.index_update()
    bm.faces.ensure_lookup_table()
    hangs = bm.verts.layers.deform.active
    names = [g.name for g in mesh.vertex_groups]
    found = []
    for faces in pieces(bm, slot):
        verts = list({v for f in faces for v in f.verts})
        bone = names[max(verts[0][hangs].items(), key=lambda q: q[1])[0]]
        found.append((bone, faces, verts))
    breast = max((v for b, _, v in found if b == "Thorax"), key=lambda vs: np.ptp([v.co.y for v in vs]))
    spots = np.array([v.co for v in breast])
    axis, long = Vector(spots.mean(0)), float(np.ptp(spots[:, 1]))
    moves, counts, worn = {}, [0, 0], {}
    for bone, faces, verts in found:
        if len(faces) < 150 or "Head" in bone or "Wing" in bone:
            continue
        shell, room = hull([v.co for v in verts])
        volume = abs(sum(f.calc_area() * f.normal.dot(f.calc_center_median() - verts[0].co) for f in faces)) / 3
        if volume < room * PLATE:
            if bone != "Thorax":
                continue
            mine = {f.index for f in faces}
            others = BVHTree.FromPolygons([v.co for v in bm.verts], [[v.index for v in f.verts] for f in bm.faces if f.index not in mine])
            made = plate(verts, others, limbs, axis, thick * long)
            counts[0] += 1
        elif bone != "Thorax" and "Abdomen" not in bone:
            made, lids = cups(verts, faces, shell, sink)
            worn[len(worn)] = (faces, lids)
            counts[1] += bool(made)
        else:
            continue
        moves.update(made)
    was = {v: v.co.copy() for v in moves}
    for v, m in moves.items():
        v.co += m
    bm.normal_update()
    # Closed cups wear shell.
    layer, cut = me.uv_layers.active.data, [mesh.matrix_world @ v.co for v in me.vertices]
    dressed = 0
    for faces, lids in worn.values():
        for i, spots in dress(bm, faces, lids, slot, first, was).items():
            p = me.polygons[i]
            p.material_index = slot
            dressed += 1
            for li in p.loop_indices:
                co = cut[me.loops[li].vertex_index]
                layer[li].uv = min(spots, key=lambda q: (q[0] - co).length_squared)[1]
    # Back onto the cut skin, with the new way every moved point and its neighbours face.
    near = {q for v in moves for f in v.link_faces for q in f.verts}
    turned = {tuple(was.get(v, v.co)): v for v in near}
    keys = list(turned.items())
    tree = KDTree(len(keys))
    for i, (co, _) in enumerate(keys):
        tree.insert(co, i)
    tree.balance()
    normals = [n.vector.copy() for n in me.corner_normals]
    back, turn = mesh.matrix_world.inverted(), mesh.matrix_world.to_3x3().transposed()
    fresh = {}
    for i, co in enumerate(before):
        _, k, gap = tree.find(co)
        if gap < 2e-5:
            v = keys[k][1]
            me.vertices[i].co = back @ v.co
            fresh[i] = (turn @ v.normal).normalized()
    for i, loop in enumerate(me.loops):
        if loop.vertex_index in fresh:
            normals[i] = fresh[loop.vertex_index]
    me.update()
    me.normals_split_custom_set(normals)
    bm.free()
    print("SOLID plates", counts[0], "cups", counts[1], "lids", dressed, "faces, points", len(moves), "longest", round(max(m.length for m in moves.values()) / long, 3) if moves else 0)
