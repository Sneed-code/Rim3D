"""Guards in white and gold plate for the preview pictures: rigid plates cut from the shape of the game's own male body.

    python3 guards.py --bodies .../Saved/MakeHuman --helmet Apparel_CataphractHelmet.glb --rifle Gun_ChargeRifle.glb --out DIR

Each plate is the convex outline of the body between two heights along a bone, a little larger, with a turned gold rim. The helmet is the game's Cataphract helmet, repainted. Names: P_guard_M9x.
"""
import argparse
import math
import os
import sys

import bpy
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import people  # noqa: E402
from people import rx, ry

# name, bones whose skin it covers, bone it is measured along, from/to along it (0 head, 1 tail), gap at both ends, swell in the middle
PLATES = [
    ("chest", ("spine_03", "clavicle_l", "clavicle_r", "spine_02"), "spine_02", .15, 2.55, .030, .040, .022),
    ("belly", ("spine_01", "spine_02"), "spine_01", .42, 1.25, .016, .022, .004),
    ("hips", ("pelvis", "spine_01", "thigh_l", "thigh_r"), "pelvis", -.72, .62, .034, .026, .006),
]
for s in "lr":
    PLATES += [
        ("arm_" + s, ("upperarm_" + s,), "upperarm_" + s, .46, .92, .020, .016, .008),
        ("fore_" + s, ("lowerarm_" + s,), "lowerarm_" + s, .12, .92, .026, .016, .008),
        ("thigh_" + s, ("thigh_" + s,), "thigh_" + s, .22, .82, .024, .018, .010),
        ("knee_" + s, ("thigh_" + s, "calf_" + s), "calf_" + s, -.10, .16, .030, .034, .014),
        ("shin_" + s, ("calf_" + s,), "calf_" + s, .20, .86, .022, .024, .008),
        ("ankle_" + s, ("calf_" + s, "foot_" + s), "calf_" + s, .84, 1.02, .020, .022, .004),
    ]


def shell(m, points, origin, axis, side, z0, z1, gap0, gap1, swell, mat="G_PLATE", rows=9, n=40):
    """A plate round `points` between two heights along `axis`: the convex outline of the body, so no muscle or skin detail shows.
    Raised lip and gold edge at both ends, a sunk line round the middle."""
    up = axis.normalized()
    x = (side - up * side.dot(up)).normalized()
    y = up.cross(x)
    local = [((p - origin).dot(x), (p - origin).dot(y), (p - origin).dot(up)) for p in points]
    span = z1 - z0
    outline = []
    for j in range(rows + 1):
        t = j / rows
        h = z0 + span * t
        near = [q for q in local if abs(q[2] - h) < max(.022, abs(span) * .09)]
        if len(near) < 8:
            near = sorted(local, key=lambda q: abs(q[2] - h))[:40]
        cx = (max(q[0] for q in near) + min(q[0] for q in near)) / 2
        cy = (max(q[1] for q in near) + min(q[1] for q in near)) / 2
        reach = [max((q[0] - cx) * math.cos(g) + (q[1] - cy) * math.sin(g) for q in near) for g in (2 * math.pi * k / n for k in range(n))]
        outline.append((cx, cy, reach, h))
    # Rows run into each other smoothly.
    for _ in range(3):
        outline = [(sum(o[0] for o in w) / 3, sum(o[1] for o in w) / 3, [sum(o[2][k] for o in w) / 3 for k in range(n)], outline[j][3])
                   for j, w in enumerate([(outline[max(0, j - 1)], outline[j], outline[min(rows, j + 1)]) for j in range(rows + 1)])]

    def ring(t, extra):
        f = t * rows
        i = min(rows - 1, int(f))
        f -= i
        a, b = outline[i], outline[i + 1]
        mix = lambda p, q: p + (q - p) * f
        off = gap0 + (gap1 - gap0) * t
        off += swell * math.sin(math.pi * t) + extra
        out = []
        for k in range(n):
            g = 2 * math.pi * k / n
            rr = mix(a[2][k], b[2][k]) + off
            u, v = mix(a[0], b[0]) + rr * math.cos(g), mix(a[1], b[1]) + rr * math.sin(g)
            out.append(tuple(origin + x * u + y * v + up * mix(a[3], b[3])))
        return out
    e = min(.12, .012 / abs(span))
    prof = [(0, -.016, "G_GOLD"), (0, .004, "G_GOLD"), (e, .004, mat), (e * 1.5, 0, mat)]
    prof += [(e * 1.5 + (1 - 3 * e) * q / 10, 0, mat) for q in range(1, 6)]
    prof += [(.5 + e * .35, -.004, mat), (.5 + e * .9, 0, mat)] if abs(span) > .16 else []
    prof += [(e * 1.5 + (1 - 3 * e) * q / 10, 0, mat) for q in range(6, 11)]
    prof += [(1 - e, .004, "G_GOLD"), (1, .004, "G_GOLD"), (1, -.016, "G_GOLD")]
    prof = [q for i, q in enumerate(prof) if i == 0 or q[0] >= prof[i - 1][0] - 1e-6]
    rings = [ring(t, ex) for t, ex, _ in prof]
    flip = span < 0
    for (lo, hi), (_, _, mt) in zip(zip(rings, rings[1:]), prof):
        for k in range(n):
            q = [lo[k], lo[(k + 1) % n], hi[(k + 1) % n], hi[k]]
            m.face(q[::-1] if flip else q, mt, smooth=True)


