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
#   - Clothes (cloth=True) are made finer by the same rule, so a tight top shows no corners the body no longer has. Two things differ:
#     an open rim (neckline, hem, cuff) is a smooth line itself, except at its corners and where another piece is sewn on; and a
#     sharp edge (a sole, a brim, a pleat: HARD) stays sharp. And snug cloth was laid over the body's FLAT faces: first each of its
#     points moves as far as the skin under it did when that became round (up to 2 to 3 mm, class Skin), or the skin would come through.
# It is written beside the body as <name>_Smooth.fbx and becomes the body's second level of detail, drawn near the camera only.
# The sums are plain numpy (tests: tools/tests/test_mh_smooth.py); only smooth_body needs Blender.
import numpy as np

TURN = 6.0           # degrees between two faces ...
GAP = 0.0003         # ... and metres between the flat face and the curve: both more than this shows, and the face is cut
GAP_FAR = 0.0006     # the same for the shapes far from the plain body (races, builds): twice as much, or everybody pays for the giant
CLOTH = 1.7          # clothes may show this much more: cloth has folds of its own, and a person wears several pieces
NEAR_KEYS = ("Breasts",)           # shapes looked at as closely as the plain body (the first of the shapes)
FACE_KEYS = ("Face_", "Shape", "Bend_")     # (Bend_: clothes at bent joints) shapes of the face: many, small, and on skin that is fine already
FOLD_ROUNDS = 6      # of laying points flat in tight folds
SWING = 1.25         # how much further than the skin's directions ask for a new point may lie ...
SWING_FREE = 0.00005 # ... and metres that are always fine
MOVED = 0.00002         # metres: a shape that moves the skin less than this doesn't move it
HARD = 65.0          # clothes: two faces that meet at more degrees than this meet in a sharp edge
RIM_CORNER = 50.0    # clothes: a rim that turns more than this at a point has a corner there
NEAR, FAR = 0.02, 0.05   # clothes this near the skin (metres) move out with it where it became round, from FAR on not at all
LIFT, LIFT_ROUNDS = 0.006, 3     # drawn skin that stands this far through cloth is covered by it (Skin.lift)
OVER = 0.0006            # ... and this much more, for what is left between the two nets' points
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
    """Faces (any number of corners): `corner` the points, `start` where each face begins. For clothes: `hard` the sides (two
    points each) that stay sharp, `tips` the points of a rim or sharp edge that stay where they are (None: all of them)."""

    def __init__(self, corner, size, points, hard=None, tips=None):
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
        if hard is not None and len(hard):
            hard = np.sort(hard, 1)
            self.rim = self.rim | np.isin(key, hard[:, 0] * self.points + hard[:, 1])
        self.tips = tips

    def finer(self):
        """Once cut: the net of quads (each corner's own quad: the point, the side after it, the middle, the side before it),
        its points the old ones, then the sides' middles, then the faces' middles."""
        n, e = self.points, len(self.ends)
        quads = np.stack([self.corner, n + self.edge, n + e + self.face, n + self.edge[self.before]], 1)
        rim = np.flatnonzero(self.rim)
        hard = np.concatenate([np.stack([self.ends[rim, i], n + rim], 1) for i in (0, 1)])
        tips = None if self.tips is None else np.r_[self.tips, np.zeros(e + len(self.size), bool)]
        return Net(quads.ravel(), np.full(len(quads), 4), n + e + len(self.size), hard, tips)

    def _stays(self):
        """Points on an open rim (or where more than two faces meet): they stay, and the rim keeps its line, so a part that
        meets the body there still does."""
        rims = np.bincount(self.ends[self.rim].ravel(), minlength=self.points)
        odd = rims > 0 if self.tips is None else (rims > 0) & ((rims != 2) | self.tips)
        return odd | (np.bincount(self.corner, minlength=self.points) == 0)

    def _along(self, stays, put, own, beside):
        """The points of a smooth rim: a sum of themselves and the two rim points beside them."""
        if self.tips is None:
            return stays
        ends = self.ends[self.rim]
        line = np.bincount(ends.ravel(), minlength=self.points) > 0
        line &= ~stays
        at = np.flatnonzero(line)
        put(at, at, own)
        for i in (0, 1):
            ok = line[ends[:, i]]
            put(ends[ok, i], ends[ok, 1 - i], beside)
        return stays | line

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
        plain = ~self._along(stays, put, 0.75, 0.125)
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
        plain = ~self._along(stays, put, 2 / 3, 1 / 6)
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


