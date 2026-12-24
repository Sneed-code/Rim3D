"""The things in the film: a severed head and arm cut from a dressed MakeHuman body as the game cuts them, a crate and a rifle
(Poly Haven, CC0), a car, a yard. Used by film.py inside Blender. LOOSE_WORK: the folder film_get.py filled."""
import math, os, sys
import bpy, bmesh, numpy as np
from mathutils import Matrix, Quaternion, Vector, noise
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', 'mocap', 'pair'))
WORK = os.environ.get('LOOSE_WORK', '/tmp/w/film')
A = WORK + '/a/'


def image(path, colour=True):
    i = bpy.data.images.load(path, check_existing=True)
    i.colorspace_settings.name = 'sRGB' if colour else 'Non-Color'
    return i


def scanned(name, tex, size, tint=(1, 1, 1), dirt=None, metal=0.0, rough=0.0, bump=1.0):
    """A photo-scanned surface laid from all three sides, `size` metres a sheet; a second, bigger copy breaks up its repeat.
    `dirt`: (from height, to height) dust and mud from the ground up."""
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; N = t.nodes; L = t.links
    b = next(n for n in N if n.type == 'BSDF_PRINCIPLED'); b.inputs['Metallic'].default_value = metal
    co = N.new('ShaderNodeTexCoord')
    def lay(kind, s, colour, turn=0.0):
        p = N.new('ShaderNodeMapping'); p.inputs['Scale'].default_value = (1 / s,) * 3; p.inputs['Rotation'].default_value = (0, 0, turn); L.new(co.outputs['Object'], p.inputs[0])
        i = N.new('ShaderNodeTexImage'); i.image = image(f'{A}tex/{tex}_{kind}.jpg', colour); i.projection = 'BOX'; i.projection_blend = .25; L.new(p.outputs[0], i.inputs[0]); return i.outputs[0]
    def mix(f, x, y, mode='MIX'):
        n = N.new('ShaderNodeMix'); n.data_type = 'RGBA'; n.blend_type = mode
        if hasattr(f, 'links'): L.new(f, n.inputs[0])
        else: n.inputs[0].default_value = f
        for k, v in ((6, x), (7, y)):
            if hasattr(v, 'links'): L.new(v, n.inputs[k])
            else: n.inputs[k].default_value = (*v, 1)
        return n.outputs[2]
    no = N.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = .55; no.inputs['Detail'].default_value = 7; L.new(co.outputs['Object'], no.inputs[0])
    r = N.new('ShaderNodeValToRGB'); r.color_ramp.elements[0].position = .42; r.color_ramp.elements[1].position = .6; L.new(no.outputs[0], r.inputs[0])
    c = mix(r.outputs[0], lay('diff', size, True), lay('diff', size * 1.73, True, .9)); c = mix(1.0, c, tint, 'MULTIPLY')
    if dirt:
        s = N.new('ShaderNodeSeparateXYZ'); L.new(co.outputs['Object'], s.inputs[0]); g = N.new('ShaderNodeMapRange'); g.inputs[1].default_value = dirt[1]; g.inputs[2].default_value = dirt[0]; L.new(s.outputs[2], g.inputs[0])
        q = N.new('ShaderNodeMath'); q.operation = 'MULTIPLY'; L.new(g.outputs[0], q.inputs[0]); L.new(no.outputs[0], q.inputs[1]); q2 = N.new('ShaderNodeMath'); q2.operation = 'MULTIPLY'; q2.use_clamp = True; q2.inputs[1].default_value = 1.7; L.new(q.outputs[0], q2.inputs[0])
        c = mix(q2.outputs[0], c, (.21, .16, .11))
    L.new(c, b.inputs['Base Color'])
    ro = lay('rough', size, False)
    if rough:
        k = N.new('ShaderNodeMath'); k.operation = 'ADD'; k.use_clamp = True; k.inputs[1].default_value = rough; L.new(ro, k.inputs[0]); ro = k.outputs[0]
    L.new(ro, b.inputs['Roughness'])
    bu = N.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .35 * bump; bu.inputs['Distance'].default_value = .01; L.new(lay('diff', size, False), bu.inputs['Height']); L.new(bu.outputs[0], b.inputs['Normal'])
    return m


