# Cloud preview of the entry heating rules (docs/design/entry-fx.md): bpy, Cycles on the CPU. Usage: python3 render_entry.py <shot> <out.png>
import sys, math, random
sys.path.insert(0, __import__('os').path.dirname(__import__('os').path.abspath(__file__)))
import bpy, bmesh
from mathutils import Vector, Matrix
from entry_rules import evaluate, shape, blackbody, LAYERS, smooth

shot, out = sys.argv[1], sys.argv[2]
SHOTS = {
    'pod_high':  dict(body='pod', v=6500, h=42000, hull=2800, smoke=0.0, sky='high'),
    'pod_mid':   dict(body='pod', v=3500, h=25000, hull=2400, smoke=0.25, sky='mid'),
    'pod_low':   dict(body='pod', v=200, h=2500, hull=1150, smoke=1.0, sky='low'),
    'chunk':     dict(body='chunk', v=5200, h=38000, hull=3000, smoke=0.0, sky='high'),
    'mech':      dict(body='mech', v=5000, h=36000, hull=2700, smoke=0.0, sky='high'),
}
S = SHOTS[shot]
random.seed(7)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.render.engine = 'CYCLES'
scene.cycles.device = 'CPU'
import os
scene.cycles.samples = int(os.environ.get('SPP','48'))
scene.cycles.use_denoising = True
scene.render.resolution_x, scene.render.resolution_y = int(os.environ.get('RX','960')), int(os.environ.get('RX','960'))*9//16
try:
    scene.view_settings.view_transform = 'AgX'
except Exception:
    pass

F = Vector((0, 0, -1))  # flight direction in the body frame: shield first, down local -z

def mesh_from(verts, faces, name):
    me = bpy.data.meshes.new(name); me.from_pydata(verts, [], faces); me.update()
    ob = bpy.data.objects.new(name, me); scene.collection.objects.link(ob); return ob

def pod_mesh():
    # 1.8 m across at the shield, 2.7 m tall, tapering; shield slightly domed. Revolve a profile.
    prof = [(0.0, -0.12), (0.45, -0.09), (0.75, -0.03), (0.9, 0.05), (0.88, 0.25), (0.78, 0.9), (0.66, 1.6), (0.56, 2.25), (0.45, 2.55), (0.2, 2.68), (0.0, 2.7)]
    seg = 64; verts = []; faces = []
    for i in range(seg):
        a = 2 * math.pi * i / seg
        for (r, z) in prof:
            verts.append((r * math.cos(a), r * math.sin(a), z))
    n = len(prof)
    for i in range(seg):
        j = (i + 1) % seg
        for k in range(n - 1):
            faces.append((i * n + k, j * n + k, j * n + k + 1, i * n + k + 1))
    return verts, faces

def chunk_mesh():
    bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=4, radius=1.0)
    for v in bm.verts:
        n = v.co.normalized()
        d = 1 + 0.22 * math.sin(3.1 * n.x + 1.3) * math.cos(2.7 * n.y) + 0.12 * math.sin(7 * n.z + 2 * n.x)
        if n.x > 0.55: d *= 0.75  # a sheared-off face
        v.co = Vector((n.x * 1.5, n.y * 0.95, n.z * 0.8)) * d
    verts = [tuple(v.co) for v in bm.verts]; faces = [tuple(v.index for v in f.verts) for f in bm.faces]; bm.free()
    return verts, faces

def box(c, s, verts, faces):
    b = len(verts)
    for dx in (-1, 1):
        for dy in (-1, 1):
            for dz in (-1, 1):
                verts.append((c[0] + dx * s[0], c[1] + dy * s[1], c[2] + dz * s[2]))
    q = [(0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3)]
    faces += [tuple(b + i for i in f) for f in q]

def mech_mesh():
    # a squat walker mech falling feet first (legs toward the flow), 4 m tall
    v, f = [], []
    box((0, 0, 2.7), (0.9, 0.7, 0.6), v, f)      # torso
    box((0, 0, 3.5), (0.35, 0.35, 0.25), v, f)   # head/turret
    box((-1.2, 0, 2.6), (0.3, 0.3, 0.7), v, f)   # arm L
    box((1.2, 0, 2.6), (0.3, 0.3, 0.7), v, f)    # arm R + gun
    box((1.2, 0.5, 2.0), (0.12, 0.6, 0.12), v, f)
    box((-0.5, 0, 1.2), (0.28, 0.32, 0.9), v, f)  # legs
    box((0.5, 0, 1.2), (0.28, 0.32, 0.9), v, f)
    box((-0.5, 0.15, 0.2), (0.35, 0.55, 0.15), v, f)  # feet
    box((0.5, 0.15, 0.2), (0.35, 0.55, 0.15), v, f)
    return v, f

