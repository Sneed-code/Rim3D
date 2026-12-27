"""Makes the great temple's models for the game, by rule, and their shared sheets (docs/design/great-temple.md). In Blender:

  blender -b --factory-startup --python-exit-code 1 -P tools/temple/make_kit.py -- <Rim3D_Codex> assets/raw/temple [prep] [Name ...]

Reads assets/raw/temple/sheets (GT_<name>_{d,n,r}.jpg, made by tools/temple/sheets.py from CC0 scans) and assets/raw/temple/scans (Poly
Haven figures and ferns). Writes <Rim3D_Codex>/<Name>/<Name>.glb, whose materials only carry names, and their pictures once to
<Rim3D_Codex>/GT_Textures. `prep`: tools/codex_prep.py then makes game models of them (assets/temple_kit.json).
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import bpy  # noqa: E402
import bmesh  # noqa: E402
import numpy as np  # noqa: E402
from mathutils import Matrix  # noqa: E402

import scene  # noqa: E402
import statues  # noqa: E402

METAL = {"GT_Bronze": 1.0, "GT_Gold": 1.0}
SCANS = {"gothic_statue": "GT_Gothic", "marble_bust_01": "GT_Bust", "fern_02": "GT_Fern"}  # whose own pictures become a sheet
PLAIN = {  # small things that need no scan: colour from and to, roughness, light
    "GT_Coal": ((.012, .010, .009), (.10, .085, .075), .85, (.22, .035, .004)),
    "GT_Wax": ((.50, .40, .26), (.68, .58, .42), .45, None),
    "GT_Leaf": ((.030, .070, .014), (.075, .150, .036), .70, None),
    "GT_Water": ((.008, .014, .011), (.014, .022, .018), .04, None),
    "GT_Flame": ((.9, .5, .2), (1.0, .7, .3), .8, (1.0, .42, .10)),
    "GT_WhiteGlow": ((.78, .80, .82), (.84, .86, .88), .4, (.30, .34, .36)),
    "GT_WhiteEye": ((.78, .80, .82), (.84, .86, .88), .4, (.80, .93, 1.0)),
    "GT_WhiteDim": ((.70, .72, .74), (.80, .82, .84), .4, (.040, .046, .050)),
}


def stored(c):  # linear light to the sheet's value
    c = np.clip(c, 0, 1)
    return np.where(c <= .0031308, c * 12.92, 1.055 * c ** (1 / 2.4) - .055)


def cloud(size, seed, slope):
    """Noise that runs on over the sheet's edge, 0 to 1."""
    f = np.hypot(np.fft.fftfreq(size)[:, None], np.fft.rfftfreq(size)[None]) * size
    f[0, 0] = 1
    n = np.fft.irfft2(np.fft.rfft2(np.random.default_rng(seed).standard_normal((size, size))) / f ** slope * (f > .5), s=(size, size))
    lo, hi = np.percentile(n, (2, 98))
    return np.clip((n - lo) / (hi - lo), 0, 1).astype(np.float32)


def load(path):
    im = bpy.data.images.load(path)
    im.colorspace_settings.name = "Non-Color"  # the stored values as they are
    a = np.empty(im.size[0] * im.size[1] * 4, np.float32)
    im.pixels.foreach_get(a)
    a = a.reshape(im.size[1], im.size[0], 4)[..., :3].copy()
    bpy.data.images.remove(im)
    return a


def save(rgb, path):
    h, w = rgb.shape[:2]
    im = bpy.data.images.new("out", w, h, alpha=False)
    im.colorspace_settings.name = "Non-Color"
    im.pixels.foreach_set(np.concatenate([np.clip(rgb, 0, 1), np.ones((h, w, 1), np.float32)], -1).astype(np.float32).ravel())
    im.filepath_raw, im.file_format = path, "PNG"
    im.save()
    bpy.data.images.remove(im)


