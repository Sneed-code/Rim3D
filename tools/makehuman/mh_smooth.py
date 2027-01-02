# The body up close (docs/design/body-builds.md "The outline"; sneed 2026-12-23: jagged fingertips, toes, feet and shoulders;
# 2027-01-02: corners an inch apart on the breasts and the rest of the body): the same body with points added between its own,
# all on one smooth surface that goes through EVERY point the body has. No old point moves, so nothing is reshaped, rounded off or
# covered: a nipple, a nail or a fold keeps its height and its place, and only the flat faces between its points become round.
#   - The surface is Catmull and Clark's, its net worked out so that it passes through the body's points. It is one fixed sum of
#     the old points, the same for every shape key, so sliders, builds, races and faces still add up exactly as before; the
#     skin weights follow by the same sum, the texture places halfway along each side.
#   - Where rings of points lie close together beside long faces (nails, knuckles, toes) such a surface swings too far and makes
#     ripples: there a new point goes no further from the flat face than the skin's own directions round it ask for.
#   - In a fold too tight for a curve (between lips, toes, in a nostril) the new points lie flat between the old ones, so no
#     face turns over in any shape.
#   - Points are added only where a flat face would show: a face is cut once or twice by the worst of ALL the body's shapes
#     (big breasts, obese, orc ...), not by how the plain body looks.
# It is written beside the body as <name>_Smooth.fbx and becomes the body's second level of detail, drawn near the camera only.
# The sums are plain numpy (tests: tools/tests/test_mh_smooth.py); only smooth_body needs Blender.
import numpy as np

TURN = 6.0           # degrees between two faces ...
GAP = 0.0003         # ... and metres between the flat face and the curve: both more than this shows, and the face is cut
GAP_FAR = 0.0006     # the same for the shapes far from the plain body (races, builds): twice as much, or everybody pays for the giant
NEAR_KEYS = ("Breasts",)           # shapes looked at as closely as the plain body (the first of the shapes)
FACE_KEYS = ("Face_", "Shape")     # shapes of the face: many, small, and on skin that is fine already
FOLD_ROUNDS = 6      # of laying points flat in tight folds
SWING = 1.25         # how much further than the skin's directions ask for a new point may lie ...
SWING_FREE = 0.00005 # ... and metres that are always fine
ROUNDS = 14          # of working out the net: what is left is under a hundredth of a millimetre


class Sum:
    """A sparse matrix: each row a sum of old rows."""

    def __init__(self, row, col, val, shape):
        key = np.asarray(row, np.int64) * shape[1] + np.asarray(col, np.int64)
        key, where = np.unique(key, return_inverse=True)
        self.val = np.bincount(where, np.asarray(val, float), len(key))
        self.row, self.col, self.shape = key // shape[1], key % shape[1], shape
        self.start = np.searchsorted(self.row, np.arange(shape[0] + 1))

    def __call__(self, x):
        x = np.asarray(x)
        out = np.zeros((self.shape[0],) + x.shape[1:], x.dtype)
        full = np.flatnonzero(np.diff(self.start))
        step = 200000        # entries at a time, so many shapes at once stay small in memory
        at = 0
        while at < len(full):
            to = max(at + 1, int(np.searchsorted(self.start[full], self.start[full[at]] + step)))
            rows = full[at:to]
            a, b = self.start[rows[0]], self.start[rows[-1] + 1]
            out[rows] = np.add.reduceat(self.val[a:b, None].astype(x.dtype) * x[self.col[a:b]].reshape(b - a, -1),
                                        self.start[rows] - a, axis=0).reshape((len(rows),) + x.shape[1:])
            at = to
        return out

    def rows(self, wanted):
        keep = np.full(self.shape[0], -1)
        keep[wanted] = np.arange(len(wanted))
        ok = keep[self.row] >= 0
        return Sum(keep[self.row[ok]], self.col[ok], self.val[ok], (len(wanted), self.shape[1]))

    def after(self, first):
        """This sum of that sum."""
        count = np.diff(first.start)[self.col]
        mine = np.repeat(np.arange(len(self.col)), count)
        theirs = np.arange(count.sum()) - np.repeat(np.cumsum(count) - count, count) + first.start[self.col][mine]
        return Sum(self.row[mine], first.col[theirs], self.val[mine] * first.val[theirs], (self.shape[0], first.shape[1]))


