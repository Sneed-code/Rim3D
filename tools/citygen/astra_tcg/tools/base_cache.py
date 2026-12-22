# Run once in Blender. Only intact hierarchies enter the linked library.
import bpy, glob, os, sys
from mathutils import Matrix

bpy.ops.wm.read_factory_settings(use_empty=True)
D = bpy.data
glbs = [
    "reference/kit_UR/UR_" + name + ".glb"
    for name in "Paver Inlet Channel Kerb LampPost Arm Lamp Palm Pit Trunk Counter Fly Tent Lantern Pots Crates Shade Blade Laundry Pipe Banner AC Shop Entry Curtain Render Ashlar Pillar Balcony Rail Spire Stripped Office Crown Fin Weed LampPost Bollard Grille Fascia Deck".split()
] + sorted(glob.glob("reference/kit_SR/srkit/SR_*.glb"))
for f in dict.fromkeys(glbs):
    if not os.path.isfile(f):
        continue
    bpy.ops.import_scene.gltf(filepath=os.path.abspath(f), import_pack_images=False, merge_vertices=False)
    objects = list(bpy.context.selected_objects)
    roots = [o for o in objects if not o.parent and "__" not in o.name and o.name.startswith(("UR_", "SR_"))]
    keep = set()
    for root in roots:
        name = root.name
        members = [
            o
            for o in [root] + list(root.children_recursive)
            if o.type == "MESH" and "__C0" not in o.name and not o.hide_render
        ]
        if not members:
            continue
        if root.type != "MESH":
            root.name = "Discard" + name
        for o in objects:
            o.select_set(o in members)
        ob = members[0]
        bpy.context.view_layer.objects.active = ob
        if len(members) > 1:
            bpy.ops.object.join()
        mat = ob.matrix_world.copy()
        ob.parent = None
        ob.data.transform(mat)
        ob.matrix_world = Matrix.Identity(4)
        ob.name = name
        ob.data.name = name
        keep.add(ob)
        print("CACHE", name, len(ob.data.polygons), list(round(x, 2) for x in ob.dimensions), flush=True)
    for o in list(bpy.context.scene.objects):
        if o not in keep and not o.get("accepted"):
            D.objects.remove(o, do_unlink=True)
        elif o in keep:
            o["accepted"] = True
    bpy.ops.outliner.orphans_purge(do_recursive=True)
for im in D.images:
    if im.filepath:
        im.filepath = os.path.abspath(bpy.path.abspath(im.filepath))
print("TOTAL", len(D.objects), len(D.materials), len(D.images))
bpy.ops.wm.save_as_mainfile(filepath=os.path.abspath("build/library.blend"), relative_remap=True)
