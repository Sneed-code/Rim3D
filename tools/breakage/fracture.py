"""Blender: breaks every building model into realistic pieces (docs/design/breakage.md).

  blender -b --factory-startup -P tools/breakage/fracture.py -- [--only Name,Name] [--force] [--selftest OUT_DIR]

Reads game/Saved/Breakable/src/<Name>.r3m (+ .json and the slot textures, written by -run=BreakArt -Export) and writes
game/Saved/Breakable/out/<Name>.r3p (+ .json) for -run=BreakArt -Build. Only models whose source or rules changed are
done again. Also makes the wall kits (assets/breakage.json "kits").

For each model:
1. Its loose parts are found (planks, legs, cushions, panels: the islands of the mesh). Bits too small to matter ride on
   the part nearest them; a model of hundreds of islands is grouped into at most 24 parts by where they are.
2. Each part's material is guessed from how it looks (colour, metalness and roughness sampled from the model's own
   textures) times what the def says (breakcore.prior_for).
3. Each part big enough is cracked into 2 to 9 pieces the way its material breaks: wood snaps across the grain in long
   jagged splinter teeth or splits along it, stone breaks in curved shells, brick in steps along its courses, concrete
   crumbly, metal tears in a few ragged rips, glass in shards from one point. A crack is a boolean cut with a displaced
   surface, never a random Voronoi cell through the whole model.
4. Every crack face gets an inside material (wood end grain or long grain, bare steel, foam, circuit board, rebar
   concrete...) with UVs in metres, the grain along the part, and the part's own colour in its vertex colour.
"""
import json
import hashlib
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import breakcore  # noqa: E402

try:
    import bpy
    import bmesh
except ImportError:  # the tests import the pure parts
    bpy = None

SAVED = breakcore.ROOT / "game" / "Saved" / "Breakable"
SRC = SAVED / "src"
OUT = SAVED / "out"
MAX_PARTS = 24


# ----------------------------------------------------------------------------------------------------------------------
# Files

def read_src(path):
    data = Path(path).read_bytes()
    if data[:4] != b"R3BM":
        raise ValueError(f"{path}: not a R3BM file")
    version, nv, nt = struct.unpack_from("<III", data, 4)
    off = 16
    pos = np.frombuffer(data, np.float32, nv * 3, off).reshape(nv, 3).astype(np.float64); off += nv * 12
    tris = np.frombuffer(data, np.uint32, nt * 3, off).reshape(nt, 3).astype(np.int64); off += nt * 12
    slot = np.frombuffer(data, np.uint16, nt, off).astype(np.int64); off += nt * 2
    nrm = np.frombuffer(data, np.float32, nt * 9, off).reshape(nt, 3, 3).astype(np.float64); off += nt * 36
    uv = np.frombuffer(data, np.float32, nt * 6, off).reshape(nt, 3, 2).astype(np.float64); off += nt * 24
    return {"pos": pos, "tris": tris, "slot": slot, "nrm": nrm, "uv": uv}


def write_src(path, mesh):
    """For the self test (the commandlet writes the real ones)."""
    nv, nt = len(mesh["pos"]), len(mesh["tris"])
    with open(path, "wb") as f:
        f.write(b"R3BM" + struct.pack("<III", 1, nv, nt))
        f.write(mesh["pos"].astype(np.float32).tobytes())
        f.write(mesh["tris"].astype(np.uint32).tobytes())
        f.write(mesh["slot"].astype(np.uint16).tobytes())
        f.write(mesh["nrm"].astype(np.float32).tobytes())
        f.write(mesh["uv"].astype(np.float32).tobytes())


def write_pieces(path, pieces):
    with open(path, "wb") as f:
        f.write(b"R3BP" + struct.pack("<II", 1, len(pieces)))
        for p in pieces:
            nv, nt = len(p["pos"]), len(p["tris"])
            f.write(struct.pack("<II", nv, nt))
            f.write(p["pos"].astype(np.float32).tobytes())
            f.write(p["tris"].astype(np.uint32).tobytes())
            f.write(p["slot"].astype(np.uint16).tobytes())
            f.write(p["nrm"].astype(np.float32).tobytes())
            f.write(p["uv"].astype(np.float32).tobytes())
            f.write(p["col"].astype(np.uint8).tobytes())


def read_pieces(path):
    data = Path(path).read_bytes()
    assert data[:4] == b"R3BP"
    _, count = struct.unpack_from("<II", data, 4)
    off, out = 12, []
    for _ in range(count):
        nv, nt = struct.unpack_from("<II", data, off); off += 8
        p = {}
        p["pos"] = np.frombuffer(data, np.float32, nv * 3, off).reshape(nv, 3); off += nv * 12
        p["tris"] = np.frombuffer(data, np.uint32, nt * 3, off).reshape(nt, 3); off += nt * 12
        p["slot"] = np.frombuffer(data, np.uint16, nt, off); off += nt * 2
        p["nrm"] = np.frombuffer(data, np.float32, nt * 9, off).reshape(nt, 3, 3); off += nt * 36
        p["uv"] = np.frombuffer(data, np.float32, nt * 6, off).reshape(nt, 3, 2); off += nt * 24
        p["col"] = np.frombuffer(data, np.uint8, nt * 12, off).reshape(nt, 3, 4); off += nt * 12
        out.append(p)
    return out


def read_rgba(path):
    """A slot texture the commandlet wrote: u32 width, u32 height, then RGBA8 rows (colour maps in sRGB)."""
    data = Path(path).read_bytes()
    w, h = struct.unpack_from("<II", data, 0)
    return np.frombuffer(data, np.uint8, w * h * 4, 8).reshape(h, w, 4).astype(np.float64) / 255.0


