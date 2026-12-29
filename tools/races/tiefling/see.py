"plain lit pictures of heads for the landmark finder and for judging shape: blender -b --python see.py -- a.json b.json"
import bpy, sys, json, math, numpy as np
from mathutils import Vector
for jf in sys.argv[sys.argv.index('--') + 1:]:
    j = json.load(open(jf)); z = np.load(j['npz']); clay = j.get('clay')
    bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene
    def mat(n, c, r=.5):
        m = bpy.data.materials.new(n); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF']; b.inputs['Base Color'].default_value = (*c, 1); b.inputs['Roughness'].default_value = r; return m
    me = bpy.data.meshes.new('m'); F = [list(dict.fromkeys(f)) for f in z['faces'].tolist()]; me.from_pydata(z['p'].tolist(), [], F); me.polygons.foreach_set('use_smooth', np.ones(len(me.polygons), bool)); o = bpy.data.objects.new('m', me); sc.collection.objects.link(o)
    me.materials.append(mat('skin', (.45, .40, .36) if clay else (.62, .40, .30))); me.materials.append(mat('lips', (.45, .40, .36) if clay else (.45, .16, .14))); lp = z['lips']; me.polygons.foreach_set('material_index', np.array([int(all(lp[v] for v in f)) for f in F]))
    m = o.modifiers.new('s', 'SUBSURF'); m.levels = m.render_levels = 1
    for k in (0, 1):
        c = z[f'e{k}']; R = c[3]
        for r, y, col in ((R, 0, (.75, .72, .68)), (R * .48, -R * .885, (.10, .06, .04))):
            bpy.ops.mesh.primitive_uv_sphere_add(segments=48, ring_count=32, radius=r, location=(c[0], c[1] + y, c[2])); q = bpy.context.object; q.scale = (1, 1 if y == 0 else .30, 1); bpy.ops.object.shade_smooth(); q.data.materials.append(mat('e', col, .25))
    v = j['view']; yaw = {'front': 0, 'side': 90}.get(v, v); a = math.radians(yaw); d = Vector((math.sin(a), -math.cos(a), 0)); right = Vector((0, 0, 1)).cross(d).normalized()
    c = right * j['centre'][0] + Vector((0, 0, j['centre'][1])) + Vector((0, j.get('mid', 0), 0)); w, h = j['size']; k = max(w, h) / j['scale']; cam = bpy.data.objects.new('c', bpy.data.cameras.new('c')); sc.collection.objects.link(cam); sc.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = k; cam.location = c + d * 5; cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    for (x, y, zz), en in (((-.7, .9, 1.1), 38), ((1.2, .3, .8), 16 if not clay else 7), ((0, -.6, 1.), 5)):
        q = bpy.data.lights.new('l', 'AREA'); q.energy = en * k * k; q.size = k * .7; lo = bpy.data.objects.new('l', q); sc.collection.objects.link(lo); V = (right * x + Vector((0, 0, 1)) * y + d * zz) * k * 1.3; lo.location = c + V; lo.rotation_euler = V.to_track_quat('Z', 'Y').to_euler()
    W = bpy.data.worlds.new('w'); sc.world = W; W.use_nodes = True; W.node_tree.nodes['Background'].inputs[1].default_value = .25; W.node_tree.nodes['Background'].inputs[0].default_value = (1, 1, 1, 1)
    r = sc.render; r.engine = 'CYCLES'; sc.cycles.samples = 10; sc.cycles.use_denoising = True; r.film_transparent = True; r.resolution_x, r.resolution_y = w, h; r.filepath = j['out']; r.image_settings.color_mode = 'RGBA'; sc.view_settings.view_transform = 'Standard'
    bpy.ops.render.render(write_still=True)
print('SEEDONE')
