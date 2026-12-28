"""The street set drawn by Astra (project files ro6qp7: street/ and furniture_slim/): lamps, traffic lights, signs, barriers, benches, bins
and the like, taken into the district kit as RD_ pieces. They keep their own pictures, laid by their UVs (picture_mat).

    python3 street_set.py --from ro6qp7 --pictures BORROWED/textures      writes their pictures, smaller, under the kit's names

export_kit.py takes the models from RIM3D_STREET (the ro6qp7 folder); without it the kit simply has no RD_ pieces to export, and keeps
their rows. Two pieces come in two states, for the two ways over a crossing: RD_SignalMast_G / _R and RD_SignalPost_G / _R."""
import argparse
import glob
import math
import os
import sys

FOLDER = os.environ.get("RIM3D_STREET", "")

# Theirs to ours. The same surfaces come twice over there, once for each half of the set: here once.
SLOTS = {"RD_S_Zinc": "RD_ZINC", "RD_F_Zinc": "RD_ZINC", "RD_S_Coat": "RD_COAT", "RD_F_Coat": "RD_COAT", "RD_S_Poly": "RD_POLY", "RD_F_Polymer": "RD_POLY",
         "RD_S_Timber": "RD_TIMBER", "RD_F_Timber": "RD_TIMBER", "RD_S_Cast": "RD_CAST", "RD_F_Cast": "RD_CASTF", "RD_F_Stone": "RD_STONE",
         "RD_S_Print": "RD_PRINTS", "RD_F_Print": "RD_PRINTF", "RD_F_Print2": "RD_PRINTF2", "RD_S_Glass": "VN_LENS", "RD_F_Glass": "VN_ROOFGLASS",
         "RD_S_LampWarm": "RD_LAMPWARM", "RD_S_LampCool": "RD_LAMPCOOL", "RD_S_LampSodium": "RD_LAMPSODIUM", "RD_S_LampAmberSmall": "RD_LAMPAMBER",
         "RD_S_SignalRed": "RD_RED", "RD_S_SignalAmber": "RD_AMBER", "RD_S_SignalGreen": "RD_GREEN",
         "RD_F_AdPanel": "RD_ADVERT", "RD_F_BoardLED": "RD_BOARD", "RD_F_ScreenLED2": "RD_SCREEN"}

# slot: (colours, orm, normal, glow, how bright, cut out by the picture's alpha)
S, F = "street/pictures/T_RD_S_", "furniture_slim/pictures/T_RD_F_"
LAMP = (S + "SignalGreen_ORM", S + "SignalGreen_Normal")
PICTURES = {
    "RD_ZINC": (S + "Zinc_BaseColor", S + "Zinc_ORM", S + "Zinc_Normal", None, 0, False),
    "RD_COAT": (S + "Coat_BaseColor_v2", S + "Coat_ORM", S + "Coat_Normal", None, 0, False),
    "RD_POLY": (S + "Poly_BaseColor_v2", S + "Poly_ORM", S + "Poly_Normal", None, 0, False),
    "RD_TIMBER": (S + "Timber_BaseColor", S + "Timber_ORM", S + "Timber_Normal", None, 0, False),
    "RD_CAST": (S + "Cast_BaseColor_v2", S + "Cast_ORM", S + "Cast_Normal", None, 0, False),
    "RD_CASTF": (F + "Cast_BaseColor", F + "Cast_ORM", F + "Cast_Normal", None, 0, False),
    "RD_STONE": (F + "Stone_BaseColor", F + "Stone_ORM", F + "Stone_Normal", None, 0, False),
    "RD_PRINTS": (S + "Print_BaseColor", S + "Print_ORM", S + "Print_Normal", None, 0, True),
    "RD_PRINTF": (F + "Print_BaseColor", F + "Print2_ORM", F + "Print2_Normal", None, 0, True),
    "RD_PRINTF2": (F + "Print2_BaseColor", F + "Print2_ORM", F + "Print2_Normal", None, 0, True),
    "RD_LAMPWARM": (S + "LampWarm_BaseColor", *LAMP, S + "LampWarm_Emissive", 7.0, False),
    "RD_LAMPCOOL": (S + "LampWarm_BaseColor", *LAMP, S + "LampCool_Emissive", 5.0, False),
    "RD_LAMPSODIUM": (S + "LampSodium_BaseColor", *LAMP, S + "LampSodium_Emissive", 7.0, False),
    "RD_LAMPAMBER": (S + "LampAmberSmall_BaseColor", *LAMP, S + "LampAmberSmall_Emissive", 4.0, False),
    "RD_RED": (S + "SignalRed_BaseColor", *LAMP, S + "SignalRed_Emissive", 5.0, False),
    "RD_GREEN": (S + "SignalGreen_BaseColor", *LAMP, S + "SignalGreen_Emissive", 5.0, False),
    "RD_REDOFF": (S + "SignalRed_BaseColor", *LAMP, None, 0, False),
    "RD_AMBEROFF": (S + "SignalAmber_BaseColor", *LAMP, None, 0, False),
    "RD_GREENOFF": (S + "SignalGreen_BaseColor", *LAMP, None, 0, False),
    "RD_ADVERT": (F + "AdPanel_BaseColor", F + "Print2_ORM", F + "Print2_Normal", F + "AdPanel_Emissive", 1.6, False),
    "RD_BOARD": (F + "BoardLED_BaseColor", F + "BoardLED_ORM", F + "BoardLED_Normal", F + "BoardLED_BaseColor", 2.4, False),
    "RD_SCREEN": (F + "Screen2_BaseColor", F + "BoardLED_ORM", F + "BoardLED_Normal", F + "Screen2_Emissive", 1.6, False),
}
GREAT = {S + "Print_BaseColor"}  # signs are read from close by: this one keeps its size
BOOM_UP = 86.0
STATES = {"TrafficSignal_Mast": "RD_SignalMast", "TrafficSignal_Post": "RD_SignalPost"}