maker = {'pod': pod_mesh, 'chunk': chunk_mesh, 'mech': mech_mesh}[S['body']]
verts, faces = maker()
root = bpy.data.objects.new('Root', None); scene.collection.objects.link(root)

def subdivided(verts, faces, cuts):
    bm = bmesh.new()
    for v in verts: bm.verts.new(v)
    bm.verts.ensure_lookup_table()
    for f in faces: bm.faces.new([bm.verts[i] for i in f])
    if cuts:
        bmesh.ops.subdivide_edges(bm, edges=bm.edges[:], cuts=cuts, use_grid_fill=True)
    bmesh.ops.triangulate(bm, faces=bm.faces[:])
    vs = [tuple(v.co) for v in bm.verts]; fs = [tuple(v.index for v in f.verts) for f in bm.faces]; bm.free()
    return vs, fs

cuts = {'pod': 1, 'chunk': 0, 'mech': 4}[S['body']]
bverts, bfaces = subdivided(verts, faces, cuts)
xs = [p[0] for p in bverts]; ys = [p[1] for p in bverts]; zs = [p[2] for p in bverts]
centre = Vector(((max(xs) + min(xs)) / 2, (max(ys) + min(ys)) / 2, (max(zs) + min(zs)) / 2))
length = max(zs) - min(zs); width = max(xs) - min(xs); height = max(ys) - min(ys)
nose = Vector((centre.x, centre.y, min(zs)))
radius = 0.5 * max(width, height)
look = evaluate(length, width, height, S['v'], S['h'], 1.0 if S['body'] != 'chunk' else 0.8)
plasma = look['plasma']
print(shot, {k: round(v, 3) for k, v in look.items()})

# --- the body, with its windward skin glowing at its temperature (M_EntryHullHeat) ---
body = mesh_from(bverts, bfaces, 'Body'); body.parent = root
for p in body.data.polygons: p.use_smooth = True
attr = body.data.color_attributes.new('heat', 'FLOAT_COLOR', 'POINT')
hullK = S['hull']
for i, p in enumerate(bverts):
    n = (Vector(p) - centre).normalized()
    wind = max(0.0, n.dot(F))
    # local skin temperature: q falls off the nose ~ cos^1.3, T ~ q^0.25; leeward ~12 %
    k = hullK * (0.12 + 0.88 * wind ** 1.3) ** 0.25
    g = smooth(800, 1700, k)
    c = blackbody(k); e = g * (k / 1500.0) ** 4 * 0.8
    attr.data[i].color = (c[0] * e, c[1] * e, c[2] * e, 1)
mb = bpy.data.materials.new('Hull'); mb.use_nodes = True; nt = mb.node_tree
bsdf = nt.nodes['Principled BSDF']; bsdf.inputs['Base Color'].default_value = (0.05, 0.05, 0.055, 1)
bsdf.inputs['Metallic'].default_value = 0.6; bsdf.inputs['Roughness'].default_value = 0.55
ca = nt.nodes.new('ShaderNodeVertexColor'); ca.layer_name = 'heat'
nz = nt.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 9.0
mix = nt.nodes.new('ShaderNodeMath'); mix.operation = 'MULTIPLY'
mr = nt.nodes.new('ShaderNodeMapRange'); mr.inputs['From Min'].default_value = 0.3; mr.inputs['From Max'].default_value = 0.7; mr.inputs['To Min'].default_value = 0.55; mr.inputs['To Max'].default_value = 1.25
nt.links.new(nz.outputs['Fac'], mr.inputs['Value'])
vm = nt.nodes.new('ShaderNodeVectorMath'); vm.operation = 'SCALE'
nt.links.new(ca.outputs['Color'], vm.inputs[0]); nt.links.new(mr.outputs['Result'], vm.inputs['Scale'])
nt.links.new(vm.outputs['Vector'], bsdf.inputs['Emission Color']); bsdf.inputs['Emission Strength'].default_value = 6.0
body.data.materials.append(mb)

