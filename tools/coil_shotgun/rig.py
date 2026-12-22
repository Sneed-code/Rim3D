"""Rig, clips and export: blender -b --python rig.py
painted.blend -> rigged.blend, Gun_CoilShotgun.glb, manifest.json. One rigid bone per moving part."""
import bpy, sys, os, json
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import motion
from math import radians
from mathutils import Matrix
W = os.environ.get('COIL_WORK', os.path.expanduser('~/work/')); NAME = 'Gun_CoilShotgun'
PIVOT = {'Root': (0, 0, 0), 'Body': (0, 0, 0), 'Bolt': (173, 0, 132), 'Extractor': (141, -26, 125), 'BoltRelease': (56, 36, 98), 'ChargingHandle': (119, 35, 135), 'MagRelease': (91, 0, 60), 'Safety': (4, 0, 71), 'Trigger': (48, 0, 48),
         'JawTop': (300, 0, 160), 'JawBottom': (300, 0, 104), 'Coil1': (293, 0, 132), 'Coil2': (338, 0, 132), 'Coil3': (383, 0, 132), 'Cell': (140, 0, 34), 'Radiator': (-36, 0, 186)}
PARENT = {'Extractor': 'Bolt', 'Body': 'Root', 'Root': None}
# hand and effect points, on the bone they ride
POINTS = {'G_Main': ('Body', (0, 0, 0)), 'G_TriggerFinger': ('Trigger', (48, -4, 26)), 'G_Off': ('Body', (330, 0, 52)), 'G_OffHip': ('Body', (330, 0, 52)), 'G_CellGrab': ('Cell', (156, 0, -62)), 'G_CellWell': ('Body', (150, 0, -30)), 'G_CellLatch': ('MagRelease', (80, 0, 24)),
          'G_ChargingHandle': ('ChargingHandle', (117, 58, 143)), 'S_Muzzle': ('Body', (0, 0, 132)), 'S_Sight': ('Body', (-210, 0, 214.5)), 'S_Stock': ('Body', (-378, 0, 72)), 'S_Heat': ('Radiator', (-36, 0, 198)), 'S_CellGlow': ('Cell', (147, 0, -10)), 'S_Charge': ('Body', (430, 0, 132))}


def merge():
    "one skinned mesh; glow split into four slots so each stage can light in turn"
    new, old = bpy.data.objects['New'], bpy.data.objects['Base']; me = new.data; gi = me.materials.find(NAME+'_Glow'); gm = me.materials[gi]; slot = {}
    for b in ('Charge1', 'Charge2', 'Charge3', 'CellGlow'):
        m = gm.copy(); m.name = f"{NAME}_{'GlowCell' if b == 'CellGlow' else 'Glow'+b[-1]}"; me.materials.append(m); slot[new.vertex_groups[b].index] = len(me.materials)-1
    vb = np.array([v.groups[0].group for v in me.vertices]); mi = np.empty(len(me.polygons), int); me.polygons.foreach_get('material_index', mi)
    st = np.empty(len(me.polygons), int); me.polygons.foreach_get('loop_start', st); lv = np.empty(len(me.loops), int); me.loops.foreach_get('vertex_index', lv); fb = vb[lv[st]]
    for g, s in slot.items(): mi[(mi == gi) & (fb == g)] = s
    assert not (mi == gi).any(); me.materials[gi] = me.materials[0]; me.polygons.foreach_set('material_index', mi.tolist())
    # the light sits still in Body or in the cell; it has no motion of its own
    for g in new.vertex_groups:
        if g.name.startswith('Charge') and g.name[-1].isdigit(): g.name = '_'+g.name
    body, cell = new.vertex_groups['Body'], new.vertex_groups['Cell']
    for g in list(new.vertex_groups):
        if g.name[0] == '_' or g.name == 'CellGlow':
            ix = np.flatnonzero(vb == g.index).tolist(); (cell if g.name == 'CellGlow' else body).add(ix, 1, 'REPLACE')
    for n in ('_Charge1', '_Charge2', '_Charge3', 'CellGlow'): new.vertex_groups.remove(new.vertex_groups[n])
    for o in (new, old):
        o.data.uv_layers[0].name = 'UVMap'
        while len(o.data.uv_layers) > 1: o.data.uv_layers.remove(o.data.uv_layers[-1])
        o.select_set(True)
    bpy.context.view_layer.objects.active = new; bpy.ops.object.join(); new.name = NAME; me.name = NAME
    used = {v.groups[0].group for v in me.vertices}; assert all(len(v.groups) == 1 for v in me.vertices)
    for g in [g for g in new.vertex_groups if g.index not in used]: new.vertex_groups.remove(g)
    return new


