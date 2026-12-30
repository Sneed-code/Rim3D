# The body's outline up close (docs/design/body-builds.md "The outline"; sneed 2026-12-23: jagged fingertips, toes, feet and
# shoulders): the same body with points added only where its surface turns sharply, each put on the curve through its two
# neighbours (the middle of a cubic edge between their normals), and the corners themselves eased a millimetre or two inward (not on the
# head, whose lids and lips must keep meeting). Every shape key, weight and texture place follows by the same rule, so
# sliders, builds, poses and clothes go on as they were; no skin goes further out than its own curve. It is
# written beside the body as <name>_Smooth.fbx and becomes the body's second level of detail, drawn near the camera only.
ANGLES = (13.0, 17.0)      # degrees between the faces at an edge, first and second round
SHORTEST = (0.0035, 0.0045)  # metres: shorter edges are fine enough
EASE = 0.40                # of the way to the middle of its neighbours, for a point on a sharp corner
STILL = ("head", "genital", "labia", "nipple")   # bones whose skin only gets points, not easing
MOST = 0.18                # of an edge's length: no point is lifted further


def normals(points, tris):
    import numpy as np
    n = np.cross(points[tris[:, 1]] - points[tris[:, 0]], points[tris[:, 2]] - points[tris[:, 0]])
    out = np.zeros_like(points)
    for i in range(3):
        np.add.at(out, tris[:, i], n)
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)


def curved_middles(points, vertex_normals, ends):
    """The point halfway along each edge (rows of two points), on the curve that leaves both ends along the surface."""
    import numpy as np
    a, b = points[ends[:, 0]], points[ends[:, 1]]
    na, nb = vertex_normals[ends[:, 0]], vertex_normals[ends[:, 1]]
    d = b - a
    lift = (((-d) * nb).sum(1)[:, None] * nb + (d * na).sum(1)[:, None] * na) * -0.125
    most = MOST * np.linalg.norm(d, axis=1, keepdims=True)
    size = np.linalg.norm(lift, axis=1, keepdims=True)
    return (a + b) / 2 + lift * np.minimum(1.0, most / np.maximum(size, 1e-12))


def eased(points, edges, share):
    """Each point moved towards the middle of its neighbours by its own share."""
    import numpy as np
    total, count = np.zeros_like(points), np.zeros(len(points))
    for a, b in ((0, 1), (1, 0)):
        np.add.at(total, edges[:, a], points[edges[:, b]])
        np.add.at(count, edges[:, a], 1.0)
    return points + (total / np.maximum(count, 1.0)[:, None] - points) * (share * (count > 0))[:, None]


def corners(mesh, still):
    """How much each point is eased (0 .. EASE): by the sharpest edge at it, nothing on open rims or at `still` points."""
    import bmesh
    import numpy as np
    bm = bmesh.new()
    bm.from_mesh(mesh)
    out = np.zeros(len(bm.verts))
    for v in bm.verts:
        if len(v.link_edges) < 3 or any(len(e.link_faces) != 2 for e in v.link_edges):
            continue
        turn = max(np.degrees(e.link_faces[0].normal.angle(e.link_faces[1].normal, 0.0)) for e in v.link_edges)
        out[v.index] = EASE * min(1.0, max(0.0, (turn - 12.0) / 18.0))
    bm.free()
    return out * (1.0 - still)


def on_bones(body, names):
    """Each point's weight on these bones (0 .. 1)."""
    import numpy as np
    wanted = {g.index for g in body.vertex_groups if g.name.lower().startswith(names)}
    out = np.zeros(len(body.data.vertices))
    for v in body.data.vertices:
        out[v.index] = min(1.0, sum(g.weight for g in v.groups if g.group in wanted))
    return out


