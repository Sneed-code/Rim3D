"""Rough look in Cycles: blender -b --python-exit-code 1 -P shot.py -- job.json   (skin set-up after tools/races/orc/render.py)
job: data, hair, tex, samples, k, views [{dir: front|side|[yaw, pitch], px_m, centre (across, up), size, out}]"""
import os, bpy, json, sys, math, numpy as np
from mathutils import Vector
C = json.load(open(sys.argv[sys.argv.index('--') + 1])); D = np.load(C['data'], allow_pickle=True); X = C['tex']
bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
def mat(name): m = bpy.data.materials.new(name); m.use_nodes = True; return m, m.node_tree, m.node_tree.nodes['Principled BSDF']
def img(t, p, raw=False):
    n = t.nodes.new('ShaderNodeTexImage'); n.image = bpy.data.images.load(p); n.interpolation = 'Cubic'
    if raw: n.image.colorspace_settings.name = 'Non-Color'
    return n
def mesh(name, p, f, m, uv=None, col=None, sub=0):
    me = bpy.data.meshes.new(name); me.from_pydata(np.asarray(p).tolist(), [], f); me.polygons.foreach_set('use_smooth', np.ones(len(me.polygons), bool))
    if uv is not None: me.uv_layers.new(name='uv').data.foreach_set('uv', np.asarray(uv, 'f4').ravel())
    if col is not None: me.color_attributes.new('col', 'FLOAT_COLOR', 'POINT').data.foreach_set('color', np.c_[col, np.ones(len(col))].astype('f4').ravel())
    o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); me.materials.append(m)
    if name == 'body':
        u0 = np.zeros(len(me.loops) * 2, 'f4'); me.uv_layers[0].data.foreach_get('uv', u0); u0 = u0.reshape(-1, 2); l2 = me.uv_layers.new(name='rel'); x = (u0[:, 0] - .70) / .26; y = 1 - (1 - u0[:, 1] - .2566) / .52; l2.data.foreach_set('uv', np.c_[x, y].astype('f4').ravel())
    if sub: s = o.modifiers.new('s', 'SUBSURF'); s.levels = s.render_levels = sub; s.uv_smooth = 'NONE'
    return o
if C.get('clay'):
    m, t, b = mat('skin'); b.inputs['Base Color'].default_value = (.42, .40, .38, 1); b.inputs['Roughness'].default_value = .55