def pictures(raw, out):
    os.makedirs(out, exist_ok=True)
    mine = os.path.getmtime(os.path.abspath(__file__))

    def want(slot, source):
        f = os.path.join(out, f"T_{slot}_BaseColor.png")
        return not os.path.exists(f) or os.path.getmtime(f) < max(mine, os.path.getmtime(source) if source else 0)
    for f in sorted(os.listdir(os.path.join(raw, "sheets"))):
        if not f.endswith("_d.jpg"):
            continue
        slot, stem = f[:-6], os.path.join(raw, "sheets", f[:-6])
        if not want(slot, stem + "_d.jpg"):
            continue
        d, r = load(stem + "_d.jpg"), load(stem + "_r.jpg")[..., 0]
        metal = np.full(r.shape, METAL.get(slot, 0.0), np.float32)
        # What the scan alone doesn't have: slow changes of shade, and dust or green that has settled in patches.
        size = r.shape[0]
        d *= (.90 + .18 * cloud(size, 3, 1.7))[..., None]
        patch = np.clip((cloud(size, 8, 1.25) - .52) / .3, 0, 1)
        if slot == "GT_Bronze":
            d = d * (1 - patch[..., None]) + stored(np.array((.10, .19, .15), np.float32)) * patch[..., None] * (.8 + .4 * cloud(size, 5, .8)[..., None])
            metal, r = 1 - .65 * patch, r + .3 * patch
        elif not slot.startswith(("GT_White", "GT_Graphite")):
            patch *= .22
            d = d * (1 - patch[..., None]) + stored(np.array((.23, .19, .14), np.float32)) * patch[..., None]
            r = r + .5 * patch
        save(load(stem + "_n.jpg"), os.path.join(out, f"T_{slot}_Normal.png"))
        save(np.stack([np.ones_like(r), r, metal], -1), os.path.join(out, f"T_{slot}_ORM.png"))
        save(d, os.path.join(out, f"T_{slot}_BaseColor.png"))
        print("TEMPLE sheet", slot, flush=True)
    for name, slot in SCANS.items():
        d = os.path.join(raw, "scans", name, "textures")
        have = {k: os.path.join(d, f) for f in sorted(os.listdir(d)) for k in ("diff", "nor_gl", "arm", "rough") if f"_{k}_" in f}
        if want(slot, have["diff"]):
            save(load(have["nor_gl"]), os.path.join(out, f"T_{slot}_Normal.png"))
            orm = load(have.get("arm") or have["rough"])
            if "arm" not in have:  # only how rough it is: stone, in full light
                orm[..., 0], orm[..., 2] = 1, 0
            save(orm, os.path.join(out, f"T_{slot}_ORM.png"))
            save(load(have["diff"]), os.path.join(out, f"T_{slot}_BaseColor.png"))
            print("TEMPLE sheet", slot, flush=True)
    for n, (slot, (a, b, rough, glow)) in enumerate(PLAIN.items()):
        if not want(slot, None):
            continue
        size = 512
        t, fine = cloud(size, 20 + n, 1.3), cloud(size, 40 + n, .7)
        t = .6 * t + .4 * fine
        gy, gx = np.gradient(t * (1.2 if slot == "GT_Water" else 5.0))
        nz = 1 / np.sqrt(1 + gx ** 2 + gy ** 2)
        save(np.stack([.5 - .5 * gx * nz, .5 - .5 * gy * nz, .5 + .5 * nz], -1), os.path.join(out, f"T_{slot}_Normal.png"))
        save(np.stack([np.ones_like(t), rough * (.8 + .4 * fine), np.zeros_like(t)], -1), os.path.join(out, f"T_{slot}_ORM.png"))
        if glow:
            how = np.clip(t * 3.2 - 1.5, 0, 1) ** 2 if slot == "GT_Coal" else .85 + .15 * t
            save(stored(np.array(glow, np.float32) * how[..., None]), os.path.join(out, f"T_{slot}_Emissive.png"))
        save(stored(np.array(a, np.float32) * (1 - t[..., None]) + np.array(b, np.float32) * t[..., None]), os.path.join(out, f"T_{slot}_BaseColor.png"))
        print("TEMPLE sheet", slot, flush=True)


def piece(name, out):
    me = scene.MAKERS[name]().mesh()
    me.name = name
    for i, m in enumerate(me.materials):  # a scan's own material: under the name of the sheet its pictures became
        slot = next((s for k, s in SCANS.items() if m.name.startswith(k)), m.name.split(".")[0])
        me.materials[i] = bpy.data.materials.get(slot) or bpy.data.materials.new(slot)
    if name.startswith("GT_"):
        # The plan places these in the map's own metres, but Unreal's import turns -Y into +Y: so they go out seen in the mirror. What
        # is a thing of the game (gates, seals, doors) stands as all its buildings do, its front to -Y here.
        me.transform(Matrix.Diagonal((1, -1, 1, 1)))
        me.flip_normals()
    thin = {i for i, m in enumerate(me.materials) if m.name in ("GT_Leaf", "GT_Fern")}
    if thin:  # the game only draws a face from its front: leaves get a back
        bm = bmesh.new()
        bm.from_mesh(me)
        twin = bmesh.ops.duplicate(bm, geom=[f for f in bm.faces if f.material_index in thin])["geom"]
        bmesh.ops.reverse_faces(bm, faces=[f for f in twin if isinstance(f, bmesh.types.BMFace)])
        bm.to_mesh(me)
        bm.free()
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    bpy.ops.object.select_all(action="DESELECT")
    o.select_set(True)
    bpy.context.view_layer.objects.active = o
    path = os.path.join(out, name, name + ".glb")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    fresh = path + ".new.glb"
    bpy.ops.export_scene.gltf(filepath=fresh, export_format="GLB", use_selection=True, export_yup=True, export_materials="EXPORT")
    # The same model again: the file stays as it is, or every later art step would run for nothing (memory pr-lessons 47).
    with open(fresh, "rb") as f:
        new = f.read()
    old = b""
    if os.path.exists(path):
        with open(path, "rb") as f:
            old = f.read()
    if new == old:
        os.remove(fresh)
    else:
        os.replace(fresh, path)
    v = np.array([p.co for p in me.vertices])
    print("TEMPLE", name, "low", v.min(0).round(2).tolist(), "high", v.max(0).round(2).tolist(), len(me.polygons), "faces", len(new) // 1024, "KB", "same" if new == old else "", flush=True)
    bpy.data.objects.remove(o)


def main():
    args = sys.argv[sys.argv.index("--") + 1:]
    out, raw = (os.path.abspath(a) for a in args[:2])
    names = [a for a in args[2:] if a != "prep"] or sorted(scene.MAKERS)
    statues.FOLDER[0] = os.path.join(raw, "scans")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    pictures(raw, os.path.join(out, "GT_Textures"))
    for n in names:
        piece(n, out)
    if "prep" in args:
        spec = importlib.util.spec_from_file_location("temple_codex_prep", os.path.join(ROOT, "tools", "codex_prep.py"))
        prep = importlib.util.module_from_spec(spec)
        sys.argv = ["codex_prep"]  # loading it runs its main(): with no arguments it only prints its usage
        spec.loader.exec_module(prep)
        prep.CONFIG = os.path.join(ROOT, "assets", "temple_kit.json")
        sys.argv = ["codex_prep", "--", out, *names]
        prep.main()


if __name__ == "__main__":
    main()