def _round(mesh, unit, angle, shortest):
    """Adds the points once. Returns how many."""
    import bmesh
    import numpy as np
    bm = bmesh.new()
    bm.from_mesh(mesh)
    bm.verts.ensure_lookup_table()
    before = len(bm.verts)
    sharp = []
    for e in bm.edges:
        if len(e.link_faces) == 2 and e.calc_length() * unit > shortest:
            f, g = e.link_faces
            if np.degrees(f.normal.angle(g.normal, 0.0)) > angle:
                sharp.append(e)
    # The other pair of a quad's sides goes with them where both are cut, or thin slivers fan out across it.
    ends = np.array([[v.index for v in e.verts] for e in sharp], dtype=np.int64).reshape(-1, 2)
    mark = bm.verts.layers.int.new("rim3d_edge")
    for v in bm.verts:
        v[mark] = -1
    # Which edge a new point halves: found again by its two old neighbours.
    pairs = {tuple(sorted(p)): i for i, p in enumerate(ends.tolist())}
    bmesh.ops.subdivide_edges(bm, edges=sharp, cuts=1, use_grid_fill=True)
    bm.verts.ensure_lookup_table()
    bm.verts.index_update()
    owner = np.full(len(bm.verts) - before, -1, dtype=np.int64)
    inner = {}
    for v in bm.verts[before:]:
        old = [e.other_vert(v).index for e in v.link_edges if e.other_vert(v).index < before]
        for i in range(len(old)):
            for j in range(i):
                k = pairs.get(tuple(sorted((old[i], old[j]))))
                if k is not None:
                    owner[v.index - before] = k
        if owner[v.index - before] < 0:     # the middle of a face whose four sides were cut
            inner[v.index] = [e.other_vert(v).index for e in v.link_edges]
    bm.verts.layers.int.remove(bm.verts.layers.int["rim3d_edge"])
    bmesh.ops.triangulate(bm, faces=[f for f in bm.faces if len(f.verts) > 4])
    bm.to_mesh(mesh)
    bm.free()
    return before, ends, owner, inner


def smooth_body(body, log=print):
    """Refines this body object in place (its mesh must be its own copy)."""
    import numpy as np
    mesh = body.data
    unit = float(np.mean(np.abs(body.matrix_world.to_scale())))
    size = body.dimensions.z
    if size > 10:
        unit *= 0.01        # already in Unreal's centimetres
    blocks = lambda: mesh.shape_keys.key_blocks if mesh.shape_keys else []  # noqa: E731

    def read(data, n):
        co = np.empty(n * 3, dtype=np.float32)
        data.foreach_get("co", co)
        return co.reshape(-1, 3).astype(np.float64)

    def triangles():
        mesh.calc_loop_triangles()
        t = np.empty(len(mesh.loop_triangles) * 3, dtype=np.int64)
        mesh.loop_triangles.foreach_get("vertices", t)
        return t.reshape(-1, 3)

    first = len(mesh.vertices)
    lifted = 0.0
    for angle, shortest in zip(ANGLES, SHORTEST):
        n = len(mesh.vertices)
        tris = triangles()
        edges = np.empty(len(mesh.edges) * 2, dtype=np.int64)
        mesh.edges.foreach_get("vertices", edges)
        edges = edges.reshape(-1, 2)
        share = corners(mesh, np.clip(on_bones(body, STILL) * 3, 0, 1))
        keep = [eased(read(k.data, n), edges, share) for k in blocks()] or [eased(read(mesh.vertices, n), edges, share)]
        before, ends, owner, inner = _round(mesh, unit, angle, shortest)
        total = len(mesh.vertices)
        on = np.where(owner >= 0)[0]
        targets = [k.data for k in blocks()] or [mesh.vertices]
        for i, (data, old) in enumerate(zip(targets, keep)):
            now = read(data, total)
            now[:before] = old
            now[before + on] = curved_middles(old, normals(old, tris), ends)[owner[on]]
            for v, round_it in inner.items():
                now[v] = now[round_it].mean(0)
            if i == 0:
                straight = (old[ends[:, 0]] + old[ends[:, 1]]) / 2
                lifted = max(lifted, float(np.linalg.norm(now[before + on] - straight[owner[on]], axis=1).max(initial=0)) * unit)
                mesh.vertices.foreach_set("co", now.astype(np.float32).ravel())
            data.foreach_set("co", now.astype(np.float32).ravel())
        mesh.update()
    log("smooth outline: %d points to %d, %d triangles, a point lifted at most %.1f mm" % (
        first, len(mesh.vertices), len(triangles()), lifted * 1000))