class Net:
    """Faces (any number of corners): `corner` the points, `start` where each face begins."""

    def __init__(self, corner, size, points):
        self.corner, self.size, self.points = np.asarray(corner, np.int64), np.asarray(size, np.int64), int(points)
        self.start = np.r_[0, np.cumsum(self.size)]
        self.face = np.repeat(np.arange(len(self.size)), self.size)
        place = np.arange(len(self.corner))
        last = place == self.start[self.face + 1] - 1
        first = place == self.start[self.face]
        self.next = np.where(last, self.start[self.face], place + 1)
        self.before = np.where(first, self.start[self.face + 1] - 1, place - 1)
        ends = np.sort(np.stack([self.corner, self.corner[self.next]], 1), 1)
        key, self.edge, self.uses = np.unique(ends[:, 0] * self.points + ends[:, 1], return_inverse=True, return_counts=True)
        self.ends = np.stack([key // self.points, key % self.points], 1)      # of each edge; .edge: of each corner, the side after it
        self.rim = self.uses != 2

    def finer(self):
        """Once cut: the net of quads (each corner's own quad: the point, the side after it, the middle, the side before it),
        its points the old ones, then the sides' middles, then the faces' middles."""
        n, e = self.points, len(self.ends)
        quads = np.stack([self.corner, n + self.edge, n + e + self.face, n + self.edge[self.before]], 1)
        return Net(quads.ravel(), np.full(len(quads), 4), n + e + len(self.size))

    def _stays(self):
        """Points on an open rim (or where more than two faces meet): they stay, and the rim keeps its line, so a part that
        meets the body there still does."""
        odd = np.bincount(self.ends[self.rim].ravel(), minlength=self.points) > 0
        return odd | (np.bincount(self.corner, minlength=self.points) == 0)

    def cut(self):
        """Catmull and Clark's sum from this net's points to the finer net's."""
        n, e, f = self.points, len(self.ends), len(self.size)
        stays = self._stays()
        R, C, V = [], [], []

        def put(r, c, v):
            R.append(r), C.append(c), V.append(np.broadcast_to(v, r.shape).astype(float))
        share = 1.0 / self.size[self.face]
        put(n + e + self.face, self.corner, share)                                                # a face's middle
        rim = np.flatnonzero(self.rim)
        inner = np.flatnonzero(~self.rim)
        for i in (0, 1):
            put(n + rim, self.ends[rim, i], 0.5)
            put(n + inner, self.ends[inner, i], 0.25)
        # an inner side: a quarter of both ends, a quarter of both faces' middles
        sides = np.flatnonzero(~self.rim[self.edge])                 # corners whose side is an inner one: its two faces
        size = self.size[self.face[sides]]
        which = np.repeat(np.arange(len(sides)), size)
        into = np.arange(size.sum()) - np.repeat(np.cumsum(size) - size, size) + np.repeat(self.start[self.face[sides]], size)
        put(n + self.edge[sides][which], self.corner[into], 0.25 / size[which])
        # the old points
        k = np.maximum(np.bincount(self.ends[~self.rim].ravel(), minlength=n), 1).astype(float)
        plain = ~stays
        at = np.flatnonzero(plain)
        put(at, at, (k[at] - 2) / k[at])
        for i in (0, 1):
            a, b = self.ends[:, i], self.ends[:, 1 - i]
            ok = plain[a]
            put(a[ok], b[ok], 1 / k[a[ok]] ** 2)
        mine = np.flatnonzero(plain[self.corner])
        size = self.size[self.face[mine]]
        which = np.repeat(np.arange(len(mine)), size)
        into = np.arange(size.sum()) - np.repeat(np.cumsum(size) - size, size) + np.repeat(self.start[self.face[mine]], size)
        v = self.corner[mine][which]
        put(v, self.corner[into], 1 / k[v] ** 2 / size[which])
        put(np.flatnonzero(stays), np.flatnonzero(stays), 1.0)
        return Sum(np.concatenate(R), np.concatenate(C), np.concatenate(V), (n + e + f, n))

    def limit(self):
        """Where this net's points (all quads) end up on the surface when it is cut for ever."""
        stays = self._stays()
        R, C, V = [], [], []

        def put(r, c, v):
            R.append(r), C.append(c), V.append(np.broadcast_to(v, r.shape).astype(float))
        k = np.bincount(self.ends.ravel(), minlength=self.points).astype(float)
        plain = ~stays
        at = np.flatnonzero(plain)
        put(at, at, k[at] / (k[at] + 5))
        for i in (0, 1):
            a, b = self.ends[:, i], self.ends[:, 1 - i]
            ok = plain[a]
            put(a[ok], b[ok], 4 / (k[a[ok]] * (k[a[ok]] + 5)))
        mine = np.flatnonzero(plain[self.corner])
        v = self.corner[mine]
        put(v, self.corner[self.next[self.next[mine]]], 1 / (k[v] * (k[v] + 5)))
        put(np.flatnonzero(stays), np.flatnonzero(stays), 1.0)
        return Sum(np.concatenate(R), np.concatenate(C), np.concatenate(V), (self.points, self.points))


class Surface:
    """The smooth surface through all of a net's points, twice as fine and four times as fine."""

    def __init__(self, net):
        self.net = net
        self.one = net.finer()
        self.two = self.one.finer()
        cut = net.cut()
        self.at_two = self.two.limit().after(self.one.cut()).after(cut)
        self.at_one = self.one.limit().after(cut)
        self.through = self.at_one.rows(np.arange(net.points))

    def net_through(self, x):
        """The net whose surface goes through x (Chebyshev's iteration: the sum's own values lie between a ninth and 1)."""
        low, high = 1.0 / 9.0, 1.05
        mid, half = (high + low) / 2, (high - low) / 2
        c = x.copy()
        left = x - self.through(c)
        step, turn = None, 0.0
        for i in range(ROUNDS):
            if i == 0:
                step, turn = left / mid, 1.0 / mid
            else:
                b = (half * turn / 2) ** 2 if i > 1 else 0.5 * (half * turn) ** 2
                turn = 1.0 / (mid - b / turn)
                step = turn * left + b * step
            c = c + step
            left = x - self.through(c)
        return c


def corner_sizes(points, tris, sides):
    """Each side's turn (degrees) and the gap between its flat faces and the curve (metres). `sides`: shared_sides(tris)."""
    ends, f, g = sides
    n = np.cross(points[tris[:, 1]] - points[tris[:, 0]], points[tris[:, 2]] - points[tris[:, 0]])
    area = np.linalg.norm(n, axis=1)
    n = n / np.maximum(area, 1e-14)[:, None]
    turn = np.arccos(np.clip((n[f] * n[g]).sum(1), -1, 1))
    long = np.linalg.norm(points[ends[:, 0]] - points[ends[:, 1]], axis=1)
    wide = np.minimum(area[f], area[g]) / np.maximum(long, 1e-9) * 0.5      # a triangle is half as wide as it is high
    return np.degrees(turn), turn * wide / 4


def shared_sides(tris):
    """Sides two triangles share: their ends and the two triangles."""
    e = np.sort(np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]]), 1)
    f = np.tile(np.arange(len(tris)), 3)
    order = np.lexsort((e[:, 1], e[:, 0]))
    e, f = e[order], f[order]
    at = np.flatnonzero((e[1:] == e[:-1]).all(1))
    return e[at], f[at], f[at + 1]