# --- the sheath layers: the body's own surface pushed off by the shock standoff and streamed back (M_EntrySheath) ---
LOOK = dict(core=(1.0, 0.85, 0.6), hot=(1.0, 0.42, 0.08), edge=(1.0, 0.18, 0.035), tail=(0.7, 0.12, 0.3))
def lerp3(a, b, t): return tuple(a[i] + (b[i] - a[i]) * t for i in range(3))
def glow_colour(sw):
    # white-hot at the nose, orange over the shoulder, red down the wake, a violet tinge far back
    if sw < 0.35: return lerp3(LOOK['core'], LOOK['hot'], sw / 0.35)
    if sw < 2.5: return lerp3(LOOK['hot'], LOOK['edge'], (sw - 0.35) / 2.15)
    return lerp3(LOOK['edge'], LOOK['tail'], min(1.0, (sw - 2.5) / 12.0))
def sheath(layer, bright, svs, sfs):
    nv = []; ts = []
    for p in svs:
        q, s2 = shape(Vector(p), centre, nose, F, radius, look, layer)
        q = Vector(q)
        sw = max(0.0, s2) / (2 * radius)
        ax = Vector((centre.x, centre.y, q.z)); rv = q - ax
        if rv.length > 1e-4 and layer != 'shock':
            ang = math.atan2(rv.y, rv.x)
            n = math.sin(ang * 5 + sw * 1.7) * 0.5 + math.sin(ang * 11 - sw * 3.1 + 1.3) * 0.3 + math.sin(ang * 3 + sw * 0.6 + 2.0) * 0.2
            rv = rv * (1.0 + 0.22 * min(1.0, sw / 3.0) * n)
            q = ax + rv
        nv.append(tuple(q)); ts.append(s2 / (length + look['wake'] + 1e-3))
    ob = mesh_from(nv, sfs, 'Sheath_' + layer); ob.parent = root
    for p in ob.data.polygons: p.use_smooth = True
    a = ob.data.color_attributes.new('glow', 'FLOAT_COLOR', 'POINT')
    across = 2 * radius
    for i, t in enumerate(ts):
        sw = max(0.0, t * (length + look['wake'] + 1e-3)) / across   # distance behind the nose in body widths
        col = glow_colour(sw)
        if layer == 'shock': fall = 0.5 * math.exp(-sw / 0.7)
        elif layer == 'sheath': fall = math.exp(-sw / 1.6)
        else: fall = math.exp(-sw / (0.22 * look['wake'] / across + 1e-3)) * min(1.0, max(0.0, sw - 0.8 * length / across) / 1.5)
        e = bright * plasma * fall
        a.data[i].color = (col[0] * e, col[1] * e, col[2] * e, 1)
    m = bpy.data.materials.new('M_' + layer); m.use_nodes = True; t = m.node_tree
    for n in list(t.nodes): t.nodes.remove(n)
    o = t.nodes.new('ShaderNodeOutputMaterial'); add = t.nodes.new('ShaderNodeAddShader')
    em = t.nodes.new('ShaderNodeEmission'); tr = t.nodes.new('ShaderNodeBsdfTransparent')
    vc = t.nodes.new('ShaderNodeVertexColor'); vc.layer_name = 'glow'
    lw = t.nodes.new('ShaderNodeLayerWeight'); lw.inputs['Blend'].default_value = 0.5
    # optical depth through a thin glowing shell ~ 1/cos(view): bright at the limb, faint face-on
    inv = t.nodes.new('ShaderNodeMath'); inv.operation = 'SUBTRACT'; inv.inputs[0].default_value = 1.0
    t.links.new(lw.outputs['Facing'], inv.inputs[1])
    mx = t.nodes.new('ShaderNodeMath'); mx.operation = 'MAXIMUM'; mx.inputs[1].default_value = 0.22
    t.links.new(inv.outputs[0], mx.inputs[0])
    dv = t.nodes.new('ShaderNodeMath'); dv.operation = 'DIVIDE'; dv.inputs[0].default_value = 0.22
    t.links.new(mx.outputs[0], dv.inputs[1])
    # streaks rushing back along the flow: noise stretched along the body's z
    tc = t.nodes.new('ShaderNodeTexCoord'); mp = t.nodes.new('ShaderNodeMapping')
    mp.inputs['Scale'].default_value = (5.0 / radius, 5.0 / radius, 0.25 / radius)
    t.links.new(tc.outputs['Object'], mp.inputs['Vector'])
    nz = t.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 1.0; nz.inputs['Detail'].default_value = 6
    t.links.new(mp.outputs['Vector'], nz.inputs['Vector'])
    mr = t.nodes.new('ShaderNodeMapRange'); mr.inputs['From Min'].default_value = 0.4; mr.inputs['From Max'].default_value = 0.62
    mr.inputs['To Min'].default_value = {'shock': 0.7, 'sheath': 0.4, 'wake': 0.05}[layer]; mr.inputs['To Max'].default_value = {'shock': 1.3, 'sheath': 1.4, 'wake': 1.9}[layer]
    t.links.new(nz.outputs['Fac'], mr.inputs['Value'])
    m1 = t.nodes.new('ShaderNodeMath'); m1.operation = 'MULTIPLY'
    t.links.new(dv.outputs[0], m1.inputs[0]); t.links.new(mr.outputs['Result'], m1.inputs[1])
    t.links.new(vc.outputs['Color'], em.inputs['Color']); t.links.new(m1.outputs[0], em.inputs['Strength'])
    t.links.new(em.outputs[0], add.inputs[0]); t.links.new(tr.outputs[0], add.inputs[1])
    t.links.new(add.outputs[0], o.inputs['Surface'])
    ob.data.materials.append(m)
    ob.visible_shadow = False
    return ob