def rig(o):
    a = bpy.data.armatures.new(NAME+'_Rig'); r = bpy.data.objects.new(NAME+'_Rig', a); bpy.context.scene.collection.objects.link(r)
    bpy.ops.object.select_all(action='DESELECT'); bpy.context.view_layer.objects.active = r; r.select_set(True); bpy.ops.object.mode_set(mode='EDIT')
    for b, p in PIVOT.items():
        e = a.edit_bones.new(b); e.head = [v*.001 for v in p]; e.tail = [p[0]*.001, p[1]*.001+.03, p[2]*.001]; e.roll = 0
    for b in PIVOT:
        q = PARENT.get(b, 'Body')
        if q: a.edit_bones[b].parent = a.edit_bones[q]
    bpy.ops.object.mode_set(mode='OBJECT')
    miss = {g.name for g in o.vertex_groups}-set(PIVOT); assert not miss, miss
    o.parent = r; m = o.modifiers.new('rig', 'ARMATURE'); m.object = r
    co = np.array([v.co.x for v in o.data.vertices]); POINTS['S_Muzzle'] = ('Body', (round(float(co.max())*1000), 0, 132))
    for n, (b, p) in POINTS.items():
        e = bpy.data.objects.new(n, None); e.empty_display_size = .01; bpy.context.scene.collection.objects.link(e); e.parent = r; e.parent_type = 'BONE'; e.parent_bone = b
        bpy.context.view_layer.update(); e.matrix_world = Matrix.Translation([v*.001 for v in p])
    return r


def pose(r, clip, f):
    for b in r.pose.bones:
        k = clip.get(b.name); v, t = motion.ease(k, f) if k else ((0, 0, 0), 0)
        b.rotation_mode = 'QUATERNION'; b.location = [q*.001 for q in v]; b.rotation_quaternion = Matrix.Rotation(radians(t), 4, 'Y').to_quaternion()


def bake(r):
    r.animation_data_create(); info = {}
    for n, c in motion.clips().items():
        a = bpy.data.actions.new(n); a.use_fake_user = True; r.animation_data.action = a; N = motion.length(c); moved = [b for b in r.pose.bones if b.name in c]
        for f in range(N+1):
            pose(r, c, f)
            for b in moved: b.keyframe_insert('location', frame=f); b.keyframe_insert('rotation_quaternion', frame=f)
        t = r.animation_data.nla_tracks.new(); t.name = n; t.strips.new(n, 0, a); t.mute = True; r.animation_data.action = None
        info[n] = {'frames': N, 'seconds': round(N/30, 3), 'loop': n in ('ChargeHold', 'Overcharge'), 'glow': {g: [[k[0], round(k[1], 3)] for k in v] for g, v in c.items() if g.startswith('Glow')}}
    pose(r, {}, 0); return info


if __name__ == '__main__':
    bpy.ops.wm.open_mainfile(filepath=W+'painted.blend'); bpy.context.scene.render.fps = 30
    o = merge(); r = rig(o); info = bake(r); bpy.ops.wm.save_as_mainfile(filepath=W+'rigged.blend')
    bpy.ops.object.select_all(action='SELECT'); out = W+NAME+'/'+NAME+'.glb'
    bpy.ops.export_scene.gltf(filepath=out, use_selection=True, export_yup=True, export_animation_mode='NLA_TRACKS', export_image_format='JPEG', export_jpeg_quality=92, export_force_sampling=True, export_optimize_animation_size=True, export_apply=False)
    tri = sum(len(p.vertices)-2 for p in o.data.polygons)
    json.dump({'name': NAME, 'variantOf': 'Gun_ChainShotgun (Astra)', 'triangles': tri, 'fps': 30, 'materials': [m.name for m in o.data.materials], 'bones': list(PIVOT), 'points_mm': {k: [v[0], list(v[1])] for k, v in POINTS.items()}, 'clips': info}, open(W+NAME+'/manifest.json', 'w'), indent=1)
    print('RIG ok', tri, os.path.getsize(out)//1048576, 'MB', list(info), POINTS['S_Muzzle'])