def fan(net):
    """A net's triangles and the face each comes from."""
    tri, own = [], []
    for k in range(1, int(net.size.max(initial=3)) - 1):
        ok = np.flatnonzero(net.size > k + 1)
        s = net.start[ok]
        tri.append(np.stack([net.corner[s], net.corner[s + k], net.corner[s + k + 1]], 1)), own.append(ok)
    return np.concatenate(tri), np.concatenate(own)


def depths(surface, shapes, unit=1.0, gaps=None):
    """How often each of the body's faces is cut (0, 1 or 2): until in none of these shapes a flat face shows. No two
    neighbours differ by more than once. `gaps`: how much may show in each shape (GAP)."""
    net = surface.net
    deep = np.zeros(len(net.size), np.int64)
    parent = net.face                                     # of each face of the net cut once
    for level, (flat, own) in enumerate(((net, np.arange(len(net.size))), (surface.one, parent))):
        tris, part = fan(flat)
        sides = shared_sides(tris)
        for x, most_gap in zip(shapes, gaps or [GAP] * len(shapes)):
            p = x if level == 0 else surface.at_one(surface.net_through(x))
            turn, gap = corner_sizes(p * unit, tris, sides)
            bad = (turn > TURN) & (gap > most_gap)
            for f in (sides[1][bad], sides[2][bad]):
                face = own[part[f]]
                deep[face[deep[face] >= level]] = level + 1
    for _ in range(2):
        most = np.zeros(len(net.ends), np.int64)
        np.maximum.at(most, net.edge, deep[net.face])
        beside = np.zeros(len(deep), np.int64)
        np.maximum.at(beside, net.face, most[net.edge])
        deep = np.maximum(deep, beside - 1)
    # A face with two or more cut sides is cut itself.
    most = np.zeros(len(net.ends), np.int64)
    np.maximum.at(most, net.edge, deep[net.face])
    cut_sides = np.bincount(net.face, (most[net.edge] > 0).astype(float), len(deep))
    return np.where((deep == 0) & (cut_sides > 1), 1, deep)


