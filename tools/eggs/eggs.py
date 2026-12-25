"""The big eggs a harpy, a Serpentrix or a lizard-kin woman lays (docs/design/egg-laying.md "The eggs"), each from one seed.

    blender -b --factory-startup -P tools/eggs/eggs.py -- <out folder> [Name ...]

Writes <out>/<Name>/<Name>.glb, which tools/codex_prep.py turns into game files (assets/eggs_art.json). A harpy's is a big bird's:
a hard shell with pores, buff with brown speckles in two depths, thicker round the blunt end. The other two are reptiles': long,
dull, tough-skinned, with a fine grain, lime in patches and a shallow dent or two. Clean, as laid. Metres, the egg on its side.
"""
import math
import os
import sys

import bpy
import numpy as np

WIDE, HIGH = 2048, 1024   # pixels of each sheet: round the egg, and from end to end

# length and width in metres; blunt: how much fatter its one end is; dents: how many, and how deep in metres
EGGS = {
    "EggHarpy": {"size": (0.152, 0.106), "blunt": 0.17, "dents": (0, 0.0), "skin": "shell", "seed": 11,
                 "base": (0.80, 0.70, 0.55), "marks": (0.36, 0.21, 0.12)},
    "EggSerpentrix": {"size": (0.190, 0.090), "blunt": 0.02, "dents": (3, 0.0065), "skin": "leather", "seed": 23,
                      "base": (0.82, 0.77, 0.67), "marks": (0.63, 0.54, 0.42)},
    "EggLizardKin": {"size": (0.166, 0.097), "blunt": 0.06, "dents": (2, 0.0050), "skin": "leather", "seed": 37,
                     "base": (0.86, 0.81, 0.69), "marks": (0.70, 0.60, 0.44)},
}


def directions():
    """Every pixel's place on a ball: the noise is taken there, so it has no seam and doesn't pinch at the ends."""
    v, u = np.meshgrid((np.arange(HIGH) + 0.5) / HIGH, (np.arange(WIDE) + 0.5) / WIDE, indexing="ij")
    a, b = u * 2 * math.pi, v * math.pi
    return np.stack([np.sin(b) * np.cos(a), np.sin(b) * np.sin(a), np.cos(b)], -1).astype("f4")


def noise(p, scale, seed):
    """Smooth noise in space, about -1 to 1."""
    grid = np.random.default_rng(seed).uniform(-1, 1, (32, 32, 32)).astype("f4")
    q = p * scale + 64.0
    i = np.floor(q).astype(int)
    f = (q - i).astype("f4")
    f = f * f * (3 - 2 * f)
    out = 0.0
    for c in range(8):
        d = [(c >> k) & 1 for k in range(3)]
        w = np.prod([f[..., k] if d[k] else 1 - f[..., k] for k in range(3)], axis=0)
        out = out + w * grid[tuple((i[..., k] + d[k]) % 32 for k in range(3))]
    return out * 1.6


def layers(p, scale, seed, count=4):
    return sum(noise(p, scale * 2.1 ** k, seed + k) * 0.55 ** k for k in range(count))


def step(x, low, high):
    t = np.clip((x - low) / (high - low), 0, 1)
    return t * t * (3 - 2 * t)


def spots(p, count, radius, seed, soft=0.35):
    """`count` ragged spots of about `radius` (radians) on the ball: 0 to 1."""
    rng = np.random.default_rng(seed)
    out = np.zeros(p.shape[:2], "f4")
    ragged = 1 + 0.45 * noise(p, 34, seed + 1) + 0.25 * noise(p, 80, seed + 2)
    for _ in range(count):
        z = rng.uniform(-1, 1)
        a = rng.uniform(0, 2 * math.pi)
        r = radius * math.exp(rng.normal(0, 0.55))
        at = np.array([math.sqrt(1 - z * z) * math.cos(a), math.sqrt(1 - z * z) * math.sin(a), z], "f4")
        rows = np.arange(HIGH)
        band = np.abs((rows + 0.5) / HIGH * math.pi - math.acos(z)) < r * 2.2
        far = np.arccos(np.clip(p[band] @ at, -1, 1)) / (r * ragged[band])
        out[band] = np.maximum(out[band], 1 - step(far, 1 - soft, 1))
    return out