def plain(name, col, rough=.5, metal=0., glass=False, glow=0.):
    m = bpy.data.materials.new(name); m.use_nodes = True; N = m.node_tree.nodes; b = next(n for n in N if n.type == 'BSDF_PRINCIPLED')
    b.inputs['Base Color'].default_value = (*col, 1); b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal
    if glow: b.inputs['Emission Color'].default_value = (*col, 1); b.inputs['Emission Strength'].default_value = glow
    if not glass:
        n = N.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = 38; n.inputs['Detail'].default_value = 9; c = N.new('ShaderNodeTexCoord'); m.node_tree.links.new(c.outputs['Object'], n.inputs[0])
        r = N.new('ShaderNodeMix'); r.data_type = 'RGBA'; r.inputs[6].default_value = (*[x * .55 for x in col], 1); r.inputs[7].default_value = (*[min(1, x * 1.5 + .01) for x in col], 1); m.node_tree.links.new(n.outputs[0], r.inputs[0]); m.node_tree.links.new(r.outputs[2], b.inputs['Base Color'])
        u = N.new('ShaderNodeBump'); u.inputs['Strength'].default_value = .2; u.inputs['Distance'].default_value = .004; m.node_tree.links.new(n.outputs[0], u.inputs['Height']); m.node_tree.links.new(u.outputs[0], b.inputs['Normal'])
    return m


def link(o):
    bpy.context.scene.collection.objects.link(o); return o


def cap(ring, along, radius_uv, half, seed):
    """A torn cut face over a ring of points: flesh from the game's own cut shader (`half` 0 the arm's, 1 the neck's)."""
    n = 64; mid = sum(ring, Vector()) / len(ring); along = along.normalized()
    x = along.orthogonal().normalized(); y = along.cross(x)
    ang = sorted((math.atan2((p - mid).dot(y), (p - mid).dot(x)), (p - mid).length, (p - mid).dot(along)) for p in ring)
    a = np.array(ang); at = np.linspace(-math.pi, math.pi, n, endpoint=False)
    rad = np.interp(at, a[:, 0], a[:, 1], period=2 * math.pi); up = np.interp(at, a[:, 0], a[:, 2], period=2 * math.pi)
    rows = 18; V = [mid + along * (.004 + .006 * noise.noise(Vector((seed, 0, 0))))]; U = [(.0, .0)]; F = []
    for r in range(1, rows + 1):
        k = r / rows
        for i in range(n):
            rag = noise.noise(Vector((math.cos(at[i]) * 2.2, math.sin(at[i]) * 2.2, seed))) + .5 * noise.noise(Vector((math.cos(at[i]) * 7, math.sin(at[i]) * 7, seed)))
            d = x * math.cos(at[i]) + y * math.sin(at[i]); q = rad[i] * k
            h = up[i] * k + (1 - k ** 3) * (.006 + .011 * noise.noise(Vector((math.cos(at[i]) * k * 3, math.sin(at[i]) * k * 3, seed + 5)))) + .006 * rag * k ** 4
            V.append(mid + d * q + along * h); U.append((math.cos(at[i]) * k * .97, math.sin(at[i]) * k * .97))
    for i in range(n): F.append((0, 1 + i, 1 + (i + 1) % n))
    for r in range(rows - 1):
        for i in range(n): a0 = 1 + r * n + i; b0 = 1 + r * n + (i + 1) % n; F.append((a0, a0 + n, b0 + n, b0))
    me = bpy.data.meshes.new('cap'); me.from_pydata([tuple(v) for v in V], [], F); uv = me.uv_layers.new()
    cx = 350 if half == 0 else 1050
    for l in me.loops:
        u, v = U[l.vertex_index]; uv.data[l.index].uv = ((cx + u * 304) / 1400, (350 + v * 304) / 700)
    me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
    m = bpy.data.materials.new('flesh'); m.use_nodes = True; N = m.node_tree.nodes; b = next(q for q in N if q.type == 'BSDF_PRINCIPLED'); t = N.new('ShaderNodeTexImage'); t.image = image(A + 'cut.png')
    g = N.new('ShaderNodeGamma'); g.inputs[1].default_value = 1.25; m.node_tree.links.new(t.outputs[0], g.inputs[0]); m.node_tree.links.new(g.outputs[0], b.inputs['Base Color'])
    b.inputs['Roughness'].default_value = .22; u = N.new('ShaderNodeBump'); u.inputs['Strength'].default_value = .7; u.inputs['Distance'].default_value = .004; m.node_tree.links.new(t.outputs[0], u.inputs['Height']); m.node_tree.links.new(u.outputs[0], b.inputs['Normal'])
    me.materials.append(m); o = link(bpy.data.objects.new('cap', me)); o['ring'] = True
    if sum((f.normal * f.area for f in me.polygons), Vector()).dot(along) < 0: me.flip_normals()
    return o


