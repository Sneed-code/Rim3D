"""Blender script: stills of cleaned mocap clips as plain dummies (grey; a pair red and blue), for contact sheets.
blender -b --python clip_sheet_render.py -- <out dir> <name=fbx[,partner fbx][@bed height m][!side]> [...]
Writes <out dir>/<name>_<0..5>.png: 6 stills spread over the clip, from its front three-quarter ("!side" turns the camera
to the other side). "@h" draws a bed top at that height under the resting hips."""
import sys
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

RADIUS = {'Hips': 0.11, 'Spine': 0.11, 'Spine1': 0.12, 'Spine2': 0.13, 'Neck': 0.045, 'Head': 0.085, 'Shoulder': 0.05, 'Arm': 0.045,
          'ForeArm': 0.036, 'Hand': 0.032, 'UpLeg': 0.07, 'Leg': 0.05, 'Foot': 0.038, 'ToeBase': 0.032}


def dummy(arm, colour):
    mat = bpy.data.materials.new('dummy')
    mat.diffuse_color = colour
    made = []
    for pb in arm.pose.bones:
        key = pb.name.split(':')[-1].replace('Left', '').replace('Right', '')
        if key not in RADIUS:
            continue
        length = pb.bone.length * (0.9 if key == 'Head' else 1.0)
        size = RADIUS[key]
        scale = arm.matrix_world.to_scale().x
        bpy.ops.mesh.primitive_uv_sphere_add(segments=20, ring_count=12, radius=1.0)
        o = bpy.context.object
        o.data.materials.append(mat)
        for p in o.data.polygons:
            p.use_smooth = True
        # A sphere stretched along the bone, head to tail.
        made.append((o, pb, Matrix.Translation((0, length / 2, 0)) @ Matrix.Diagonal((size / scale, length / 2 + size / scale * 0.55, size / scale, 1))))
    return made


out = Path(sys.argv[sys.argv.index('--') + 1])
out.mkdir(parents=True, exist_ok=True)
for job in sys.argv[sys.argv.index('--') + 2:]:
    name, spec = job.split('=', 1)
    side = spec.endswith('!side')
    spec = spec.replace('!side', '')
    files, _, bed = spec.partition('@')
    bpy.ops.wm.read_factory_settings(use_empty=True)
    scene = bpy.context.scene
    dummies, arms = [], []
    paths = files.split(',')
    for i, path in enumerate(paths):
        before = set(scene.objects)
        bpy.ops.import_scene.fbx(filepath=path)
        new = [o for o in scene.objects if o not in before]
        for o in new:
            if o.type == 'MESH':
                bpy.data.objects.remove(o)
        arm = next(o for o in scene.objects if o.type == 'ARMATURE' and o not in arms)
        arms.append(arm)
        arm.hide_render = True
        dummies += dummy(arm, ((0.72, 0.12, 0.1, 1), (0.1, 0.25, 0.72, 1))[i] if len(paths) > 1 else (0.75, 0.75, 0.72, 1))
    f0, f1 = (int(x) for x in arms[0].animation_data.action.frame_range)
    lo, hi, rest = Vector((1e9,) * 3), Vector((-1e9,) * 3), []
    for f in range(f0, f1 + 1, 5):
        scene.frame_set(f)
        for arm in arms:
            for pb in arm.pose.bones:
                p = arm.matrix_world @ pb.head
                lo, hi = Vector(map(min, lo, p)), Vector(map(max, hi, p))
    centre, size = (lo + hi) / 2, hi - lo
    grey = bpy.data.materials.new('floor')
    grey.diffuse_color = (0.33, 0.35, 0.38, 1)
    bpy.ops.mesh.primitive_plane_add(size=40, location=(centre.x, centre.y, 0))
    bpy.context.object.data.materials.append(grey)
    if bed:
        # Along the body lying at the clip's lower end (hips to head), a single bed for one, a double for two.
        poses = []
        for f in (f0, f1):
            scene.frame_set(f)
            bones = {k: sum((arm.matrix_world @ next(pb for pb in arm.pose.bones if pb.name.split(':')[-1] == k).head for arm in arms),
                            Vector()) / len(arms) for k in ('Hips', 'Head')}
            poses.append(bones)
        pose = min(poses, key=lambda b: b['Head'].z)
        along = pose['Head'] - pose['Hips']
        along.z = 0
        bpy.ops.mesh.primitive_cube_add(size=1, location=(pose['Hips'].x, pose['Hips'].y, float(bed) / 2))
        o = bpy.context.object
        o.rotation_euler = (0, 0, along.to_track_quat('X', 'Z').to_euler().z)
        o.scale = (1.75, 0.8 if len(arms) == 1 else 1.4, float(bed))
        wood = bpy.data.materials.new('bed')
        wood.diffuse_color = (0.55, 0.5, 0.42, 1)
        o.data.materials.append(wood)
    cam_data = bpy.data.cameras.new('cam')
    cam_data.type = 'ORTHO'
    cam_data.ortho_scale = max(size.x, size.y, size.z) * 1.15 + 0.35
    cam = bpy.data.objects.new('cam', cam_data)
    scene.collection.objects.link(cam)
    d = Vector((-0.75 if side else 0.75, -1.0, 0.3)).normalized() * 15
    cam.location = centre + d
    cam.rotation_euler = (-d).to_track_quat('-Z', 'Y').to_euler()
    scene.camera = cam
    r = scene.render
    r.engine = 'BLENDER_WORKBENCH'
    r.resolution_x = r.resolution_y = 400
    r.image_settings.file_format = 'PNG'
    scene.display.shading.light = 'STUDIO'
    scene.display.shading.color_type = 'MATERIAL'
    scene.display.shading.show_shadows = True
    for k in range(6):
        scene.frame_set(round(f0 + (f1 - f0) * k / 5))
        for o, pb, m in dummies:
            o.matrix_world = pb.id_data.matrix_world @ pb.matrix @ m
        r.filepath = str(out / f'{name}_{k}.png')
        bpy.ops.render.render(write_still=True)
    print('SHEET_RENDER', name, flush=True)
