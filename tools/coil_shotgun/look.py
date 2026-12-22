"""renders of the painted gun: blender -b --python look.py -- <view> ..."""
import bpy, sys, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import studio
bpy.ops.wm.open_mainfile(filepath=studio.W+'rigged.blend')
studio.setup(14); studio.stage(1.)
for n in sys.argv[1:]:
    if n in studio.VIEWS: studio.shot(studio.W+f'r/k_{n}.png', *studio.VIEWS[n], scale=.75)
