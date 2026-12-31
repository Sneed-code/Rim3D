"""Plates of a blizzard film, without the blizzard: blender -b -P film.py -- <work> <shot> <width> <height> <samples> <part of parts, 0/2> [frame,frame..]
<work>: ph/ (free Poly Haven scans: brown_mud_leaves_01, sky.hdr), o/ (motion.py), ice.so (ice.cpp). People: tools/mocap/pair. Writes <work>/plates/<shot>/NNNN.exr with depth, normals, base colours and
where on a body each dot is; comp.py puts rime, shade and storm on them with the game's own shader text."""
import ctypes, json, math, os, sys
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [HERE + '/../mocap/pair']
import bpy, bmesh
from mathutils import Vector
import rend as R
from cast import who
a = sys.argv[sys.argv.index('--') + 1:]; WK, SHOT, W, H, SPP = a[0], a[1], int(a[2]), int(a[3]), int(a[4]); PART, OF = map(int, a[5].split('/')); P = WK + '/ph/'; J = json.load(open(f'{WK}/o/{SHOT}.json')); Z = np.load(f'{WK}/o/{SHOT}.npz')
bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; R.sc = s; r = s.render; r.engine = 'CYCLES'; s.cycles.samples = SPP; s.cycles.use_denoising = True; s.cycles.max_bounces = 3; s.cycles.diffuse_bounces = 2; s.cycles.caustics_reflective = s.cycles.caustics_refractive = False; r.use_persistent_data = True; r.resolution_x, r.resolution_y = W, H; s.cycles.pixel_filter_type = 'BOX'; s.cycles.filter_width = 1.
if 'THREADS' in os.environ: r.threads_mode = 'FIXED'; r.threads = int(os.environ['THREADS'])
w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; nt = w.node_tree; bg = next(x for x in nt.nodes if x.type == 'BACKGROUND'); e = nt.nodes.new('ShaderNodeTexEnvironment'); e.image = bpy.data.images.load(P + 'sky.hdr'); nt.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .55
su = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); su.data.energy = 3.2; su.data.angle = .02; su.data.color = (1, .93, .84); s.collection.objects.link(su); su.rotation_euler = Vector((.62, -.50, -.75)).to_track_quat('-Z', 'Y').to_euler()
v = s.view_layers[0]; v.use_pass_z = v.use_pass_normal = v.use_pass_diffuse_color = v.use_pass_object_index = True; q = v.aovs.add(); q.name = 'Rest'; q.type = 'COLOR'


def rest(m):
    """Its own place on the body, whatever the body does: an attribute the figure's meshes carry."""
    N = m.node_tree; o = N.nodes.new('ShaderNodeOutputAOV'); o.aov_name = 'Rest'; x = N.nodes.new('ShaderNodeAttribute'); x.attribute_name = 'rest'; N.links.new(x.outputs['Vector'], o.inputs['Color'])