if plasma > 0.01:
    sv, sf = subdivided(verts, faces, {'pod': 2, 'chunk': 1, 'mech': 4}[S['body']])
    sheath('sheath', 5.0, sv, sf)
    sheath('shock', 1.2, sv, sf)
    sheath('wake', 1.8, sv, sf)
    # the ionised trail left in the sky: a soft ribbon tube behind the wake, widening and fading (M_EntryTrail)
    tl = look['wake'] * 2.5; segs = 60; ring = 24; tv = []; tf = []
    for i in range(segs + 1):
        u = i / segs; z = nose.z + length * 0.6 + u * tl; rr = radius * (0.7 + 2.5 * u)
        for j in range(ring):
            a = 2 * math.pi * j / ring; tv.append((centre.x + rr * math.cos(a), centre.y + rr * math.sin(a), z))
    for i in range(segs):
        for j in range(ring):
            k = (j + 1) % ring; tf.append((i * ring + j, i * ring + k, (i + 1) * ring + k, (i + 1) * ring + j))
    tob = mesh_from(tv, tf, 'Trail'); tob.parent = root
    a = tob.data.color_attributes.new('glow', 'FLOAT_COLOR', 'POINT')
    for i in range(segs + 1):
        u = i / segs; col = lerp3(LOOK['edge'], LOOK['tail'], min(1, u * 1.5)); e = 0.45 * plasma * (1 - u) ** 3.0
        for j in range(ring): a.data[i * ring + j].color = (col[0] * e, col[1] * e, col[2] * e, 1)
    tob.data.materials.append(bpy.data.materials['M_wake'])
    tob.visible_shadow = False

# --- light from the plasma ---
if plasma > 0.01:
    L = bpy.data.lights.new('Glow', 'POINT'); L.energy = 2.0e5 * plasma ** 1.5 * (radius / 0.9) ** 2; L.color = (1, 0.6, 0.3)
    lo = bpy.data.objects.new('Glow', L); lo.location = nose + Vector((0, 0, 0.4)); lo.parent = root; scene.collection.objects.link(lo)

