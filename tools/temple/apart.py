"""The town kit's rule against faces that lie in one another (tools/towns/kit.py, which can't be imported without its own arguments)."""
import os
import sys

import bpy  # noqa: F401  (bmesh only exists once bpy is loaded)
import bmesh
import numpy as np

sys.path.append(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
import check_doubles  # noqa: E402


def apart(bm):
    """No two faces lie in one another: what was drawn twice goes, and a side that lies in another part's side comes out of it by a
    millimetre. Two such faces flicker in the game and come out black in pictures (tools/check_doubles.py)."""
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    for _ in range(6):
        bm.faces.ensure_lookup_table()
        bm.verts.index_update()
        tris = np.array([[v.co[:] for v in f.verts] for f in bm.faces], np.float64)
        found = check_doubles.doubles(tris) if len(tris) else []
        if not found:
            return
        part = {}
        for v in bm.verts:
            if v in part:
                continue
            part[v], todo = v.index, [v]
            while todo:
                for e in todo.pop().link_edges:
                    for w in e.verts:
                        if w not in part:
                            part[w] = v.index
                            todo.append(w)
        twice, ways = set(), {}
        for i, j, _area in found:
            i, j = min(i, j), max(i, j)
            if all(min(np.abs(p - q).max() for q in tris[i]) < 5e-5 for p in tris[j]):
                twice.add(j)
                continue
            f, g = bm.faces[i], bm.faces[j]
            a, b = part[f.verts[0]], part[g.verts[0]]
            if a != b:
                late = g if b > a else f
                have = ways.setdefault(max(a, b), [])
                side = (late.normal.copy(), late.normal.dot(late.verts[0].co))
                if all(n.dot(side[0]) < 0.999 or abs(d - side[1]) > 0.0003 for n, d in have):
                    have.append(side)
        if not twice and not ways:
            return
        for v, p in part.items():
            at = v.co.copy()
            for n, d in ways.get(p, ()):
                if abs(n.dot(at) - d) < 0.0006:
                    v.co += n * 0.001
        bmesh.ops.delete(bm, geom=[bm.faces[i] for i in twice], context="FACES")