def rim_turns(net):
    """Where a rim goes on: pairs of its sides and the point between them (points with two of them)."""
    rim = np.flatnonzero(net.rim)
    at = np.concatenate([net.ends[rim, 0], net.ends[rim, 1]])
    side = np.r_[rim, rim]
    order = np.argsort(at, kind="stable")
    at, side = at[order], side[order]
    first = np.flatnonzero(np.r_[True, at[1:] != at[:-1]])
    two = first[np.diff(np.r_[first, len(at)]) == 2]
    return at[two], side[two], side[two + 1]


def rim_bends(net, points, turns):
    """How much a rim turns at each of these places (degrees), and its shorter side there."""
    at, a, b = turns
    u = points[at] - points[net.ends[a].sum(1) - at]
    v = points[net.ends[b].sum(1) - at] - points[at]
    lu, lv = np.linalg.norm(u, axis=1), np.linalg.norm(v, axis=1)
    return np.degrees(np.arccos(np.clip((u * v).sum(1) / np.maximum(lu * lv, 1e-14), -1, 1))), np.minimum(lu, lv)


def rim_shows(net, points, most_gap):
    """Each side: True where it is part of a smooth rim whose corners show."""
    turns = rim_turns(net)
    turn, long = rim_bends(net, points, turns)
    bad = (turn > TURN) & (np.radians(turn) * long / 8 > most_gap) & ~net._stays()[turns[0]]
    out = np.zeros(len(net.ends), bool)
    out[turns[1][bad]] = out[turns[2][bad]] = True
    return out


def sharp_edges(corner, size, points, unit=1.0):
    """What of a garment stays sharp, as it is on the plain body: (sides, points that are corners of a rim)."""
    net = Net(corner, size, len(points))
    normal = np.add.reduceat(np.cross(points[net.corner], points[net.corner[net.next]]), net.start[:-1], axis=0)
    normal /= np.maximum(np.linalg.norm(normal, axis=1, keepdims=True), 1e-14)
    order = np.argsort(net.edge, kind="stable")
    edge, face = net.edge[order], net.face[order]
    two = np.flatnonzero((edge[1:] == edge[:-1]) & (net.uses[edge[1:]] == 2))
    bent = (normal[face[two]] * normal[face[two + 1]]).sum(1) < np.cos(np.radians(HARD))
    hard = net.ends[edge[two[bent]]]
    net = Net(corner, size, len(points), hard, np.zeros(len(points), bool))
    turns = rim_turns(net)
    tips = np.zeros(len(points), bool)
    tips[turns[0][rim_bends(net, points, turns)[0] > RIM_CORNER]] = True
    # Two points in one place: another piece is sewn on here, and both keep the same straight line.
    place = np.round(points * unit / 0.00005).astype(np.int64)
    _, same, count = np.unique(place, axis=0, return_inverse=True, return_counts=True)
    return hard, tips | (count[same.ravel()] > 1)


