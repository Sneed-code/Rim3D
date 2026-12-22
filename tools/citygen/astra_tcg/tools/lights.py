# Independent inspection rig. The original camera, shadows and practical sources are retained.
for mode, power, tint, angle, sky_color, strength, alt in [
    ("day", 5, (1, 0.92, 0.76), 0.018, (0.61, 0.77, 1.05), 0.77, 2.5),
    ("soft", 0.56, (0.9, 0.95, 1), 0.9, (0.72, 0.78, 0.88), 1.16, 1.5),
    ("dusk", 4.8, (1, 0.48, 0.215), 0.04, (0.2, 0.33, 0.65), 0.29, 0.24),
]:
    sun.data.energy = power
    sun.data.color = tint
    sun.data.angle = angle
    sun.rotation_euler = Vector((0.9, -0.32, -alt)).to_track_quat("-Z", "Y").to_euler()
    value(bg, "Strength", strength)
    if bg.inputs[0].links:
        for lk in list(bg.inputs[0].links):
            bg.id_data.links.remove(lk)
    value(bg, "Color", (*sky_color, 1))
    value(mix, 7, (*sky_color, 1))
    for slot in walls:
        shader = mats[slot].node_tree.nodes.get("Principled BSDF")
        value(shader.inputs["Emission Strength"].links[0].from_node, 1, 0.75 if mode == "dusk" else 0.025)
    S.render.filepath = os.path.abspath(out + "_" + mode + ".png")
    if not os.path.isfile(S.render.filepath):
        bpy.ops.render.render(write_still=True)
