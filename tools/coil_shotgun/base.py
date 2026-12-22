"""Astra's chain shotgun, cut down to what the coil shotgun keeps: receiver, bolt, lower, grip, trigger, stock.
Reads the original GLB and never writes to it."""
import bpy, numpy as np
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
DROP_BONES = {'Mag', 'MagFollower', 'MagSpring', 'MagRound_01', 'MagRound_02', 'MagRound_03', 'ChamberRound', 'JamCasing'}


def load(glb):
    bpy.ops.import_scene.gltf(filepath=glb, bone_heuristic='BLENDER')
    o = bpy.data.objects['Gun_ChainShotgun']; me = o.data; n = len(me.vertices)
    co = np.empty(n*3); me.vertices.foreach_get('co', co); co = co.reshape(-1, 3)*1000
    _, w = np.unique(np.round(co*100).astype(np.int64), axis=0, return_inverse=True); w = w.ravel()
    e = np.empty(len(me.edges)*2, int); me.edges.foreach_get('vertices', e); e = w[e.reshape(-1, 2)]
    nc, l = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), shape=(w.max()+1,)*2)); l = l[w]
    names = [g.name for g in o.vertex_groups]; vb = np.array([v.groups[0].group for v in me.vertices])
    first = np.unique(l, return_index=True)[1]; bone = [names[vb[i]] for i in first]
    lo = np.full((nc, 3), 1e9); hi = np.full((nc, 3), -1e9); np.minimum.at(lo, l, co); np.maximum.at(hi, l, co); c = (lo+hi)/2
    keep = np.array([bone[i] not in DROP_BONES and not (c[i, 0] > 226) and not (lo[i, 2] > 176.8 and c[i, 0] > -115 and c[i, 2] > 181.5) and not (212 < c[i, 0] < 224 and abs(c[i, 1]) > 29.5 and 85 < c[i, 2] < 118 and hi[i, 0]-lo[i, 0] < 34) for i in range(nc)])
    return o, l, keep, bone, co


def cut(glb, name='Base'):
    "keep only the wanted shells; vertex group = bone"
    import bmesh
    old = set(bpy.data.objects); o, l, keep, bone, co = load(glb)
    for x in list(bpy.data.objects):
        if x is not o and x not in old and x.type != 'ARMATURE': bpy.data.objects.remove(x)
    rig = o.parent; m = o.matrix_world.copy(); o.modifiers.clear(); o.parent = None; o.matrix_world = m
    if rig: bpy.data.objects.remove(rig)
    bm = bmesh.new(); bm.from_mesh(o.data); bm.verts.ensure_lookup_table()
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if not keep[l[v.index]]], context='VERTS'); bm.to_mesh(o.data); bm.free()
    o.name = name; return o
