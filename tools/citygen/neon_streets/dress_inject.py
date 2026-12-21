# Exec'd inside TC_G tools/render.py (street shots) before build_instances(): adds Neon StreetDress output near the camera.
import json as _j, glob as _g, os as _o, math as _m
_TILE = {"B3_street": "B3", "C3_street": "C3", "C4_street": "C4", "market": "C4"}.get(shot)
_R = float(_o.environ.get("DRESS_R", "75"))
if _TILE:
    _D = _j.load(open(f"/tmp/d_{_TILE}.json"))
    _T = _j.load(open("/work/neon/NS/p2/out/assets/street_textures.json"))["layers"]
    _ex, _ey = eye.x, eye.y
    _lx, _ly = look.x, look.y
    def _near(o):
        dx, dy = o["x"] - _ex, o["y"] - _ey
        d = _m.hypot(dx, dy)
        return d < _R and (d < 6 or (dx * _lx + dy * _ly) / max(d, 1e-6) > 0.2)
    def _files(L, kind):
        if L.get("source") == "megascans":
            return sorted(_g.glob(f"/work/neon/ms/ms1k/*_{L['id']}_4K_{'BaseColor' if kind == 'diff' else 'Normal'}.jpg"))
        return sorted(_g.glob(f"/work/neon/tex1k/{L.get('id','x')}/*_{kind}_*.jpg"))
    _ph = {k: v for k, v in _T.items() if _files(v, "diff")}
    _grp = {}
    for s in _D["surfaces"]:
        if s["primary"] in _ph:
            _grp.setdefault(s["group"], s["primary"])
    _fallback = next(iter(_ph))
    _mats = {}
    def _lmat(key, wet):
        w = round(min(1.0, wet) * 2) / 2
        k = (key, w)
        if k in _mats: return _mats[k]
        L = _T[key]
        m = bpy.data.materials.new("SD_" + key); m.use_nodes = True
        nt = m.node_tree; b = nt.nodes["Principled BSDF"]
        b.inputs["Roughness"].default_value = max(0.22, L.get("roughness", 0.8) * (1 - 0.55 * w))
        tc = nt.nodes.new("ShaderNodeTexCoord"); mp = nt.nodes.new("ShaderNodeMapping")
        sc = 1.0 / max(0.5, L.get("tileMetres", 2.0)); mp.inputs["Scale"].default_value = (sc, sc, sc)
        nt.links.new(tc.outputs["Object"] if False else tc.outputs["Generated"], mp.inputs["Vector"])
        nt.links.new(nt.nodes.new("ShaderNodeNewGeometry").outputs["Position"], mp.inputs["Vector"])
        f = _files(L, "diff")
        if f:
            im = nt.nodes.new("ShaderNodeTexImage"); im.image = bpy.data.images.load(f[0]); nt.links.new(mp.outputs[0], im.inputs[0])
            if w:
                dk = nt.nodes.new("ShaderNodeMixRGB"); dk.blend_type = "MULTIPLY"; dk.inputs[0].default_value = 0.3 * w
                dk.inputs[2].default_value = (0.35, 0.35, 0.37, 1); nt.links.new(im.outputs[0], dk.inputs[1]); nt.links.new(dk.outputs[0], b.inputs["Base Color"])
            else:
                nt.links.new(im.outputs[0], b.inputs["Base Color"])
        n = _files(L, "nor_gl")
        if n:
            ni = nt.nodes.new("ShaderNodeTexImage"); ni.image = bpy.data.images.load(n[0]); ni.image.colorspace_settings.name = "Non-Color"
            nt.links.new(mp.outputs[0], ni.inputs[0]); nm = nt.nodes.new("ShaderNodeNormalMap"); nm.inputs["Strength"].default_value = 0.8
            nt.links.new(ni.outputs[0], nm.inputs["Color"]); nt.links.new(nm.outputs[0], b.inputs["Normal"])
        _mats[k] = m; return m
    _col = bpy.data.collections.new("StreetDress"); bpy.context.scene.collection.children.link(_col)
    def _box(x, y, z, yaw, l, w, h, m):
        me = bpy.data.meshes.new("sd"); c, s = _m.cos(_m.radians(yaw)), _m.sin(_m.radians(yaw))
        pts = [(-l / 2, -w / 2), (l / 2, -w / 2), (l / 2, w / 2), (-l / 2, w / 2)]
        vs = [(x + c * u - s * v, y + s * u + c * v, z + hh) for hh in (0, h) for u, v in pts]
        fs = [(4, 5, 6, 7)] if h <= 0.003 else [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)]
        if h <= 0.003: vs = vs[4:] ; fs = [(0, 1, 2, 3)]
        me.from_pydata(vs, [], fs); me.materials.append(m); o = bpy.data.objects.new("sd", me); _col.objects.link(o); return o
    ns = 0
    for s in _D["surfaces"]:
        if not _near(s): continue
        key = s["primary"] if s["primary"] in _ph else _grp.get(s["group"], _fallback)
        kerb = s["zone"] in ("kerb", "kerb_return")
        _box(s["x"], s["y"], s["z"] + 0.018, s["yaw"], s["length"] + 0.03, s["width"], 0.14 if kerb else 0.0, _lmat(key, s.get("wet", 0.6)))
        ns += 1
    def _solid(name, rgba, rough, alpha=1.0):
        m = bpy.data.materials.new(name); m.use_nodes = True; b = m.node_tree.nodes["Principled BSDF"]
        b.inputs["Base Color"].default_value = rgba; b.inputs["Roughness"].default_value = rough; b.inputs["Alpha"].default_value = alpha
        return m
    _dm = {"puddle": _solid("SD_puddle", (0.015, 0.017, 0.02, 1), 0.02), "white": _solid("SD_paint", (0.75, 0.74, 0.68, 1), 0.45),
           "yellow": _solid("SD_yellow", (0.7, 0.52, 0.08, 1), 0.45), "dark": _solid("SD_dark", (0.03, 0.03, 0.03, 1), 0.3, 0.55),
           "moss": _solid("SD_moss", (0.06, 0.12, 0.03, 1), 0.8, 0.7), "leaf": _solid("SD_leaf", (0.2, 0.12, 0.04, 1), 0.7, 0.8)}
    nd = 0
    for d in _D["decals"]:
        if not _near(d): continue
        i = d["id"]
        m = _dm["puddle"] if "puddle" in i else _dm["yellow"] if "yellow" in i else _dm["white"] if ("paint" in i or "zebra" in i or "stop" in i or "dash" in i) else _dm["moss"] if "moss" in i else _dm["leaf"] if ("leaf" in i or "frond" in i or "litter" in i) else _dm["dark"]
        _box(d["x"], d["y"], d["z"] + 0.026, d["yaw"], d["l"], d["w"], 0.0, m); nd += 1
    _C = {_o.path.basename(f)[:-4]: f for f in _g.glob("/work/neon/glbcache/*.glb")}
    _KW = [("bollard", "UR_Bollard"), ("lantern", "UR_Lantern"), ("lamp", "UR_LampPost"), ("streetlight", "UR_LampPost"), ("light", "UR_LampPost"),
           ("sign", "UR_Sign"), ("crate", "UR_Crates"), ("pot", "UR_Pots"), ("planter", "UR_Pots"), ("bench", "UR_Bench"), ("palm", "UR_Palm"),
           ("tree", "UR_Plant"), ("plant", "UR_Plant"), ("rack", "UR_Rack"), ("tank", "UR_Tank"), ("barrel", "barrel_stove"), ("pipe", "UR_Pipe"),
           ("ac_", "UR_AC"), ("bag", "UR_Bags"), ("stool", "wooden_stool_01"), ("table", "round_wooden_table_01"), ("cabinet", "utility_box_01"),
           ("generator", "portable_generator")]
    _loaded = {}
    def _proto(nm):
        if nm in _loaded: return _loaded[nm]
        before = set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=_C[nm])
        pc = bpy.data.collections.new("SDP_" + nm)
        for ob in [o for o in bpy.data.objects if o not in before]:
            for c in list(ob.users_collection): c.objects.unlink(ob)
            pc.objects.link(ob)
        _loaded[nm] = pc; return pc
    np_ = nl = 0
    lits = []
    for p in _D["props"]:
        if not _near(p): continue
        nm = p["mesh"].split(":", 1)[1]
        if nm not in _C:
            key = (p["id"] + " " + nm).lower()
            nm = next((v for k, v in _KW if k in key and v in _C), None)
            if nm is None: continue
        if p.get("flush"): continue
        e = bpy.data.objects.new("sdp", None); e.instance_type = "COLLECTION"; e.instance_collection = _proto(nm)
        e.location = (p["x"], p["y"], p["z"] + p.get("mountOffsetZ", 0)); e.rotation_euler[2] = _m.radians(p["yaw"]); _col.objects.link(e); np_ += 1
        if p.get("lit"): lits.append(p)
    lits.sort(key=lambda p: _m.hypot(p["x"] - _ex, p["y"] - _ey))
    for p in lits[:60]:
        L = bpy.data.lights.new("sdl", "POINT"); L.energy = 120; L.color = (1.0, 0.74, 0.48); L.shadow_soft_size = 0.3
        o = bpy.data.objects.new("sdl", L); o.location = (p["x"], p["y"], p["z"] + p.get("mountOffsetZ", 0) + max(p["footprint"][2], 2.2)); _col.objects.link(o); nl += 1
    print("StreetDress inject", _TILE, "surfaces", ns, "decals", nd, "props", np_, "lights", nl, "kinds", len(_loaded), flush=True)