else:
    m, t, b = mat('skin'); t.links.new(img(t, X + '/body_colour.png').outputs[0], b.inputs['Base Color']); t.links.new(img(t, X + '/rough.png', True).outputs[0], b.inputs['Roughness']); n = img(t, X + '/normal.png', True); s = t.nodes.new('ShaderNodeSeparateColor'); k = t.nodes.new('ShaderNodeCombineColor'); v = t.nodes.new('ShaderNodeMath'); v.operation = 'SUBTRACT'; v.inputs[0].default_value = 1
    t.links.new(n.outputs[0], s.inputs[0]); t.links.new(s.outputs[0], k.inputs[0]); t.links.new(s.outputs[1], v.inputs[1]); t.links.new(v.outputs[0], k.inputs[1]); t.links.new(s.outputs[2], k.inputs[2]); nm = t.nodes.new('ShaderNodeNormalMap'); nm.inputs[0].default_value = C.get('bump', 1.); t.links.new(k.outputs[0], nm.inputs[1]); t.links.new(nm.outputs[0], b.inputs['Normal'])
    b.inputs['Subsurface Weight'].default_value = C.get('sss', .55); b.inputs['Subsurface Radius'].default_value = (.0026, .0008, .0007); b.inputs['Subsurface Scale'].default_value = 1; b.inputs['Specular IOR Level'].default_value = .5
    # the finest layer, as the game lays it on: a real face's pores from the free scan (relief.png, blue = height), and grown pores where the scan has none
    def math_(op, a, b_=None, c=None, clamp=False):
        n_ = t.nodes.new('ShaderNodeMath'); n_.operation = op; n_.use_clamp = clamp
        for i_, v_ in enumerate((a, b_, c)):
            if v_ is None: continue
            if isinstance(v_, (int, float)): n_.inputs[i_].default_value = v_
            else: t.links.new(v_, n_.inputs[i_])
        return n_.outputs[0]
    # the head's own fine sheets (skin47.py: the game's skin rules on this race's colour); the body keeps the plain ones
    uv = t.nodes.new('ShaderNodeUVMap'); uv.uv_map = 'rel'; hd = []
    for f_, raw in (('head_colour', False), ('head_rough', True), ('head_normal', True)): im = img(t, X + '/' + f_ + '.png', raw); im.extension = 'CLIP'; t.links.new(uv.outputs[0], im.inputs[0]); hd.append(im)
    has = hd[0].outputs[1]; into = lambda sock: [l for l in t.links if l.to_socket == sock][0].from_socket
    def mixed(a, b_): m_ = t.nodes.new('ShaderNodeMix'); m_.data_type = 'RGBA'; t.links.new(has, m_.inputs[0]); t.links.new(a, m_.inputs[6]); t.links.new(b_, m_.inputs[7]); return m_.outputs[2]
    t.links.new(mixed(into(b.inputs['Base Color']), hd[0].outputs[0]), b.inputs['Base Color']); t.links.new(mixed(into(b.inputs['Roughness']), hd[1].outputs[0]), b.inputs['Roughness']); t.links.new(mixed(into(s.inputs[0]), hd[2].outputs[0]), s.inputs[0]); rel = math_('MULTIPLY', has, 0.0)
    tc = t.nodes.new('ShaderNodeTexCoord'); vo = t.nodes.new('ShaderNodeTexVoronoi'); vo.inputs['Scale'].default_value = 1050; t.links.new(tc.outputs['Object'], vo.inputs['Vector']); vo2 = t.nodes.new('ShaderNodeTexVoronoi'); vo2.feature = 'DISTANCE_TO_EDGE'; vo2.inputs['Scale'].default_value = 620; t.links.new(tc.outputs['Object'], vo2.inputs['Vector']); no = t.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 1500; no.inputs['Detail'].default_value = 3; t.links.new(tc.outputs['Object'], no.inputs['Vector'])
    pore = math_('MULTIPLY', math_('SUBTRACT', math_('MINIMUM', vo.outputs[0], .35), .35), .30); web = math_('MULTIPLY', math_('SUBTRACT', math_('MINIMUM', vo2.outputs[0], .10), .10), .7); own = math_('ADD', math_('ADD', pore, web), math_('MULTIPLY', math_('SUBTRACT', no.outputs[0], .5), .10)); hgt = math_('ADD', math_('MULTIPLY', rel, 1.0), math_('MULTIPLY', own, math_('SUBTRACT', 1.0, math_('MULTIPLY', has, .80))))
    bp = t.nodes.new('ShaderNodeBump'); bp.inputs['Distance'].default_value = C.get('pore', .0011); t.links.new(hgt, bp.inputs['Height']); t.links.new(nm.outputs[0], bp.inputs['Normal']); t.links.new(bp.outputs[0], b.inputs['Normal'])
    ci = [l for l in t.links if l.to_socket == b.inputs['Base Color']][0].from_socket; ro = [l for l in t.links if l.to_socket == b.inputs['Roughness']][0].from_socket
    dark = math_('ADD', 1.0, math_('MULTIPLY', math_('MINIMUM', hgt, .04), 1.5)); hs = t.nodes.new('ShaderNodeVectorMath'); hs.operation = 'SCALE'; t.links.new(ci, hs.inputs[0]); t.links.new(dark, hs.inputs['Scale']); t.links.new(hs.outputs[0], b.inputs['Base Color'])
    rr = math_('ADD', ro, math_('MULTIPLY', hgt, -1.1), None, True); t.links.new(rr, b.inputs['Roughness']); oil = math_('MULTIPLY', math_('SUBTRACT', .47, ro), 1.3, None, True); t.links.new(oil, b.inputs['Coat Weight']); t.links.new(math_('ADD', .20, math_('MULTIPLY', hgt, -1.6), None, True), b.inputs['Coat Roughness']); t.links.new(bp.outputs[0], b.inputs['Coat Normal'])
mesh('body', D['p'], [list(dict.fromkeys(f)) for f in D['faces'].tolist()], m, D['uv'], sub=1)
for i in range(int(D['parts'])):
    q = D[f'part{i}'].item(); m, t, b = mat(q['mat'])
    if q.get('clear'):
        t.nodes.remove(b); gl = t.nodes.new('ShaderNodeBsdfGlossy'); gl.inputs['Roughness'].default_value = q['rough']; tr = t.nodes.new('ShaderNodeBsdfTransparent'); fr = t.nodes.new('ShaderNodeFresnel'); fr.inputs[0].default_value = 1.376; mx = t.nodes.new('ShaderNodeMixShader'); ge = t.nodes.new('ShaderNodeNewGeometry'); mu = t.nodes.new('ShaderNodeMath'); mu.operation = 'MULTIPLY_ADD'; mu.inputs[1].default_value = -1; mu.inputs[2].default_value = 1; t.links.new(ge.outputs['Backfacing'], mu.inputs[0]); m2 = t.nodes.new('ShaderNodeMath'); m2.operation = 'MULTIPLY'; t.links.new(fr.outputs[0], m2.inputs[0]); t.links.new(mu.outputs[0], m2.inputs[1]); t.links.new(m2.outputs[0], mx.inputs[0]); t.links.new(tr.outputs[0], mx.inputs[1]); t.links.new(gl.outputs[0], mx.inputs[2]); t.links.new(mx.outputs[0], t.nodes['Material Output'].inputs[0])
    else:
        a = t.nodes.new('ShaderNodeVertexColor'); a.layer_name = 'col'; t.links.new(a.outputs[0], b.inputs['Base Color']); b.inputs['Roughness'].default_value = q['rough']; b.inputs['Coat Weight'].default_value = q.get('coat', 0); b.inputs['Coat Roughness'].default_value = .25
        if q['mat'] == 'eyeball': b.inputs['Specular IOR Level'].default_value = .1
        if q.get('grain'): bn = t.nodes.new('ShaderNodeBump'); no = t.nodes.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = q['grain']; no.inputs['Detail'].default_value = 4; bn.inputs['Distance'].default_value = .00025; t.links.new(no.outputs[0], bn.inputs['Height']); t.links.new(bn.outputs[0], b.inputs['Normal'])
    fs, pp = [list(f) for f in q['faces']], np.asarray(q['p'])
    if q['mat'] in ('cornea', 'eyeball'):
        fs = np.array(fs); a = pp[fs]; nn = np.cross(a[:, 1] - a[:, 0], a[:, 3] - a[:, 0]) + np.cross(a[:, 2] - a[:, 0], a[:, 3] - a[:, 0]); fs = fs[:, ::-1] if (nn * (a.mean(1) - pp.mean(0))).sum() < 0 else fs
        fs = fs.tolist()
    mesh(q['mat'], pp, fs, m, col=q['col'])
