"""The breacher (Mech_Tunneler) as a machine paint.py can paint: its finished GLB cut into plates and innards, each loose piece
given the family's surface that its old picture shows (yellow plate, dark hull, chrome claw, rubber, lamp). Used by repaint.py.
"""
import collections
import io
import json
import os
import struct
import types
import bpy
import numpy as np
from PIL import Image
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
import kit

# The Remnant's war paint (tools/remnant_mechs/war.py): slightly whitish plates over near-black steel, so an enemy reads at once.
PAINT = {
    "armour": dict(scan="PaintedMetal009", tile=0.8, tint=(182, 178, 167), detail=0.45, rough=0.46, rvar=0.9, paint=1, bump=0.00022),
    "paint2": dict(scan="PaintedMetal004", tile=0.45, tint=(60, 60, 59), detail=1.5, rough=0.55, rvar=0.8, paint=1, bump=0.0002),
    "frame": dict(scan="Metal046B", tile=0.5, tint=(40, 40, 40), detail=0.9, rough=0.44, rvar=0.8, metal=1, bump=0.00014),
    "steel": dict(scan="Metal032", tile=0.4, tint=(116, 114, 110), detail=0.9, rough=0.36, metal=1, bump=0.00008),
    "gun": dict(scan="Metal012", tile=0.35, tint=(50, 50, 51), detail=0.9, rough=0.38, metal=1, bump=0.00008),
}
WIDTH = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}
KIND = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}


class Glb:
    """A GLB with one mesh of one surface: its arrays, ready to read and to put back."""
    def __init__(self, path):
        raw = open(path, "rb").read()
        n = struct.unpack("<I", raw[12:16])[0]
        self.g, self.body = json.loads(raw[20:20 + n]), raw[28 + n:]
        self.prim = self.g["meshes"][0]["primitives"][0]
        at = self.prim["attributes"]
        self.P, self.uv = self.read(at["POSITION"]), self.read(at["TEXCOORD_0"])
        self.tri = self.read(self.prim["indices"]).reshape(-1, 3).astype(int)

    def read(self, i):
        a = self.g["accessors"][i]
        v = self.g["bufferViews"][a["bufferView"]]
        w = WIDTH[a["type"]]
        return np.frombuffer(self.body, KIND[a["componentType"]], a["count"] * w, v.get("byteOffset", 0) + a.get("byteOffset", 0)).reshape(-1, w)

    def picture(self, tag):
        im = next(i for i in self.g["images"] if i["name"].endswith("_" + tag))
        v = self.g["bufferViews"][im["bufferView"]]
        o = v.get("byteOffset", 0)
        return np.asarray(Image.open(io.BytesIO(self.body[o:o + v["byteLength"]])).convert("RGB")).astype(np.float32) / 255


def surface(colour, orm, area):
    """The family surface a loose piece gets, from the mean of its old picture."""
    r, _, b = colour
    rough, metal = orm[1], orm[2]
    if r - b > 0.2:
        return "armour"
    if metal > 0.6:
        return "steel" if r > 0.3 else ("paint2" if area > 0.3 else "gun")
    if metal > 0.25:
        return "steel" if r > 0.32 and area > 0.6 else "frame"
    return "rubber" if r < 0.3 else ("cable" if rough > 0.5 else "polymer")