# --- smoke: puffs laid by distance flown, swelling and thinning with age, drifting (the game's photographed smoke) ---
if S['smoke'] > 0:
    spacing = 0.6 * max(width, height); n = 40
    vol = bpy.data.materials.new('Smoke'); vol.use_nodes = True; vt = vol.node_tree
    for nd in list(vt.nodes): vt.nodes.remove(nd)
    vo = vt.nodes.new('ShaderNodeOutputMaterial'); pv = vt.nodes.new('ShaderNodeVolumePrincipled')
    pv.inputs['Color'].default_value = (0.33, 0.31, 0.29, 1)
    tc = vt.nodes.new('ShaderNodeTexCoord'); nz = vt.nodes.new('ShaderNodeTexNoise'); nz.inputs['Scale'].default_value = 2.2; nz.inputs['Detail'].default_value = 8
    vt.links.new(tc.outputs['Object'], nz.inputs['Vector'])
    gr = vt.nodes.new('ShaderNodeTexGradient'); gr.gradient_type = 'SPHERICAL'
    vt.links.new(tc.outputs['Object'], gr.inputs['Vector'])
    mul = vt.nodes.new('ShaderNodeMath'); mul.operation = 'MULTIPLY'
    vt.links.new(nz.outputs['Fac'], mul.inputs[0]); vt.links.new(gr.outputs['Fac'], mul.inputs[1])
    mr = vt.nodes.new('ShaderNodeMapRange'); mr.inputs['From Min'].default_value = 0.12; mr.inputs['From Max'].default_value = 0.45
    vt.links.new(mul.outputs[0], mr.inputs['Value'])
    at = vt.nodes.new('ShaderNodeAttribute'); at.attribute_type = 'OBJECT'; at.attribute_name = 'dens'
    m2 = vt.nodes.new('ShaderNodeMath'); m2.operation = 'MULTIPLY'
    vt.links.new(mr.outputs['Result'], m2.inputs[0]); vt.links.new(at.outputs['Fac'], m2.inputs[1])
    vt.links.new(m2.outputs[0], pv.inputs['Density']); vt.links.new(pv.outputs[0], vo.inputs['Volume'])
    for i in range(n):
        age = i * spacing / max(S['v'], 1) * 6.0  # film time: older puffs further back
        r0 = 0.6 * radius; size = r0 + radius * 1.6 * math.sqrt(i * 0.35)
        d = S['smoke'] * 3.0 * (1.0 - i / n) ** 1.4 / (size / r0)
        bpy.ops.mesh.primitive_uv_sphere_add(radius=1, segments=16, ring_count=8)
        sp = bpy.context.object; sp.parent = root
        drift = Vector((0.08 * i * random.uniform(0.6, 1.2), 0.05 * i * random.uniform(-1, 1), 0))
        sp.location = Vector((centre.x, centre.y, nose.z + length * 0.9 + i * spacing)) + drift
        sp.scale = (size * random.uniform(0.85, 1.15), size * random.uniform(0.85, 1.15), size * 1.2)
        sp.rotation_euler = (random.uniform(0, 6), random.uniform(0, 6), random.uniform(0, 6))
        sp['dens'] = d; sp.data.materials.append(vol)

# --- compose: flight slanted down, camera beside ---
tilt = {'pod_high': 35, 'pod_mid': 30, 'pod_low': 12, 'chunk': 40, 'mech': 30}[shot]
root.rotation_euler = (math.radians(tilt), 0, math.radians(20))
scene.view_layers[0].update()
bc = root.matrix_world @ centre
dist = float(os.environ.get('DIST','0')) or {'pod_high': 16, 'pod_mid': 16, 'pod_low': 15, 'chunk': 16, 'mech': 22}[shot]
cam_d = bpy.data.cameras.new('Cam'); cam_d.lens = 35
cam = bpy.data.objects.new('Cam', cam_d); scene.collection.objects.link(cam); scene.camera = cam
fwd = (root.matrix_world.to_3x3() @ F).normalized()
side = fwd.cross(Vector((0, 0, 1))).normalized()
cam.location = bc + side * dist - fwd * (dist * 0.25) + Vector((0, 0, dist * 0.1))
aim = bc - fwd * (dist * 0.35) + Vector((0, 0, -dist * 0.25))
cam.rotation_euler = (aim - cam.location).to_track_quat('-Z', 'Y').to_euler()

# --- sky: dark at altitude, a sun low to one side ---
world = bpy.data.worlds.new('W'); scene.world = world; world.use_nodes = True; wt = world.node_tree
bg = wt.nodes['Background']
try:
    sky = wt.nodes.new('ShaderNodeTexSky')
    for t in ('MULTIPLE_SCATTERING', 'NISHITA'):
        try: sky.sky_type = t; break
        except Exception: pass
    sky.altitude = min(S['h'], 59000.0); sky.sun_elevation = math.radians(8); sky.sun_rotation = math.radians(250)
    wt.links.new(sky.outputs['Color'], bg.inputs['Color']); bg.inputs['Strength'].default_value = {'high': 0.025, 'mid': 0.04, 'low': 0.1}[S['sky']]
except Exception as ex:
    print('no sky node', ex); bg.inputs['Color'].default_value = (0.01, 0.015, 0.04, 1)
sun = bpy.data.lights.new('Sun', 'SUN'); sun.energy = {'high': 1.5, 'mid': 2.0, 'low': 3.0}[S['sky']]
so = bpy.data.objects.new('Sun', sun); so.rotation_euler = (math.radians(70), 0, math.radians(250)); scene.collection.objects.link(so)
scene.render.filepath = out
bpy.ops.render.render(write_still=True)
print('wrote', out)
