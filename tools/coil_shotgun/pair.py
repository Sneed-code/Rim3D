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
studio.setup(24)
if who == 'coil': studio.stage(1.)
for v in views: studio.shot(studio.W+f'r/{who}_{v}.png', *studio.VIEWS[v])