def build():
    glb = Glb(os.environ["TUNNELER_GLB"])
    P, T = glb.P, glb.tri
    _, weld = np.unique(P.round(5), axis=0, return_inverse=True)
    weld = weld.ravel()
    F = weld[T]
    n = weld.max() + 1
    count, label = connected_components(coo_matrix((np.ones(len(F) * 2), (F[:, [0, 1]].ravel(), F[:, [1, 2]].ravel())), (n, n)), False)
    piece = label[F[:, 0]]
    area = np.linalg.norm(np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]]), axis=1) / 2
    A = np.bincount(piece, area, count)
    at = glb.uv[T].mean(1) % 1
    look = lambda s: s[(at[:, 1] * s.shape[0]).astype(int), (at[:, 0] * s.shape[1]).astype(int)]
    colour, orm, glow = (look(glb.picture(k)) for k in ("BaseColor", "ORM", "Emissive"))
    mean = lambda v: np.stack([np.bincount(piece, area * v[:, k], count) / A for k in range(3)], 1)
    mc, mo = mean(colour), mean(orm)
    co = np.stack([P[:, 0], -P[:, 2], P[:, 1]], 1)  # Blender's frame, nose to -Y
    spot = np.zeros((n, 3), np.float32)
    spot[weld] = co
    mats = np.zeros(len(F), int)
    for i in range(count):
        mats[piece == i] = kit.MI[surface(mc[i], mo[i], A[i])]
    # lamps and eyes: white is a lamp, blue on the head the family's red eye, blue at the back and orange the hot work inside
    lit = glow.max(1) > 0.25
    y, z = spot[F].mean(1)[:, 1], spot[F].mean(1)[:, 2]
    blue = glow[:, 2] > glow[:, 0]
    mats[lit] = np.where(glow[lit].min(1) > 0.5, kit.MI["lamp"], np.where(blue[lit] & (y[lit] < -0.2) & (z[lit] > 1.4), kit.MI["eye"], kit.MI["glow"]))
    # big plates and hull boxes are pieces of their own, so they can get skin joints and rivets; everything else is one piece
    plate = lambda i: A[i] > (0.2 if mats[piece == i][0] == kit.MI["armour"] else 0.4)
    own = [i for i in np.argsort(-A) if plate(i)][:200]
    groups = collections.OrderedDict((f"plate{k}", np.flatnonzero(piece == i)) for k, i in enumerate(own))
    groups["rest"] = np.flatnonzero(~np.isin(piece, own))
    M = types.SimpleNamespace(name="Mech_Tunneler", lift=0.0, muzzles=[], fx={}, palette=dict(PAINT), chips=0.05, dirt=0.8, info_mud=0.45, rivets=0.055, grey_chips=True, seam=0.0022, glb=glb, groups=groups)
    # the file's glow is multiplied by five in the game, so the lenses are painted dimmer than the family's
    for k, tint, emit in (("eye", (120, 10, 6), (128, 9, 3)), ("lamp", (150, 148, 138), (62, 58, 46)), ("glow", (120, 62, 22), (128, 62, 14))):
        M.palette[k] = dict(kit.PALETTE[k], tint=tint, emit=emit)
    M.parts = {k: types.SimpleNamespace(name=k, like=None, uvfrom=None, repeat=None, parent=None, info={}, pivot=kit.Vector((0, 0, 0))) for k in groups}
    # these two forearm plates lie a few millimetres over others: moved aside while edges are looked for, or they count as all edge
    for k in ("plate14", "plate15"):
        M.parts[k].info["shed"] = True
    M.under, M.seams = [], []
    for k, f in groups.items():
        if k == "rest":
            continue
        q = spot[F[f]].reshape(-1, 3)
        q = np.stack([-q[:, 1], q[:, 0], q[:, 2]], 1)  # the machine's frame: x forward, y left
        lo, hi = q.min(0), q.max(0)
        if mats[f[0]] == kit.MI["steel"]:
            continue
        for rank, ax in enumerate(np.argsort(lo - hi)[:2]):
            size = hi[ax] - lo[ax]
            hull = mats[f[0]] != kit.MI["armour"]
            for share in ((0.18, 0.5, 0.82) if hull and size > 0.55 else (0.3, 0.7) if size > 0.55 else (0.36,)) if rank == 0 else ((0.3, 0.72) if hull else (0.6,) if size > 0.4 else ()):
                M.seams.append((k, int(ax), float(lo[ax] + size * share)))

    def finish():
        M.obs = {}
        mt = [bpy.data.materials.new(m) for m in kit.MATS]
        for i, (k, f) in enumerate(groups.items()):
            used, idx = np.unique(F[f], return_inverse=True)
            me = bpy.data.meshes.new(k)
            me.from_pydata(spot[used].tolist(), [], idx.reshape(-1, 3).tolist())
            for m in mt:
                me.materials.append(m)
            me.polygons.foreach_set("material_index", mats[f])
            me.update()
            o = M.obs[k] = bpy.data.objects.new(k, me)
            o.pass_index = i + 1
            bpy.context.scene.collection.objects.link(o)
            # an edge between flat faces stays sharp; the finished model keeps its own shading anyway
            me.set_sharp_from_angle(angle=0.73)
        return M.obs
    M.finish = finish
    M.tris = lambda: len(F)
    return M
