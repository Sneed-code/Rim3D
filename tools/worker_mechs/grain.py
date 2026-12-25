"""The game's shared close-up grain in Blender previews (docs/design/micro-surfaces.md): what tools/micro_surfaces.py --png wrote,
laid on a material from three sides at its real size, over the model's own pictures. Metal takes the machined grain where smooth and
the cast one where rough, everything else the paint's. For looking only: the game puts it on by itself.
"""
import json
import os
import bpy
import numpy as np

KINDS = {"painted": .16, "machined": .20, "cast": .17}


def sheets(folder):
    """One picture a grain: red the height, green gloss, blue tone. The scans hold slopes, a preview needs the height they came from."""
    out = {}
    note = f"{folder}/height.json"
    if os.path.exists(note):
        return {k: (f"{folder}/h_{k}.png", v) for k, v in json.load(open(note)).items()}
    from PIL import Image
    span = {}
    for k, metres in KINDS.items():
        a = np.asarray(Image.open(f"{folder}/micro_{k}.png")).astype(np.float32) / 255
        n = a.shape[0]
        gx, gy = -(a[..., 0] * 2 - 1), (a[..., 1] * 2 - 1)
        fx, fy = np.fft.fftfreq(n)[None, :] * 2j * np.pi, np.fft.fftfreq(n)[:, None] * 2j * np.pi
        d = (fx * fx + fy * fy).real
        d[0, 0] = 1
        h = np.fft.ifft2((np.conj(fx) * np.fft.fft2(gx) + np.conj(fy) * np.fft.fft2(gy)) / -d).real
        lo, hi = np.percentile(h, (.2, 99.8))
        span[k] = float((hi - lo) * metres / n)
        Image.fromarray(np.uint8(np.clip(np.dstack([(h - lo) / (hi - lo), a[..., 2], a[..., 3]]), 0, 1) * 255)).save(f"{folder}/h_{k}.png")
        out[k] = (f"{folder}/h_{k}.png", span[k])
    json.dump(span, open(note, "w"))
    return out


def lay(m, folder, amount=1.0):
    """The grain over material m, between its pictures and its shader."""
    nt = m.node_tree
    b = next((n for n in nt.nodes if n.type == "BSDF_PRINCIPLED"), None)
    if not b or m.get("grain"):
        return
    m["grain"] = 1
    ln, new = nt.links.new, nt.nodes.new

    def source(name):
        i = b.inputs[name]
        if i.is_linked:
            return i.links[0].from_socket
        v = new("ShaderNodeRGB" if name == "Base Color" else "ShaderNodeValue")
        v.outputs[0].default_value = i.default_value
        return v.outputs[0]

    def math(op, x, y, clamp=False):
        n = new("ShaderNodeMath")
        n.operation, n.use_clamp = op, clamp
        for s, v in zip(n.inputs, (x, y)):
            ln(v, s) if hasattr(v, "node") else setattr(s, "default_value", v)
        return n.outputs[0]

    def mix(f, x, y):
        n = new("ShaderNodeMix")
        n.data_type = "RGBA"
        ln(f, n.inputs["Factor"])
        ln(x, n.inputs["A"])
        ln(y, n.inputs["B"])
        return n.outputs["Result"]
    base, rough, metal = source("Base Color"), source("Roughness"), source("Metallic")
    pos = new("ShaderNodeNewGeometry").outputs["Position"]
    got, wide, dist = {}, {}, {}
    for k, (path, span) in sheets(folder).items():
        for into, far in ((got, 1.0), (wide, 4.3)):
            mp = new("ShaderNodeMapping")
            mp.inputs["Scale"].default_value = (1 / KINDS[k] / far,) * 3
            mp.inputs["Location"].default_value = (.37 * (far > 1),) * 3
            t = new("ShaderNodeTexImage")
            t.image = bpy.data.images.load(path, check_existing=True)
            t.image.colorspace_settings.name = "Non-Color"
            t.projection, t.projection_blend = "BOX", .15
            ln(pos, mp.inputs[0])
            ln(mp.outputs[0], t.inputs[0])
            into[k] = t.outputs[0]
        dist[k] = span
    ramp = lambda v, a, c: math("MULTIPLY", math("SUBTRACT", v, a), 1 / (c - a), True)
    isrough, ismetal = ramp(rough, .26, .46), ramp(metal, .35, .65)
    one = lambda d: mix(ismetal, d["painted"], mix(isrough, d["machined"], d["cast"]))
    f, w = new("ShaderNodeSeparateColor"), new("ShaderNodeSeparateColor")
    ln(one(got), f.inputs[0])
    ln(one(wide), w.inputs[0])
    tone = math("ADD", math("MULTIPLY", math("SUBTRACT", f.outputs[2], .5), 1.1 * amount), math("MULTIPLY", math("SUBTRACT", w.outputs[2], .5), .9 * amount))
    gloss = math("ADD", math("MULTIPLY", math("SUBTRACT", f.outputs[1], .5), .45 * amount), math("MULTIPLY", math("SUBTRACT", w.outputs[1], .5), .45 * amount))
    s = new("ShaderNodeVectorMath")
    s.operation = "SCALE"
    ln(base, s.inputs[0])
    ln(math("ADD", tone, 1.0), s.inputs["Scale"])
    ln(s.outputs[0], b.inputs["Base Color"])
    ln(math("ADD", rough, gloss, True), b.inputs["Roughness"])
    bump = new("ShaderNodeBump")
    bump.inputs["Strength"].default_value = amount
    bump.inputs["Distance"].default_value = sum(dist.values()) / len(dist)
    ln(f.outputs[0], bump.inputs["Height"])
    if b.inputs["Normal"].is_linked:
        ln(b.inputs["Normal"].links[0].from_socket, bump.inputs["Normal"])
    ln(bump.outputs[0], b.inputs["Normal"])