def depths(surface, shapes, unit=1.0, gaps=None):
    """How often each of the body's faces is cut (0, 1 or 2): until in none of these shapes a flat face shows. No two
    neighbours differ by more than once. `gaps`: how much may show in each shape (GAP)."""
    net = surface.net
    deep = np.zeros(len(net.size), np.int64)
    parent = net.face                                     # of each face of the net cut once
    for level, (flat, own) in enumerate(((net, np.arange(len(net.size))), (surface.one, parent))):
        tris, part = fan(flat)
        sides = shared_sides(tris)
        sharp = np.isin(sides[0][:, 0] * flat.points + sides[0][:, 1], (flat.ends[:, 0] * flat.points + flat.ends[:, 1])[flat.rim])
        for x, most_gap in zip(shapes, gaps or [GAP] * len(shapes)):
            p = x if level == 0 else surface.at_one(surface.net_through(x))
            turn, gap = corner_sizes(p * unit, tris, sides)
            bad = (turn > TURN) & (gap > most_gap) & ~sharp
            shows = [own[part[f]] for f in (sides[1][bad], sides[2][bad])]
            if net.tips is not None:
                shows.append(own[flat.face[rim_shows(flat, p * unit, most_gap)[flat.edge]]])
            for face in shows:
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
    """A body's (or a garment's: `cloth`) net made finer. `shapes`: the whole body (points x 3) in every shape that decides where."""

    def __init__(self, corner, size, points, shapes, unit=1.0, gaps=None, cloth=False):
        self.surface = Surface(Net(corner, size, points, *(sharp_edges(corner, size, shapes[0], unit) if cloth else ())))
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
            if gap <= (GAP * CLOTH if cloth else GAP):
                self.calm(x, unit, None if x is shapes[0] else shapes[0])

    def calm(self, x, unit, plain=None):
        """Lays back the new points that swing further out than the directions of the skin at the old points ask for. Of a shape
        that is not the `plain` body only where it moves the skin beside them: the curve's fading ripple of a bigger breast
        would else still count at the knees, a millionth of a millimetre, and no trousers could be kept (mh_work.py)."""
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
        back = 1 - np.minimum(1, most / np.maximum(np.abs(has), 1e-12))
        if plain is not None:
            moved = np.abs(x - plain).max(1) * unit > MOVED
            beside = np.zeros(len(back), bool)
            np.logical_or.at(beside, row, moved[col])
            back = np.where(beside, back, 0)
        self.flat = np.maximum(self.flat, back)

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


def _read(data, name, width, kind=np.float32):
    a = np.empty(len(data) * width, dtype=kind)
    data.foreach_get(name, a)
    return a.reshape(-1, width) if width > 1 else a


