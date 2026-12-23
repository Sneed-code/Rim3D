"""The close-up sheets of make_micro.py on painted models, for preview pictures: what M_SuitPlate does in the game (SuitArtCommandlet.cpp, "SuitNear").

    import close_up; close_up.over(bpy.data.objects, "<sheets>")        after importing a suit or weapon GLB
"""
import bpy
import numpy as np

REPEAT = {"Weave": .20, "Cast": .16, "Paint": .32}                                      # metres a repeat


def metres(obs):
    """How many metres of surface one turn of the texture covers, on average."""
    area = sheet = 0.0
    for o in obs:
        me = o.data
        me.calc_loop_triangles()
        n = len(me.loop_triangles)
        t, v = np.zeros(n * 3, np.int32), np.zeros(n * 3, np.int32)
        me.loop_triangles.foreach_get("loops", t)
        me.loop_triangles.foreach_get("vertices", v)
        co, uv = np.zeros(len(me.vertices) * 3), np.zeros(len(me.loops) * 2)
        me.vertices.foreach_get("co", co)
        me.uv_layers[0].data.foreach_get("uv", uv)
        p, q = co.reshape(-1, 3)[v].reshape(-1, 3, 3) * np.array(o.matrix_world.to_scale()), uv.reshape(-1, 2)[t].reshape(-1, 3, 2)
        area += np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1).sum()
        a, b = q[:, 1] - q[:, 0], q[:, 2] - q[:, 0]
        sheet += np.abs(a[:, 0] * b[:, 1] - a[:, 1] * b[:, 0]).sum()
    return (area / max(sheet, 1e-9)) ** .5


def over(obs, tex):
    by = {}
    for o in obs:
        if o.type == "MESH" and o.data.materials and o.data.uv_layers:
            by.setdefault(o.data.materials[0], []).append(o)
    for m, os_ in by.items():
        t = m.node_tree
        b = next((n for n in t.nodes if n.type == "BSDF_PRINCIPLED"), None)
        if not b or not b.inputs["Base Color"].is_linked or not b.inputs["Normal"].is_linked:
            continue
        new, link, per = t.nodes.new, t.links.new, metres(os_)

        def mth(op, a, c=0.0, d=None, cl=False):
            n = new("ShaderNodeMath")
            n.operation, n.use_clamp = op, cl
            for i, v in enumerate((a, c, d)):
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                elif v is not None:
                    link(v, n.inputs[i])
            return n.outputs[0]

        def step(a, lo, hi):
            return mth("MULTIPLY_ADD", a, 1 / (hi - lo), -lo / (hi - lo), True)
        col, rough, metal = (b.inputs[k].links[0].from_socket for k in ("Base Color", "Roughness", "Metallic"))
        uv, rgb = new("ShaderNodeTexCoord"), new("ShaderNodeSeparateColor")
        link(col, rgb.inputs[0])
        r, g = rgb.outputs[0], rgb.outputs[1]
        dull = step(rough, .64, .76)
        red = step(mth("SUBTRACT", r, mth("MULTIPLY", g, 3.0)), .005, .03)
        braid = mth("MULTIPLY", step(metal, .15, .22), mth("SUBTRACT", 1.0, step(metal, .5, .6)))
        cloth = mth("MULTIPLY", dull, mth("MAXIMUM", red, braid))
        bare = mth("MULTIPLY", step(metal, .4, .6), mth("SUBTRACT", 1.0, cloth))
        share = {"Weave": cloth, "Cast": mth("MULTIPLY", bare, .55), "Paint": mth("SUBTRACT", mth("SUBTRACT", 1.0, cloth), bare, None, True)}
        vec, dr, dt = None, None, None
        for k, w in share.items():
            im, mp, s = new("ShaderNodeTexImage"), new("ShaderNodeMapping"), new("ShaderNodeSeparateColor")
            im.image = bpy.data.images.load(f"{tex}/IS_Micro_{k}.png", check_existing=True)
            im.image.colorspace_settings.name, im.image.alpha_mode = "Non-Color", "CHANNEL_PACKED"
            mp.inputs["Scale"].default_value = (per / REPEAT[k],) * 3
            link(uv.outputs["UV"], mp.inputs[0])
            link(mp.outputs[0], im.inputs[0])
            link(im.outputs[0], s.inputs[0])
            half = [mth("MULTIPLY", mth("SUBTRACT", c, .5), w) for c in (s.outputs[0], s.outputs[1], s.outputs[2], im.outputs[1])]
            vec = half[:2] if vec is None else [mth("ADD", a, c) for a, c in zip(vec, half)]
            dr, dt = (half[2], half[3]) if dr is None else (mth("ADD", dr, half[2]), mth("ADD", dt, half[3]))
        cx = new("ShaderNodeCombineXYZ")
        link(vec[0], cx.inputs[0])
        link(vec[1], cx.inputs[1])
        nm = b.inputs["Normal"].links[0].from_node
        src, add = nm.inputs["Color"].links[0].from_socket, new("ShaderNodeVectorMath")
        link(src, add.inputs[0])
        link(cx.outputs[0], add.inputs[1])
        link(add.outputs[0], nm.inputs["Color"])
        link(mth("MULTIPLY_ADD", dr, 2.0, rough, True), b.inputs["Roughness"])
        k = new("ShaderNodeVectorMath")
        k.operation = "SCALE"
        link(col, k.inputs[0])
        link(mth("MULTIPLY_ADD", dt, 2.0, 1.0), k.inputs["Scale"])
        link(k.outputs[0], b.inputs["Base Color"])
        link(mth("MULTIPLY", cloth, .3), b.inputs["Sheen Weight"])
        b.inputs["Sheen Roughness"].default_value = .35
        b.inputs["Sheen Tint"].default_value = (1.0, .45, .40, 1)
