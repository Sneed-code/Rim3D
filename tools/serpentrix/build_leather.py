"""Makes the Serpentrix's game-ready leather wings (docs/design/serpentrix.md): run in Blender, in the cloud.

    blender -b --python-exit-code 1 --python tools/serpentrix/build_leather.py -- <out folder>

Writes LeatherWings.fbx and LeatherWings_LOD1..3.fbx: both wings, spread, on a skeleton with the harpy wings' bone names, so the
same nineteen bones a side fly and fold them. The pictures are leather_paint.py's.
"""
import os
import sys

import bpy
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, os.path.join(HERE, "..", "harpy")]
import build_wings as B  # noqa: E402
import leather as L  # noqa: E402

LODS = (1.0, 0.5, 0.25, 0.10)
SLOTS = ("LeatherSkin", "LeatherArm", "LeatherClaw")


class Rest:
    """The leather wings in the shape build_wings.py asks for."""
    BONES, PARENT = L.BONES, L.PARENT

    @staticmethod
    def bones(_):
        return L.HEAD, L.FRAME


def mesh(rig, detail):
    m = L.wing({"detail": detail})
    n = len(m["p"])
    points = np.concatenate([(m["p"] + (B.APART, 0, 0)) * (k, 1, 1) * 100 for _, k in B.SIDES])
    quads = np.concatenate([m["quads"][:, ::k] + i * n for i, (_, k) in enumerate(B.SIDES)])
    uv = np.concatenate([m["uv"], m["uv"]]) * (1, -1) + (0, 1)      # the pictures are painted from the top down
    me = bpy.data.meshes.new("LeatherWings")
    me.from_pydata(points.tolist(), [], quads.tolist())
    me.polygons.foreach_set("use_smooth", np.ones(len(quads), bool))
    for name in SLOTS:
        me.materials.append(B.material(name))
    me.polygons.foreach_set("material_index", np.tile(m["part"][m["quads"][:, 0]].astype(int), 2))
    me.uv_layers.new(name="UVMap").data.foreach_set("uv", uv[quads.ravel()].astype("f4").ravel())
    o = bpy.data.objects.new("LeatherWingsMesh", me)
    bpy.context.scene.collection.objects.link(o)
    o.parent = rig
    o.modifiers.new("Armature", "ARMATURE").object = rig
    q = np.round(m["w"] * 128).astype(int)
    for i, (side, _) in enumerate(B.SIDES):
        for b, name in enumerate(L.BONES):
            g = o.vertex_groups.new(name=f"{name}_{side}")
            for level in np.unique(q[q[:, b] > 0, b]):
                g.add((np.nonzero(q[:, b] == level)[0] + i * n).tolist(), level / 128, "REPLACE")
    return o


def main(out):
    os.makedirs(out, exist_ok=True)
    B.W = Rest
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 0.01
    rig = B.skeleton()
    rig.name = rig.data.name = "LeatherWings"
    worst = max(float(np.abs(np.array(rig.data.bones[n].matrix_local) - m).max()) for n, m in B.frames("spread").items())
    assert worst < 0.01, ("the skeleton is not the wing's", worst)
    for i, detail in enumerate(LODS):
        o = mesh(rig, detail)
        B.export(os.path.join(out, "LeatherWings.fbx" if i == 0 else f"LeatherWings_LOD{i}.fbx"), [rig, o])
        print("leather LOD", i, len(o.data.vertices), "points", 2 * len(o.data.polygons), "triangles")
        bpy.data.objects.remove(o)


if __name__ == "__main__":
    main(sys.argv[sys.argv.index("--") + 1])
