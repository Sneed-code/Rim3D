"""Low-frequency spill from the survey lights on aerial receiving surfaces.

Sample the cosine-weighted contribution of each downward lamp on the street.
Local frames come directly from the exports. This is a lighting layer only,
independent of the material atlas, and rebuilt when the lamp records change.
"""


def light_field():
    metres = 2.5
    size = 2048
    pixels = np.zeros((size, size, 4), dtype=np.float32)
    pixels[:, :, 3] = 1
    for tile in tiles.values():
        for run in tile["streets"].values():
            for x, y, height, temperature, lumens, angle, offset in run["lights"].values():
                x, y = place(x, y, angle, 0, offset)
                x = x / metres - 0.5
                y = y / metres - 0.5
                h = max(3, run["rule"]["height"])
                spread = int(3.3 * h / metres) + 1
                x0, x1 = max(0, int(x) - spread), min(size, int(x) + spread + 1)
                y0, y1 = max(0, int(y) - spread), min(size, int(y) + spread + 1)
                if x1 <= x0 or y1 <= y0:
                    continue
                dy, dx = np.ogrid[y0:y1, x0:x1]
                r2 = ((dx - x) ** 2 + (dy - y) ** 2) * (metres / h) ** 2
                spill = lumens / (h * h * 160) * (1 + r2) ** (-1.5) * np.maximum(0.0, 1 - r2 / 11)
                tint = (1.0, 0.60, 0.31) if temperature < 3400 else (0.71, 0.81, 1.0)
                pixels[y0:y1, x0:x1, :3] += spill[:, :, None] * np.array(tint)
    field = D.images.new("Street illuminance", size, size, float_buffer=True)
    field.colorspace_settings.name = "Non-Color"
    field.pixels.foreach_set(pixels.ravel())
    field.update()
    for index, gain in ((asphalt, 0.19), (earth, 0.092), (plaza, 0.14)):
        t = mats[index].node_tree
        uv = node(t, "VectorMath")
        uv.operation = "SCALE"
        value(uv, "Scale", 1 / (metres * size))
        link(t, node(t, "NewGeometry").outputs["Position"], uv.inputs[0])
        light = node(t, "TexImage")
        light.image = field
        light.extension = "CLIP"
        link(t, uv.outputs[0], light.inputs[0])
        shader = t.nodes.get("Principled BSDF")
        link(t, light.outputs[0], shader.inputs["Emission Color"])
        value(shader, "Emission Strength", gain)


light_field()
value(bg, "Strength", 1.17)
sun.data.energy = 0.52
for i, material in enumerate(walls):
    wall = mats[material].node_tree.nodes.get("Principled BSDF")
    tint = [
        (1, 0.56, 0.27, 1),
        (0.69, 0.85, 1, 1),
        (1, 0.46, 0.19, 1),
        (1, 0.74, 0.49, 1),
        (0.98, 0.62, 0.32, 1),
        (0.65, 0.86, 1, 1),
        (0.88, 0.75, 0.59, 1),
    ]
    value(wall, "Emission Color", tint[i])