def mat(n, size, bump):
    m = bpy.data.materials.new(n); m.use_nodes = True; N = m.node_tree; L = N.links.new; b = next(x for x in N.nodes if x.type == 'BSDF_PRINCIPLED'); co = N.nodes.new('ShaderNodeTexCoord'); mp = N.nodes.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1 / size,) * 3; L(co.outputs['Object'], mp.inputs[0])
    def t(k, c): x = N.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images.load(f'{P}{n}_{k}.jpg'); x.image.colorspace_settings.name = c; L(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    L(t('diff', 'sRGB'), b.inputs['Base Color']); L(t('rough', 'Non-Color'), b.inputs['Roughness']); bu = N.nodes.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = 1; bu.inputs['Distance'].default_value = bump; L(t('disp', 'Non-Color'), bu.inputs['Height']); L(bu.outputs[0], b.inputs['Normal']); return m


bpy.ops.mesh.primitive_plane_add(size=400); g = bpy.context.object; g.data.materials.append(mat('brown_mud_leaves_01', 2.6, .03)); g.pass_index = 1
FIG = []
for i, k in enumerate(J['names']):
    f = R.Fig(who(k[:-1])); FIG.append((f, Z[k + '_D'], Z[k + '_X']))
    for o in f.o:
        o.pass_index = 2 + i; c = np.zeros(len(o.data.vertices) * 3, 'f4'); o.data.vertices.foreach_get('co', c); o.data.attributes.new('rest', 'FLOAT_VECTOR', 'POINT').data.foreach_set('vector', c); [rest(m) for m in o.data.materials if m]

# ---- The ice: six lumps, broken, never round.
im = bpy.data.materials.new('ice'); im.use_nodes = True; N_ = im.node_tree; b = next(x for x in N_.nodes if x.type == 'BSDF_PRINCIPLED'); b.inputs['Base Color'].default_value = (.86, .93, .98, 1); b.inputs['Roughness'].default_value = .22; b.inputs['IOR'].default_value = 1.31; b.inputs['Transmission Weight'].default_value = .12
no = N_.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 160; g_ = N_.nodes.new('ShaderNodeNewGeometry'); N_.links.new(g_.outputs['Position'], no.inputs['Vector']); rr = N_.nodes.new('ShaderNodeMapRange'); rr.inputs[3].default_value = .1; rr.inputs[4].default_value = .6; N_.links.new(no.outputs[0], rr.inputs[0]); N_.links.new(rr.outputs[0], b.inputs['Roughness'])
KIT = []
for k in range(6):
    rn = np.random.default_rng(40 + k); m = bmesh.new(); [m.verts.new(p / np.linalg.norm(p) * rn.uniform(.72, 1.)) for p in rn.normal(size=(15, 3))]; h = bmesh.ops.convex_hull(m, input=m.verts); bmesh.ops.delete(m, geom=[x for x in h['geom_interior'] if isinstance(x, bmesh.types.BMVert)], context='VERTS'); m.verts.index_update(); KIT.append((np.array([x.co for x in m.verts]), np.array([[x.index for x in f.verts] for f in m.faces]))); m.free()
L = ctypes.CDLL(WK + '/ice.so'); L.ice.argtypes = [ctypes.c_float] * 4 + [ctypes.c_uint, np.ctypeslib.ndpointer('f4', flags='C')]; ME = [None]; IO = bpy.data.objects.new('ice', bpy.data.meshes.new('none')); s.collection.objects.link(IO); IO.pass_index = 60


def ice(t):
    o = np.zeros((L.many(), 10), 'f4'); L.ice(t, J['radius'], J['life'], J['thaw'], J['seed'], o); o = o[o[:, 7] > .0004]; V, F, n = [], [], 0
    for k in range(6):
        q = o[o[:, 9] == k]; v, f = KIT[k]
        if not len(q): continue
        p = v[None] * np.stack([q[:, 7] * q[:, 8], q[:, 7] * q[:, 8] * .9, q[:, 7]], 1)[:, None]; ax = q[:, None, 3:6]; c, si = np.cos(q[:, 6])[:, None, None], np.sin(q[:, 6])[:, None, None]; p = p * c + np.cross(np.broadcast_to(ax, p.shape), p) * si + ax * (p * ax).sum(2, keepdims=True) * (1 - c)
        V.append((p + q[:, None, :3]).reshape(-1, 3)); F.append((f[None] + n + np.arange(len(q))[:, None, None] * len(v)).reshape(-1, 3)); n += len(q) * len(v)
    me = bpy.data.meshes.new('ice')
    if V: V, F = np.concatenate(V), np.concatenate(F); me.vertices.add(len(V)); me.vertices.foreach_set('co', V.astype('f4').ravel()); me.loops.add(len(F) * 3); me.loops.foreach_set('vertex_index', F.astype('i4').ravel()); me.polygons.add(len(F)); me.polygons.foreach_set('loop_start', np.arange(0, len(F) * 3, 3, dtype='i4')); me.update(calc_edges=True)
    me.materials.append(im); old = IO.data; IO.data = me; bpy.data.meshes.remove(old)


c = bpy.data.objects.new('c', bpy.data.cameras.new('c')); s.collection.objects.link(c); s.camera = c; c.data.clip_start = .05; c.data.clip_end = 900
r.image_settings.media_type = 'MULTI_LAYER_IMAGE'; r.image_settings.file_format = 'OPEN_EXR_MULTILAYER'; r.image_settings.color_depth = '32'; r.image_settings.exr_codec = 'ZIP'
out = f'{WK}/plates/{SHOT}'; os.makedirs(out, exist_ok=True)
for i in [int(x) for x in a[6].split(',')] if len(a) > 6 else range(PART, J['frames'], OF):
    at, to, c.data.lens = J['cam'][i]; c.location = at; c.rotation_euler = (Vector(to) - Vector(at)).to_track_quat('-Z', 'Y').to_euler()
    for f, D, X in FIG: f.set(D[i], X[i])
    ice(J['storm'][i]['clock']); r.filepath = f'{out}/{i:04d}.exr'; bpy.ops.render.render(write_still=True); print('FRAME', i, flush=True)