def soak(mat, mid, along, reach):
    """Blood soaked in from the cut, thinning out unevenly over `reach` metres."""
    t = mat.node_tree; N = t.nodes; L = t.links; b = next(n for n in N if n.type == 'BSDF_PRINCIPLED'); src = b.inputs['Base Color'].links[0].from_socket
    co = N.new('ShaderNodeTexCoord'); s = N.new('ShaderNodeVectorMath'); s.operation = 'SUBTRACT'; s.inputs[1].default_value = mid; L.new(co.outputs['Object'], s.inputs[0])
    d = N.new('ShaderNodeVectorMath'); d.operation = 'DOT_PRODUCT'; d.inputs[1].default_value = -along; L.new(s.outputs[0], d.inputs[0])
    no = N.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 34; no.inputs['Detail'].default_value = 5; L.new(co.outputs['Object'], no.inputs[0])
    a = N.new('ShaderNodeMath'); a.operation = 'MULTIPLY_ADD'; a.inputs[1].default_value = reach * 1.7; a.inputs[2].default_value = -reach * .55; L.new(no.outputs[0], a.inputs[0])
    r = N.new('ShaderNodeMath'); r.operation = 'SUBTRACT'; L.new(a.outputs[0], r.inputs[0]); L.new(d.outputs['Value'], r.inputs[1])
    g = N.new('ShaderNodeMapRange'); g.inputs[1].default_value = 0; g.inputs[2].default_value = reach * .35; L.new(r.outputs[0], g.inputs[0])
    m = N.new('ShaderNodeMix'); m.data_type = 'RGBA'; m.blend_type = 'MULTIPLY'; L.new(g.outputs[0], m.inputs[0]); L.new(src, m.inputs[6]); m.inputs[7].default_value = (.32, .02, .015, 1); L.new(m.outputs[2], b.inputs['Base Color'])