def rules_hash():
    h = hashlib.sha1()
    for p in (breakcore.CONFIG, Path(__file__), Path(breakcore.__file__)):
        h.update(Path(p).read_bytes())
    return h.hexdigest()[:16]


# ----------------------------------------------------------------------------------------------------------------------
# Parts

def islands(pos, tris):
    """Connected triangle groups (vertices welded within 0.05 cm). Returns a label per triangle."""
    key = np.round(pos / 0.05).astype(np.int64)
    _, weld = np.unique(key, axis=0, return_inverse=True)
    weld = weld.reshape(-1)
    parent = np.arange(weld.max() + 1)

    def find(a):
        root = a
        while parent[root] != root:
            root = parent[root]
        while parent[a] != root:
            parent[a], a = root, parent[a]
        return root

    w = weld[tris]
    for a, b, c in w:
        ra, rb, rc = find(a), find(b), find(c)
        if ra != rb:
            parent[rb] = ra
        rc = find(rc)
        ra = find(ra)
        if ra != rc:
            parent[rc] = ra
    roots = np.array([find(a) for a in w[:, 0]])
    _, label = np.unique(roots, return_inverse=True)
    return label.reshape(-1)


def group_parts(pos, tris, label, rng):
    """Merges tiny islands into the part nearest them and caps the number of parts. Returns a part index per triangle."""
    n = label.max() + 1
    lo = np.full((n, 3), np.inf)
    hi = np.full((n, 3), -np.inf)
    corners = pos[tris]  # (N,3,3)
    tlo, thi = corners.min(axis=1), corners.max(axis=1)
    np.minimum.at(lo, label, tlo)
    np.maximum.at(hi, label, thi)
    diag = np.linalg.norm(hi - lo, axis=1)
    model_diag = np.linalg.norm(pos.max(axis=0) - pos.min(axis=0))
    big = diag >= max(0.04 * model_diag, 5.0)
    if not big.any():
        big[np.argmax(diag)] = True
    centre = (lo + hi) * 0.5
    owner = np.arange(n)
    bigs = np.flatnonzero(big)
    for i in np.flatnonzero(~big):
        # the big island whose box is nearest this one's middle
        d = np.maximum(np.maximum(lo[bigs] - centre[i], centre[i] - hi[bigs]), 0.0)
        owner[i] = bigs[np.argmin(np.linalg.norm(d, axis=1))]
    parts = np.unique(owner)
    if len(parts) > MAX_PARTS:
        # k-means on the parts' middles, weighted by size
        pts = centre[parts]
        k = MAX_PARTS
        seeds = pts[rng.choice(len(pts), k, replace=False)]
        for _ in range(12):
            assign = np.argmin(((pts[:, None, :] - seeds[None, :, :]) ** 2).sum(-1), axis=1)
            for j in range(k):
                if (assign == j).any():
                    seeds[j] = pts[assign == j].mean(axis=0)
        remap = {p: int(a) for p, a in zip(parts, assign)}
        owner = np.array([remap[owner[i]] for i in range(n)])
    _, part_of_island = np.unique(owner, return_inverse=True)
    return part_of_island.reshape(-1)[label]


def sample_part(src, sel, textures):
    """Average linear colour, metalness and roughness of the triangles `sel`, from the slot textures."""
    tris = src["tris"][sel]
    p = src["pos"][tris]
    area = 0.5 * np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) + 1e-9
    uvc = src["uv"][sel].mean(axis=1)
    slots = src["slot"][sel]
    col = np.zeros((len(sel), 3))
    metal = np.zeros(len(sel))
    rough = np.full(len(sel), 0.6)
    for s in np.unique(slots):
        m = slots == s
        tex = textures.get(int(s), {})
        base = tex.get("color")
        uv = uvc[m]
        if base is not None:
            h, w = base.shape[:2]
            x = (np.mod(uv[:, 0], 1.0) * (w - 1)).astype(int)
            y = (np.mod(uv[:, 1], 1.0) * (h - 1)).astype(int)
            c = base[y, x, :3]
            col[m] = np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4) * np.array(tex.get("tint", (1, 1, 1)))
        else:
            col[m] = np.array(tex.get("constColor", (0.5, 0.5, 0.5)))
        orm, mt, rt = tex.get("orm"), tex.get("metal"), tex.get("rough")
        for img, ch, target in ((orm, 2, "metal"), (orm, 1, "rough"), (mt, 0, "metal"), (rt, 0, "rough")):
            if img is None or (img is orm and not tex.get("useOrm", True)) or (img is not orm and orm is not None and tex.get("useOrm", True)):
                continue
            h, w = img.shape[:2]
            x = (np.mod(uv[:, 0], 1.0) * (w - 1)).astype(int)
            y = (np.mod(uv[:, 1], 1.0) * (h - 1)).astype(int)
            v = img[y, x, ch]
            if target == "metal":
                metal[m] = v
            else:
                rough[m] = np.clip(v * tex.get("roughScale", 1.0), 0, 1)
        if orm is None and mt is None:
            metal[m] = tex.get("constMetal", 0.0)
        if orm is None and rt is None:
            rough[m] = tex.get("constRough", 0.6)
    wsum = area.sum()
    return (tuple((col * area[:, None]).sum(axis=0) / wsum), float((metal * area).sum() / wsum), float((rough * area).sum() / wsum))


