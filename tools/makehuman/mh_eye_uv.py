"""MakeHuman's eyeball has two faces on the LEFT eye's clear front whose texture places are turned round, one right over the iris: a dark square speck towards the nose, in every
eye material, on every person (seen in Unreal 2027-01-01, found in the mesh 01-02). The right eye has none. Here each corner of the left front takes the place its mirrored
point has on the right (docs/design/eyes.md). Used by mh_export.py on every body."""
import numpy as np

MIDDLE = np.array([0.9353, 0.0668])     # of the clear front's round piece in the texture (v up), both eyes lie on the same one
REACH = 0.07
OFF = 0.001                             # further off than this is wrong: the two eyes agree to 0.0001


def mended(points, corner_point, uv):
    """(uv, how many corners were wrong). points: (n, 3), x across; corner_point: each face corner's point; uv: each corner's place."""
    points, corner_point, uv = np.asarray(points, float), np.asarray(corner_point), np.array(uv, float)
    front = np.where(np.linalg.norm(uv - MIDDLE, axis=1) < REACH)[0]
    if not len(front):
        return uv, 0
    x = points[corner_point[front], 0]
    across = (x.min() + x.max()) / 2
    left, right = front[x > across], front[x <= across]
    if not len(left) or not len(right):
        return uv, 0
    there, first = np.unique(corner_point[right], return_index=True)
    place = uv[right][first]
    mirrored = points[there] * [-1, 1, 1] + [2 * across, 0, 0]
    ids, back = np.unique(corner_point[left], return_inverse=True)
    gap = np.linalg.norm(points[ids][:, None] - mirrored[None], axis=2)
    near = gap.argmin(1)
    if gap.min(1).max() > 0.02 * np.ptp(x):      # not a mirrored pair of eyes: leave it alone
        return uv, 0
    want = place[near][back]
    wrong = np.linalg.norm(uv[left] - want, axis=1) > OFF
    uv[left[wrong]] = want[wrong]
    return uv, int(wrong.sum())


def mend(obj, log=print):
    """The same on a Blender object that has the eyes."""
    me = obj.data
    if not me.uv_layers:
        return 0
    co, cp = np.empty(len(me.vertices) * 3, "f4"), np.empty(len(me.loops), "i4")
    me.vertices.foreach_get("co", co)
    me.loops.foreach_get("vertex_index", cp)
    layer, uv = me.uv_layers[0].data, np.empty(len(me.loops) * 2, "f4")
    layer.foreach_get("uv", uv)
    new, wrong = mended(co.reshape(-1, 3), cp, uv.reshape(-1, 2))
    if wrong:
        layer.foreach_set("uv", new.astype("f4").ravel())
        me.update()
    log("eyes %s: %d corners of the left front had the wrong place in the picture" % (obj.name, wrong))
    return wrong