class Piece:
    """Part of a body cut off by a plane: its meshes, moved as one; an arm also bends at the elbow."""
    def __init__(s, body, keep, at, along, half, seed, reach, bones=None, size=1.0):
        import rend
        s.root = link(bpy.data.objects.new('piece', None)); s.root.rotation_mode = 'QUATERNION'; s.o = []; s.low = []; at = Vector(at); along = Vector(along).normalized(); ring = []
        for p in body['parts']:
            W = p['W']; ok = keep(p, W)
            f = p['f'][ok[p['f']].all(1)]; uvf = p['uv'][ok[p['f']].all(1)]
            if not len(f): continue
            tri = f[:, 3] == f[:, 0]; F = [list(map(int, q[:3] if t else q)) for q, t in zip(f, tri)]
            used = sorted({i for q in F for i in q}); back = {v: i for i, v in enumerate(used)}
            me = bpy.data.meshes.new(p['name']); me.from_pydata([tuple(p['v'][i]) for i in used], [], [[back[i] for i in q] for q in F]); uv = me.uv_layers.new()
            uv.data.foreach_set('uv', np.concatenate([p['tc'][u[:3]] if t else p['tc'][u] for u, t in zip(uvf, tri)]).astype('f4').ravel())
            w = me.attributes.new('low', 'FLOAT', 'POINT')
            w.data.foreach_set('value', (W[used][:, bones].sum(1) if bones is not None else np.zeros(len(used))).astype('f4'))
            bm = bmesh.new(); bm.from_mesh(me)
            if p['name'] in ('skin',) or len(used) < 9000: bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=1, smooth=1.0, use_grid_fill=True) if len(used) < 6000 else None
            bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], plane_co=at, plane_no=along, clear_outer=True)
            edge = [v for v in bm.verts if abs((v.co - at).dot(along)) < 1e-4]
            if edge and p['name'] not in ('low-poly', 'eyebrow001') and 'short' not in p['name']:
                ring.append([v.co.copy() for v in edge])
                for v in edge:   # torn, not sawn
                    q = (v.co - at) * 45
                    v.co -= along * (.007 + .016 * noise.noise(q) + .01 * noise.noise(q * 3.1))
            bm.to_mesh(me); bm.free()
            if not len(me.vertices): continue
            me.polygons.foreach_set('use_smooth', [True] * len(me.polygons)); mat = rend.texmat(p); me.materials.append(mat)
            if p['name'] not in ('low-poly', 'eyebrow001'): soak(mat, at, along, reach)
            o = link(bpy.data.objects.new(p['name'], me)); s.o.append(o)
        ring = max(ring, key=len); c = sum(ring, Vector()) / len(ring); ring = [c + (v - c) * size - along * .004 for v in ring]
        k = cap(ring, along, 1, half, seed); k.data.attributes.new('low', 'FLOAT', 'POINT'); s.o.append(k)
        s.rest = [np.array([v.co[:] for v in o.data.vertices]) for o in s.o]
        s.low = [np.array([q.value for q in o.data.attributes['low'].data]) for o in s.o]
        # Its own middle is where the model's origin is.
        mid = (min(r.min(0).tolist() for r in s.rest), max(r.max(0).tolist() for r in s.rest)); s.mid = np.concatenate(s.rest).mean(0)
        s.elbow = None
        for o in s.o: o.parent = s.root; o.location = -Vector(s.mid)

    def bend(s, elbow, axis, angle):
        s.elbow = np.array(elbow); s.axis = Vector(axis).normalized(); s.angle = angle; s.now = None; s.flop(0.0)

    def flop(s, more):
        if s.elbow is None: return
        more = max(-s.angle * .9, min(.9, more))
        if s.now is not None and abs(more - s.now) < .004: return
        s.now = more; q = np.array(Quaternion(s.axis, s.angle + more).to_matrix())
        for o, r, w in zip(s.o, s.rest, s.low):
            v = r + ((r - s.elbow) @ q.T + s.elbow - r) * np.clip(w, 0, 1)[:, None]
            o.data.vertices.foreach_set('co', v.astype('f4').ravel()); o.data.update()

    def points(s):
        P, T = [], []
        for o in s.o:
            base = len(P); P += [tuple(np.array(v.co) - s.mid) for v in o.data.vertices]
        return P, T

    def pose(s, at, q, swell, flop):
        s.root.location = at; s.root.rotation_quaternion = (q[3], q[0], q[1], q[2]); s.root.scale = [1 + x for x in swell]
        if s.elbow is not None: s.flop(Vector(flop).dot(s.axis))