def pca_axes(points):
    c = points.mean(axis=0)
    q = points - c
    if len(q) < 3:
        return c, np.eye(3), np.ones(3)
    w, v = np.linalg.eigh(q.T @ q / len(q))
    order = np.argsort(w)[::-1]
    axes = v[:, order].T  # rows: longest first
    proj = q @ axes.T
    ext = proj.max(axis=0) - proj.min(axis=0)
    return c, axes, ext


# ----------------------------------------------------------------------------------------------------------------------
# Blender meshes

def make_object(name, pos, tris, slot, nrm, uv, materials):
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(p) for p in pos], [], [tuple(int(i) for i in t) for t in tris])
    for m in materials:
        me.materials.append(m)
    me.polygons.foreach_set("material_index", slot.astype(np.int32))
    layer = me.uv_layers.new(name="UVMap")
    layer.data.foreach_set("uv", uv.reshape(-1).astype(np.float32))
    on = me.attributes.new("onorm", "FLOAT_VECTOR", "CORNER")
    on.data.foreach_set("vector", nrm.reshape(-1).astype(np.float32))
    me.update()
    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def mesh_arrays(me):
    """Triangulated arrays of a Blender mesh: pos, tris, slot (material index), corner normals (original or zero), uv."""
    me.calc_loop_triangles()
    nv = len(me.vertices)
    pos = np.zeros(nv * 3, np.float32)
    me.vertices.foreach_get("co", pos)
    lt = me.loop_triangles
    n = len(lt)
    tris = np.zeros(n * 3, np.int32)
    lt.foreach_get("vertices", tris)
    loops = np.zeros(n * 3, np.int32)
    lt.foreach_get("loops", loops)
    mat = np.zeros(n, np.int32)
    lt.foreach_get("material_index", mat)
    nl = len(me.loops)
    uv_all = np.zeros(nl * 2, np.float32)
    if me.uv_layers.get("UVMap"):
        me.uv_layers["UVMap"].data.foreach_get("uv", uv_all)
    on_all = np.zeros(nl * 3, np.float32)
    if "onorm" in me.attributes:
        me.attributes["onorm"].data.foreach_get("vector", on_all)
    return (pos.reshape(-1, 3).astype(np.float64), tris.reshape(-1, 3).astype(np.int64), mat.astype(np.int64),
            on_all.reshape(-1, 3)[loops].reshape(n, 3, 3).astype(np.float64), uv_all.reshape(-1, 2)[loops].reshape(n, 3, 2).astype(np.float64))


def drop_object(obj):
    me = obj.data
    bpy.data.objects.remove(obj, do_unlink=True)
    if me and me.users == 0:
        bpy.data.meshes.remove(me)


# ----------------------------------------------------------------------------------------------------------------------
# Crack surfaces

def crack_height(style, u, v, size, seed):
    """How far the crack surface stands off its plane at (u, v), cm; `size` the part's size across the cut, cm."""
    s = max(size, 1.0)
    if style == "splinter":
        # Long fibre bundles torn at different depths: sharp teeth along the grain (the cut's normal), small across it.
        f = max(s * 0.18, 0.6)
        teeth = breakcore.fbm(u / f, v / f, seed, 3)
        teeth = math.copysign(abs(teeth) ** 0.55, teeth)
        tilt = 0.45 * breakcore.hash_noise(seed * 0.37, 1.7, seed)
        return 0.55 * s * teeth + tilt * u
    if style == "grain":
        return 0.03 * s * breakcore.fbm(u / (0.5 * s), v / (0.07 * s), seed, 3)
    if style == "conchoidal":
        k = 0.22 * breakcore.hash_noise(seed * 0.71, 3.1, seed)
        return k * (u * u + v * v) / s + 0.035 * s * breakcore.fbm(u / (0.45 * s), v / (0.45 * s), seed, 3)
    if style == "rough":
        return 0.07 * s * breakcore.fbm(u / (0.28 * s), v / (0.28 * s), seed, 4) + 0.05 * s * breakcore.hash_noise(u / (0.6 * s), v / (0.6 * s), seed + 5)
    if style == "mortar":
        course, brick = 6.5, 22.0
        step = math.floor(u / brick + 0.5 * breakcore.hash_noise(math.floor(v / course), 0.5, seed))
        return course * step * 0.5 + 0.01 * s * breakcore.fbm(u / 3.0, v / 3.0, seed, 2)
    if style == "tear":
        tri = abs(((u / max(0.11 * s, 0.5)) % 2.0) - 1.0) * 2.0 - 1.0
        return 0.05 * s * tri + 0.03 * s * breakcore.fbm(u / (0.2 * s), v / (0.2 * s), seed, 2)
    if style == "panel":
        return 0.01 * s * breakcore.fbm(u / (0.3 * s), v / (0.3 * s), seed, 2)
    if style == "brittle":
        return 0.045 * s * breakcore.fbm(u / (0.35 * s), v / (0.35 * s), seed, 2) + 0.12 * breakcore.hash_noise(seed, 0.3, seed) * u
    if style == "radial":
        return 0.008 * s * breakcore.fbm(u / (0.2 * s), v / (0.2 * s), seed, 2)
    return 0.0