def pieces(surface, deep):
    """The new faces: [(points of the net cut twice, [(corner of the old net, weight), ...] per point, old face)]. Point
    numbers are those of surface.two: the old points first."""
    net, one = surface.net, surface.one
    n1, e1 = one.points, len(one.ends)
    most = np.zeros(len(net.ends), np.int64)
    np.maximum.at(most, net.edge, deep[net.face])
    out = []
    edge_mid = net.points + net.edge
    for f in range(len(net.size)):
        a, b = net.start[f], net.start[f + 1]
        cs = range(a, b)
        side = {c: most[net.edge[c]] for c in cs}
        if deep[f] == 0:
            cut = [c for c in cs if side[c] > 0]
            ring = []
            for c in cs:
                ring.append((int(net.corner[c]), ((c, 1.0),)))
                if side[c] > 0:
                    ring.append((int(edge_mid[c]), ((c, 0.5), (int(net.next[c]), 0.5))))
            if not cut:
                out.append((ring, f))
            else:                                   # one side cut: three triangles from its middle
                at = next(i for i, r in enumerate(ring) if len(r[1]) == 2)
                ring = ring[at:] + ring[:at]
                out.extend(([ring[0], ring[i], ring[i + 1]], f) for i in range(1, len(ring) - 1))
            continue
        middle = (net.points + len(net.ends) + f, tuple((c, 1.0 / (b - a)) for c in cs))
        for c in cs:
            p = int(net.before[c])
            quad = [(int(net.corner[c]), ((c, 1.0),)), (int(edge_mid[c]), ((c, 0.5), (int(net.next[c]), 0.5))), middle,
                    (int(edge_mid[p]), ((p, 0.5), (c, 0.5)))]
            finer = [deep[f] == 2] * 4
            finer[0] = finer[0] or side[c] > 1
            finer[3] = finer[3] or side[p] > 1
            if not any(finer):
                out.append((quad, f))
                continue
            k = 4 * c                                # this quad's own corners in the net cut once
            mids = []
            for i in range(4):
                u, v = quad[i], quad[(i + 1) % 4]
                mids.append((n1 + int(one.edge[k + i]), tuple((x, w / 2) for x, w in u[1] + v[1])))
            heart = (n1 + e1 + c, tuple((x, w / 4) for q in quad for x, w in q[1]))
            if all(finer):
                out.extend(([quad[i], mids[i], heart, mids[i - 1]], f) for i in range(4))
                continue
            ring = []
            for i in range(4):
                ring.append(quad[i])
                if finer[i]:
                    ring.append(mids[i])
            if sum(finer) == 1:
                at = ring.index(mids[finer.index(True)])
                ring = ring[at:] + ring[:at]
                out.extend(([ring[0], ring[i], ring[i + 1]], f) for i in range(1, len(ring) - 1))
            else:
                out.extend(([heart, ring[i], ring[(i + 1) % len(ring)]], f) for i in range(len(ring)))
    return out