class Model:
    """A Poly Haven model, moved as one."""
    def __init__(s, name, scale=1.0, turn=(0, 0, 0)):
        was = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=f'{A}{name}/{name}.gltf'); new = [o for o in bpy.data.objects if o not in was]
        s.root = link(bpy.data.objects.new(name, None)); s.root.rotation_mode = 'QUATERNION'; bpy.context.view_layer.update(); s.o = [o for o in new if o.type == 'MESH']
        fix = Matrix.LocRotScale(None, Quaternion((1, 0, 0), turn[0]) @ Quaternion((0, 1, 0), turn[1]) @ Quaternion((0, 0, 1), turn[2]), (scale,) * 3)
        for o in s.o: o.data = o.data.copy(); o.data.transform(fix @ o.matrix_world)
        P = np.concatenate([[v.co[:] for v in o.data.vertices] for o in s.o]); s.lo, s.hi = P.min(0), P.max(0); mid = Vector((s.lo + s.hi) / 2)
        for o in s.o: o.data.transform(Matrix.Translation(-mid)); o.parent = None; o.matrix_world = Matrix(); o.parent = s.root; o.matrix_parent_inverse = Matrix()
        s.size = s.hi - s.lo

    def points(s):
        P, T = [], []
        for o in s.o:
            base = len(P); P += [tuple(v.co) for v in o.data.vertices]; o.data.calc_loop_triangles(); T += [tuple(base + i for i in t.vertices) for t in o.data.loop_triangles]
        return P, T

    def pose(s, at, q, swell=(0, 0, 0), flop=None):
        s.root.location = at; s.root.rotation_quaternion = (q[3], q[0], q[1], q[2]); s.root.scale = [1 + x for x in swell]

    def show(s, on):
        for o in s.o: o.hide_render = not on


def solid(name, pts, y0, y1, mat, bevel=.02, top=None):
    """A side view (x, z) pulled across from y0 to y1; `top`: (from z, to z, narrower by) leans the sides in."""
    n = len(pts); V = []
    for y in (y0, y1):
        for x, z in pts:
            k = 0 if top is None else max(0, min(1, (z - top[0]) / (top[1] - top[0]))) * top[2]
            V.append((x, y + (k if y == y0 else -k), z))
    F = [tuple(range(n)), tuple(reversed(range(n, 2 * n)))] + [(i, i + n, (i + 1) % n + n, (i + 1) % n) for i in range(n)]
    me = bpy.data.meshes.new(name); me.from_pydata(V, [], F); bm = bmesh.new(); bm.from_mesh(me); bmesh.ops.recalc_face_normals(bm, faces=bm.faces); bm.to_mesh(me); bm.free()
    me.materials.append(mat); o = link(bpy.data.objects.new(name, me))
    if bevel:
        b = o.modifiers.new('b', 'BEVEL'); b.width = bevel; b.segments = 3; b.limit_method = 'ANGLE'; b.angle_limit = .5; b.harden_normals = True
    for p in me.polygons: p.use_smooth = True
    return o


def tube(pts, r, mat):
    c = bpy.data.curves.new('t', 'CURVE'); c.dimensions = '3D'; c.bevel_depth = r; c.bevel_resolution = 4; s = c.splines.new('POLY'); s.points.add(len(pts) - 1)
    for p, q in zip(s.points, pts): p.co = (*q, 1)
    o = link(bpy.data.objects.new('t', c)); c.materials.append(mat); return o


