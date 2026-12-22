"""Unwrap and paint the new parts, bake them to one 4K set. blender -b --python paint.py -- [size] [map ...]
Named maps are baked, the others are taken from the last run, so a long bake can go one map at a time.
Scans (ambientCG, CC0) give the grain, chips, scratches and grime; bevel and occlusion place the wear."""
import bpy, sys, os, time, numpy as np
H = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, H)
W = os.environ.get('COIL_WORK', os.path.expanduser('~/work/')); TEX = W+'tex/'
BASE = W+'astra/Gun_ChainShotgun/Gun_ChainShotgun/Gun_ChainShotgun.glb'
SIZE = int(([a for a in sys.argv[1:] if a.isdigit()] or [4096])[0])
MAPS = ('BaseColor', 'ORM', 'Normal', 'Emissive'); ONLY = [m for m in MAPS if m in sys.argv] or MAPS
NAME = 'Gun_CoilShotgun'; OUT = W+NAME+'/'; os.makedirs(OUT, exist_ok=True)
import base, shape
from PIL import Image, ImageDraw, ImageFont
t0 = time.time()

# ---- stencils: x 200..640, z -120..220 mm, 6 px a mm; R = white paint, G = amber paint
def stencils():
    S = 6; im = Image.new('RGB', (440*S, 340*S)); d = ImageDraw.Draw(im)
    def font(h): return ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSansMono-Bold.ttf', int(h*S))
    def tx(x, z, s, h, c=(230, 0, 0), sp=0):
        px = (x-200)*S
        for q in s:
            d.text((px, (220-z)*S), q, font=font(h), fill=c, anchor='ls'); px += (h*.602+sp)*S
    tx(301, 169, 'HIGH FIELD', 3.6, sp=.5); tx(352, 169, 'KEEP CLEAR', 3.6, sp=.5)
    tx(530, 180.5, 'C-12', 5.2, sp=.8)
    tx(345, 72.2, 'STAGE  1   2   3', 3.2, sp=.3)
    # hazard bars on the yoke hood and rail end
    for i in range(5):
        x0 = (417+5.4*i-200)*S; d.polygon([(x0, (220-187)*S), (x0+2.7*S, (220-187)*S), (x0+5.2*S, (220-181.5)*S), (x0+2.5*S, (220-181.5)*S)], fill=(0, 230, 0))
    im.save(W+'stencil.png'); return bpy.data.images.load(W+'stencil.png')


# ---- node helper
class G:
    def __init__(s, m): s.t = m.node_tree; s.n = s.t.nodes; s.l = s.t.links; s.co = None
    def node(s, k, **kw):
        x = s.n.new('ShaderNode'+k)
        for a, b in kw.items(): setattr(x, a, b)
        return x
    def link(s, a, b):
        if hasattr(a, 'default_value') or hasattr(a, 'is_output'): s.l.new(a, b)
        else: b.default_value = a
    def math(s, op, a, b=0., c=None, clamp=False):
        x = s.node('Math', operation=op, use_clamp=clamp); s.link(a, x.inputs[0]); s.link(b, x.inputs[1])
        if c is not None: s.link(c, x.inputs[2])
        return x.outputs[0]
    def mix(s, f, a, b):
        x = s.node('Mix', data_type='RGBA'); s.link(f, x.inputs[0])
        for v, i in ((a, 6), (b, 7)): s.link((*v, 1) if isinstance(v, tuple) and len(v) == 3 else v, x.inputs[i])
        return x.outputs[2]
    def fmix(s, f, a, b): return s.math('ADD', s.math('MULTIPLY', s.math('SUBTRACT', 1., f), a), s.math('MULTIPLY', f, b))
    def scan(s, asset, ch, mm, off=0., rot=0.):
        "box-projected scan, mm = width of one tile"
        if s.co is None: s.co = s.node('NewGeometry')
        mp = s.node('Mapping'); s.link(s.co.outputs['Position'], mp.inputs[0]); k = 1000/mm; mp.inputs['Scale'].default_value = (k, k, k); mp.inputs['Location'].default_value = (off, off*1.7, off*.6); mp.inputs['Rotation'].default_value = (0, rot, 0)
        x = s.node('TexImage', projection='BOX', projection_blend=.2); f = f'{TEX}{asset}/{asset}_2K-JPG_{ch}.jpg'; x.image = bpy.data.images.load(f, check_existing=True)
        if ch != 'Color': x.image.colorspace_settings.name = 'Non-Color'
        s.link(mp.outputs[0], x.inputs[0]); return x.outputs[0]
    def bw(s, c): x = s.node('RGBToBW'); s.link(c, x.inputs[0]); return x.outputs[0]
    def noise(s, scale, detail=4.):
        x = s.node('TexNoise'); s.link(s.co.outputs['Position'] if s.co else 0., x.inputs['Vector']); x.inputs['Scale'].default_value = scale; x.inputs['Detail'].default_value = detail; return x.outputs[0]
    def ramp(s, v, a, b): return s.math('DIVIDE', s.math('SUBTRACT', v, a), b-a, clamp=True)


