"""One gun, one light: blender -b --python pair.py -- coil|astra|astratech <view> ...  renders for the comparison."""
import bpy, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import studio
who, *views = sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else sys.argv[1:]
if who == 'coil':
    bpy.ops.wm.open_mainfile(filepath=studio.W+'rigged.blend')
else:
    n = {'astra': 'Gun_ChainShotgun', 'astratech': 'Gun_TechShotgun'}[who]; bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.gltf(filepath=studio.W+f'astra/{n}/{n}/{n}.glb', bone_heuristic='BLENDER')
    for o in list(bpy.data.objects):          # the spare magazines and shells laid out beside the gun
        if o.type == 'MESH' and o.name != n or o.name.startswith('Icosphere'): o.hide_render = True
        if o.type == 'ARMATURE': o.animation_data_clear(); [setattr(b, 'matrix_basis', b.matrix_basis.Identity(4)) for b in o.pose.bones]
studio.setup(20)
if who == 'coil': studio.stage(1.)
# whole-gun views are framed to each gun's own length, details use the same lens distance
import numpy as np
o = bpy.data.objects[{'coil': 'Gun_CoilShotgun', 'astra': 'Gun_ChainShotgun', 'astratech': 'Gun_TechShotgun'}[who]]; bpy.context.view_layer.update()
b = np.array([o.matrix_world @ __import__('mathutils').Vector(c) for c in o.bound_box])*1000; mid = (b.min(0)+b.max(0))/2; L = np.ptp(b[:, 0]); print('size mm', np.round(np.ptp(b, 0)), 'tris', sum(len(p.vertices)-2 for p in o.data.polygons)); mx = b[:, 0].max()
FIT = {'side': ((mid[0], -1500, 60), (mid[0], 0, 60), L*1.08, (1600, 700), True), 'front': ((mid[0]+905, -1230, 480), (mid[0]+55, 0, 70), L*1.03, (1600, 900)),
       'muzzle': ((mx+320, -330, 230), (mx-105, 0, 125), 300), 'receiver': ((330, -430, 230), (80, 0, 90), 400)}
for v in views: studio.shot(studio.W+f'r/{who}_{v}.png', *FIT[v])