def skin(body, bones):
    groups = {g.index: g.name for g in body.vertex_groups}
    out = []
    for v in body.data.vertices:
        g = max(v.groups, key=lambda q: q.weight, default=None)
        if g is not None and groups[g.group] in bones:
            out.append(body.matrix_world @ v.co)
    return out


def hung(ob, rig, bone):
    bpy.context.scene.collection.objects.link(ob)
    ob.vertex_groups.new(name=bone).add(range(len(ob.data.vertices)), 1, "REPLACE")
    ob.data.transform(rig.matrix_world.inverted())
    ob.parent = rig
    ob.modifiers.new("a", "ARMATURE").object = rig
    return ob


def plates(body, rig):
    from kit import Mesh
    out = []
    for name, bones, along, t0, t1, g0, g1, swell in PLATES:
        b = rig.data.bones[along]
        head = rig.matrix_world @ b.head_local
        axis = (rig.matrix_world @ b.tail_local) - head
        if along in ("spine_01", "spine_02", "pelvis"):
            axis = Vector((0, 0, axis.length if along != "pelvis" else .12))
        pts = skin(body, bones)
        if name == "hips":  # legs taper off at once, so the plate reads as a short skirt and nothing of the body shows
            pts = [p for p in pts if p.z > head.z - .13]
        m = Mesh()
        shell(m, pts, head, axis, Vector((1, 0, 0)), t0 * axis.length, t1 * axis.length, g0, g1, swell)
        out.append(hung(m.build(name), rig, {"chest": "spine_03", "belly": "spine_01", "hips": "pelvis"}.get(name, along)))
    for s, sg in (("l", 1), ("r", -1)):
        up = rig.data.bones["upperarm_" + s]
        p = rig.matrix_world @ up.head_local
        d = ((rig.matrix_world @ up.tail_local) - p).normalized()
        m = Mesh()  # pauldron: a ribbed dome over the shoulder, a second lame below it
        side = Vector((0, 1, 0))
        nrm = side.cross(d).normalized()
        nrm = nrm if nrm.z > 0 else -nrm
        for (at, r0, long), mt in (((.035, .102, .105), "G_PLATE"), ((.105, .088, .085), "G_PLATE")):
            c = p + d * at
            fn = lambda u, v, c=c, r0=r0, long=long: tuple(c + nrm * (r0 * math.cos((u - .5) * 3.5) * math.cos((v - .5) * 2.1)) + side * (r0 * 1.05 * math.sin((u - .5) * 3.5))
                                                          + d * (long * math.sin((v - .5) * 2.1)))
            m.grid(fn, 22, 12, mt)
            for v in (0, 1):
                m.tube([fn(i / 22, v) for i in range(23)], .006, "G_GOLD", 6)
            for u in (0, 1):
                m.tube([fn(u, i / 12) for i in range(13)], .006, "G_GOLD", 6)
        out.append(hung(m.build("pauldron_" + s), rig, "upperarm_" + s))
        # Boot: the outline of the foot at each height, on a thick sole.
        f = skin(body, ("foot_" + s, "ball_" + s))
        low = min(q.z for q in f)
        m = Mesh()
        o = Vector((sum(q.x for q in f) / len(f), sum(q.y for q in f) / len(f), low))
        shell(m, f, o, Vector((0, 0, 1)), Vector((1, 0, 0)), -.03, .012, .02, .02, 0, "G_VISOR", rows=2, n=48)
        shell(m, f, o, Vector((0, 0, 1)), Vector((1, 0, 0)), .006, .075, .014, .010, .002, "G_PLATE", rows=6, n=48)
        out.append(hung(m.build("boot_" + s), rig, "foot_" + s))
        # Tassets: two flaps over the top of the thigh.
        th = rig.matrix_world @ rig.data.bones["thigh_" + s].head_local
        m = Mesh()
        for yy, dy in ((-.145, -1), (.125, 1)):
            fn = lambda u, v, yy=yy, dy=dy: (th.x + sg * .015 + (u - .5) * .15 * (1 - .22 * v), th.y + yy + dy * (.018 * math.sin(math.pi * v) - .03 * (2 * u - 1) ** 2), th.z + .06 - .2 * v)
            m.grid(fn, 10, 8, "G_PLATE")
            m.tube([fn(u, v) for u, v in [(0, i / 6) for i in range(7)] + [(i / 6, 1) for i in range(1, 7)] + [(1, 1 - i / 6) for i in range(1, 7)]], .006, "G_GOLD", 6)
        out.append(hung(m.build("tasset_" + s), rig, "pelvis"))
    neck = rig.matrix_world @ rig.data.bones["neck_01"].head_local
    m = Mesh()
    for i in range(4):
        z = neck.z - .005 + .024 * i
        rr = .098 - .009 * i
        m.tube([(neck.x + rr * math.cos(q * math.pi / 14), neck.y - .006 * i + rr * 1.05 * math.sin(q * math.pi / 14), z) for q in range(29)], .016, "G_SUIT", 8)
    out.append(hung(m.build("collar"), rig, "neck_01"))
    return out