def car():
    """A worn off-road pickup, nose along +x, 4.5 m long, standing on z = 0. Returns its root and its wheels."""
    paint = scanned('paint', 'green_metal_rust', 1.6, (1.0, .95, .85), dirt=(.35, .95), metal=.25, rough=.05); dark = plain('trim', (.028, .028, .03), .6); steel = plain('steel', (.16, .15, .14), .38, .9)
    glass = plain('glass', (.012, .016, .018), .04, 0, True); seam = plain('seam', (.006, .006, .006), .9); lamp = plain('lamp', (.75, .76, .72), .08, .3, True); red = plain('red', (.35, .012, .01), .15, 0, True)
    o = []; R = .43; wx = (1.38, -1.32)
    def arch(cx, r=.52, n=14): return [(cx + r * math.cos(t), .44 + r * math.sin(t) * .96) for t in np.linspace(0, math.pi, n)]
    low = [(2.12, .5), *arch(wx[0]), *arch(wx[1]), (-2.2, .5), (-2.22, 1.05), (-.55, 1.06), (.72, 1.08), (1.9, 1.0), (2.16, .92)]
    o.append(solid('body', low, -.86, .86, paint, .025, (.75, 1.1, .035)))
    for cx in wx: o.append(solid('well', arch(cx, .56), -.58, .58, seam, 0))   # no seeing through behind the wheels
    cab = [(.95, 1.04), (.34, 1.62), (.16, 1.68), (-.52, 1.68), (-.62, 1.62), (-.66, 1.04)]; o.append(solid('cab', cab, -.8, .8, paint, .03, (1.05, 1.7, .13)))
    # Glass: set into the cab, a finger's width over its skin, with dark rubber round it.
    def pane(q, off, m, grow=0.):
        q = [Vector(p) for p in q]; c = sum(q, Vector()) / len(q); nrm = (q[1] - q[0]).cross(q[2] - q[0]).normalized() * off; me = bpy.data.meshes.new('pane'); me.from_pydata([tuple(p + (p - c).normalized() * grow + nrm) for p in q], [], [tuple(range(len(q)))]); me.materials.append(m); x = link(bpy.data.objects.new('pane', me)); y = x.modifiers.new('s', 'SOLIDIFY'); y.thickness = .006; y.offset = 0; o.append(x)
    lean = lambda z: .8 - max(0, min(1, (z - 1.05) / .65)) * .13
    for s in (1, -1):
        for q in ([(.72, 1.13), (.3, 1.57), (.12, 1.6), (.12, 1.13)], [(.06, 1.13), (.06, 1.6), (-.5, 1.6), (-.56, 1.13)]):
            P = [(x, s * lean(z), z) for x, z in (q if s < 0 else q[::-1])]; pane(P, .005, seam, .018); pane(P, .009, glass)
    fr = [(.9, -.7, 1.1), (.9, .7, 1.1), (.4, .6, 1.575), (.4, -.6, 1.575)]; n = Vector((.58, 0, .61)).normalized() * .012
    fr = [tuple(Vector(p) + n * .6) for p in fr]; pane(fr, .004, seam, .02); pane(fr, .009, glass)
    pane([(-.655, .62, 1.12), (-.655, -.62, 1.12), (-.62, -.55, 1.56), (-.62, .55, 1.56)], .006, glass)
    # The load bed, an open box behind the cab.
    o.append(solid('bed', [(-2.12, 1.045), (-.74, 1.045), (-.74, 1.066), (-2.12, 1.066)], -.72, .72, seam, 0))
    for s in (1, -1): o.append(tube([(-.72, s * .78, 1.12), (-2.18, s * .78, 1.12)], .022, dark))
    for x in (.98, .09, -.62):
        for s in (1, -1): o.append(solid('seam', [(x - .004, .56), (x + .004, .56), (x + .004, 1.04), (x - .004, 1.04)], s * .845 - .02, s * .845 + .02, seam, 0))
    for s in (1, -1):
        for x in (.2, -.5): o.append(solid('handle', [(x - .07, .93), (x + .07, .93), (x + .07, .955), (x - .07, .955)], s * .855 - .02, s * .855 + .02, dark, .006))
        o.append(solid('mirror', [(.62, 1.12), (.7, 1.12), (.68, 1.3), (.6, 1.3)], s * .99 - .09, s * .99 + .09, dark, .02)); o.append(tube([(.62, s * .78, 1.14), (.65, s * .95, 1.18)], .012, dark))
        for cx in wx:   # rubber lips over the wheels
            o.append(tube([(cx + .535 * math.cos(t), s * .865, .44 + .52 * math.sin(t)) for t in np.linspace(.05, math.pi - .05, 20)], .026, dark))
        o.append(solid('step', [(-.72, .4), (.78, .4), (.78, .46), (-.72, .46)], s * .85 - .09, s * .85 + .05, dark, .015))
        o.append(solid('tail', [(-2.24, .72), (-2.2, .72), (-2.2, .95), (-2.24, .95)], s * .72 - .07, s * .72 + .07, red, .01))
    # A pressed line along the sides, the fuel flap, the aerial.
    for s in (1, -1):
        for a, b in ((-2.2, -1.88), (-.78, .84), (1.93, 2.1)): o.append(tube([(a, s * .852, .8), (b, s * .852, .8)], .014, paint))
    o.append(solid('flap', [(-1.0, .86), (-.86, .86), (-.86, .99), (-1.0, .99)], -.868, -.84, paint, .008)); o.append(tube([(.7, -.74, 1.1), (.62, -.76, 1.95)], .004, dark))
    # Nose: grille, lamps in their buckets, bumper, bull bar.
    o.append(solid('grille', [(2.1, .66), (2.165, .66), (2.155, .9), (2.1, .9)], -.8, .8, dark, .012))
    for z in np.linspace(.69, .87, 6): o.append(solid('slat', [(2.14, z), (2.18, z), (2.18, z + .014), (2.14, z + .014)], -.42, .42, steel, .004))
    for s in (1, -1):
        for r, x, m in ((.1, 2.165, steel), (.085, 2.178, lamp)):
            bpy.ops.mesh.primitive_uv_sphere_add(segments=28, ring_count=14, radius=r, location=(x, s * .6, .78), scale=(.22, 1, 1)); q = bpy.context.object; q.data.materials.append(m); o.append(q)
            for f in q.data.polygons: f.use_smooth = True
    o.append(solid('bumper', [(2.12, .25), (2.27, .25), (2.35, .36), (2.36, .6), (2.32, .63), (2.12, .63)], -.9, .9, steel, .02))
    o.append(solid('rear', [(-2.36, .46), (-2.2, .46), (-2.2, .62), (-2.36, .62)], -.84, .84, steel, .02))
    for s in (1, -1): o.append(tube([(2.28, s * .5, .6), (2.33, s * .5, .95), (2.2, s * .5, 1.06)], .026, dark))
    for z in (.78, .97): o.append(tube([(2.33, -.52, z), (2.33, .52, z)], .024, dark))
    o.append(solid('under', [(2.1, .27), (2.1, .5), (-2.1, .5), (-2.1, .33)], -.4, .4, seam, .02))
    root = link(bpy.data.objects.new('car', None)); wheels = []
    for x in wx:
        for s in (1, -1):
            hub = link(bpy.data.objects.new('hub', None)); hub.parent = root; hub.location = (x, s * .74, R)
            for name in ('old_tyre', 'rusted_wheel_rim_01'):
                m = Model(name); d = m.size; ax = int(np.argmin(d)); big = max(d); k = (2 * R if name == 'old_tyre' else R * 1.27) / big
                turn = Matrix.Rotation(math.pi / 2, 4, 'X') if ax == 2 else Matrix.Rotation(math.pi / 2, 4, 'Z') if ax == 0 else Matrix()
                if s > 0: turn = Matrix.Rotation(math.pi, 4, 'Z') @ turn
                wide = .27 / (d[ax] * k) if name == 'old_tyre' else 1
                for q in m.o: q.data.transform(Matrix.Diagonal((1, wide, 1, 1)) @ turn @ Matrix.Scale(k, 4)); q.parent = hub
            wheels.append(hub)
    for q in o: q.parent = root
    return root, wheels, R