def make_cutter(name, centre, normal, uaxis, half_u, half_v, style, size, seed, material, tile_cm, grain):
    """A closed slab whose top is the crack surface through `centre` facing `normal`, reaching half_u/half_v each way
    and far down. Its top's UVs are in metres of the inside material, the grain (if any) along V."""
    vaxis = np.cross(normal, uaxis)
    res = 26 if style == "splinter" else 18
    us = np.linspace(-half_u, half_u, res)
    vs = np.linspace(-half_v, half_v, res)
    depth = 3.0 * max(half_u, half_v) + 10.0
    verts, faces, uvs = [], [], []
    # UV axes: V along the grain where the grain lies in the cut, else the cut's own axes.
    if grain is not None and abs(float(np.dot(grain, normal))) < 0.7:
        gv = grain - normal * np.dot(grain, normal)
        gv /= np.linalg.norm(gv)
        gu = np.cross(normal, gv)
    else:
        gu, gv = uaxis, vaxis
    top = np.zeros((res, res), dtype=np.int64)
    for i, u in enumerate(us):
        for j, v in enumerate(vs):
            h = crack_height(style, u, v, size, seed)
            p = centre + uaxis * u + vaxis * v + normal * h
            top[i, j] = len(verts)
            verts.append(p)
    bottom = np.zeros((res, res), dtype=np.int64)
    for i, u in enumerate(us):
        for j, v in enumerate(vs):
            bottom[i, j] = len(verts)
            verts.append(centre + uaxis * u + vaxis * v - normal * depth)
    face_top = []
    for i in range(res - 1):
        for j in range(res - 1):
            faces.append((top[i, j], top[i + 1, j], top[i + 1, j + 1], top[i, j + 1]))
            face_top.append(True)
            faces.append((bottom[i, j], bottom[i, j + 1], bottom[i + 1, j + 1], bottom[i + 1, j]))
            face_top.append(False)
    ring = [(i, 0) for i in range(res - 1)] + [(res - 1, j) for j in range(res - 1)] + [(i, res - 1) for i in range(res - 1, 0, -1)] + [(0, j) for j in range(res - 1, 0, -1)]
    for k in range(len(ring)):
        a, b = ring[k], ring[(k + 1) % len(ring)]
        faces.append((top[b], top[a], bottom[a], bottom[b]))
        face_top.append(False)
    me = bpy.data.meshes.new(name)
    me.from_pydata([tuple(v) for v in verts], [], faces)
    me.materials.append(material)
    # Make sure the slab faces outward (the top must face along `normal`).
    me.update()
    bm = bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    bm.to_mesh(me)
    bm.free()
    layer = me.uv_layers.new(name="UVMap")
    co = np.array(verts)
    data = []
    for poly in me.polygons:
        for li in poly.loop_indices:
            p = co[me.loops[li].vertex_index] - centre
            data.extend((float(np.dot(p, gu)) / tile_cm, float(np.dot(p, gv)) / tile_cm))
    layer.data.foreach_set("uv", np.array(data, np.float32))
    me.attributes.new("onorm", "FLOAT_VECTOR", "CORNER")  # zero: a crack face
    obj = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(obj)
    return obj


def boolean(obj, cutter, op):
    mod = obj.modifiers.new("cut", "BOOLEAN")
    mod.object = cutter
    mod.operation = op
    mod.solver = "EXACT"
    mod.use_hole_tolerant = True
    mod.material_mode = "TRANSFER"
    dg = bpy.context.evaluated_depsgraph_get()
    me = bpy.data.meshes.new_from_object(obj.evaluated_get(dg))
    obj.modifiers.remove(mod)
    if len(me.polygons) < 4:
        bpy.data.meshes.remove(me)
        return None
    out = bpy.data.objects.new(obj.name + ("i" if op == "INTERSECT" else "d"), me)
    bpy.context.scene.collection.objects.link(out)
    return out


def volume_of(obj):
    pos, tris, _, _, _ = mesh_arrays(obj.data)
    if len(tris) == 0:
        return 0.0, np.zeros(3), np.zeros(3)
    p = pos[tris]
    vol = abs(np.einsum("ij,ij->i", p[:, 0], np.cross(p[:, 1], p[:, 2])).sum()) / 6.0
    return vol, pos.min(axis=0), pos.max(axis=0)


# ----------------------------------------------------------------------------------------------------------------------
# Breaking one part

def cut_plan(cls, crack, axes, ext, rng, impact):
    """The normal and style of the next cut for a cell with these principal axes and extents."""
    g = axes[0]
    if crack == "splinter":
        if ext[0] > 2.2 * max(ext[1], 1e-3):
            n = g + rng.normal(0, 0.22, 3)
            return n / np.linalg.norm(n), "splinter", True
        ang = rng.uniform(0, math.pi)
        n = math.cos(ang) * axes[1] + math.sin(ang) * axes[2]
        return n / np.linalg.norm(n), "grain", False
    if crack == "radial":
        ang = rng.uniform(0, math.pi)
        n = math.cos(ang) * axes[0] + math.sin(ang) * axes[1]
        return n / np.linalg.norm(n), "radial", False
    bias = {"tear": 0.25, "panel": 0.2}.get(crack, 0.55)
    n = g + rng.normal(0, bias, 3)
    return n / np.linalg.norm(n), crack, False


