"""Hair of our own made strand by strand somewhere else (the orcs': tools/races/orc/hairgame.py), kept small in Git and handed to
grow_hair.py as it takes the MetaHuman grooms: assets/hair_own.json, assets/hair_own/<Style>.strands.xz and the plain heads they lie on.

A file is lzma over: "RHQ1", strands, points, the unit in metres; points of each strand (u16); each strand's first point (3 i32); then x of
all points, y, z as steps of steps (i16; a strand's first is 0, its second the first step). grow_hair_cached.py calls unpack() and grows
these in a pass of their own, so that no other style is grown again for them."""
import json
import lzma
import os
import struct

import numpy as np

TO_UNREAL = np.array([100.0, -100.0, 100.0])       # what mh_hair_import.py turns back


def read(path):
    """(points of each strand, all points in metres, Blender's axes)."""
    with lzma.open(path) as f:
        data = f.read()
    magic, strands, points, unit = struct.unpack_from("<4siif", data)
    if magic != b"RHQ1":
        raise ValueError(f"{path}: not our own hair")
    at = 16
    counts = np.frombuffer(data, "<u2", strands, at).astype(np.int64)
    at += strands * 2
    first = np.frombuffer(data, "<i4", strands * 3, at).reshape(-1, 3).astype(np.int64)
    at += strands * 12
    steps = np.frombuffer(data, "<i2", points * 3, at).reshape(3, -1).T.astype(np.int64)
    if counts.sum() != points:
        raise ValueError(f"{path}: {counts.sum()} points by the counts, {points} in the file")
    start = np.r_[0, np.cumsum(counts)[:-1]]

    def add_up(x):
        """Running sums that begin again at every strand."""
        total = np.cumsum(x, axis=0)
        return total - np.repeat(total[start] - x[start], counts, axis=0)
    return counts, (add_up(add_up(steps)) + np.repeat(first, counts, axis=0)) * unit


def rooted(counts, pts, head, triangles):
    """Every strand begins in the skin: one that starts off it (a plait's) gets a short first piece down to it."""
    from mathutils.bvhtree import BVHTree
    tree = BVHTree.FromPolygons(head.tolist(), triangles.tolist())
    start = np.r_[0, np.cumsum(counts)[:-1]]
    foot = np.array([tree.find_nearest(p)[0][:] for p in pts[start].tolist()])
    return counts + 1, np.insert(pts, start, foot, axis=0)


def unpack(folder, names, sex_of, out):
    """The styles as mh_hair_import.load_strands and load_head read them: one folder for each head they were made on."""
    for sex in sorted({sex_of[n] for n in names}):
        with lzma.open(os.path.join(folder, f"head_{sex}.json.xz"), "rt") as f:
            head = json.load(f)
        p = np.array(head["positions"]).reshape(-1, 3)
        tri = np.array(head["triangles"]).reshape(-1, 3)
        os.makedirs(os.path.join(out, sex), exist_ok=True)
        head.update(positions=(p * TO_UNREAL).ravel().tolist(), bonePositions=(np.array(head["bonePositions"]) * TO_UNREAL).tolist())
        with open(os.path.join(out, sex, "mesh_head.json"), "w") as f:
            json.dump(head, f)
        for name in (n for n in names if sex_of[n] == sex):
            counts, pts = rooted(*read(os.path.join(folder, name + ".strands.xz")), p, tri)
            with open(os.path.join(out, sex, name + ".strands"), "wb") as f:
                f.write(b"RHS1" + struct.pack("<ii", len(counts), len(pts)) + counts.astype("<i4").tobytes() + (pts * TO_UNREAL).astype("<f4").tobytes())