def yard():
    """Cracked tarmac, a concrete wall, barriers: enough to see size and shadow by."""
    w = bpy.data.worlds.new('sky'); bpy.context.scene.world = w; w.use_nodes = True; N = w.node_tree.nodes; e = N.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(A + 'sky.hdr'); m = N.new('ShaderNodeMapping'); m.inputs['Rotation'].default_value = (0, 0, 2.4); c = N.new('ShaderNodeTexCoord')
    b = next(n for n in N if n.type == 'BACKGROUND'); L = w.node_tree.links; L.new(c.outputs['Generated'], m.inputs[0]); L.new(m.outputs[0], e.inputs[0]); L.new(e.outputs[0], b.inputs[0]); b.inputs[1].default_value = .75
    s = bpy.data.lights.new('sun', 'SUN'); s.energy = 3.2; s.angle = .012; s.color = (1, .93, .82); q = link(bpy.data.objects.new('sun', s)); q.rotation_euler = (math.radians(50), 0, math.radians(-38))
    bpy.ops.mesh.primitive_plane_add(size=80); bpy.context.object.data.materials.append(scanned('ground', 'asphalt_02', 2.6, (.8, .78, .75), rough=.1, bump=1.6))
    solid('wall', [(-20, 0), (20, 0), (20, 2.6), (-20, 2.6)], 4.2, 4.5, scanned('wall', 'concrete_wall_008', 3.0, (.85, .83, .8), dirt=(0, .8)), .02); solid('coping', [(-20, 2.6), (20, 2.6), (20, 2.72), (-20, 2.72)], 4.12, 4.58, scanned('coping', 'dirty_concrete', 1.5), .02)
    for x in range(-18, 20, 3): solid('pier', [(x, 0), (x + .32, 0), (x + .32, 2.6), (x, 2.6)], 4.08, 4.3, scanned('pier%d' % x, 'dirty_concrete', 1.7, dirt=(0, .7)), .02)
    for x, y, t in ((-4.6, 3.3, .06), (-2.3, 3.36, -.05), (4.1, 3.2, .16)):
        k = Model('concrete_road_barrier'); long = 0 if k.size[0] > k.size[1] else 1; k.pose((x, y, k.size[2] / 2), Quaternion((0, 0, 1), t + (0 if long == 0 else math.pi / 2))[:][1:] + (Quaternion((0, 0, 1), t + (0 if long == 0 else math.pi / 2)).w,))
    for x, y, z, t in ((2.0, 3.45, 0, .2), (2.05, 3.42, .2, 1.1), (2.72, 3.3, 0, 2.)):
        k = Model('old_tyre'); ax = int(np.argmin(k.size)); q = Quaternion((0, 0, 1), t) @ (Quaternion() if ax == 2 else Quaternion((1, 0, 0), math.pi / 2) if ax == 1 else Quaternion((0, 1, 0), math.pi / 2)); k.pose((x, y, z + k.size[ax] / 2), (q.x, q.y, q.z, q.w))


def head(body):
    from body import BONES
    i = BONES.index('head'); z = body['head'][i][2]; at = body['head'][i] + np.array([0, 0, -.018])
    return Piece(body, lambda p, W: p['v'][:, 2] > z - .1, at, (0, 0, -1), 1, 3.0, .03)


def arm(body, side='r'):
    from body import BONES
    I = {b: n for n, b in enumerate(BONES)}; H = body['head']; u, l, h = (H[I[f'{b}_{side}']] for b in ('upperarm', 'lowerarm', 'hand'))
    low = [n for n, b in enumerate(BONES) if b.endswith('_' + side) and (b.startswith(('lowerarm', 'hand', 'thumb', 'index', 'middle', 'ring', 'pinky')))]
    every = low + [I[f'upperarm_{side}']]; along = (u - l) / np.linalg.norm(u - l); at = u + (l - u) * .42
    p = Piece(body, lambda q, W: W[:, every].sum(1) > .5, at, along, 0, 8.0, .07, low, .92)
    axis = np.cross(l - u, h - l); axis = axis / np.linalg.norm(axis); p.bend(l, axis, .38); return p