def hair(H, r, colour, rough=.24):
    cu = bpy.data.hair_curves.new('h'); cu.add_curves([H.shape[1]] * len(H)); cu.attributes['position'].data.foreach_set('vector', H.astype('f4').ravel()); a = cu.attributes.get('radius') or cu.attributes.new('radius', 'FLOAT', 'POINT'); a.data.foreach_set('value', r.astype('f4').ravel()); sc.collection.objects.link(bpy.data.objects.new('h', cu))
    m = bpy.data.materials.new('hair'); m.use_nodes = True; t = m.node_tree; t.nodes.clear(); h = t.nodes.new('ShaderNodeBsdfHairPrincipled'); h.parametrization = 'COLOR'; h.inputs['Color'].default_value = (*[float(x) for x in colour], 1); h.inputs['Roughness'].default_value = rough; h.inputs['Radial Roughness'].default_value = .32; t.links.new(h.outputs[0], t.nodes.new('ShaderNodeOutputMaterial').inputs[0]); cu.materials.append(m)
if not C.get('clay'):
    for i in range(6):
        if f'hair{i}' in D.files: hair(D[f'hair{i}'], D[f'hairr{i}'], D[f'haircol{i}'], .45)
if C.get('hair'):
    Z = np.load(C['hair']); i = 0
    while f'h{i}' in Z.files: hair(Z[f'h{i}'], Z[f'r{i}'], Z['col']); i += 1
w = bpy.data.worlds.new('w'); sc.world = w; w.use_nodes = True; w.node_tree.nodes['Background'].inputs[1].default_value = C.get('sky', .16); w.node_tree.nodes['Background'].inputs[0].default_value = (1, 1, 1, 1)
r = sc.render; r.engine = 'CYCLES'; sc.cycles.samples = C.get('samples', 40); sc.cycles.use_denoising = True; sc.cycles.max_bounces = 6; sc.cycles.transparent_max_bounces = 12; r.film_transparent = True; r.image_settings.file_format = 'PNG'; r.image_settings.color_mode = 'RGBA'; sc.view_settings.view_transform = 'Standard'; r.use_persistent_data = True
for j in C['views']:
    v = j['dir']; yaw, pit = {'front': (0, 0), 'side': (90, 0), 'back': (180, 0)}.get(v, v) if isinstance(v, str) else v; a, e = math.radians(yaw), math.radians(pit); d = Vector((math.sin(a) * math.cos(e), -math.cos(a) * math.cos(e), math.sin(e))); right = Vector((0, 0, 1)).cross(d).normalized(); W, H = j['size']
    c = right * j['centre'][0] + Vector((0, 0, 1)) * j['centre'][1]; cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = max(W, H) / j['px_m']; cam.location = c + d * 5; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler(); L = []
    for (x, y, z), en, sz in C.get('lights', [((-.5, 1.1, 1.0), 88, .45), ((.95, .3, .8), 6, 1.4), ((.4, .9, -.9), 22, .8), ((-1.1, .2, -.3), 12, .8)]):
        q = bpy.data.lights.new('l', 'AREA'); q.energy = en * C.get('light', 1); q.size = sz; o = bpy.data.objects.new('l', q); sc.collection.objects.link(o); V = (right * x + Vector((0, 0, 1)) * y + d * z) * 2; o.location = Vector((0, 0, c.z)) + V; o.rotation_euler = V.to_track_quat('Z', 'Y').to_euler(); L.append(o)
    r.resolution_x, r.resolution_y = W, H; r.resolution_percentage = int(100 * C.get('k', 1)); r.filepath = j['out']
    if j.get('raw'): r.image_settings.color_depth = '16'; sc.view_settings.view_transform = 'Raw'      # plain light, for the game's own curve
    bpy.ops.render.render(write_still=True)
    for o in L: bpy.data.objects.remove(o)
print('RENDERDONE')
