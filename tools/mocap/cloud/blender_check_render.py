"""Blender (bundled 4.5) script: render a retargeted FBX side-on with Workbench to PNG frames.
blender -b --factory-startup --python blender_check_render.py -- <fbx> <out_dir> [step]
"""
import sys, bpy, mathutils
argv = sys.argv[sys.argv.index('--') + 1:]
fbx, out_dir = argv[0], argv[1]
step = int(argv[2]) if len(argv) > 2 else 2

bpy.ops.wm.read_factory_settings(use_empty=True)
for one in fbx.split(','):  # several FBX (a pair's two halves) share the scene and the camera
    bpy.ops.import_scene.fbx(filepath=one)
scene = bpy.context.scene
arm = next(o for o in scene.objects if o.type == 'ARMATURE')
act = arm.animation_data.action if arm.animation_data else None
f0, f1 = (int(act.frame_range[0]), int(act.frame_range[1])) if act else (1, 1)
scene.frame_start, scene.frame_end, scene.frame_step = f0, f1, step
meshes = [o for o in scene.objects if o.type == 'MESH']

# Bounding box of the deformed body over the whole clip (sample every 5th frame).
lo = mathutils.Vector((1e9,) * 3); hi = mathutils.Vector((-1e9,) * 3)
for f in range(f0, f1 + 1, 5):
    scene.frame_set(f)
    dg = bpy.context.evaluated_depsgraph_get()
    for m in meshes:
        e = m.evaluated_get(dg)
        for c in e.bound_box:
            w = e.matrix_world @ mathutils.Vector(c)
            lo = mathutils.Vector(map(min, lo, w)); hi = mathutils.Vector(map(max, hi, w))
center = (lo + hi) / 2
size = hi - lo

# Floor plane at the lowest point.
bpy.ops.mesh.primitive_plane_add(size=max(size.x, size.y, size.z) * 3, location=(center.x, center.y, lo.z))

# Three-quarter front orthographic camera (retargeted character faces +Y), fixed for the clip.
cam_data = bpy.data.cameras.new('cam'); cam_data.type = 'ORTHO'
cam_data.ortho_scale = max(size.x, size.y, size.z) * 1.25
cam_data.clip_end = 1000
cam = bpy.data.objects.new('cam', cam_data); scene.collection.objects.link(cam)
d = mathutils.Vector((0.6, -1.0 if len(argv) > 3 and argv[3] == 'back' else 1.0, 0.35)).normalized() * (max(size) * 5 + 8)
cam.location = center + d
cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
scene.camera = cam

r = scene.render
r.engine = 'BLENDER_WORKBENCH'
r.resolution_x = r.resolution_y = 480; r.resolution_percentage = 100
r.image_settings.file_format = 'PNG'
r.filepath = out_dir.rstrip('/\\') + '/f_'
shading = scene.display.shading
shading.light = 'STUDIO'; shading.color_type = 'MATERIAL'
shading.show_cavity = True
scene.world = bpy.data.worlds.new('w'); scene.world.color = (0.18, 0.18, 0.2)
bpy.ops.render.render(animation=True)
print('CHECK_RENDER_DONE', f0, f1, step, tuple(round(v, 3) for v in size))