def ours(theirs):
    """The name of a picture in the kit."""
    cut = any(p[0] == theirs and p[5] for p in PICTURES.values())
    return "RD_" + os.path.basename(theirs)[len("T_RD_"):] + (".png" if cut else ".jpg")


def build_materials(picture_mat):
    for slot, (diff, orm, nor, glow, power, cut) in PICTURES.items():
        picture_mat(slot, ours(diff), ours(orm), ours(nor), True, ours(glow) if glow else None, power or 1.0, cut=cut)


class Street:
    """One of their models as one object of the kit."""
    def __init__(self, path, state=None):
        self.path, self.state = path, state

    def lit(self, node, slot):
        """Which lamps of a traffic light burn."""
        if self.state is None:
            return slot
        go = self.state == "G"
        name = node.split(".")[0]
        if name.startswith("Wait"):
            return "RD_LAMPAMBER"
        if name.startswith(("Amber", "Green", "Red", "StopMan", "WalkMan")):
            colour = "AMBER" if name.startswith("Amber") else "GREEN" if name.startswith(("Green", "WalkMan")) else "RED"
            on = go if name.startswith(("Green", "StopMan")) else not go if name.startswith(("Red", "WalkMan")) else False
            return "RD_" + colour + ("" if on else "OFF")
        return slot

    def build(self, name):
        import bmesh
        import bpy
        import mathutils
        sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "../.."))
        import check_doubles
        before = set(bpy.data.objects)
        bpy.ops.import_scene.gltf(filepath=self.path)
        new = [o for o in bpy.data.objects if o not in before]
        for o in new:
            if o.name.split(".")[0] == "Boom":  # up: what stands at a yard's gate lets everybody through
                o.rotation_mode = "XYZ"
                o.matrix_basis = o.matrix_basis @ mathutils.Matrix.Rotation(math.radians(BOOM_UP), 4, "X")
        bpy.context.view_layer.update()
        meshes = [o for o in new if o.type == "MESH"]
        slots, verts, faces, uvs, colours, index, smooth = [], [], [], [], [], [], []
        for o in meshes:
            me, at = o.data, o.matrix_world
            flip = at.determinant() < 0
            base = len(verts)
            verts += [tuple(at @ v.co) for v in me.vertices]
            uv = me.uv_layers.active
            paint = me.color_attributes[0] if len(me.color_attributes) else None
            for p in me.polygons:
                slot = SLOTS[me.materials[p.material_index].name.split(".")[0]]
                slot = self.lit(o.name, slot)
                if slot not in slots:
                    slots.append(slot)
                loops = list(p.loop_indices)
                if flip:
                    loops.reverse()
                faces.append([base + me.loops[k].vertex_index for k in loops])
                index.append(slots.index(slot))
                smooth.append(p.use_smooth)
                uvs += [tuple(uv.data[k].uv) if uv else (0.0, 0.0) for k in loops]
                if paint is None:
                    colours += [(1.0, 1.0, 1.0, 1.0)] * len(loops)
                else:
                    colours += [tuple(paint.data[me.loops[k].vertex_index if paint.domain == "POINT" else k].color) for k in loops]
        me = bpy.data.meshes.new(name)
        me.from_pydata(verts, [], faces)
        for s in slots:
            me.materials.append(bpy.data.materials.get(s) or bpy.data.materials.new(s))
        me.polygons.foreach_set("material_index", index)
        me.polygons.foreach_set("use_smooth", smooth)
        layer = me.uv_layers.new(name="UVMap")
        layer.data.foreach_set("uv", [c for q in uvs for c in q])
        col = me.color_attributes.new("Col", "FLOAT_COLOR", "CORNER")
        col.data.foreach_set("color", [c for q in colours for c in (*q[:3], 1.0)])
        for o in new:
            bpy.data.objects.remove(o)
        for m in list(bpy.data.materials):
            if m.name.startswith(("RD_S_", "RD_F_")):
                bpy.data.materials.remove(m)
        me.update()
        bm = bmesh.new()
        bm.from_mesh(me)
        check_doubles.apart(bm)
        bm.to_mesh(me)
        bm.free()
        return bpy.data.objects.new(name, me)


def pieces():
    out = {}
    for path in sorted(glob.glob(os.path.join(FOLDER, "street/pieces/*.glb")) + glob.glob(os.path.join(FOLDER, "furniture_slim/pieces/*.glb"))) if FOLDER else []:
        name = os.path.splitext(os.path.basename(path))[0]
        if name in STATES:
            out.update({STATES[name] + "_" + s: lambda path=path, s=s: Street(path, s) for s in "GR"})
        else:
            out["RD_" + name] = lambda path=path: Street(path)
    return out


def main():
    from PIL import Image
    Image.MAX_IMAGE_PIXELS = None
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--from", dest="source", required=True)
    ap.add_argument("--pictures", required=True)
    a = ap.parse_args()
    for f in sorted({p for row in PICTURES.values() for p in row[:4] if p}):
        picture = Image.open(os.path.join(a.source, f + ".png"))
        if max(picture.size) > 2048 and f not in GREAT:
            picture = picture.resize((2048, 2048), Image.LANCZOS)
        to = os.path.join(a.pictures, ours(f))
        if to.endswith(".png"):
            picture.save(to)
        else:
            picture.convert("RGB").save(to, quality=92, subsampling=0)
    print("pictures written to", a.pictures)


if __name__ == "__main__":
    main()