def break_part(name, part_obj, cls, colour, metal, cells, config, rng, inside_mats, grain_hint=None):
    """Cracks one part into up to `cells` pieces. Returns the pieces (Blender objects)."""
    crack = config["classes"][cls]["crack"]
    pieces = [part_obj]
    if cells <= 1:
        return pieces
    pos_all, _, _, _, _ = mesh_arrays(part_obj.data)
    _, part_axes, _ = pca_axes(pos_all)
    grain = grain_hint if grain_hint is not None else part_axes[0]
    impact = pos_all[rng.integers(len(pos_all))] if crack == "radial" else None
    part_vol = max(volume_of(part_obj)[0], 1.0)
    tries = 0
    while len(pieces) < cells and tries < cells * 3:
        tries += 1
        # the biggest piece so far is cut next
        sizes = [np.prod(np.maximum(np.ptp(mesh_arrays(p.data)[0], axis=0), 0.1)) for p in pieces]
        idx = int(np.argmax(sizes))
        target = pieces[idx]
        pos, _, _, _, _ = mesh_arrays(target.data)
        centre, axes, ext = pca_axes(pos)
        if ext[0] < 4.0:
            break
        normal, style, cross = cut_plan(cls, crack, axes, ext, rng, impact)
        if style in ("splinter", "grain"):
            grain_use = grain
        else:
            grain_use = None
        at = centre + axes[0] * rng.uniform(-0.22, 0.22) * ext[0] + axes[1] * rng.uniform(-0.15, 0.15) * ext[1]
        if impact is not None:
            at = impact
        uaxis = np.cross(normal, [0.0, 0.0, 1.0] if abs(normal[2]) < 0.9 else [1.0, 0.0, 0.0])
        uaxis /= np.linalg.norm(uaxis)
        vaxis = np.cross(normal, uaxis)
        rel = pos - at
        half_u = np.abs(rel @ uaxis).max() * 1.25 + 2.0
        half_v = np.abs(rel @ vaxis).max() * 1.25 + 2.0
        across = float(min(np.ptp(rel @ uaxis), np.ptp(rel @ vaxis)))
        size = max(across, 2.0) if style != "splinter" else max(min(across, ext[0] * 0.6), 2.0)
        inside = breakcore.inside_for(config, cls, colour, metal, cross=cross)
        mat = inside_mats[inside]
        tile = config["insides"][inside]["tile"] * 100.0
        cutter = make_cutter(f"{name}_cut{tries}", at, normal, uaxis, half_u, half_v, style, size, int(rng.integers(1, 1 << 30)), mat, tile, grain_use)
        a = boolean(target, cutter, "INTERSECT")
        b = boolean(target, cutter, "DIFFERENCE")
        drop_object(cutter)
        va = volume_of(a)[0] if a else 0.0
        vb = volume_of(b)[0] if b else 0.0
        # A cut that only shaved a sliver off, or failed on a messy mesh, is thrown away and tried elsewhere.
        if a is None or b is None or min(va, vb) < 0.03 * part_vol / max(cells, 1):
            for o in (a, b):
                if o is not None:
                    drop_object(o)
            continue
        drop_object(target)
        pieces[idx] = a
        pieces.append(b)
    return pieces


# ----------------------------------------------------------------------------------------------------------------------
# A whole model

def materials_for(config, outer_count):
    outer = [bpy.data.materials.get(f"OUT_{i}") or bpy.data.materials.new(f"OUT_{i}") for i in range(outer_count)]
    inside = {}
    for iid in breakcore.inside_ids(config):
        inside[iid] = bpy.data.materials.get(f"IN_{iid}") or bpy.data.materials.new(f"IN_{iid}")
    return outer, inside


def piece_arrays(obj, outer_count, inside_index, tint):
    """A piece as output arrays: outer slots kept, crack faces moved to their inside slot, normals and vertex colours."""
    me = obj.data
    pos, tris, mat, on, uv = mesh_arrays(me)
    names = [m.name if m else "" for m in me.materials]
    slot = np.zeros(len(tris), np.int64)
    inside_face = np.zeros(len(tris), bool)
    for i, mi in enumerate(mat):
        n = names[mi] if mi < len(names) else "OUT_0"
        if n.startswith("IN_"):
            slot[i] = outer_count + inside_index[n[3:]]
            inside_face[i] = True
        else:
            slot[i] = int(n[4:]) if n.startswith("OUT_") and n[4:].isdigit() else 0
    p = pos[tris]
    fn = np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0])
    fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
    nrm = on.copy()
    bad = np.linalg.norm(nrm, axis=2) < 0.5
    bad |= inside_face[:, None]
    nrm[bad] = np.repeat(fn[:, None, :], 3, axis=1)[bad]
    nrm /= np.maximum(np.linalg.norm(nrm, axis=2, keepdims=True), 1e-12)
    col = np.full((len(tris), 3, 4), 255, np.uint8)
    t = np.array([int(round(v * 255)) for v in breakcore.srgb(tint)] + [255], np.uint8)
    col[inside_face] = t
    return {"pos": pos, "tris": tris, "slot": slot, "nrm": nrm, "uv": uv, "col": col}