#        base colour, metal, rough, kind
SPEC = dict(
 olive=dict(c=(.094, .093, .069), m=0, r=.56, kind='paint', under=(.40, .385, .36), chips=1.7, stencil=1),
 blued=dict(c=(.040, .050, .066), m=1, r=.36, kind='metal', scan='Metal046A', edge=(.46, .45, .44), chips=1.1),
 steel=dict(c=(.40, .385, .36), m=1, r=.30, kind='metal', scan='Metal009', edge=(.62, .60, .57), chips=.5),
 chrome=dict(c=(.56, .56, .55), m=1, r=.16, kind='metal', scan='Metal009', edge=(.7, .7, .7), chips=0),
 bolt=dict(c=(.30, .285, .255), m=1, r=.34, kind='metal', scan='Metal009', edge=(.55, .53, .5), chips=.1),
 copper=dict(c=(.60, .265, .125), m=1, r=.29, kind='metal', scan='Metal035', edge=(.82, .45, .27), chips=.2, tarnish=1),
 fin=dict(c=(.20, .095, .052), m=1, r=.42, kind='metal', scan='Metal035', edge=(.62, .33, .2), chips=.4, tarnish=1),
 graphite=dict(c=(.028, .028, .030), m=.2, r=.5, kind='plain', scan='Metal046A'),
 scorch=dict(c=(.020, .019, .020), m=.7, r=.58, kind='plain', scan='Metal046A'),
 ceramic=dict(c=(.43, .405, .335), m=0, r=.33, kind='paint', under=(.115, .10, .085), chips=.9, dull=1),
 polymer=dict(c=(.030, .030, .031), m=0, r=.56, kind='plain', scan='Rubber004', bump=.25),
 stipple=dict(c=(.033, .032, .031), m=0, r=.74, kind='stipple', scan='Rubber004'),
 rubber=dict(c=(.022, .022, .022), m=0, r=.8, kind='plain', scan='Rubber004', bump=.5),
 braid=dict(c=(.050, .048, .046), m=.3, r=.55, kind='braid', scan='Fabric061'),
 cable=dict(c=(.48, .125, .018), m=0, r=.46, kind='plain', scan='Rubber004', bump=.1),
 amber=dict(c=(.74, .235, .018), m=0, r=.44, kind='paint', under=(.30, .29, .28), chips=.7),
 screen=dict(c=(.006, .007, .009), m=0, r=.10, kind='plain', scan='Plastic010'),
 glass=dict(c=(.05, .07, .08), m=0, r=.05, kind='plain', scan='Plastic010'),
 glow=dict(c=(.05, .20, .32), m=0, r=.30, kind='plain', scan='Plastic010', e=1))