GRIP = Matrix(((0, 1, 0, 0), (0, 0, -1, 0), (-1, 0, 0, 0), (0, 0, 0, 1)))  # the model points along +x; carried muzzle down, top ahead


def boxes(rig):
    """Belt with pouches, a back unit, a chest lamp and the slung rifle, in world space of the rest pose."""
    from kit import Mesh
    m = Mesh()
    p = lambda b: rig.matrix_world @ rig.data.bones[b].head_local
    hip, chest = p("pelvis"), p("spine_03")
    ring = [(hip.x + .182 * math.cos(a), hip.y + .005 + .142 * math.sin(a), hip.z + .055) for a in [2 * math.pi * i / 36 for i in range(37)]]
    m.tube(ring, .026, "G_SUIT", 6)
    for i, a in enumerate((-150, -125, -62, -38, 20, 160, 60, 120)):
        c, s = math.cos(math.radians(a)), math.sin(math.radians(a))
        x, y = hip.x + .205 * c, hip.y + .16 * s
        m.box(x - .036, x + .036, y - .03, y + .03, hip.z - .02, hip.z + .1, "G_SUIT")
        m.box(x - .038, x + .038, y - .033, y + .033, hip.z + .07, hip.z + .085, "G_GOLD")
    m.box(hip.x - .045, hip.x + .045, hip.y - .172, hip.y - .13, hip.z + .02, hip.z + .09, "G_GOLD")
    m.box(chest.x - .15, chest.x + .15, chest.y + .10, chest.y + .22, chest.z - .16, chest.z + .16, "G_PLATE")
    for x in (-.08, .08):
        m.tube([(chest.x + x, chest.y + .235, chest.z - .15), (chest.x + x, chest.y + .235, chest.z + .13)], .035, "G_SUIT", 10)
    return m


def rifle(path):
    """The game's charge rifle, muzzle down (-z), grip at the origin."""
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    parts = [o for o in bpy.data.objects if o not in before and o.type == "MESH"]
    for ob in parts:
        ob.data.transform(GRIP @ ob.matrix_world)
        ob.parent = None
        ob.matrix_world = Matrix()
        for i in range(len(ob.data.materials)):
            ob.data.materials[i] = bpy.data.materials.get("G_RIFLE") or bpy.data.materials.new("G_RIFLE")
    return parts


def to_object(mesh, name, matrix=None):
    ob = mesh.build(name)
    if matrix:
        ob.data.transform(matrix)
    bpy.context.scene.collection.objects.link(ob)
    return ob


def helmet(path, rig):
    before = set(bpy.data.objects)
    bpy.ops.import_scene.gltf(filepath=path)
    new = [o for o in bpy.data.objects if o not in before]
    ob = next(o for o in new if o.type == "MESH")
    ob.data.transform(ob.matrix_world)
    ob.parent = None
    ob.matrix_world = Matrix()
    for i, m in enumerate(ob.data.materials):
        ob.data.materials[i] = bpy.data.materials.get("G_HELMET") or bpy.data.materials.new("G_HELMET")
    ob.data.materials.append(bpy.data.materials.get("G_GOLD"))
    ob.data.materials.append(bpy.data.materials.new("G_VISOR") if "G_VISOR" not in bpy.data.materials else bpy.data.materials["G_VISOR"])
    head = rig.matrix_world @ rig.data.bones["head"].head_local
    ob.data.transform(Matrix.Translation((head.x, head.y - .012, head.z + .098)) @ Matrix.Scale(.93, 4))
    # A raised comb from brow to nape, as in the concept.
    top = max(v.co.z for v in ob.data.vertices)
    me = bpy.data.meshes.new("comb")
    vs, fs = [], []
    for i in range(15):
        a = math.radians(-20 + 150 * i / 14)
        for rr, w in ((.115, .022), (.166, .011)):
            for s in (-1, 1):
                vs.append((head.x + s * w, head.y - .012 - rr * math.cos(a) * 1.02, top - .148 + rr * math.sin(a) * 1.0))
    for i in range(14):
        a, b = i * 4, i * 4 + 4
        fs += [(a, b, b + 2, a + 2), (a + 1, a + 3, b + 3, b + 1), (a + 2, b + 2, b + 3, a + 3)]
    fs += [(0, 2, 3, 1), (56, 57, 59, 58)]
    me.from_pydata(vs, [], fs)
    me.materials.append(bpy.data.materials["G_PLATE"])
    comb = bpy.data.objects.new("comb", me)
    bpy.context.scene.collection.objects.link(comb)
    return [ob, comb]


