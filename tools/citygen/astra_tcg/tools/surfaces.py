# CC0 Poly Haven scans in survey coordinates. Box projection has no plot seams.
def scan(index, source, span, mix=0.52, rain=False):
    t = mats[index].node_tree
    b = t.nodes.get("Principled BSDF")
    worldpos = node(t, "NewGeometry").outputs["Position"]
    p = node(t, "VectorMath")
    p.operation = "SCALE"
    value(p, "Scale", 1 / span)
    link(t, worldpos, p.inputs[0])

    def tex(channel):
        im = node(t, "TexImage")
        im.projection = "BOX"
        im.projection_blend = 0.14
        im.image = D.images.load(
            "/work/scans/polyhaven/" + source + "/" + source + "_" + channel + "_2k.jpg", check_existing=True
        )
        if channel != "diff":
            im.image.colorspace_settings.name = "Non-Color"
        link(t, p.outputs[0], im.inputs[0])
        return im.outputs[0]

    tint = node(t, "MixRGB")
    tint.blend_type = "MULTIPLY"
    value(tint, 0, mix)
    if b.inputs[0].links:
        link(t, b.inputs[0].links[0].from_socket, tint.inputs[1])
    else:
        value(tint, 1, b.inputs[0].default_value)
    link(t, tex("diff"), tint.inputs[2])
    link(t, tint.outputs[0], b.inputs[0])
    if rain:
        packed = node(t, "SeparateColor")
        link(t, tex("arm"), packed.inputs[0])
        rough = mathnode(t, "MULTIPLY", packed.outputs[1], 0.24)
        pools = ramp(t, noise(t, 0.86, 5), [(0.38, (0.06,) * 3), (0.62, (0.33,) * 3)])
        blend = node(t, "MixRGB")
        value(blend, 0, 0.61)
        link(t, rough, blend.inputs[1])
        link(t, pools, blend.inputs[2])
        link(t, blend.outputs[0], b.inputs["Roughness"])
        # Sediment and tile recesses retain a thinner film than broad depressions.
        detail = tex("disp")
        puddled = ramp(t, detail, [(0.30, (0.17,) * 3), (0.56, (0.058,) * 3), (0.81, (0.13,) * 3)])
        link(t, puddled, b.inputs["Coat Roughness"])
        normal = node(t, "NormalMap")
        value(normal, "Strength", 0.23)
        link(t, tex("nor_gl"), normal.inputs[1])
        # Horizontal surfaces have world XY mapping.
        normal.space = "WORLD"
        link(t, normal.outputs[0], b.inputs["Normal"])
        bump(t, b, noise(t, 5.3), 0.17, 0.004)
        link(t, normal.outputs[0], b.inputs["Normal"].links[0].from_node.inputs["Normal"])
        link(t, b.inputs["Normal"].links[0].from_socket, b.inputs["Coat Normal"])


scan(stone, "concrete_panels", 6 if street else 18, 0.4)
scan(earth, "concrete_moss", 18, 0.57)
scan(plaza, "stone_pavers" if market else "concrete_floor_worn_02", 2 if street else 9, 0.59, street)
scan(asphalt, "asphalt_04", 2 if street else 8, 0.55, street)
shore = mat("Intertidal", "968774", 0.67)
scan(shore, "low_tide_rocks", 5, 0.92)
for i, m in enumerate(walls):
    scan(
        m,
        [
            "concrete_wall_004",
            "concrete_tile_facade",
            "chipped_concrete",
            "concrete_layers",
            "painted_concrete",
            "concrete_slab_wall",
            "brushed_concrete",
        ][i],
        11,
        0.29,
    )
