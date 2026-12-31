"""Finds the leg chains of the hive insects' models: the bones of each leg from hip to foot, and where the foot's tip is
from its last bone (docs/design/insect-motion.md). Run in Blender: blender -b -P tools/insects/legs.py -- <out.json> <glb>...
The result goes into `rig.legs` of the model's entry in assets/animal_art.json."""
import json
import os
import re
import sys

import bpy
import mathutils

LEG = {
    "Chitinid_Ravager": (["Coxa", "Femur", "Tibia", "Tarsus"], ["F", "B"]),
    "Chitinid_Warrior": (["Coxa", "Femur", "Tibia", "Tarsus"], ["F", "M", "B"]),
    "Chitinid_Razorwing": (["Coxa", "Femur", "Tibia", "Tarsus"], ["M", "H"]),
}


def find(bones, part, pair, side):
    for name in bones:
        if part in name and re.search(rf"(^|_){pair}_?{side}(_|$)", name.replace(part, "_")):
            return name
    return None


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    out = {}
    for path in args[1:]:
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=path)
        model = os.path.basename(path)[:-4]
        arm = next(o for o in bpy.data.objects if o.type == "ARMATURE")
        for m in bpy.data.objects:
            if m.type == "MESH" and m.find_armature():
                m.data.update()
        arm.data.pose_position = "REST"
        bpy.context.view_layer.update()
        names = [b.name for b in arm.data.bones]
        # The lowest point of the skin each bone carries.
        low = {}
        for m in bpy.data.objects:
            if m.type != "MESH" or not m.find_armature():
                continue
            groups = {g.index: g.name for g in m.vertex_groups}
            for v in m.data.vertices:
                best = max(v.groups, key=lambda g: g.weight, default=None)
                if best is None:
                    continue
                p = m.matrix_world @ v.co
                n = groups[best.group]
                if n not in low or p.z < low[n].z:
                    low[n] = p
        chains = []
        if model == "Chitinid_Tunnelwyrm":
            count = sum(1 for n in names if re.fullmatch(r"Leg\d+L", n))
            sets = [[f"Leg{i:02d}{s}", f"Leg{i:02d}{s}_Tip"] for i in range(1, count + 2) for s in "LR"]
            sets = [c for c in sets if all(b in names for b in c)]
        elif model in LEG:
            parts, pairs = LEG[model]
            sets = [[find(names, part, pair, side) for part in parts] for pair in pairs for side in "LR"]
        else:
            continue
        for bones in sets:
            if None in bones:
                print("MISSING", model, bones, names)
                continue
            head = arm.matrix_world @ arm.data.bones[bones[-1]].head_local
            hip = arm.matrix_world @ arm.data.bones[bones[0]].head_local
            tip = low.get(bones[-1], arm.matrix_world @ arm.data.bones[bones[-1]].tail_local)
            away = mathutils.Vector((head.x - hip.x, head.y - hip.y))
            away.normalize()
            flat = mathutils.Vector((tip.x - head.x, tip.y - head.y))
            chains.append({"bones": bones, "tip": [round(flat.dot(away), 4), round(tip.z - head.z, 4)],
                           "foot": [round(tip.x, 3), round(tip.y, 3), round(tip.z, 3)], "hip": [round(c, 3) for c in hip]})
        out[model] = chains
        print("LEGS", model, len(chains), chains[:3])
    json.dump(out, open(args[0], "w"), indent=1)


main()