def pose(kind):
    d = {b: Matrix() for b in ("pelvis", "spine_01", "spine_02", "spine_03", "neck_01")}
    d["head"] = Matrix.Rotation(math.radians((18, -10)[kind]), 4, "Z") @ rx(6)
    for s, sg in (("l", 1), ("r", -1)):
        d["thigh_" + s] = ry(-sg * 5) @ rx(-3 if s == "l" else 4)
        d["calf_" + s] = ry(-sg * 3) @ rx(4)
        d["foot_" + s] = d["ball_" + s] = Matrix.Rotation(math.radians(sg * 14), 4, "Z")
        d["clavicle_" + s] = Matrix()
        d["upperarm_" + s] = rx(6) @ ry(sg * 33)
        d["lowerarm_" + s] = rx(-10) @ ry(sg * 36)
        d["hand_" + s] = d["lowerarm_" + s]
    # One hand rests ahead on the rail, or both hold the rifle across the chest.
    if kind == 0:
        d["upperarm_l"] = rx(-16) @ ry(30)
        d["lowerarm_l"] = rx(-52) @ ry(33)
        d["hand_l"] = rx(-25) @ ry(33)
    return d


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--bodies", required=True)
    ap.add_argument("--helmet", required=True)
    ap.add_argument("--rifle", required=True)
    ap.add_argument("--out", required=True)
    a = ap.parse_args()
    for kind in (0, 1):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        rig, parts = people.load_gender(a.bodies, "M")
        body = parts["body"]
        for k, o in list(parts.items()):
            if k != "body":
                bpy.data.objects.remove(o)
        if body.data.shape_keys:
            body.shape_key_clear()
        bpy.context.view_layer.update()
        figure = plates(body, rig)
        rigid = helmet(a.helmet, rig)
        gear = to_object(boxes(rig), "gear")
        for o in rigid + [gear]:
            g = o.vertex_groups.new(name="head" if o is not gear else "pelvis")
            g.add(range(len(o.data.vertices)), 1, "REPLACE")
            if o is gear:
                back = rig.matrix_world @ rig.data.bones["spine_03"].head_local
                up = [v.index for v in o.data.vertices if v.co.z > back.z - .2]
                g.remove(up)
                o.vertex_groups.new(name="spine_03").add(up, 1, "REPLACE")
            o.data.transform(rig.matrix_world.inverted())
            o.parent = rig
            o.modifiers.new("a", "ARMATURE").object = rig
        people.tidy(body, "G_SUIT")
        figure += [body, gear] + rigid
        bpy.context.view_layer.update()
        people.apply_pose(rig, pose(kind))
        bpy.context.view_layer.update()
        hand = rig.matrix_world @ rig.pose.bones["hand_r"].matrix.translation
        fore = (hand - rig.matrix_world @ rig.pose.bones["lowerarm_r"].matrix.translation).normalized()
        grip = hand + fore * .08
        dg = bpy.context.evaluated_depsgraph_get()
        baked = []
        for o in figure:
            me = bpy.data.meshes.new_from_object(o.evaluated_get(dg))
            me.transform(o.matrix_world)
            for u in me.uv_layers[:1]:
                u.name = "UVMap"
            baked.append(bpy.data.objects.new("b", me))
        for o in baked:
            bpy.context.scene.collection.objects.link(o)
        for o in rifle(a.rifle):
            o.data.transform(Matrix.Translation((grip.x, grip.y - .02, grip.z)) @ rx(-14))
            baked.append(o)
        low = min(v.co.z for o in baked for v in o.data.vertices)
        for o in baked:
            o.data.transform(Matrix.Translation((0, 0, -low)))
        with bpy.context.temp_override(active_object=baked[0], object=baked[0], selected_editable_objects=baked, selected_objects=baked):
            bpy.ops.object.join()
        o = baked[0]
        o.name = "P_guard_M9%d" % kind
        bpy.data.libraries.write(os.path.join(a.out, o.name + ".blend"), {o}, fake_user=True)
        print("FIGURE", o.name, len(o.data.polygons), [round(v, 2) for v in o.dimensions], [m.name for m in o.data.materials], flush=True)


if __name__ == "__main__":
    main()