class Finer:
    """A body's net made finer. `shapes`: the whole body (points x 3) in every shape that decides where."""

    def __init__(self, corner, size, points, shapes, unit=1.0, gaps=None):
        self.surface = Surface(Net(corner, size, points))
        self.deep = depths(self.surface, shapes, unit, gaps)
        made = pieces(self.surface, self.deep)
        ids = np.array([p for ring, _ in made for p, _ in ring], np.int64)
        used = np.unique(ids)
        used = np.union1d(np.arange(points), used)          # every old point stays, in its old place in the list
        self.points = len(used)
        self.faces = np.searchsorted(used, ids)
        self.sizes = np.array([len(ring) for ring, _ in made], np.int64)
        self.old_face = np.array([f for _, f in made], np.int64)
        row = np.array([i for i, mix in enumerate(m for ring, _ in made for _, m in ring) for _ in mix], np.int64)
        mix = np.array([x for ring, _ in made for _, m in ring for x in m], float).reshape(-1, 2)
        self.corners = Sum(row, mix[:, 0].astype(np.int64), mix[:, 1], (len(ids), len(self.surface.net.corner)))
        self.old = points
        # Where each new point would lie with no curve at all: its own mix of its old face's corners.
        ids_row = self.faces[self.corners.row]
        first = np.zeros(self.points, np.int64)
        first[self.faces[::-1]] = np.arange(len(ids))[::-1]
        own = self.corners.row == first[ids_row]
        new = own & (ids_row >= points)
        self.flat_move = Sum(ids_row[new] - points, self.surface.net.corner[self.corners.col[new]], self.corners.val[new],
                             (self.points - points, points))
        self.move = self.surface.at_two.rows(used[points:])
        self.flat = np.zeros(self.points - points)          # of each new point: 0 on the curve, 1 flat
        for x, gap in zip(shapes, gaps or [GAP] * len(shapes)):
            if gap <= GAP:
                self.calm(x, unit)

    def calm(self, x, unit):
        """Lays back the new points that swing further out than the directions of the skin at the old points ask for."""
        net = self.surface.net
        normal = np.zeros_like(x)
        whole = np.add.reduceat(np.cross(x[net.corner], x[net.corner[net.next]]), net.start[:-1], axis=0)
        np.add.at(normal, net.corner, whole[net.face])
        normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-12)
        curve, flat = self.both(x)
        row, col = self.flat_move.row, self.flat_move.col
        rise = self.flat_move.val * ((x[col] - flat[row]) * normal[col]).sum(1)
        asked = np.zeros_like(flat)
        np.add.at(asked, row, rise[:, None] * normal[col] / 2)       # half way to the old points' tangent planes: a circle's own curve
        up = self.flat_move(normal)
        up /= np.maximum(np.linalg.norm(up, axis=1, keepdims=True), 1e-12)
        has, may = ((curve - flat) * up).sum(1), (asked * up).sum(1)
        most = np.where(has * may > 0, np.abs(may) * SWING, 0) + SWING_FREE / unit
        self.flat = np.maximum(self.flat, 1 - np.minimum(1, most / np.maximum(np.abs(has), 1e-12)))

    def both(self, x):
        return self.move(self.surface.net_through(x)), self.flat_move(x)

    def __call__(self, x):
        """Anything the old points have (places, moves, skin weights) for the new ones; the old points' own stay as they are."""
        curve, flat = self.both(x)
        share = self.flat.reshape((-1,) + (1,) * (x.ndim - 1))
        return np.concatenate([x, curve + (flat - curve) * share])

    def lay_folds(self, shapes):
        """Lays the new points flat round every new face that is turned over against its old face in one of these shapes.
        Returns how many are left turned over (where the body itself is folded that way) and how many points lie flat."""
        tris, own = fan(Net(self.faces, self.sizes, self.points))
        own = self.old_face[own]
        net = self.surface.net

        def turned(p, x):
            a, b = x[net.corner], x[net.corner[net.next]]
            whole = np.add.reduceat(np.cross(a, b), net.start[:-1], axis=0)
            return (np.cross(p[tris[:, 1]] - p[tris[:, 0]], p[tris[:, 2]] - p[tris[:, 0]]) * whole[own]).sum(1) < 0
        known = [(x, *self.both(x)) for x in shapes]
        left = 0
        for _ in range(FOLD_ROUNDS):
            add = np.zeros(self.points)
            left = 0
            for x, curve, flat in known:
                bad = turned(np.concatenate([x, curve + (flat - curve) * self.flat[:, None]]), x)
                left += int(bad.sum())
                add[tris[bad].ravel()] = 1.0
            if not left:
                break
            near = add.copy()                                 # the ring round them half as much, so nothing breaks off
            np.maximum.at(near, tris.ravel(), np.repeat(add[tris].max(1), 3) * 0.5)
            self.flat = np.maximum(np.minimum(self.flat + near[self.old:] * 0.5, 1.0), self.flat)
        return left, int((self.flat > 0).sum())