def _finer(mesh, blocks, first, keys, unit, cloth=False):
    """The mesh's net made finer, by all the shapes that count, and its tight folds laid flat."""
    more = CLOTH if cloth else 1.0
    deciding, gaps = [first], [GAP * more]
    for b, k in list(zip(blocks, keys))[1:]:
        if not b.name.startswith(FACE_KEYS) and np.abs(k - first).max() * unit > 0.002:
            deciding.append(k.astype(np.float64))
            gaps.append((GAP if b.name.startswith(NEAR_KEYS) else GAP_FAR) * more)
    made = Finer(_read(mesh.loops, "vertex_index", 1, np.int32), _read(mesh.polygons, "loop_total", 1, np.int32), len(mesh.vertices),
                 deciding, unit, gaps, cloth)
    faces = [k.astype(np.float64) for b, k in zip(blocks, keys) if b.name.startswith(FACE_KEYS) and np.abs(k - first).max() * unit > 0.004]
    left, lying = made.lay_folds(deciding + faces[::max(1, len(faces) // 40)])
    return made, len(deciding), left, lying


def nearest_on(p, face):
    """The nearest place to p on a triangle (3 x 3)."""
    a, b, c = face
    u, v, w = b - a, c - a, p - a
    uu, uv, vv, wu, wv = u @ u, u @ v, v @ v, w @ u, w @ v
    den = uu * vv - uv * uv
    if den > 1e-24:
        y, z = (vv * wu - uv * wv) / den, (uu * wv - uv * wu) / den
        if y >= 0 and z >= 0 and y + z <= 1:
            return a + u * y + v * z
    best = None
    for s, e in ((a, b), (b, c), (c, a)):
        d = e - s
        at = s + d * min(1.0, max(0.0, float((p - s) @ d) / max(float(d @ d), 1e-24)))
        far = float((p - at) @ (p - at))
        if best is None or far < best[0]:
            best = far, at
    return best[1]


class Skin:
    """How far a body's skin moved out when its flat faces became round, for the clothes on it. In metres, as it stands in the scene."""

    def __init__(self, body):
        from mathutils.bvhtree import BVHTree
        mesh = body.data
        blocks = list(mesh.shape_keys.key_blocks) if mesh.shape_keys else []
        keys = [_read(k.data, "co", 3) for k in blocks]
        self.shapes = {b.name: k for b, k in zip(blocks, keys)}         # (kept as numbers: the mesh itself may go)
        first = _read(blocks[0].data if blocks else mesh.vertices, "co", 3).astype(np.float64)
        self.world = np.array(body.matrix_world)
        self.unit = float(np.mean(np.abs(body.matrix_world.to_scale()))) * (0.01 if body.dimensions.z > 10 else 1.0)
        self.scale = 0.01 if body.dimensions.z > 10 else 1.0
        self.finer = _finer(mesh, blocks, first, keys, self.unit)
        self.made = self.finer[0]
        self.first = first
        self.tris = fan(Net(self.made.faces, self.made.sizes, self.made.points))[0]
        flat = (np.concatenate([first, self.made.flat_move(first)]) @ self.world[:3, :3].T + self.world[:3, 3]) * self.scale
        self.flat = flat
        normal = np.cross(flat[self.tris[:, 1]] - flat[self.tris[:, 0]], flat[self.tris[:, 2]] - flat[self.tris[:, 0]])
        self.up = np.zeros_like(flat)
        for i in range(3):
            np.add.at(self.up, self.tris[:, i], normal)
        self.up /= np.maximum(np.linalg.norm(self.up, axis=1, keepdims=True), 1e-14)
        self.tree = BVHTree.FromPolygons(flat.tolist(), self.tris.tolist(), all_triangles=True)
        self.known, self.rounds = {}, {}
        self.texture = np.zeros((self.made.points, 2))      # one place on the skin's picture for each point
        if mesh.uv_layers.active:
            at = self.made.corners(_read(mesh.uv_layers.active.data, "uv", 2).astype(np.float64))
            self.texture[self.made.faces[::-1]] = at[::-1]

    def under(self, points):
        """For these points (metres): the skin's points each goes with and how much."""
        from mathutils import Vector
        tri, spot, far = np.zeros(len(points), np.int64), points.copy(), np.full(len(points), np.inf)
        for i, p in enumerate(points):
            hit = self.tree.find_nearest(Vector(p), FAR)
            if hit[0] is None:
                continue
            # A spot on the line between two faces belongs to both, and which one the search names hangs on how the whole body is
            # cut. Here it is always the same one, worked out from that face alone: so a change to the breasts' net leaves the trousers
            # the same to the last digit (mh_work.py).
            near = [h[2] for h in self.tree.find_nearest_range(hit[0], 1e-6)] or [hit[2]]
            tri[i] = near[0] if len(near) == 1 else min(near, key=lambda t: tuple(self.flat[self.tris[t]].sum(0)) + tuple(self.flat[self.tris[t]].ravel()))
            spot[i] = nearest_on(p, self.flat[self.tris[tri[i]]])
            far[i] = np.linalg.norm(p - spot[i])
        t = np.clip((FAR - np.minimum(far, FAR)) / (FAR - NEAR), 0, 1)
        corner = self.tris[tri]
        a, b, c = (self.flat[corner[:, i]] for i in range(3))
        u, v, w = b - a, c - a, spot - a
        uu, uv, vv, wu, wv = (u * u).sum(1), (u * v).sum(1), (v * v).sum(1), (w * u).sum(1), (w * v).sum(1)
        den = np.maximum(uu * vv - uv * uv, 1e-20)
        y, z = (vv * wu - uv * wv) / den, (uu * wv - uv * wu) / den
        mix = np.clip(np.stack([1 - y - z, y, z], 1), 0, 1)
        mix /= mix.sum(1, keepdims=True)
        return corner, mix * (t * t * (3 - 2 * t))[:, None]

    def out(self, name, under):
        """How far the skin under these points moved out in this shape (metres; zero in a shape the body doesn't have: None)."""
        if name not in self.known:
            if name is not None and name not in self.shapes:
                return None
            x = self.first if name is None else self.shapes[name].astype(np.float64)
            curve, flat = self.made.both(x)
            moved = (flat - curve) * (self.made.flat[:, None] - 1)
            self.known[name] = np.concatenate([np.zeros((self.made.old, 3)), moved]) @ self.world[:3, :3].T * self.scale
        corner, mix = under
        return (self.known[name][corner] * mix[:, :, None]).sum(1)


    def round(self, name):
        """The whole rounder skin in this shape (None: the plain body), and which way it faces at each point. Worked out once for all
        clothes (a few MB a shape)."""
        if name not in self.rounds:
            self.rounds[name] = self._round(name)
        return self.rounds[name]

    def _round(self, name):
        x = self.first if name is None else self.shapes[name].astype(np.float64)
        p = (self.made(x) @ self.world[:3, :3].T + self.world[:3, 3]) * self.scale
        n = np.zeros_like(p)
        whole = np.cross(p[self.tris[:, 1]] - p[self.tris[:, 0]], p[self.tris[:, 2]] - p[self.tris[:, 0]])
        for i in range(3):
            np.add.at(n, self.tris[:, i], whole)
        return p, n / np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-14)

    def lift(self, name, cloth, tris, leave=None, box=None):
        """How far this cloth (metres) must move for no skin to come through it in this shape: pushed out over what stands through (a
        nipple, a fold), less and less round about. `leave`: the skin's points that are let be (one bool each).
        `box` (mh_work.Box): what was worked out before from the same cloth and the same skin near it is taken as it was."""
        from mathutils import Vector
        from mathutils.bvhtree import BVHTree
        skin, way = self.round(name)
        near = ((skin > cloth.min(0) - 0.01) & (skin < cloth.max(0) + 0.01)).all(1)
        if leave is not None:
            near &= ~leave
        near = np.flatnonzero(near)
        skin, way, near = skin[near], way[near], np.arange(len(near))       # (nothing else of the skin counts)
        if box is not None:
            import mh_work
            sum_key = mh_work.key(("mh_smooth.py",), skin, way, cloth, tris)
            kept = box.find(sum_key)
            if kept is not None:
                return kept["moved"]
        sides = np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
        sides = np.concatenate([sides, sides[:, ::-1]])
        long = np.linalg.norm(cloth[sides[:, 0]] - cloth[sides[:, 1]], axis=1)
        moved = np.zeros_like(cloth)
        for _ in range(LIFT_ROUNDS):
            tree = BVHTree.FromPolygons((cloth + moved).tolist(), tris.tolist(), all_triangles=True)
            push, out = np.zeros(len(cloth)), np.zeros_like(cloth)
            left = []
            for i in near:
                n = Vector(way[i])
                hit = tree.ray_cast(Vector(skin[i] - way[i] * LIFT), n, LIFT + OVER / 2)
                if hit[0] is None or hit[1].dot(n) < 0.5:
                    continue
                left.append(i)
                for v in tris[hit[2]]:
                    need = LIFT + OVER - hit[3]
                    if need > push[v]:
                        push[v], out[v] = need, way[i]
            if not left:
                break
            near = np.array(left) if _ else near                # (after the second look only where there still was some)
            for _round in range(12):                            # a slope of one in two at most round what is lifted
                least = push[sides[:, 1]] - long * 0.5
                more = np.flatnonzero(least > push[sides[:, 0]] + 1e-6)
                if not len(more):
                    break
                more = more[np.argsort(least[more])]
                push[sides[more, 0]], out[sides[more, 0]] = least[more], out[sides[more, 1]]
            moved += out * push[:, None]
        if box is not None:
            box.put(sum_key, {"moved": moved})
        return moved


def smooth_body(body, log=print, cloth=False, unit=None, skin=None, leave=None, finer=None):
    """Makes this body (or garment: `cloth`) object finer in place (its mesh must be its own copy). Returns how many points it had and has.
    `unit`: metres in one of its units, where its size doesn't tell (a small garment). `skin`: the Skin it is worn on.
    `leave`: then it is also lifted off what skin still comes through, in every shape, but not where this says so (one bool
    for each point of the rounder skin: hidden under it, or between the legs).
    `finer`: what _finer made of it already."""
    import bpy
    mesh = body.data
    if unit is None:
        unit = float(np.mean(np.abs(body.matrix_world.to_scale())))
        if body.dimensions.z > 10:
            unit *= 0.01        # already in Unreal's centimetres
    n = len(mesh.vertices)

    blocks = list(mesh.shape_keys.key_blocks) if mesh.shape_keys else []
    first = _read(blocks[0].data if blocks else mesh.vertices, "co", 3).astype(np.float64)
    keys = [_read(k.data, "co", 3) for k in blocks]
    if skin is not None:
        under = skin.under(first * unit)
        over = (skin.up[under[0]] * under[1][:, :, None]).sum(1) * OVER
        plain = (skin.out(None, under) + over) / unit
        moved = [skin.out(b.name, under) for b in blocks[1:]]
        moved = [m if m is None else m + over for m in moved]
        keys = [(first + plain).astype(np.float32)] + [k + (plain if m is None else m / unit).astype(np.float32) for k, m in zip(keys[1:], moved)]
        first = first + plain
    made, shapes, left, lying = finer or _finer(mesh, blocks, first, keys, unit, cloth)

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
        fine.polygons.foreach_set(name, _read(mesh.polygons, name, 1, kind)[made.old_face])
    for layer in mesh.uv_layers:
        new = fine.uv_layers.new(name=layer.name)
        new.data.foreach_set("uv", made.corners(_read(layer.data, "uv", 2).astype(np.float64)).astype(np.float32).ravel())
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
    lifts = {}
    if leave is not None:
        tris = fan(Net(made.faces, made.sizes, made.points))[0]
        import mh_work
        with mh_work.Box("smooth", body.get("rim3d_garment") or body.name.split(".")[0]) as box:
            lifts[None] = skin.lift(None, places * unit, tris, leave, box) / unit
            for b, k in list(zip(relative, keys))[1:]:
                move = k - first
                if b[0] in skin.shapes and not b[0].startswith(FACE_KEYS) and np.abs(move).max() * unit > 0.002:
                    lifts[b[0]] = lifts[None] + skin.lift(b[0], (places + lifts[None] + made(move.astype(np.float64))) * unit, tris, leave, box) / unit
        log("lifted off the skin: at most %.1f mm" % max(np.linalg.norm(m, axis=1).max() * unit * 1000 for m in lifts.values()))
        fine.vertices.foreach_set("co", (places + lifts[None]).astype(np.float32).ravel())
    if blocks:
        for at in range(0, len(keys), 48):                     # many at once: the same sum for each
            some = np.stack([k - first for k in keys[at:at + 48]], 2).reshape(n, -1)
            moves = made(some).reshape(made.points, 3, -1)
            for i in range(moves.shape[2]):
                row = relative[at + i]
                key = body.shape_key_add(name=row[0], from_mix=False)
                key.data.foreach_set("co", (places + moves[:, :, i] + lifts.get(row[0], lifts.get(None, 0.0))).astype(np.float32).ravel())
        for row in relative:
            key = fine.shape_keys.key_blocks[row[0]]
            key.relative_key = fine.shape_keys.key_blocks[row[1]]
            key.slider_min, key.slider_max, key.value, key.mute = row[2:]
    bpy.data.meshes.remove(mesh)
    fine.name = name
    fine.update()
    miss = np.abs(made.surface.through(made.surface.net_through(first)) - first).max() * unit
    log("smooth outline: %d points to %d, %d faces (%d cut once, %d twice) by %d shapes; the surface passes %.4f mm from the old points; %d new points laid back (folds, ripples), %d small faces stay turned over" % (
        n, made.points, len(made.sizes), int((made.deep == 1).sum()), int((made.deep == 2).sum()), shapes, miss * 1000, lying, left))
    return n, made.points
