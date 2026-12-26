#!/usr/bin/env python3
"""Download the free (CC0) Poly Haven models in assets/polyhaven_models.json and turn each into one GLB that
tools/codex_prep.py reads like a Codex model. Runs on sneed's PC (needs the network and Blender).

  python tools/polyhaven_models.py <Rim3D_Codex folder> [name ...]

For each model: <folder>/<name>/src/<id>_2k.gltf (+ textures), then <folder>/<name>/<name>.glb (Blender import/export,
textures embedded; a "handle" turns a tool to lie in the fist, a "neck" an instrument, "keep" and "size" take one thing out of a set and size it) and <name>/preview_34.png, a quick look. Models already done (the .glb exists) are skipped.
"""
import json, os, shutil, subprocess, sys, urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
LIST = ROOT / "assets" / "polyhaven_models.json"
UA = {"User-Agent": "Rim3D-asset-fetch"}


def fetch(url, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=180) as r:
        path.write_bytes(r.read())


def download(mesh_id, src, res="2k"):
    gltf = src / f"{mesh_id}_{res}.gltf"
    if gltf.exists():
        return gltf
    with urllib.request.urlopen(urllib.request.Request(f"https://api.polyhaven.com/files/{mesh_id}", headers=UA), timeout=60) as r:
        files = json.load(r)["gltf"][res]["gltf"]
    for rel, info in files.get("include", {}).items():
        fetch(info["url"], src / rel)
    fetch(files["url"], gltf)
    print("downloaded", mesh_id)
    return gltf


def blender_exe():
    found = shutil.which("blender")
    if found:
        return found
    base = Path(r"C:\Program Files\Blender Foundation")
    for exe in sorted(base.glob("Blender*/blender.exe"), reverse=True):
        return str(exe)
    sys.exit("no Blender found")


CONVERT = r'''
import bpy, re, sys, math, mathutils
gltf, glb, png, handle, neck, keep, size = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=gltf)
if handle:
    # A long tool standing on its head: the fist's grip at the origin, the handle along +X to the head (docs/design/work-tools.md).
    grip, scale = (float(v) for v in handle.split(","))
    tool = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    top = max((o.matrix_world @ v.co).z for o in tool for v in o.data.vertices)
    place = mathutils.Matrix.Rotation(-math.pi / 2, 4, "Y") @ mathutils.Matrix.Scale(scale, 4) @ mathutils.Matrix.Translation((0, 0, grip - top))
    for o in tool:
        o.data = o.data.copy()
        o.data.transform(place @ o.matrix_world)
    for o in tool:
        o.parent = None
        o.matrix_world = mathutils.Matrix.Identity(4)
if neck:
    # An instrument standing on its end, strings to -Y: where it is strummed at the origin, the neck along +X, the strings to +Z.
    up, front, scale = (float(v) for v in neck.split(","))
    place = mathutils.Matrix.Scale(scale, 4) @ mathutils.Matrix(((0, 0, 1, 0), (-1, 0, 0, 0), (0, -1, 0, 0), (0, 0, 0, 1))) @ mathutils.Matrix.Translation((0, front, -up))
    for o in [o for o in bpy.context.scene.objects if o.type == "MESH"]:
        o.data = o.data.copy()
        o.data.transform(place @ o.matrix_world)
        o.parent = None
        o.matrix_world = mathutils.Matrix.Identity(4)
if keep or size:
    # One thing out of a set (the names that match "keep"), its real size times "size", standing on the origin.
    for o in [o for o in bpy.context.scene.objects if keep and not re.search(keep, o.name)]:
        bpy.data.objects.remove(o)
    bpy.context.view_layer.update()
    kept = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    corners = [o.matrix_world @ v.co for o in kept for v in o.data.vertices]
    middle = [(min(c[i] for c in corners) + max(c[i] for c in corners)) / 2 for i in range(2)]
    place = mathutils.Matrix.Scale(float(size or 1), 4) @ mathutils.Matrix.Translation((-middle[0], -middle[1], -min(c.z for c in corners)))
    for o in kept:
        o.data = o.data.copy()
        o.data.transform(place @ o.matrix_world)
        o.parent = None
        o.matrix_world = mathutils.Matrix.Identity(4)
bpy.ops.export_scene.gltf(filepath=glb, export_format="GLB")
objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
pts = [o.matrix_world @ mathutils.Vector(c) for o in objs for c in o.bound_box]
lo = mathutils.Vector([min(p[i] for p in pts) for i in range(3)]); hi = mathutils.Vector([max(p[i] for p in pts) for i in range(3)])
print("PHSIZE", glb, [round(v, 3) for v in (hi - lo)])
ctr = (lo + hi) / 2; r = max((hi - lo).length, 0.2)
cam = bpy.data.objects.new("cam", bpy.data.cameras.new("cam")); bpy.context.scene.collection.objects.link(cam)
cam.location = ctr + mathutils.Vector((0.9, -1.6, 0.9)).normalized() * r * 1.6
cam.rotation_euler = (ctr - cam.location).to_track_quat("-Z", "Y").to_euler(); bpy.context.scene.camera = cam
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3; sun.rotation_euler = (0.8, 0.2, 0.6)
bpy.context.scene.collection.objects.link(sun)
w = bpy.data.worlds.new("w"); w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = 0.8
bpy.context.scene.world = w
s = bpy.context.scene; s.render.engine = "BLENDER_EEVEE_NEXT" if "BLENDER_EEVEE_NEXT" in [e.identifier for e in bpy.types.RenderSettings.bl_rna.properties["engine"].enum_items] else "BLENDER_EEVEE"
s.render.resolution_x, s.render.resolution_y = 1200, 900; s.render.filepath = png
bpy.ops.render.render(write_still=True)
'''


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out = Path(sys.argv[1])
    only = set(sys.argv[2:])
    models = json.loads(LIST.read_text())["models"]
    script = out / "_polyhaven_convert.py"
    out.mkdir(parents=True, exist_ok=True)
    script.write_text(CONVERT)
    blender = blender_exe()
    for m in models:
        if only and m["name"] not in only:
            continue
        folder = out / m["name"]
        glb = folder / f"{m['name']}.glb"
        if glb.exists():
            print("skip", m["name"])
            continue
        gltf = download(m["id"], folder / "src", m.get("res", "2k"))
        subprocess.run([blender, "-b", "--factory-startup", "-P", str(script), "--", str(gltf), str(glb),
                        str(folder / "preview_34.png"),
                        ",".join(str(m["handle"][k]) for k in ("gripFromTop", "scale")) if "handle" in m else "",
                        ",".join(str(m["neck"][k]) for k in ("strumUp", "stringsOut", "scale")) if "neck" in m else "",
                        m.get("keep", ""), str(m.get("size", ""))], check=True)
        (folder / "README.md").write_text(f"Poly Haven '{m['id']}' (CC0, https://polyhaven.com/a/{m['id']}), 2k glTF, "
                                          f"converted by tools/polyhaven_models.py.\n")
    print("polyhaven done")


if __name__ == "__main__":
    main()
