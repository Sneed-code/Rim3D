"""The blood and the fear of the executions' films, as in the first film: a stain that spreads in cloth and skin from the wound, a pool that
grows under it, drops as the point comes out, a wet point; a face in terror until the end. It stands in for the game's own gore. Used by blowfilm.py --scene."""
import math
import numpy as np, bpy, bmesh
from mathutils import Vector
import rend as R
from blow import *


def wet(name="blood", patchy=False):
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Base Color"].default_value = (.042, .0012, .0010, 1); b.inputs["Roughness"].default_value = .12
    t = n.nodes.new("ShaderNodeTexNoise"); t.inputs["Scale"].default_value = 60; x = n.nodes.new("ShaderNodeBump"); x.inputs["Strength"].default_value = .12; n.links.new(t.outputs[0], x.inputs["Height"]); n.links.new(x.outputs[0], b.inputs["Normal"])
    if patchy: s = n.nodes.new("ShaderNodeTexNoise"); s.inputs["Scale"].default_value = 45; s.inputs["Detail"].default_value = 5; q = n.nodes.new("ShaderNodeMath"); q.operation = "GREATER_THAN"; q.inputs[1].default_value = .44; c = n.nodes.new("ShaderNodeTexCoord"); n.links.new(c.outputs["Object"], s.inputs[0]); n.links.new(s.outputs[0], q.inputs[0]); n.links.new(q.outputs[0], b.inputs["Alpha"])
    return m


def soaked(m):
    """Blood on what is worn and on the skin: a painted share a vertex, its edge broken up."""
    n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); at = n.nodes.new("ShaderNodeAttribute"); at.attribute_name = "blood"; ns = n.nodes.new("ShaderNodeTexNoise"); ns.inputs["Scale"].default_value = 26; ns.inputs["Detail"].default_value = 6
    s = n.nodes.new("ShaderNodeMath"); s.operation = "MULTIPLY_ADD"; s.inputs[1].default_value = 2.4; n.links.new(at.outputs["Fac"], s.inputs[0]); q = n.nodes.new("ShaderNodeMath"); q.operation = "MULTIPLY"; q.inputs[1].default_value = -1.5; n.links.new(ns.outputs[0], q.inputs[0]); n.links.new(q.outputs[0], s.inputs[2])
    c = n.nodes.new("ShaderNodeClamp"); n.links.new(s.outputs[0], c.inputs[0]); src = b.inputs["Base Color"].links[0].from_socket; x = n.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.inputs[7].default_value = (.075, .002, .0015, 1); n.links.new(c.outputs[0], x.inputs[0]); n.links.new(src, x.inputs[6]); n.links.new(x.outputs[2], b.inputs["Base Color"])
    r = n.nodes.new("ShaderNodeMix"); r.inputs[2].default_value = b.inputs["Roughness"].default_value; r.inputs[3].default_value = .2; n.links.new(c.outputs[0], r.inputs[0]); n.links.new(r.outputs[0], b.inputs["Roughness"])


def terror(size):
    """The skin's own offsets for a face in terror (MakeHuman's units)."""
    from body import T, B
    out = np.zeros((len(B["coord"]), 3)); k = 18. * size / 16.5
    for u, w in (("mouth-open", .75), ("mouth-retraction", .7), ("eyebrows-left-inner-up", 1.), ("eyebrows-right-inner-up", 1.), ("eye-left-opened-up", .6), ("eye-right-opened-up", .6), ("neck-platysma", .7), ("mouth-depression", .4)):
        q = f"targets/expression/units/caucasian/{u}"
        if q + ".index" in T.files: out[T[q + ".index"]] += T[q + ".vector"] * (w * 1e-3) * k
    return np.stack([out[:, 0], -out[:, 2], out[:, 1]], -1) * .1