def fracture_model(name, src, textures, prior, config, glass_ok=True):
    """Breaks one model. Returns (pieces arrays, info)."""
    rng = np.random.default_rng(int(hashlib.sha1(name.encode()).hexdigest()[:8], 16))
    outer_count = int(src["slot"].max()) + 1 if len(src["slot"]) else 1
    label = islands(src["pos"], src["tris"])
    part_of = group_parts(src["pos"], src["tris"], label, rng)
    nparts = int(part_of.max()) + 1
    outer, inside_mats = materials_for(config, outer_count)
    mats = outer + list(inside_mats.values())
    budget = config["budget"]
    # Plan each part's material and pieces first, so the budget can be shared out.
    plans = []
    for p in range(nparts):
        sel = np.flatnonzero(part_of == p)
        colour, metal, rough = sample_part(src, sel, textures)
        use_prior = dict(prior)
        if not glass_ok:
            use_prior["glass"] = 0.0
        cls = breakcore.classify(colour, metal, rough, use_prior)
        pts = src["pos"][src["tris"][sel]].reshape(-1, 3)
        size_m = float(np.ptp(pts, axis=0).max()) / 100.0
        cells = breakcore.cells_for(config, cls, size_m)
        plans.append({"sel": sel, "class": cls, "colour": colour, "metal": metal, "rough": rough, "cells": cells, "size": size_m})
    total = sum(pl["cells"] for pl in plans)
    if total > budget["maxPieces"]:
        scale = (budget["maxPieces"] - nparts) / max(total - nparts, 1)
        for pl in plans:
            pl["cells"] = 1 + int((pl["cells"] - 1) * max(scale, 0.0))
    used_insides = []
    pieces_out, info_parts, info_pieces = [], [], []
    tris_total = len(src["tris"])
    for p, pl in enumerate(plans):
        sel = pl["sel"]
        tris = src["tris"][sel]
        used = np.unique(tris)
        remap = -np.ones(len(src["pos"]), np.int64)
        remap[used] = np.arange(len(used))
        obj = make_object(f"{name}_p{p}", src["pos"][used], remap[tris], src["slot"][sel], src["nrm"][sel], src["uv"][sel], mats)
        if tris_total > budget["maxTriangles"] and len(sel) > 200:
            ratio = max(budget["maxTriangles"] / tris_total, 0.1)
            dec = obj.modifiers.new("dec", "DECIMATE")
            dec.ratio = ratio
            dg = bpy.context.evaluated_depsgraph_get()
            me = bpy.data.meshes.new_from_object(obj.evaluated_get(dg))
            obj.modifiers.remove(dec)
            old = obj.data
            obj.data = me
            bpy.data.meshes.remove(old)
        cells = break_part(f"{name}_p{p}", obj, pl["class"], pl["colour"], pl["metal"], pl["cells"], config, rng, inside_mats)
        part_pieces = []
        for c, piece in enumerate(cells):
            _, _, fmat, _, _ = mesh_arrays(piece.data)
            mats_here = piece.data.materials
            mnames = sorted({mats_here[i].name[3:] for i in np.unique(fmat) if i < len(mats_here) and mats_here[i] and mats_here[i].name.startswith("IN_")})
            for iid in mnames:
                if iid not in used_insides:
                    used_insides.append(iid)
            part_pieces.append((c, piece))
        info_parts.append({"class": pl["class"], "tint": [round(v, 4) for v in pl["colour"]], "metal": round(pl["metal"], 3),
                           "rough": round(pl["rough"], 3), "sizeM": round(pl["size"], 3), "pieces": []})
        for c, piece in part_pieces:
            info_parts[-1]["pieces"].append(len(info_pieces))
            info_pieces.append({"part": p, "cell": c, "obj": piece})
    inside_index = {iid: i for i, iid in enumerate(used_insides)}
    for entry in info_pieces:
        piece = entry.pop("obj")
        part = info_parts[entry["part"]]
        arr = piece_arrays(piece, outer_count, inside_index, tuple(part["tint"]))
        drop_object(piece)
        ext = np.ptp(arr["pos"], axis=0) if len(arr["pos"]) else np.zeros(3)
        entry["bone"] = breakcore.bone_name(entry["part"], entry["cell"], part["class"], "", tuple(part["tint"]))
        entry["sizeCm"] = round(float(ext.max()), 2)
        entry["small"] = bool(ext.max() < budget["smallPieceCm"])
        entry["triangles"] = int(len(arr["tris"]))
        pieces_out.append(arr)
    info = {"outerSlots": outer_count, "insides": used_insides, "parts": info_parts, "pieces": info_pieces,
            "thresholds": {cls: breakcore.damage_threshold(config, cls) for cls in sorted({p["class"] for p in info_parts})},
            "density": {cls: config["classes"][cls]["density"] for cls in sorted({p["class"] for p in info_parts})},
            "jointThreshold": config["baseThreshold"] * config["jointStrength"]}
    return pieces_out, info


def drop_empty(pieces_out, info, min_tris=4):
    """Leaves out pieces a crack left with (nearly) no faces: the game can't make a body of them (the commandlet's
    mesh step asserts on a piece with no triangles, PC test 2026-12-11). Renumbers the parts' piece lists."""
    def solid(p):
        t = np.asarray(p["tris"]).reshape(-1, 3)
        if len(t) < min_tris or len(p["pos"]) == 0:
            return False
        pos = np.asarray(p["pos"], float)
        if t.max() >= len(pos):
            return False
        area = np.linalg.norm(np.cross(pos[t[:, 1]] - pos[t[:, 0]], pos[t[:, 2]] - pos[t[:, 0]]), axis=1)
        real = (t[:, 0] != t[:, 1]) & (t[:, 1] != t[:, 2]) & (t[:, 0] != t[:, 2]) & (area >= 1e-3)
        return int(real.sum()) >= min_tris and float(np.ptp(np.asarray(p["pos"]), axis=0).max()) > 0.2

    keep = [i for i, p in enumerate(pieces_out) if solid(p)]
    if len(keep) == len(pieces_out):
        return pieces_out, info
    new_index = {old: new for new, old in enumerate(keep)}
    info["pieces"] = [info["pieces"][i] for i in keep]
    for part in info["parts"]:
        part["pieces"] = [new_index[i] for i in part["pieces"] if i in new_index]
    info["dropped"] = len(pieces_out) - len(keep)
    return [pieces_out[i] for i in keep], info


# ----------------------------------------------------------------------------------------------------------------------
# Wall kits (stuff walls): built from boxes, then cracked like any part.

