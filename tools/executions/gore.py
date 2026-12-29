"""The blood and the fear of the executions' films, as in the first film: a stain that spreads in cloth and skin from the wound, a pool that
grows under it, drops as the point comes out, a wet point; a face in terror until the end. It stands in for the game's own gore. Used by blowfilm.py --scene."""
import math
import numpy as np, bpy, bmesh
from mathutils import Vector
import rend as R
from blow import *


def unit(v): return v / (np.linalg.norm(v) + 1e-9)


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


class Parts(Bleeds):
    """Someone whose head can come off, or be broken in. The skin and all it wears are cut in two at the neck, and the cut ends closed with flesh (EXECUTION_TEX/cut.png)."""
    def __init__(s, b, size, tex, off=True):
        b = dict(b, parts=[dict(p) for p in b["parts"]]); super().__init__(b, size); H = b["head"]; neck, head = H[I["neck_01"]], H[I["head"]]; s.up = unit(head - neck); s.cut = neck + (head - neck) * .42; s.size = size; s.stain = [np.zeros(len(v)) for v in s.rest]; s.split = s.halves(tex) if off else None

    def halves(s, tex):
        out = []
        for i, (o, p) in enumerate(zip(list(s.o), s.b["parts"])):
            if not ((s.rest[i] - s.cut) @ s.up > 0).any(): out.append(None); continue
            pieces = []; at = s.cut - s.up * (9 if "/hair/" in p.get("dir", "") else 0)     # hair goes with the head, however long
            for sign in (1, -1):
                bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=Vector(at), plane_no=Vector(s.up * -sign), clear_outer=True); me = o.data.copy(); bm.to_mesh(me); bm.free(); q = o.copy(); q.data = me; R.sc.collection.objects.link(q); v = np.array([x.co for x in me.vertices]).reshape(-1, 3)
                if len(v) == 0: pieces.append(None); bpy.data.objects.remove(q); continue
                d, g = np.empty((len(v), 2), int), np.empty((len(v), 2))
                for lo in range(0, len(v), 4000): dd = ((v[lo:lo + 4000, None] - s.rest[i][None]) ** 2).sum(-1); idx = np.argpartition(dd, 1, 1)[:, :2]; d[lo:lo + 4000] = idx; g[lo:lo + 4000] = np.sqrt(np.take_along_axis(dd, idx, 1))
                wt = 1 / (g + 1e-6); wt /= wt.sum(1, keepdims=True); pieces.append((q, v, (p["W"][d] * wt[..., None]).sum(1), sign)); q.hide_render = True
            out.append(pieces)
        s.caps = []; rng = np.random.default_rng(5)
        for _, v, _, sign in out[0]:
            r = v[np.abs((v - s.cut) @ s.up) < 2e-4]; r = r[np.linalg.norm(r - s.cut, axis=1) < .12]; c = r.mean(0); x = unit(np.cross(s.up, [1., 0, 0])); y = np.cross(s.up, x); an = np.arctan2((r - c) @ y, (r - c) @ x); r = r[np.argsort(an)]; an = np.sort(an); n, rings = 48, 9; q = np.linspace(-np.pi, np.pi, n, endpoint=False); far = np.interp(q, an, np.linalg.norm(r - c, axis=1), period=2 * np.pi); V, U = [c - s.up * sign * .004], [(.75, .5)]
            for j in range(1, rings + 1):
                f = j / rings
                for k in range(n): bump = (.004 * np.sin(5 * q[k] + j) + rng.normal() * .0018) * (1 - f) + .010 * (1 - f * f); V.append(c + (x * np.cos(q[k]) + y * np.sin(q[k])) * far[k] * f * (1.012 if j == rings else 1) + s.up * sign * bump * .6); U.append((.75 + .215 * f * np.cos(q[k]), .5 + .43 * f * np.sin(q[k])))
            F = [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)] + [(1 + j * n + k, 1 + (j + 1) * n + k, 1 + (j + 1) * n + (k + 1) % n, 1 + j * n + (k + 1) % n) for j in range(rings - 1) for k in range(n)]
            me = bpy.data.meshes.new("cap"); me.from_pydata([tuple(z) for z in V], [], F); uv = me.uv_layers.new(); idx = np.zeros(len(me.loops), int); me.loops.foreach_get("vertex_index", idx); uv.data.foreach_set("uv", np.array(U, "f4")[idx].ravel()); me.polygons.foreach_set("use_smooth", [True] * len(F))
            m = bpy.data.materials.new("flesh"); m.use_nodes = True; N_ = m.node_tree; b = next(z for z in N_.nodes if z.type == "BSDF_PRINCIPLED"); t = N_.nodes.new("ShaderNodeTexImage"); t.image = R.img(tex + "/cut.png"); N_.links.new(t.outputs[0], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = .22; me.materials.append(m)
            o = bpy.data.objects.new("cap", me); R.sc.collection.objects.link(o); o.hide_render = True; W = np.zeros((len(V), len(BONES))); W[:, I["neck_01"]] = 1; s.caps.append((o, np.array(V), W, sign))
        return out

    def soak(s, where, much, wide):
        """Blood about a place on the body at rest: it only ever grows."""
        for i, v in enumerate(s.rest): s.stain[i] = np.maximum(s.stain[i], np.clip(1.25 - np.linalg.norm(v - where, axis=1) / max(wide, 1e-3), 0, 1) * much)

    def show(s, D, X, fear=0., head=None, broken=None, pool=(0, 0, 0)):
        """head: (turn, place) of the loose head's bone, once it is off. broken: (how far, the way of the blow, where): the skull given in."""
        H = s.b["head"]
        def put(o, v, W, D=D, X=X):
            q = np.zeros_like(v)
            for n in np.nonzero(W.max(0) > 1e-4)[0]: m = W[:, n] > 1e-4; q[m] += W[m, n][:, None] * ((v[m] - H[n]) @ D[n].T + X[n])
            if broken and broken[0] > 0:
                u, way, c = broken; hd = W[:, I["head"]]; side = unit(np.cross(way, [.3, .2, 1.])); up = np.cross(side, way); r = q - c; al = r @ way; out = np.linalg.norm(r - np.outer(al, way), axis=1); gone = u * hd * np.clip(1.15 - out / (.16 * s.size), 0, 1); lump = .012 * np.sin(q @ side * 95) * np.sin(q @ up * 80 + 1); low = c @ way + .055 * s.size
                q = q + np.outer((np.maximum(q @ way, low - .055 + lump) - q @ way) * gone, way) + (r - np.outer(al, way)) * (.35 * u * hd * np.clip(1.4 - out / (.2 * s.size), 0, 1))[:, None]; q[:, 2] = np.maximum(q[:, 2], .006)
            o.data.vertices.foreach_set("co", q.astype("f4").ravel()); o.data.update()
        def whole(o, v): M, at = head; o.data.vertices.foreach_set("co", ((v - H[I["head"]]) @ M.T + at).astype("f4").ravel()); o.data.update()
        for i, (o, p) in enumerate(zip(s.o, s.b["parts"])):
            off = head is not None and s.split[i] is not None; o.hide_render = off; v = s.rest[i] + (s.fear[:len(s.rest[0])] * fear if i == 0 else 0)
            if not off: o.data.attributes["blood"].data.foreach_set("value", s.stain[i].astype("f4")); put(o, v, p["W"]); continue
            for pc in s.split[i]:
                if pc is None: continue
                q, v, W, sign = pc; q.hide_render = False; at = q.data.attributes.get("blood") or q.data.attributes.new("blood", "FLOAT", "POINT"); at.data.foreach_set("value", np.clip(1.15 - np.linalg.norm(v - s.cut, axis=1) / (.13 if sign > 0 else .22), 0, 1).astype("f4")); whole(q, v) if sign > 0 else put(q, v, W)
        for o, v, W, sign in s.caps if s.split else []:
            o.hide_render = head is None
            if head is not None: whole(o, v) if sign > 0 else put(o, v, W)
        s.spread(*pool)

    def spread(s, x, y, r):
        s.pool.hide_render = bool(r < .01); e = s.e ** min(1.6, .6 + r * 2); s.pool.data.vertices.foreach_set("co", np.array([(x, y, .006)] + [(x + r * f * np.cos(q) * g, y + r * f * np.sin(q) * g, h) for f, h in ((.8, .006), (.96, .005), (1., .0005)) for q, g in zip(s.q, e)], "f4").ravel()); s.pool.data.update()
