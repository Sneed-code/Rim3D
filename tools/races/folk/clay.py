"""Bare heads or bodies in clay, several in one picture: python3 clay.py <MH> out.png heads|bodies elf:f0 dwarf:m1 ... [yaw=0,40,90]   (Blender, seconds)"""
import json, os, subprocess, sys, tempfile
import numpy as np
if "--" in sys.argv:
    import bpy, math; from mathutils import Vector
    J = json.load(open(sys.argv[-1])); D = np.load(J["data"]); bpy.ops.wm.read_factory_settings(use_empty=True); sc = bpy.context.scene; F = [list(dict.fromkeys(f)) for f in D["f"].tolist()]
    mt = bpy.data.materials.new("c"); mt.use_nodes = True; b = mt.node_tree.nodes["Principled BSDF"]; b.inputs["Base Color"].default_value = (.36, .30, .26, 1); b.inputs["Roughness"].default_value = .5
    for i, yaw in enumerate(J["yaw"]):
        for k in range(J["n"]):
            me = bpy.data.meshes.new("m"); q = D[f"p{k}"]; me.from_pydata(q.tolist(), [], F + [[v for v in f] for f in D["eyes"].tolist()]); me.polygons.foreach_set("use_smooth", np.ones(len(me.polygons), bool)); o = bpy.data.objects.new("m", me); sc.collection.objects.link(o); s = o.modifiers.new("s", "SUBSURF"); s.render_levels = J["sub"]; me.materials.append(mt)
            o.rotation_euler = (0, 0, math.radians(-yaw)); o.location = (k * J["dx"], 0, -i * J["dz"])
    W, H = (J["n"]) * J["dx"], len(J["yaw"]) * J["dz"]; c = bpy.data.objects.new("c", bpy.data.cameras.new("c")); sc.collection.objects.link(c); sc.camera = c; c.data.type = "ORTHO"; c.data.ortho_scale = max(W, H); c.location = (W / 2 - J["dx"] / 2, -20, J["mid"] - H / 2 + J["dz"] / 2); c.rotation_euler = (math.pi / 2, 0, 0)
    for d, e, a in (((-.6, -.7, .6), 2.6, .12), ((.9, -.5, .2), .7, .5), ((.3, .9, .5), 1.0, .2)):
        l = bpy.data.lights.new("l", "SUN"); l.energy = e; l.angle = a; o = bpy.data.objects.new("l", l); sc.collection.objects.link(o); o.rotation_euler = Vector(d).to_track_quat("Z", "Y").to_euler()
    w = bpy.data.worlds.new("w"); sc.world = w; w.use_nodes = True; w.node_tree.nodes["Background"].inputs[1].default_value = .35; r = sc.render; r.engine = "CYCLES"; sc.cycles.samples = 12; sc.cycles.use_denoising = True; r.resolution_x = int(J["px"] * W / max(W, H)); r.resolution_y = int(J["px"] * H / max(W, H)); r.filepath = J["out"]; sc.view_settings.view_transform = "Standard"; bpy.ops.render.render(write_still=True); sys.exit()
import folk
F = folk.Folk(sys.argv[1]); out, kind = sys.argv[2:4]; who = [a for a in sys.argv[4:] if ":" in a]; yaw = next((a[4:] for a in sys.argv if a.startswith("yaw=")), "0,40,90").split(","); D = {}; S = folk.S
f = F.h.faces; D["eyes"] = np.array([x for x in np.load(os.path.join(sys.argv[1], "3dobjs", "base.npz"))["fvert"].astype(int) if 14598 <= x.min() and x.max() < 14742])
for k, w in enumerate(who):
    race, c = w.split(":"); p = F.person(race, c[0], int(c[1]), build=kind != "heads"); e = F.eye(p)
    if kind == "heads": p = p - e
    else: p = p * folk.RACES[race]["height"][c[0]]; p[:, 2] -= p[:S, 2].min()
    D[f"p{k}"] = p
z = D["p0"]; D["f"] = np.array([x for x in f if kind != "heads" or z[x][:, 2].min() > -.235]); t = tempfile.mkdtemp(); np.savez(t + "/d.npz", **D)
J = dict(data=t + "/d.npz", n=len(who), yaw=[float(y) for y in yaw], out=os.path.abspath(out), px=int(next((a[3:] for a in sys.argv if a.startswith("px=")), 2000)), sub=2 if kind == "heads" else 1, **(dict(dx=.27, dz=.36, mid=-.035) if kind == "heads" else dict(dx=1.3, dz=2.0, mid=.95)))
json.dump(J, open(t + "/j.json", "w")); r = subprocess.run(["blender", "-b", "--python-exit-code", "1", "-P", os.path.abspath(__file__), "--", t + "/j.json"], capture_output=True, text=True)
if r.returncode: sys.exit(r.stdout[-1500:] + r.stderr[-1500:])