def box_arrays(lo, hi, slot=0, uv_scale=0.01):
    lo, hi = np.array(lo, float), np.array(hi, float)
    c = np.array([[lo[0], lo[1], lo[2]], [hi[0], lo[1], lo[2]], [hi[0], hi[1], lo[2]], [lo[0], hi[1], lo[2]],
                  [lo[0], lo[1], hi[2]], [hi[0], lo[1], hi[2]], [hi[0], hi[1], hi[2]], [lo[0], hi[1], hi[2]]])
    quads = [(0, 3, 2, 1, (0, 0, -1)), (4, 5, 6, 7, (0, 0, 1)), (0, 1, 5, 4, (0, -1, 0)), (2, 3, 7, 6, (0, 1, 0)), (1, 2, 6, 5, (1, 0, 0)), (3, 0, 4, 7, (-1, 0, 0))]
    tris, nrm, uv = [], [], []
    for a, b, cc, d, n in quads:
        n = np.array(n, float)
        ax = [i for i in range(3) if abs(n[i]) < 0.5]
        for t in ((a, b, cc), (a, cc, d)):
            tris.append(t)
            nrm.append([n, n, n])
            uv.append([[c[k][ax[0]] * uv_scale, c[k][ax[1]] * uv_scale] for k in t])
    return {"pos": c, "tris": np.array(tris), "slot": np.full(len(tris), slot), "nrm": np.array(nrm), "uv": np.array(uv)}