def smooth_body(body, log=print):
    """Makes this body object finer in place (its mesh must be its own copy)."""
    import bpy
    mesh = body.data
    unit = float(np.mean(np.abs(body.matrix_world.to_scale())))
    if body.dimensions.z > 10:
        unit *= 0.01        # already in Unreal's centimetres
    n = len(mesh.vertices)

    def read(data, name, width, kind=np.float32):
        a = np.empty(len(data) * width, dtype=kind)
        data.foreach_get(name, a)
        return a.reshape(-1, width) if width > 1 else a

    blocks = list(mesh.shape_keys.key_blocks) if mesh.shape_keys else []
    first = read(blocks[0].data if blocks else mesh.vertices, "co", 3).astype(np.float64)
    keys = [read(k.data, "co", 3) for k in blocks]
    deciding, gaps = [first], [GAP]
    for b, k in list(zip(blocks, keys))[1:]:
        if not b.name.startswith(FACE_KEYS) and np.abs(k - first).max() * unit > 0.002:
            deciding.append(k.astype(np.float64))
            gaps.append(GAP if b.name.startswith(NEAR_KEYS) else GAP_FAR)
    made = Finer(read(mesh.loops, "vertex_index", 1, np.int32), read(mesh.polygons, "loop_total", 1, np.int32), n, deciding, unit, gaps)

    faces = [k.astype(np.float64) for b, k in zip(blocks, keys) if b.name.startswith(FACE_KEYS) and np.abs(k - first).max() * unit > 0.004]
    left, lying = made.lay_folds(deciding + faces[::max(1, len(faces) // 40)])

    fine = bpy.data.meshes.new(mesh.name + "_fine")
    fine.vertices.add(made.points)
    fine.loops.add(len(made.faces))
    fine.polygons.add(len(made.sizes))
    places = made(first)
    fine.vertices.foreach_set("co", places.astype(np.float32).ravel())
    fine.loops.foreach_set("vertex_index", made.faces.astype(np.int32))
    fine.polygons.foreach_set("loop_start", np.r_[0, np.cumsum(made.sizes)[:-1]].astype(np.int32))
    for m in mesh.materials:
        fine.materials.append(m)
    for name, kind in (("material_index", np.int32), ("use_smooth", bool)):
        fine.polygons.foreach_set(name, read(mesh.polygons, name, 1, kind)[made.old_face])
    for layer in mesh.uv_layers:
        new = fine.uv_layers.new(name=layer.name)
        new.data.foreach_set("uv", made.corners(read(layer.data, "uv", 2).astype(np.float64)).astype(np.float32).ravel())
        new.active_render = layer.active_render
    if mesh.uv_layers.active:
        fine.uv_layers.active = fine.uv_layers[mesh.uv_layers.active.name]
    fine.update(calc_edges=True)

    weights = np.zeros((n, len(body.vertex_groups)))
    for v in mesh.vertices:
        for g in v.groups:
            weights[v.index, g.group] = g.weight
    relative = [(k.name, k.relative_key.name, k.slider_min, k.slider_max, k.value, k.mute) for k in blocks]
    name = mesh.name
    groups = [g.name for g in body.vertex_groups]
    body.data = fine
    body.vertex_groups.clear()
    more = np.maximum(made(weights)[n:], 0.0)
    more[more < 0.002] = 0.0
    # As much weight in all as the points round about have (1, or less where the skin has less).
    more *= np.clip(made(weights.sum(1, keepdims=True))[n:], 0, None) / np.maximum(more.sum(1, keepdims=True), 1e-9)
    weights = np.concatenate([weights, more])
    for i, g in enumerate(groups):
        group = body.vertex_groups.new(name=g)
        for v in np.flatnonzero(weights[:, i] > 0):
            group.add([int(v)], float(weights[v, i]), "REPLACE")
    if blocks:
        for at in range(0, len(keys), 48):                     # many at once: the same sum for each
            some = np.stack([k - first for k in keys[at:at + 48]], 2).reshape(n, -1)
            moves = made(some).reshape(made.points, 3, -1)
            for i in range(moves.shape[2]):
                row = relative[at + i]
                key = body.shape_key_add(name=row[0], from_mix=False)
                key.data.foreach_set("co", (places + moves[:, :, i]).astype(np.float32).ravel())
        for row in relative:
            key = fine.shape_keys.key_blocks[row[0]]
            key.relative_key = fine.shape_keys.key_blocks[row[1]]
            key.slider_min, key.slider_max, key.value, key.mute = row[2:]
    bpy.data.meshes.remove(mesh)
    fine.name = name
    fine.update()
    miss = np.abs(made.surface.through(made.surface.net_through(first)) - first).max() * unit
    log("smooth outline: %d points to %d, %d faces (%d cut once, %d twice) by %d shapes; the surface passes %.4f mm from the old points; %d new points laid back (folds, ripples), %d small faces stay turned over" % (
        n, made.points, len(made.sizes), int((made.deep == 1).sum()), int((made.deep == 2).sum()), len(deciding), miss * 1000, lying, left))