def dents(p, egg):
    count, deep = egg["dents"]
    rng = np.random.default_rng(egg["seed"] + 90)
    out = np.zeros(p.shape[:-1], "f4")
    for _ in range(count):
        at = rng.normal(0, 1, 3)
        at[2] *= 0.4
        at = (at / np.linalg.norm(at)).astype("f4")
        far = np.arccos(np.clip(p @ at, -1, 1)) / rng.uniform(0.35, 0.6)
        out -= deep * (1 - step(far, 0.0, 1.0)) * rng.uniform(0.6, 1.0)
    return out


def sheets(egg):
    """Colour (0 to 1), gloss's opposite, and height in metres."""
    p, s = directions(), egg["seed"]
    base, marks = np.array(egg["base"], "f4"), np.array(egg["marks"], "f4")
    tone = 0.055 * layers(p, 2.2, s) + 0.03 * layers(p, 17, s + 10)
    colour = base * (1 + tone[..., None] * np.array([0.8, 1.0, 1.35], "f4"))
    if egg["skin"] == "shell":
        pores = spots(p, 2600, 0.0052, s + 20, 0.8)
        deep = spots(p, 420, 0.020, s + 30, 0.6) * (0.45 + 0.35 * step(-p[..., 2], -0.6, 0.8))   # lie under the last of the lime
        top = np.maximum(spots(p, 520, 0.013, s + 40), spots(p, 60, 0.042, s + 50)) * step(noise(p, 3.1, s + 60) - 0.7 * p[..., 2], -0.9, 0.5)
        grain = layers(p, 90, s + 70, 3)
        colour = colour * (1 - deep[..., None]) + (0.62 * base + 0.38 * np.array([0.50, 0.46, 0.50], "f4")) * deep[..., None]
        colour = colour * (1 - 0.9 * top[..., None]) + marks * (1 + 0.25 * grain[..., None]) * 0.9 * top[..., None]
        colour *= 1 - 0.30 * pores[..., None]
        height = 0.00003 * grain - 0.00020 * pores + 0.00004 * top + 0.00006 * layers(p, 14, s + 80, 2)
        rough = 0.46 + 0.08 * grain + 0.10 * noise(p, 6, s + 81) + 0.2 * pores - 0.06 * top
    else:
        # A skin like good leather: rounded grains between fine creases, long soft folds from end to end.
        cells = np.abs(noise(p, 88, s + 20)) + 0.6 * np.abs(noise(p, 170, s + 21))
        crease = 1 - step(cells, 0.03, 0.30)
        around = np.stack([p[..., 0], p[..., 1], 0.45 * p[..., 2]], -1)
        folds = layers(around, 9, s + 30, 3)
        lime = step(layers(p, 5.5, s + 40), 0.25, 0.9) * (0.6 + 0.4 * step(noise(p, 70, s + 41), -0.4, 0.4))
        stain = step(layers(p, 3.0, s + 50), 0.3, 1.2)
        colour = colour * (1 - 0.30 * stain[..., None]) + marks * 0.30 * stain[..., None]
        colour = colour * (1 - 0.16 * crease[..., None]) * (1 + 0.02 * folds[..., None])
        colour = colour * (1 - 0.5 * lime[..., None]) + np.array([0.93, 0.91, 0.86], "f4") * 0.5 * lime[..., None]
        height = -0.00012 * crease + 0.00014 * folds + 0.00010 * lime * (1 + noise(p, 120, s + 60)) + 0.00005 * noise(p, 150, s + 61)
        rough = 0.62 + 0.10 * lime + 0.09 * crease + 0.07 * noise(p, 8, s + 70) - 0.06 * stain
    return np.clip(colour, 0, 1), np.clip(rough, 0.2, 0.95), height


