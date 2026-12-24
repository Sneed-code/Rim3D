"""Draws dressed people with their cloth moving (docs/design/cloth.md), in Blender: the parts people_shots.py and other films share."""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "../mocap/pair")]
import people  # noqa: E402
import rend  # noqa: E402
from pose import skin  # noqa: E402


def faces(part):
    f = part["f"]
    return [list(q[:3]) if q[3] == q[0] else list(q) for q in f]


def smooth(values, rings, levels):
    """Any values on a mesh's points (points x n) as Blender's own rounding makes them on its finer points; and the finer mesh."""
    out, made = [], None
    for k in range(0, values.shape[1], 3):
        three = np.zeros((len(values), 3))
        three[:, :min(3, values.shape[1] - k)] = values[:, k:k + 3]
        me = bpy.data.meshes.new("fine")
        me.from_pydata(three, [], rings)
        ob = bpy.data.objects.new("fine", me)
        bpy.context.scene.collection.objects.link(ob)
        mod = ob.modifiers.new("s", "SUBSURF")
        mod.levels = mod.render_levels = levels
        made = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
        at = np.zeros(len(made.vertices) * 3, "f4")
        made.vertices.foreach_get("co", at)
        out.append(at.reshape(-1, 3))
        if k == 0:
            corners = np.zeros(len(made.loops), "i4")
            made.loops.foreach_get("vertex_index", corners)
            fine = corners.reshape(-1, 4).copy()
        bpy.data.objects.remove(ob)
    return np.concatenate(out, 1)[:, :values.shape[1]], fine


class Dressed:
    """A preview body whose garments are fine enough to show a wrinkle."""

    def __init__(self, body, levels=2, pictures=None):
        self.body, self.o, self.fine = body, [], {}
        worn = people.garments(body)
        for i, p in enumerate(body["parts"]):
            rings = faces(p)
            me = bpy.data.meshes.new(p["name"])
            loops = np.concatenate([p["tc"][t[:len(q)]] for q, t in zip(rings, p["uv"])])
            if i in worn:
                level = levels + (1 if len(p["v"]) < 2500 else 0)
                bones = np.nonzero(p["W"].max(0) > 1e-4)[0]
                values, quads = smooth(np.concatenate([p["v"], p["W"][:, bones]], 1), rings, level)
                share = np.zeros((len(values), p["W"].shape[1]), "f4")
                share[:, bones] = np.clip(values[:, 3:], 0, None)
                share /= share.sum(1, keepdims=True)
                p["watch"] = values[:, :3]
                self.fine[i] = dict(v=values[:, :3], W=share, f=quads)
                # The picture's own coordinates, split where they part: rounded on a mesh of the corners.
                keys, back = np.unique(np.concatenate([np.stack([q, t[:len(q)]], 1) for q, t in zip(rings, p["uv"])]), axis=0, return_inverse=True)
                back = back.ravel()
                at, split = 0, []
                for q in rings:
                    split.append(list(back[at:at + len(q)]))
                    at += len(q)
                tex, quads2 = straight(p["tc"][keys[:, 1]], split, level)
                me.from_pydata(values[:, :3], [], quads)
                uv = tex[quads2].reshape(-1, 2)
                loops = uv
            else:
                me.from_pydata(p["v"], [], rings)
            layer = me.uv_layers.new()
            layer.data.foreach_set("uv", loops.astype("f4").ravel())
            me.polygons.foreach_set("use_smooth", [True] * len(me.polygons))
            mat = rend.texmat(p)
            if pictures and i in pictures:
                node = next(n for n in mat.node_tree.nodes if n.type == "TEX_IMAGE" and n.image.colorspace_settings.name == "sRGB")
                node.image = pictures[i]
            me.materials.append(mat)
            ob = bpy.data.objects.new(p["name"], me)
            bpy.context.scene.collection.objects.link(ob)
            self.o.append(ob)

    def set(self, turn, at, moves=None, frame=0):
        body = self.body
        posed = skin(dict(body, parts=[self.fine.get(i, p) for i, p in enumerate(body["parts"])]), turn, at)
        for i, (ob, v) in enumerate(zip(self.o, posed)):
            if moves is not None and i in moves:
                v = v + moves[i][0][frame]
                q = self.fine[i]["f"]
                n = np.cross(v[q[:, 2]] - v[q[:, 0]], v[q[:, 3]] - v[q[:, 1]])
                total = np.zeros_like(v)
                for c in range(4):
                    for a in range(3):
                        total[:, a] += np.bincount(q[:, c], n[:, a], len(v))
                total /= np.maximum(np.linalg.norm(total, axis=1, keepdims=True), 1e-9)
                v = v + total * moves[i][1][frame][:, None]
            ob.data.vertices.foreach_set("co", v.astype("f4").ravel())
            ob.data.update()


def straight(values, rings, levels):
    """As smooth, but only halving the edges: for picture coordinates."""
    me = bpy.data.meshes.new("flat")
    me.from_pydata(np.concatenate([values, np.zeros((len(values), 1))], 1), [], rings)
    ob = bpy.data.objects.new("flat", me)
    bpy.context.scene.collection.objects.link(ob)
    mod = ob.modifiers.new("s", "SUBSURF")
    mod.subdivision_type = "SIMPLE"
    mod.levels = mod.render_levels = levels
    made = ob.evaluated_get(bpy.context.evaluated_depsgraph_get()).to_mesh()
    at = np.zeros(len(made.vertices) * 3, "f4")
    made.vertices.foreach_get("co", at)
    corners = np.zeros(len(made.loops), "i4")
    made.loops.foreach_get("vertex_index", corners)
    bpy.data.objects.remove(ob)
    return at.reshape(-1, 3)[:, :2], corners.reshape(-1, 4)