def material(k, q, sten):
    m = bpy.data.materials.new('P_'+k); m.use_nodes = True; m.node_tree.nodes.clear(); g = G(m)
    geo = g.node('NewGeometry'); g.co = geo; c, metal, rough = q['c'], q['m'], q['r']
    bev = g.node('Bevel', samples=8); bev.inputs[0].default_value = .0011
    dot = g.node('VectorMath', operation='DOT_PRODUCT'); g.link(bev.outputs[0], dot.inputs[0]); g.link(geo.outputs['Normal'], dot.inputs[1])
    ao = g.node('AmbientOcclusion', samples=12); ao.inputs['Distance'].default_value = .012; occ = ao.outputs['AO']
    wide = g.node('AmbientOcclusion', samples=12); wide.inputs['Distance'].default_value = .05
    edge = g.math('MULTIPLY', g.ramp(g.math('SUBTRACT', 1., dot.outputs['Value']), .004, .055), g.ramp(occ, .55, .85), clamp=True)
    chip = g.bw(g.scan('PaintedMetal004', 'Opacity', 210, .31)); chip2 = g.bw(g.scan('PaintedMetal004', 'Opacity', 95, .77, .6))
    scr = g.bw(g.scan('Scratches005', 'Opacity', 160, .13, .35)); smudge = g.bw(g.scan('SurfaceImperfections013', 'Opacity', 240, .4)); grime = g.bw(g.scan('SurfaceImperfections003', 'Opacity', 190, .9))
    big = g.noise(24., 5.); fine = g.noise(420., 3.)
    col = c; r = rough; me = float(metal); h = g.math('MULTIPLY', fine, .02)
    if q.get('scan'):
        a = q['scan']; mm = 60 if a == 'Metal009' else 90 if a != 'Fabric061' else 34
        lum = g.bw(g.scan(a, 'Color', mm)); rs = g.bw(g.scan(a, 'Roughness', mm))
        mean = {'Metal009': .30, 'Metal046A': .115, 'Metal035': .24, 'Rubber004': .025, 'Fabric061': .2, 'Plastic010': .37}[a]
        v = g.math('POWER', g.math('DIVIDE', lum, mean), .8 if a != 'Fabric061' else 1.4)
        col = _scale(g, c, g.math('MINIMUM', v, 1.9))
        rm = {'Metal009': .45, 'Metal046A': .2, 'Metal035': .25, 'Rubber004': .6, 'Fabric061': .85, 'Plastic010': .38}[a]
        r = g.math('ADD', rough, g.math('MULTIPLY', g.math('SUBTRACT', rs, rm), .55))
        h = g.math('ADD', h, g.math('MULTIPLY', g.bw(g.scan(a, 'Displacement', mm)), q.get('bump', .05) if a != 'Fabric061' else .9))
    else:
        col = _scale(g, c, g.math('MULTIPLY', g.fmix(big, .72, 1.25), g.math('SUBTRACT', 1.1, g.math('MULTIPLY', grime, .55))))
    r = g.math('ADD', r, g.math('MULTIPLY', g.math('SUBTRACT', big, .5), .16))
    if q['kind'] in ('paint', 'metal'):
        # chips: the scan breaks through where edges or knocks are; bare metal below
        k1 = q['chips']; near = g.math('ADD', g.math('MULTIPLY', edge, 1.15), g.math('MULTIPLY', g.ramp(big, .60, .74), .22*k1))
        w = g.ramp(g.math('ADD', g.math('MULTIPLY', near, g.math('ADD', .42, g.math('MULTIPLY', chip2, 1.2))), g.math('MULTIPLY', g.math('MULTIPLY', chip, chip), .30*k1)), .40, .52)
        hair = g.math('MULTIPLY', g.ramp(scr, .07, .26), min(.8, .45*k1+.1))
        if q['kind'] == 'paint':
            u = q['under']; col = g.mix(g.math('MULTIPLY', hair, .7), col, tuple(min(1, x*2.3) for x in c)); col = g.mix(w, col, u)
            if not q.get('dull'): me = g.math('MULTIPLY', w, .9); r = g.fmix(w, r, .36)
            h = g.math('SUBTRACT', h, g.math('MULTIPLY', w, .10)); h = g.math('SUBTRACT', h, g.math('MULTIPLY', hair, .05))
        else:
            col = g.mix(g.math('MAXIMUM', g.math('MULTIPLY', w, .85), g.math('MULTIPLY', hair, .35)), col, q['edge']); r = g.math('SUBTRACT', r, g.math('MULTIPLY', w, .06))
            h = g.math('SUBTRACT', h, g.math('MULTIPLY', hair, .04))
    if q.get('tarnish'):
        tn = g.math('MULTIPLY', g.ramp(g.math('ADD', big, g.math('MULTIPLY', g.math('SUBTRACT', 1., occ), .6)), .52, .85), .7); col = g.mix(tn, col, (.11, .055, .04)); r = g.math('ADD', r, g.math('MULTIPLY', tn, .18))
    if q['kind'] == 'stipple':
        vo = g.node('TexVoronoi'); g.link(geo.outputs['Position'], vo.inputs['Vector']); vo.inputs['Scale'].default_value = 620.; h = g.math('ADD', h, g.math('MULTIPLY', g.ramp(vo.outputs['Distance'], .7, .1), .55))
    if q.get('stencil'):
        sp = g.node('SeparateXYZ'); g.link(geo.outputs['Position'], sp.inputs[0]); sn = g.node('SeparateXYZ'); g.link(geo.outputs['Normal'], sn.inputs[0])
        lf = g.math('GREATER_THAN', sn.outputs[1], 0.)       # left side: slide the words back so they still read left to right
        ux = g.math('DIVIDE', g.math('SUBTRACT', sp.outputs[0], .2), .44); mx = g.math('DIVIDE', g.math('SUBTRACT', LEFT, sp.outputs[0]), .44)
        cx = g.node('CombineXYZ'); g.link(g.fmix(lf, ux, mx), cx.inputs[0]); g.link(g.math('DIVIDE', g.math('ADD', sp.outputs[2], .12), .34), cx.inputs[1])
        im = g.node('TexImage', extension='CLIP'); im.image = sten; im.image.colorspace_settings.name = 'Non-Color'; g.link(cx.outputs[0], im.inputs[0]); ss = g.node('SeparateColor'); g.link(im.outputs[0], ss.inputs[0])
        side = g.math('GREATER_THAN', g.math('ABSOLUTE', sn.outputs[1]), .9); keep = g.math('MULTIPLY', side, g.math('SUBTRACT', 1., g.math('MAXIMUM', w, g.ramp(chip2, .3, .6))))
        col = g.mix(g.math('MULTIPLY', keep, g.math('MULTIPLY', ss.outputs[0], .95)), col, (.55, .54, .48)); col = g.mix(g.math('MULTIPLY', keep, ss.outputs[1]), col, (.72, .22, .015))
    # grime in the corners, dust and hand smears over everything
    dirt = g.math('MULTIPLY', g.ramp(g.math('SUBTRACT', 1., wide.outputs['AO']), .18, .72), g.math('ADD', .55, g.math('MULTIPLY', grime, 1.4)), clamp=True)
    if k not in ('glow', 'glass', 'screen'):
        lim = .62 if metal else .74; col = g.mix(g.math('MULTIPLY', dirt, lim), col, (.040, .033, .025)); r = g.math('ADD', r, g.math('MULTIPLY', dirt, .22)); me = g.math('MULTIPLY', me, g.math('SUBTRACT', 1., g.math('MULTIPLY', dirt, .35)))
        r = g.math('ADD', r, g.math('MULTIPLY', smudge, .16))
    lit = (0., 0., 0.)
    if q.get('e'):
        mp = g.node('Mapping'); g.link(geo.outputs['Position'], mp.inputs[0]); mp.inputs['Scale'].default_value = (45., 380., 380.); n1 = g.node('TexNoise'); g.link(mp.outputs[0], n1.inputs['Vector']); n1.inputs['Scale'].default_value = 1.; n1.inputs['Detail'].default_value = 5.; n1.inputs['Distortion'].default_value = 1.6
        f1 = g.math('POWER', g.ramp(n1.outputs[0], .30, .70), 1.6); lit = g.mix(f1, (.0, .045, .30), (.10, .50, 1.))
    bp = g.node('Bump'); bp.inputs['Strength'].default_value = .55; bp.inputs['Distance'].default_value = .0006; g.link(h, bp.inputs['Height']); g.link(bev.outputs[0], bp.inputs['Normal'])
    pr = g.node('BsdfPrincipled'); g.link(bp.outputs[0], pr.inputs['Normal'])
    r = g.math('MINIMUM', g.math('MAXIMUM', r, .06), .95)
    orm = g.node('CombineColor'); g.link(g.math('POWER', wide.outputs['AO'], .85), orm.inputs[0]); g.link(r, orm.inputs[1]); g.link(me, orm.inputs[2])
    em = g.node('Emission'); out = g.node('OutputMaterial'); tgt = g.node('TexImage'); tgt.name = 'BAKE'
    g.passes = dict(BaseColor=(em, col), ORM=(em, orm.outputs[0]), Emissive=(em, lit), Normal=(pr, None)); g.out = out; g.tgt = tgt
    return m, g