class Bleeds(R.Fig):
    """The one on the ground."""
    def __init__(s, b, size):
        super().__init__(b); s.fear = terror(size); s.rest = [np.array(p["v"], float) for p in b["parts"]]; s.where = None
        for o in s.o:
            for m in o.data.materials: soaked(m)
            o.data.attributes.new("blood", "FLOAT", "POINT")
        s.wet = wet(); r = np.random.default_rng(3); s.rng = r; n = 96; s.q = np.linspace(0, 2 * np.pi, n, endpoint=False); s.e = 1 + sum(r.uniform(.03, .16) / k ** .6 * np.sin(k * s.q + r.uniform(0, 6)) for k in range(2, 12)); me = bpy.data.meshes.new("pool")
        me.from_pydata([(0, 0, 0)] * (3 * n + 1), [], [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)] + [(1 + j * n + k, 1 + (j + 1) * n + k, 1 + (j + 1) * n + (k + 1) % n, 1 + j * n + (k + 1) % n) for j in range(2) for k in range(n)]); me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); me.materials.append(s.wet); s.pool = bpy.data.objects.new("pool", me); R.sc.collection.objects.link(s.pool)
        s.ball, s.blot, s.drops = bpy.data.meshes.new("drop"), bpy.data.meshes.new("blot"), []
        for me, make in ((s.ball, lambda bm: bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.)), (s.blot, lambda bm: bmesh.ops.create_circle(bm, cap_ends=True, segments=14, radius=1.))): bm = bmesh.new(); make(bm); bm.to_mesh(me); bm.free(); me.materials.append(s.wet)

    def wound(s, D, X, point):
        """Where on the body at rest a point touches it, and which bone it goes with."""
        near = []
        for v, w, p in zip(R.skin(s.b, D, X), s.rest, s.b["parts"]): d = np.linalg.norm(v - point, axis=1); i = int(d.argmin()); near.append((d[i], tuple(w[i]), int(p["W"][i].argmax())))
        _, at, s.bone = min(near); s.where = np.array(at)

    def there(s, D, X): return (s.where - s.b["head"][s.bone]) @ D[s.bone].T + X[s.bone]

    def show(s, D, X, wide, pool, fear):
        s.b["parts"][0]["v"] = s.rest[0] + s.fear[:len(s.rest[0])] * fear; s.set(D, X); s.b["parts"][0]["v"] = s.rest[0]
        for o, v in zip(s.o, s.rest): o.data.attributes["blood"].data.foreach_set("value", (np.clip(1.25 - np.linalg.norm(v - s.where, axis=1) / wide, 0, 1) if wide > 0 else np.zeros(len(v))).astype("f4"))
        x, y, _ = s.there(D, X); s.pool.hide_render = pool < .01; e = s.e ** min(1.6, .6 + pool * 2); s.pool.data.vertices.foreach_set("co", np.array([(x, y, .006)] + [(x + pool * f * np.cos(q) * g, y + pool * f * np.sin(q) * g, h) for f, h in ((.8, .006), (.96, .005), (1., .0005)) for q, g in zip(s.q, e)], "f4").ravel()); s.pool.data.update()

    def spray(s, t0, at, way, n, speed, wide, size=.006, lasts=.05):
        """Drops thrown from a place; each falls and leaves a blot."""
        for _ in range(n):
            v = way * speed * s.rng.uniform(.35, 1.1) + s.rng.normal(size=3) * wide; t = t0 + s.rng.uniform(0, lasts); h = max(at[2], .02); fall = (v[2] + math.sqrt(v[2] ** 2 + 19.6 * h)) / 9.8; o, q = bpy.data.objects.new("d", s.ball), bpy.data.objects.new("b", s.blot); R.sc.collection.objects.link(o); R.sc.collection.objects.link(q); s.drops.append((t, np.array(at) + s.rng.normal(size=3) * .01, v, t + fall, size * .55 * s.rng.lognormal(0, .45), o, q))

    def fall(s, t):
        for t0, p, v, t1, r, o, q in s.drops:
            o.hide_render = bool(not t0 <= t < t1); q.hide_render = bool(t < t1)
            if t0 <= t < t1: u = t - t0; o.location = p + v * u - np.array([0, 0, 4.9 * u * u]); w = v - np.array([0, 0, 9.8 * u]); o.scale = (r, r, r * (1 + .22 * np.linalg.norm(w))); o.rotation_euler = Vector(w).to_track_quat("Z", "Y").to_euler()
            elif t >= t1: e = p + v * (t1 - t0); k = np.hypot(*v[:2]); q.location = (e[0], e[1], .0035); q.scale = (r * (2 + .9 * k), r * 2.1, 1); q.rotation_euler = (0, 0, math.atan2(v[1], v[0]))