def normals(height, egg):
    """OpenGL normals, by the sheet's real size at each height of it."""
    long_, wide = egg["size"]
    b = (np.arange(HIGH) + 0.5) / HIGH * math.pi
    round_ = np.maximum(math.pi * wide * np.sin(b), 0.012)[:, None]
    du = (np.roll(height, -1, 1) - np.roll(height, 1, 1)) * WIDE / (2 * round_)
    dv = np.gradient(height, axis=0) * HIGH / (0.5 * math.pi * (long_ + wide) / 2)
    n = np.stack([-du, dv, np.ones_like(du)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return n * 0.5 + 0.5


def picture(name, data, colour):
    image = bpy.data.images.new(name, WIDE, HIGH, alpha=False)
    image.colorspace_settings.name = "sRGB" if colour else "Non-Color"
    full = np.ones((HIGH, WIDE, 4), "f4")
    full[..., :3] = data[::-1]        # Blender counts rows from the bottom
    image.pixels.foreach_set(full.ravel())
    image.pack()
    return image


def shape(egg, rings=40, sides=64):
    """Points, faces and picture places of the egg along x, its lowest point at z 0."""
    long_, wide = egg["size"]
    points, places = [], []
    for r in range(rings + 1):
        b = math.pi * r / rings
        for k in range(sides + 1):
            a = 2 * math.pi * k / sides
            points.append((math.sin(b) * math.cos(a), math.sin(b) * math.sin(a), math.cos(b)))
            places.append((k / sides, 1 - r / rings))
    ball = np.array(points, "f4")
    fat = 1 + egg["blunt"] * ball[:, 2] * -1
    ball_dent = dents(ball, egg)[:, None] * ball
    p = np.stack([ball[:, 2] * long_ / 2, ball[:, 0] * fat * wide / 2, ball[:, 1] * fat * wide / 2], -1) + ball_dent[:, [2, 0, 1]]
    p[:, 2] -= p[:, 2].min()
    row = sides + 1
    faces = []
    for r in range(rings):
        for k in range(sides):
            quad = [r * row + k, (r + 1) * row + k, (r + 1) * row + k + 1, r * row + k + 1]
            faces.append(quad[:3] if r == 0 else [quad[0], quad[1], quad[3]] if r == rings - 1 else quad)
    return p, faces, places


def build(name, out):
    egg = EGGS[name]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    points, faces, places = shape(egg)
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(points.tolist(), [], faces)
    sheet = mesh.uv_layers.new(name="UVMap")
    for loop in mesh.loops:
        sheet.data[loop.index].uv = places[loop.vertex_index]
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    thing = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(thing)
    colour, rough, height = sheets(egg)
    material = bpy.data.materials.new(name)
    material.use_nodes = True
    nodes, links = material.node_tree.nodes, material.node_tree.links
    shader = next(n for n in nodes if n.type == "BSDF_PRINCIPLED")
    seen = nodes.new("ShaderNodeTexImage")
    seen.image = picture(name + "_BaseColor", colour, True)
    links.new(seen.outputs["Color"], shader.inputs["Base Color"])
    packed = np.stack([np.ones_like(rough), rough, np.zeros_like(rough)], -1)
    orm = nodes.new("ShaderNodeTexImage")
    orm.image = picture(name + "_ORM", packed, False)
    split = nodes.new("ShaderNodeSeparateColor")
    links.new(orm.outputs["Color"], split.inputs["Color"])
    links.new(split.outputs["Green"], shader.inputs["Roughness"])
    links.new(split.outputs["Blue"], shader.inputs["Metallic"])
    bumps = nodes.new("ShaderNodeTexImage")
    bumps.image = picture(name + "_Normal", normals(height, egg), False)
    turn = nodes.new("ShaderNodeNormalMap")
    links.new(bumps.outputs["Color"], turn.inputs["Color"])
    links.new(turn.outputs["Normal"], shader.inputs["Normal"])
    mesh.materials.append(material)
    os.makedirs(os.path.join(out, name), exist_ok=True)
    bpy.ops.export_scene.gltf(filepath=os.path.join(out, name, name + ".glb"), export_format="GLB", export_tangents=False)


if __name__ == "__main__":
    args = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:]
    for wanted in args[1:] or list(EGGS):
        build(wanted, args[0])