def _scale(g, c, f):
    x = g.node('VectorMath', operation='SCALE'); x.inputs[0].default_value = c; g.link(f, x.inputs['Scale']); return x.outputs[0]


LEFT = .864   # left-side stencil origin: words sit over the same panels
if __name__ == '__main__':
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sten = stencils(); made = {k: material(k, q, sten) for k, q in SPEC.items()}
    parts = shape.build(); names = list(SPEC); V = []; F = []; mi = []; bo = []; n = 0; bones = []
    for b, m, v, f in parts:
        if b not in bones: bones.append(b)
        V.append(v); F.append(f+n); n += len(v); mi += [names.index(m)]*len(f); bo += [bones.index(b)]*len(v)
    V = np.concatenate(V)*.001; F = np.concatenate(F); me = bpy.data.meshes.new('New'); me.from_pydata(V.tolist(), [], F.tolist())
    for k in names: me.materials.append(made[k][0])
    me.polygons.foreach_set('material_index', mi); o = bpy.data.objects.new('New', me); s = bpy.context.scene; s.collection.objects.link(o)
    for i, b in enumerate(bones): o.vertex_groups.new(name=b).add([j for j in np.flatnonzero(np.array(bo) == i).tolist()], 1, 'REPLACE')
    bpy.context.view_layer.objects.active = o; o.select_set(True); bpy.ops.object.shade_smooth_by_angle(angle=.6)
    bpy.ops.object.mode_set(mode='EDIT'); bpy.ops.mesh.select_all(action='SELECT')
    bpy.ops.uv.smart_project(angle_limit=1.13, island_margin=.0006, area_weight=.3, scale_to_bounds=False); bpy.ops.uv.select_all(action='SELECT'); bpy.ops.uv.average_islands_scale(); bpy.ops.uv.pack_islands(rotate=True, rotate_method='AXIS_ALIGNED', scale=True, margin_method='FRACTION', margin=.0006, shape_method='AABB'); bpy.ops.object.mode_set(mode='OBJECT')
    uv = np.empty(len(me.loops)*2); me.uv_layers[0].data.foreach_get('uv', uv); q = uv.reshape(-1, 3, 2); d1, d2 = q[:, 1]-q[:, 0], q[:, 2]-q[:, 0]; a = np.abs(d1[:, 0]*d2[:, 1]-d1[:, 1]*d2[:, 0]).sum()/2; ar = np.empty(len(F)); me.polygons.foreach_get('area', ar)
    print(f'unwrap {time.time()-t0:.0f}s fill {a:.2f} density {np.sqrt(a/ar.sum())*4096:.0f} px/m at 4K, {len(F)} tris', flush=True)
    s.render.engine = 'CYCLES'; s.cycles.use_denoising = False; s.render.bake.margin = max(4, SIZE//512); s.render.bake.margin_type = 'EXTEND'; s.render.use_persistent_data = True
    for name, spp in (('BaseColor', 6), ('ORM', 8), ('Normal', 8), ('Emissive', 1)):
        if name not in ONLY:
            im = bpy.data.images.load(f'{OUT}T_{NAME}_{name}.png'); im.name = f'T_{NAME}_{name}'; im.colorspace_settings.name = 'sRGB' if name in ('BaseColor', 'Emissive') else 'Non-Color'; continue
        im = bpy.data.images.new(f'T_{NAME}_{name}', SIZE, SIZE, alpha=False, float_buffer=False); im.colorspace_settings.name = 'sRGB' if name in ('BaseColor', 'Emissive') else 'Non-Color'
        for k, (m, g) in made.items():
            sh, val = g.passes[name]; g.tgt.image = im; m.node_tree.nodes.active = g.tgt
            for l in list(m.node_tree.links):
                if l.to_node == g.out: m.node_tree.links.remove(l)
            if val is not None:
                g.link((*val, 1.) if isinstance(val, tuple) else val, sh.inputs[0])
            m.node_tree.links.new(sh.outputs[0], g.out.inputs[0])
        s.cycles.samples = spp; bpy.ops.object.bake(type='NORMAL' if name == 'Normal' else 'EMIT'); im.filepath_raw = f'{OUT}T_{NAME}_{name}.png'; im.file_format = 'PNG'; im.save(); print(name, f'{time.time()-t0:.0f}s', flush=True)
    # one clean material on the baked mesh, next to Astra's own materials on the kept parts
    fm = bpy.data.materials.new(NAME+'_Coil'); fm.use_nodes = True; t = fm.node_tree; p = t.nodes['Principled BSDF']
    def tex(n, nc): x = t.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images[f'T_{NAME}_{n}']; x.image.colorspace_settings.name = 'Non-Color' if nc else 'sRGB'; return x
    sp = t.nodes.new('ShaderNodeSeparateColor'); o1 = tex('ORM', 1); t.links.new(o1.outputs[0], sp.inputs[0]); t.links.new(sp.outputs[1], p.inputs['Roughness']); t.links.new(sp.outputs[2], p.inputs['Metallic'])
    t.links.new(tex('BaseColor', 0).outputs[0], p.inputs['Base Color']); nm = t.nodes.new('ShaderNodeNormalMap'); t.links.new(tex('Normal', 1).outputs[0], nm.inputs['Color']); t.links.new(nm.outputs[0], p.inputs['Normal'])
    # glow keeps its own slot so the game can drive it with the charge
    gm = bpy.data.materials.new(NAME+'_Glow'); gm.use_nodes = True; p = gm.node_tree.nodes['Principled BSDF']; p.inputs['Base Color'].default_value = (.03, .13, .22, 1); p.inputs['Roughness'].default_value = .3; p.inputs['Emission Strength'].default_value = 1; x = gm.node_tree.nodes.new('ShaderNodeTexImage'); x.image = bpy.data.images[f'T_{NAME}_Emissive']; gm.node_tree.links.new(x.outputs[0], p.inputs['Emission Color'])
    ls = bpy.data.materials.new(NAME+'_Glass'); ls.use_nodes = True; p = ls.node_tree.nodes['Principled BSDF']; p.inputs['Base Color'].default_value = (.04, .09, .11, 1); p.inputs['Roughness'].default_value = .03; p.inputs['Alpha'].default_value = .16
    kk = np.array(mi); new = np.zeros(len(kk), int); new[kk == names.index('glow')] = 1; new[kk == names.index('glass')] = 2
    me.materials.clear(); [me.materials.append(x) for x in (fm, gm, ls)]; me.polygons.foreach_set('material_index', new.tolist())
    base.cut(BASE)
    bpy.ops.wm.save_as_mainfile(filepath=W+'painted.blend'); print('saved', f'{time.time()-t0:.0f}s')
