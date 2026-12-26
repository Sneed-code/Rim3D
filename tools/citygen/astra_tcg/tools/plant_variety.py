# Exec'd in TC_G render.py after the scene is assembled: per-plant species colour + flowering variety on every
# foliage material (UR_Green atlas, far "Leaf cloud" canopies, palms). Seeded by each instance's Object Info Random,
# so every tree/vine/planter gets its own species tint and some flower in magenta, orange, yellow, white, purple, red.
def _pv_ramp(t, stops, inp):
    r = node(t, "ValToRGB"); r.color_ramp.interpolation = "CONSTANT"
    el = r.color_ramp.elements
    while len(el) < len(stops): el.new(0.5)
    for i, c in enumerate(stops):
        el[i].position = i / len(stops); el[i].color = (*c, 1)
    link(t, inp, r.inputs[0]); return r.outputs[0]
def _pm(t, op, a, b=0.0):
    n = node(t, "Math"); n.operation = op
    for i, v in enumerate((a, b)):
        if isinstance(v, (int, float)): n.inputs[i].default_value = v
        else: link(t, v, n.inputs[i])
    return n.outputs[0]
_PV_LEAF = [(0.10, 0.30, 0.07), (0.36, 0.58, 0.10), (0.30, 0.36, 0.12), (0.10, 0.34, 0.24), (0.46, 0.10, 0.15),
            (0.58, 0.52, 0.12), (0.18, 0.45, 0.09), (0.26, 0.27, 0.09), (0.05, 0.22, 0.12), (0.40, 0.48, 0.20)]
_PV_FLOWER = [(0.90, 0.05, 0.42), (0.98, 0.32, 0.03), (0.98, 0.80, 0.08), (0.95, 0.93, 0.88), (0.48, 0.18, 0.75),
              (0.85, 0.04, 0.04), (0.98, 0.50, 0.66), (0.95, 0.60, 0.10)]
_pv_n = 0
for material in list(D.materials):
    nm = material.name
    if not material.node_tree or not ("Green" in nm or "Leaf" in nm or "Fern" in nm or "Jade" in nm) or "Glass" in nm:
        continue
    if "Bark" in nm or "Straw" in nm:
        continue
    t = material.node_tree
    bs = next((b for b in t.nodes if b.type == "BSDF_PRINCIPLED"), None)
    if not bs:
        continue
    base_in = bs.inputs["Base Color"]
    if base_in.links:
        base = base_in.links[0].from_socket
    else:
        rgb = node(t, "RGB"); rgb.outputs[0].default_value = tuple(base_in.default_value); base = rgb.outputs[0]
    info = node(t, "ObjectInfo")
    _tc0 = node(t, "TexCoord"); _vo = node(t, "TexVoronoi"); value(_vo, "Scale", 0.33)
    link(t, _tc0.outputs["Object"], _vo.inputs["Vector"])
    _vs = node(t, "SeparateColor"); link(t, _vo.outputs["Color"], _vs.inputs[0])
    rnd = _pm(t, "FRACT", _pm(t, "ADD", _vs.outputs[0], info.outputs["Random"]))
    # greenness mask: G above max(R, B)
    sep = node(t, "SeparateColor"); link(t, base, sep.inputs[0])
    mx = _pm(t, "MAXIMUM", sep.outputs[0], sep.outputs[2])
    g = _pm(t, "SUBTRACT", sep.outputs[1], mx)
    gm = _pm(t, "MULTIPLY", g, 16.0); gm_node = gm.node; gm_node.use_clamp = True
    luma = node(t, "RGBToBW"); link(t, base, luma.inputs[0])
    lum2 = _pm(t, "MULTIPLY", luma.outputs[0], 2.8)
    tint = _pv_ramp(t, _PV_LEAF, rnd)
    leaf = node(t, "MixRGB"); leaf.blend_type = "MULTIPLY"; value(leaf, 0, 1.0)
    link(t, lum2, leaf.inputs[1]); link(t, tint, leaf.inputs[2])
    mixleaf = node(t, "MixRGB"); link(t, gm, mixleaf.inputs[0]); link(t, base, mixleaf.inputs[1]); link(t, leaf.outputs[0], mixleaf.inputs[2])
    # flowering: ~45% of plants, blooms in clumps (object-space noise), colour per plant
    r2 = _pm(t, "FRACT", _pm(t, "MULTIPLY", rnd, 7.31), 0)
    flowering = _pm(t, "LESS_THAN", r2, 0.4)
    r3 = _pm(t, "FRACT", _pm(t, "MULTIPLY", rnd, 13.7), 0)
    fcol = _pv_ramp(t, _PV_FLOWER, r3)
    tc = node(t, "TexCoord"); nz = node(t, "TexNoise"); value(nz, "Scale", 1.1); value(nz, "Detail", 3.0)
    link(t, tc.outputs["Object"], nz.inputs["Vector"])
    clump = _pm(t, "GREATER_THAN", nz.outputs["Fac"], 0.53)
    fm = _pm(t, "MULTIPLY", _pm(t, "MULTIPLY", clump, flowering), gm)
    bloom = node(t, "MixRGB"); bloom.blend_type = "MULTIPLY"; value(bloom, 0, 1.0)
    link(t, _pm(t, "ADD", _pm(t, "MULTIPLY", luma.outputs[0], 0.5), 1.05), bloom.inputs[1]); link(t, fcol, bloom.inputs[2])
    final = node(t, "MixRGB"); link(t, fm, final.inputs[0]); link(t, mixleaf.outputs[0], final.inputs[1]); link(t, bloom.outputs[0], final.inputs[2])
    link(t, final.outputs[0], base_in)
    _pv_n += 1
print("Plant variety materials", _pv_n, flush=True)