def kit_boxes(pattern, size_cm, rng):
    """The boxes a kit is made of, each (lo, hi, group): stone blocks in courses, a timber frame with planks, steel skins."""
    sx, sy, sz = size_cm
    out = []
    gap = 0.4
    if pattern == "blocks":
        course, length = 25.0, 50.0
        for row in range(int(round(sz / course))):
            z0 = row * course
            offset = length * 0.5 if row % 2 else 0.0
            x = -sx / 2 - offset
            while x < sx / 2 - 1.0:
                x0, x1 = max(x, -sx / 2), min(x + length, sx / 2)
                if x1 - x0 > 2.0:
                    out.append(((x0 + gap, -sy / 2, z0 + gap), (x1 - gap, sy / 2, z0 + course - gap), row // 3))
                x += length
    elif pattern == "planks":
        skin, stud = 3.0, 6.0
        width = 12.5
        n = int(round(sx / width))
        for side, y0 in ((0, -sy / 2), (1, sy / 2 - skin)):
            for i in range(n):
                x0 = -sx / 2 + i * width
                out.append(((x0 + 0.3, y0, 0.0), (x0 + width - 0.3, y0 + skin, sz), side * 10 + i // 2))
        for xs in (-sx / 2, -stud / 2, sx / 2 - stud):
            out.append(((xs, -sy / 2 + skin, 0.0), (xs + stud, sy / 2 - skin, sz), 20))
        out.append(((-sx / 2, -sy / 2 + skin, 0.0), (sx / 2, sy / 2 - skin, stud), 21))
        out.append(((-sx / 2, -sy / 2 + skin, sz - stud), (sx / 2, sy / 2 - skin, sz), 22))
    else:  # sheet
        skin, stud = 1.5, 5.0
        for side, y0 in ((0, -sy / 2), (1, sy / 2 - skin)):
            for half in range(2):
                z0, z1 = half * sz / 2, (half + 1) * sz / 2
                out.append(((-sx / 2, y0, z0), (sx / 2, y0 + skin, z1 - 0.2), side * 2 + half))
        for xs in (-sx / 2, sx / 2 - stud):
            out.append(((xs, -sy / 2 + skin, 0.0), (xs + stud, sy / 2 - skin, sz), 10))
    return out


def fracture_kit(name, spec, config):
    rng = np.random.default_rng(int(hashlib.sha1(name.encode()).hexdigest()[:8], 16))
    size = [v * 100.0 for v in spec["size"]]
    cls = spec["class"]
    _, inside_mats = materials_for(config, 1)
    stuff_mat = bpy.data.materials.get("IN_STUFF") or bpy.data.materials.new("IN_STUFF")
    insides = {k: stuff_mat for k in inside_mats}  # every crack shows the stuff's own inside (set by the game)
    outer = [bpy.data.materials.get("OUT_0") or bpy.data.materials.new("OUT_0")]
    pieces_out, info_parts, info_pieces = [], [], []
    groups = {}
    for lo, hi, group in kit_boxes(spec["pattern"], size, rng):
        groups.setdefault(group, []).append((lo, hi))
    tint = (0.5, 0.5, 0.5)
    for gi, group in enumerate(sorted(groups)):
        info_parts.append({"class": cls, "tint": list(tint), "pieces": []})
        for lo, hi in groups[group]:
            arr = box_arrays(lo, hi)
            obj = make_object(f"{name}_b", arr["pos"], arr["tris"], arr["slot"], arr["nrm"], arr["uv"], outer + [stuff_mat])
            longest = max(hi[i] - lo[i] for i in range(3)) / 100.0
            cells = 1
            if spec["pattern"] == "blocks":
                cells = 2 if rng.random() < 0.35 else 1
            elif spec["pattern"] == "planks" and longest > 1.0:
                cells = int(rng.integers(2, 4))
            elif spec["pattern"] == "sheet" and longest > 0.8:
                cells = 2
            grain = np.array([0.0, 0.0, 1.0]) if spec["pattern"] == "planks" else None
            cracked = break_part(f"{name}_g{gi}", obj, cls, (0.4, 0.3, 0.2), 0.0, cells, config, rng, insides, grain)
            for c, piece in enumerate(cracked):
                me = piece.data
                pos, tris, mat, on, uv = mesh_arrays(me)
                names = [m.name if m else "" for m in me.materials]
                slot = np.array([1 if names[m].startswith("IN_") else 0 for m in mat])
                p3 = pos[tris]
                fn = np.cross(p3[:, 1] - p3[:, 0], p3[:, 2] - p3[:, 0])
                fn /= np.maximum(np.linalg.norm(fn, axis=1, keepdims=True), 1e-12)
                nrm = on.copy()
                bad = (np.linalg.norm(nrm, axis=2) < 0.5) | (slot == 1)[:, None]
                nrm[bad] = np.repeat(fn[:, None, :], 3, axis=1)[bad]
                # Outer faces keep box UVs in metres (the stuff's surface tiles by its own size in the game).
                col = np.full((len(tris), 3, 4), 255, np.uint8)
                drop_object(piece)
                ext = np.ptp(pos, axis=0)
                info_parts[-1]["pieces"].append(len(info_pieces))
                info_pieces.append({"part": gi, "cell": c, "bone": breakcore.bone_name(gi, c, cls, "", tint), "sizeCm": round(float(ext.max()), 2),
                                    "small": bool(ext.max() < config["budget"]["smallPieceCm"]), "triangles": int(len(tris))})
                pieces_out.append({"pos": pos, "tris": tris, "slot": slot, "nrm": nrm, "uv": uv, "col": col})
    info = {"outerSlots": 1, "insides": ["STUFF"], "parts": info_parts, "pieces": info_pieces, "kit": True,
            "thresholds": {cls: breakcore.damage_threshold(config, cls)}, "density": {cls: config["classes"][cls]["density"]},
            "jointThreshold": config["baseThreshold"] * config["jointStrength"]}
    return pieces_out, info


# ----------------------------------------------------------------------------------------------------------------------

def load_textures(meta, folder):
    textures = {}
    for i, slot in enumerate(meta.get("slots", [])):
        tex = {"useOrm": bool(slot.get("useOrm", True)), "roughScale": float(slot.get("roughScale", 1.0)),
               "constColor": tuple(slot.get("constColor", (0.5, 0.5, 0.5))), "constMetal": float(slot.get("constMetal", 0.0)),
               "constRough": float(slot.get("constRough", 0.6)), "tint": tuple(slot.get("tint", (1, 1, 1)))}
        for kind in ("color", "orm", "metal", "rough"):
            f = slot.get(kind)
            if f and (folder / f).exists():
                tex[kind] = read_rgba(folder / f)
        textures[i] = tex
    return textures


def reset_scene():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def run(only=None, force=False):
    config = breakcore.load_config()
    rules = rules_hash()
    OUT.mkdir(parents=True, exist_ok=True)
    listing = json.loads((SAVED / "models.json").read_text(encoding="utf-8")) if (SAVED / "models.json").exists() else {"models": [], "kits": config["kits"]}
    done = failed = skipped = 0
    for kit_name, spec in config["kits"].items():
        if only and kit_name not in only:
            continue
        out_json = OUT / f"{kit_name}.json"
        if not force and out_json.exists() and json.loads(out_json.read_text())["rulesHash"] == rules:
            skipped += 1
            continue
        reset_scene()
        pieces, info = drop_empty(*fracture_kit(kit_name, spec, config))
        info.update({"name": kit_name, "srcHash": "kit", "rulesHash": rules})
        write_pieces(OUT / f"{kit_name}.r3p", pieces)
        out_json.write_text(json.dumps(info, indent=1), encoding="utf-8")
        done += 1
        print(f"kit {kit_name}: {len(pieces)} pieces")
    for model in listing["models"]:
        name = model["name"]
        if only and name not in only and model["def"] not in only:
            continue
        meta_file = SRC / f"{name}.json"
        if not meta_file.exists():
            continue  # not exported (the mesh is not on this PC)
        meta = json.loads(meta_file.read_text(encoding="utf-8"))
        out_json = OUT / f"{name}.json"
        if not force and out_json.exists():
            old = json.loads(out_json.read_text(encoding="utf-8"))
            if old.get("srcHash") == meta.get("hash") and old.get("rulesHash") == rules:
                skipped += 1
                continue
        try:
            reset_scene()
            src = read_src(SRC / f"{name}.r3m")
            textures = load_textures(meta, SRC / name)
            glass_ok = model["prior"].get("glass", 0.0) > 0.0
            pieces, info = drop_empty(*fracture_model(name, src, textures, model["prior"], config, glass_ok))
            info.update({"name": name, "def": model["def"], "srcHash": meta.get("hash"), "rulesHash": rules})
            write_pieces(OUT / f"{name}.r3p", pieces)
            out_json.write_text(json.dumps(info, indent=1), encoding="utf-8")
            done += 1
            classes = sorted({p["class"] for p in info["parts"]})
            print(f"{name}: {len(info['parts'])} parts ({', '.join(classes)}), {len(pieces)} pieces")
        except Exception as e:  # one bad model must not stop the rest
            failed += 1
            print(f"FAILED {name}: {e}")
    print(f"fracture: {done} broken, {skipped} unchanged, {failed} failed")
    return failed


def main():
    argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
    only, force = None, False
    if "--only" in argv:
        only = set(argv[argv.index("--only") + 1].split(","))
    if "--force" in argv:
        force = True
    if "--selftest" in argv:
        import selftest  # noqa: F401  (tools/breakage/selftest.py)
        selftest.main(Path(argv[argv.index("--selftest") + 1]))
        return
    failed = run(only, force)
    sys.exit(1 if failed else 0)


if __name__ == "__main__" and bpy is not None:
    main()
