"""Pictures of the executions on dressed people (people.py): blender -b -P film.py -- MOVE OUT [--at 1.0,2.2 | --range 0,4 --fps 24]
[--size 960x540] [--who man,tallman] [--cam yaw,degrees up[,lens,drift,near]] [--wall] [--part 0/2] [--weapon Name]. The blood, the cut neck and the loose head
stand in for the game's own (gore and loose things have their own films); bodies, clips, weapon path and hands are what the game draws."""
import argparse, math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from people import *
import rend as R, bpy, bmesh
from mathutils import Matrix, Vector

TEX = os.environ.get("EXECUTION_TEX", "/root/work/tex")
P = argparse.ArgumentParser(); P.add_argument("move"); P.add_argument("out"); P.add_argument("--at"); P.add_argument("--range"); P.add_argument("--fps", type=int, default=24); P.add_argument("--size", default="960x540"); P.add_argument("--who", default="man,tallman")
P.add_argument("--cam", default="-60,14"); P.add_argument("--wall", help="how far off and how turned"); P.add_argument("--part", default="0/1"); P.add_argument("--samples", type=int, default=10); P.add_argument("--weapon")
P.add_argument("--player", action="store_true", help="the camera of the player's own executions (UExecutionSubsystem::PickView, BlendCamera), in the open")
P.add_argument("--shots", help="from,yaw,degrees up,lens,near;...: cameras that stand still, each cut in at its time. Only what moves is drawn anew; shots.py puts it on the plates.")
a = P.parse_args(sys.argv[sys.argv.index("--") + 1:]); W, H = map(int, a.size.split("x")); os.makedirs(a.out, exist_ok=True); rng = np.random.default_rng(5)


def scan(name, scale=1., tint=None, bump=1., metal=0., rough=None, coords="Object"):
    """A scanned material (Poly Haven) laid on by position, with its grain."""
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); c = n.nodes.new("ShaderNodeTexCoord"); mp = n.nodes.new("ShaderNodeMapping"); mp.inputs["Scale"].default_value = (scale,) * 3; n.links.new(c.outputs[coords], mp.inputs[0])
    def t(k, cs):
        f = f"{TEX}/{name}_{k}_1k.jpg"
        if not os.path.exists(f): return None
        x = n.nodes.new("ShaderNodeTexImage"); x.image = R.img(f, cs); x.projection = "BOX"; x.projection_blend = .2; n.links.new(mp.outputs[0], x.inputs[0]); return x
    d, r, h = t("diff", "sRGB"), t("rough", "Non-Color"), t("nor_gl", "Non-Color")
    if d:
        out = d.outputs[0]
        if tint: x = n.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.blend_type = "MULTIPLY"; x.inputs[0].default_value = 1; x.inputs[7].default_value = (*tint, 1); n.links.new(out, x.inputs[6]); out = x.outputs[2]
        n.links.new(out, b.inputs["Base Color"])
    elif tint: b.inputs["Base Color"].default_value = (*tint, 1)
    if r and rough is None: n.links.new(r.outputs[0], b.inputs["Roughness"])
    elif rough is not None: b.inputs["Roughness"].default_value = rough
    if h and coords == "UV": x = n.nodes.new("ShaderNodeNormalMap"); x.inputs[0].default_value = bump; n.links.new(h.outputs[0], x.inputs[1]); n.links.new(x.outputs[0], b.inputs["Normal"])
    elif d: x = n.nodes.new("ShaderNodeBump"); x.inputs["Strength"].default_value = .35 * bump; x.inputs["Distance"].default_value = .01; n.links.new((r or d).outputs[0], x.inputs["Height"]); n.links.new(x.outputs[0], b.inputs["Normal"])
    b.inputs["Metallic"].default_value = metal; return m


def blood(name="blood", dark=1.):
    m = bpy.data.materials.new(name); m.use_nodes = True; n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); b.inputs["Base Color"].default_value = (.042 * dark, .0012, .0010, 1); b.inputs["Roughness"].default_value = .12
    t = n.nodes.new("ShaderNodeTexNoise"); t.inputs["Scale"].default_value = 60; x = n.nodes.new("ShaderNodeBump"); x.inputs["Strength"].default_value = .12; n.links.new(t.outputs[0], x.inputs["Height"]); n.links.new(x.outputs[0], b.inputs["Normal"]); return m


def soaked(m):
    """Blood on what is worn and on the skin: a painted share a vertex, its edge broken up."""
    n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); at = n.nodes.new("ShaderNodeAttribute"); at.attribute_name = "blood"; ns = n.nodes.new("ShaderNodeTexNoise"); ns.inputs["Scale"].default_value = 26; ns.inputs["Detail"].default_value = 6
    s = n.nodes.new("ShaderNodeMath"); s.operation = "MULTIPLY_ADD"; s.inputs[1].default_value = 2.4; n.links.new(at.outputs["Fac"], s.inputs[0]); q = n.nodes.new("ShaderNodeMath"); q.operation = "MULTIPLY"; q.inputs[1].default_value = -1.5; n.links.new(ns.outputs[0], q.inputs[0]); n.links.new(q.outputs[0], s.inputs[2])
    c = n.nodes.new("ShaderNodeClamp"); n.links.new(s.outputs[0], c.inputs[0]); src = b.inputs["Base Color"].links[0].from_socket; x = n.nodes.new("ShaderNodeMix"); x.data_type = "RGBA"; x.inputs[7].default_value = (.075, .002, .0015, 1); n.links.new(c.outputs[0], x.inputs[0]); n.links.new(src, x.inputs[6]); n.links.new(x.outputs[2], b.inputs["Base Color"])
    r = n.nodes.new("ShaderNodeMix"); r.inputs[2].default_value = b.inputs["Roughness"].default_value; r.inputs[3].default_value = .2; n.links.new(c.outputs[0], r.inputs[0]); n.links.new(r.outputs[0], b.inputs["Roughness"])


R.start(W, H, a.samples); sc = R.sc; sc.render.threads_mode = "FIXED"; sc.render.threads = int(os.environ.get("THREADS", 2))
for o in [o for o in sc.objects if o.type == "LIGHT"]: bpy.data.objects.remove(o)
w = sc.world.node_tree; e = w.nodes.new("ShaderNodeTexEnvironment"); e.image = bpy.data.images.load(TEX + "/sky.hdr"); bg = next(x for x in w.nodes if x.type == "BACKGROUND"); mp = w.nodes.new("ShaderNodeMapping"); mp.inputs["Rotation"].default_value = (0, 0, 2.4); tc = w.nodes.new("ShaderNodeTexCoord")
w.links.new(tc.outputs["Generated"], mp.inputs[0]); w.links.new(mp.outputs[0], e.inputs[0]); w.links.new(e.outputs[0], bg.inputs[0]); bg.inputs[1].default_value = .8
sun = bpy.data.objects.new("sun", bpy.data.lights.new("sun", "SUN")); sun.data.energy = 3.2; sun.data.angle = .03; sun.data.color = (1, .93, .82); sun.rotation_euler = (math.radians(48), 0, math.radians(-35)); sc.collection.objects.link(sun)
# The ground: a hand's breadth of real unevenness far off, flat where they lie.
bpy.ops.mesh.primitive_grid_add(x_subdivisions=160, y_subdivisions=160, size=40); g = bpy.context.object; me = g.data; co = np.zeros(len(me.vertices) * 3, "f4"); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3); far = np.clip((np.hypot(co[:, 0], co[:, 1]) - 2.5) / 4, 0, 1)
co[:, 2] = far * (.09 * np.sin(co[:, 0] * 1.3 + 1) * np.cos(co[:, 1] * 1.1) + .05 * np.sin(co[:, 0] * 3.1) * np.sin(co[:, 1] * 2.7 + 2)); me.vertices.foreach_set("co", co.ravel()); me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); g.data.materials.append(scan("brown_mud_02", .42, bump=1.6))


def wall_at(y, turn=0., long=14., gap=None):
    bpy.ops.mesh.primitive_cube_add(size=1); o = bpy.context.object; o.scale = (long, .3, 3.2); o.rotation_euler = (0, 0, turn); o.location = Matrix.Rotation(turn, 3, "Z") @ Vector((0, y, 1.0)); o.data.materials.append(scan("castle_brick_07", 1.)); bpy.ops.object.transform_apply(scale=True); return o


pair = Haul(a.move, *a.who.split(",")) if a.move.endswith(".log") else Pair(a.move, *a.who.split(",")); [wall_at(*w) for w in ((5.5, .12), (7.5, -1.35), (-8., .2, 9.)) if pair.name != "Haul"]
if a.wall: wall_at(*map(float, a.wall.split(",")), 9.)
GROUND = [o for o in sc.objects if o.type == "MESH"]

# Weapons: turned and forged shapes, the grip's middle at 0 and the weapon along +x, the edge towards +y.
MET, WOOD, LEA, DARK = scan("metal_plate", 5, (.80, .80, .82), .5, 1.), scan("dark_wood", 4, None, 1.), scan("brown_leather", 7, (.10, .055, .03), 1.5, 0.), scan("rusty_metal_02", 5, (.30, .30, .32), .6, .9)


def solid(name, rows, mat, sides=4, edge=None):
    """Rows of (along, half width, half thickness[, sideways]); sides 4 is a blade's diamond, more a round bar."""
    v, f = [], []
    for x, wd, th, *s in rows:
        for k in range(sides): q = 2 * math.pi * k / sides; v.append((x, wd * math.cos(q) + (s[0] if s else 0), th * math.sin(q)))
    for i in range(len(rows) - 1):
        for k in range(sides): f.append((sides * i + k, sides * i + (k + 1) % sides, sides * (i + 1) + (k + 1) % sides, sides * (i + 1) + k))
    f += [tuple(range(sides))[::-1], tuple(range(len(v) - sides, len(v)))]; me = bpy.data.meshes.new(name); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new(name, me); sc.collection.objects.link(o)
    if sides > 4: me.polygons.foreach_set("use_smooth", [len(p.vertices) == 4 for p in me.polygons])
    return o


def block(name, x0, x1, wd, th, mat, bevel=.008, side=0.):
    bpy.ops.mesh.primitive_cube_add(size=1); o = bpy.context.object; o.name = name; o.scale = (x1 - x0, 2 * wd, 2 * th); o.location = ((x0 + x1) / 2, side, 0); bpy.ops.object.transform_apply(location=True, scale=True); o.data.materials.append(mat); b = o.modifiers.new("b", "BEVEL"); b.width = bevel; b.segments = 2; return o


def plate(name, pts, th, mat):
    """A flat outline (along, sideways) drawn to an edge on its far side."""
    n = len(pts); v = [(x, y, th * t) for x, y, t in pts] + [(x, y, -th * t) for x, y, t in pts]; f = [tuple(range(n)), tuple(range(2 * n - 1, n - 1, -1))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i)[::-1] for i in range(n)]
    me = bpy.data.meshes.new(name); me.from_pydata(v, [], f); me.materials.append(mat); o = bpy.data.objects.new(name, me); sc.collection.objects.link(o); return o


def make(kind, which):
    grip = lambda x0, x1, r=.015: solid("grip", [(x0 + (x1 - x0) * i / 24, r * (1 + .07 * (i % 2)), r * .85 * (1 + .07 * (i % 2))) for i in range(25)], LEA, 10)
    if kind in ("Slash", "TwoSlash"):
        L, b, _ = ARMS[kind]; two = kind == "TwoSlash"; w0 = .026 if two else .029
        return [grip(-b + .03, .05), solid("pommel", [(-b - .01, .006, .006), (-b, .021, .019), (-b + .02, .024, .021), (-b + .035, .015, .013)], DARK, 12), solid("guard", [(.045, .010, .010), (.05, .10 if two else .05, .012), (.066, .10 if two else .05, .012), (.071, .012, .010)], DARK, 8),
                solid("blade", [(.066, w0, .0055), (L * .55, w0 * .9, .005), (L * .86, w0 * .68, .004), (L * .95, w0 * .42, .003), (L, .0008, .0006)], MET), solid("fuller", [(.07, .007, .0062), (L * .62, .005, .0052)], DARK)]
    if kind == "Blunt":
        out = [solid("haft", [(-.12, .017, .017), (.1, .015, .015), (.50, .016, .016)], WOOD, 12), grip(-.10, .09, .018), solid("core", [(.46, .020, .020), (.50, .034, .034), (.64, .036, .036), (.67, .018, .018), (.69, .006, .006)], DARK, 14)]
        for k in range(6):
            o = plate("flange", [(.49, .030, 1), (.53, .072, .5), (.60, .080, .4), (.65, .050, .7), (.655, .030, 1)], .006, MET); o.data.transform(Matrix.Rotation(k * math.pi / 3, 4, "X")); out.append(o)
        return out
    if kind == "TwoBlunt": return [solid("haft", [(-.52, .019, .017), (-.1, .017, .015), (.80, .018, .016)], WOOD, 14), grip(-.42, -.12, .019), block("head", .70, .86, .125, .062, DARK, .014), block("band", .73, .83, .085, .066, MET, .006), solid("cap", [(.855, .026, .024), (.885, .022, .020), (.89, .006, .006)], MET, 12)]
    if kind == "Spear": return [solid("haft", [(-.92, .010, .010), (-.88, .015, .015), (.86, .0145, .0145)], WOOD, 14), solid("socket", [(.80, .018, .018), (.88, .016, .016), (.92, .009, .009)], DARK, 12), solid("point", [(.90, .008, .008), (.955, .036, .007), (1.0, .031, .006), (1.09, .010, .003), (1.12, .0006, .0006)], MET), grip(-.06, .06, .0165), solid("butt", [(-.98, .002, .002), (-.92, .013, .013), (-.86, .016, .016)], DARK, 10)]
    if kind in ("Axe", "TwoAxe"):
        L, b, _ = ARMS[kind]; k = 1.35 if kind == "TwoAxe" else 1.; out = [solid("haft", [(-b, .021, .014), (-b * .7, .016, .012), (0, .016, .0125), (L - .02, .017, .0125), (L + .05, .018, .013)], WOOD, 12), block("eye", L - .055 * k, L + .035 * k, .034, .024, DARK, .008)]
        out.append(plate("bit", [(L - .045 * k, .02, 1), (L - .030 * k, .06 * k, .7), (L - .10 * k, .135 * k, .05), (L - .03 * k, .150 * k, .05), (L + .05 * k, .145 * k, .05), (L + .085 * k, .125 * k, .05), (L + .030 * k, .06 * k, .7), (L + .025 * k, .02, 1)], .018, MET)); out.append(block("poll", L - .03, L + .02, .022, .018, DARK, .005, -.045)); return out
    if kind == "Pistol": # the bore is a little over the fist
        out = [block("slide", -.045, .175, .0165, .013, DARK, .004, .055), block("frame", -.02, .15, .010, .012, MET, .003, .034), solid("barrel", [(.17, .0075, .0075, .055), (.19, .0075, .0075, .055)], MET, 14), block("sight", .150, .158, .003, .002, MET, .001, .074), block("rear", -.040, -.030, .004, .008, MET, .001, .074)]
        s = block("butt", -.016, .022, .050, .0135, LEA, .006, -.005); s.data.transform(Matrix.Rotation(.18, 4, "Z")); return out + [s, plate("guardrail", [(.022, .024, 1), (.062, .024, 1), (.062, .000, 1), (.056, .000, 1), (.054, .019, 1), (.022, .019, 1)], .004, DARK)]
    if kind == "Gun":
        out = [solid("barrel", [(.10, .010, .010, .055), (.56, .0085, .0085, .055)], DARK, 14), solid("brake", [(.54, .014, .014, .055), (.60, .014, .014, .055)], MET, 14), block("body", -.09, .16, .026, .018, DARK, .006, .045), block("fore", .13, .42, .021, .020, WOOD, .008, .035), block("stock", -.36, -.07, .030, .017, WOOD, .012, .015), block("plate", -.375, -.355, .055, .019, DARK, .006, -.01), block("sight", .51, .52, .012, .003, MET, .001, .075), block("mag", .04, .10, .045, .013, DARK, .005, -.015)]
        s = block("grip", -.02, .022, .045, .015, WOOD, .006, -.005); s.data.transform(Matrix.Rotation(.3, 4, "Z")); return out + [s, block("rail", -.05, .13, .004, .010, MET, .002, .074)]
    return []


arm = make(pair.kind, a.weapon); WET = {"sever", "throat", "stab", "chop", "saw", "crush", "bash", "crack"}
EDGED = pair.kind in ("Slash", "TwoSlash", "Axe", "TwoAxe", "Spear")
killer = R.Fig(pair.k.b.b); beats = [(b["at"], b["cue"]) for b in pair.m["beats"]]; cue = pair.cues; sever = cue.get("sever"); crush = cue.get("crush"); FACE = {}


def expression(person):
    """The skin's own offsets for a face in terror (MakeHuman's units), and the eyes pressed shut."""
    from body import T, B
    n = len(B["coord"]); out = np.zeros((n, 3)); k = 18. * person.h / 16.5
    for u, w in (("mouth-open", .75), ("mouth-retraction", .7), ("eyebrows-left-inner-up", 1.), ("eyebrows-right-inner-up", 1.), ("eye-left-opened-up", .6), ("eye-right-opened-up", .6), ("neck-platysma", .7), ("mouth-depression", .4)):
        q = f"targets/expression/units/caucasian/{u}"
        if q + ".index" in T.files: out[T[q + ".index"]] += T[q + ".vector"] * (w * 1e-3) * k
    return np.stack([out[:, 0], -out[:, 2], out[:, 1]], -1) * .1


class Victim(R.Fig):
    """The other body: its face can show fear, it bleeds, and its head can come off or be broken."""
    def __init__(s, person):
        s.p = person; b = dict(person.b.b); H = b["head"]; neck, head = H[I["neck_01"]], H[I["head"]]; up = unit(head - neck); s.cut = neck + (head - neck) * .42; s.up = up; b["parts"] = [dict(p) for p in b["parts"]]
        super().__init__(b); s.fear = expression(person); s.split = None; s.rest = [np.array(p["v"], float) for p in b["parts"]]
        for o, v in zip(s.o, s.rest):
            for m in o.data.materials: soaked(m) if m.node_tree.nodes.get("Attribute") is None else None
            o.data.attributes.new("blood", "FLOAT", "POINT")
        if sever: s.split = s.halves()

    def halves(s):
        """Every part of it that crosses the cut, in two; the skin's cut ends closed with the flesh of a neck."""
        out = []
        for i, (o, p) in enumerate(zip(list(s.o), s.b["parts"])):
            side = (s.rest[i] - s.cut) @ s.up; near = np.linalg.norm(np.cross(s.rest[i] - s.cut, s.up), axis=1) < .13
            if not (side > 0).any(): out.append(None); continue
            pieces = []; at = s.cut - s.up * (9 if "/hair/" in p.get("dir", "") else 0)  # hair grows on the head and goes with it, however long
            for sign in (1, -1):
                bm = bmesh.new(); bm.from_mesh(o.data); bmesh.ops.bisect_plane(bm, geom=bm.verts[:] + bm.edges[:] + bm.faces[:], dist=1e-5, plane_co=Vector(at), plane_no=Vector(s.up * -sign), clear_outer=True)
                me = o.data.copy(); bm.to_mesh(me); bm.free(); q = o.copy(); q.data = me; sc.collection.objects.link(q); v = np.array([x.co for x in me.vertices]).reshape(-1, 3)
                if len(v) == 0: pieces.append(None); bpy.data.objects.remove(q); continue
                d = np.empty((len(v), 2), int); g = np.empty((len(v), 2))
                for lo in range(0, len(v), 4000): dd = ((v[lo:lo + 4000, None] - s.rest[i][None]) ** 2).sum(-1); idx = np.argpartition(dd, 1, 1)[:, :2]; d[lo:lo + 4000] = idx; g[lo:lo + 4000] = np.sqrt(np.take_along_axis(dd, idx, 1))
                wt = 1 / (g + 1e-6); wt /= wt.sum(1, keepdims=True); pieces.append(dict(o=q, v=v, W=(p["W"][d] * wt[..., None]).sum(1), sign=sign)); q.hide_render = True
            out.append(pieces)
        s.caps = []
        for sign, pc in zip((1, -1), out[0]):
            v = pc["v"]; rim = np.abs((v - s.cut) @ s.up) < 2e-4; r = v[rim]; r = r[np.linalg.norm(r - s.cut, axis=1) < .12]; c = r.mean(0); x = unit(np.cross(s.up, [1., 0, 0])); y = np.cross(s.up, x); an = np.arctan2((r - c) @ y, (r - c) @ x); r = r[np.argsort(an)]; an = np.sort(an)
            rad = np.linalg.norm(r - c, axis=1); n = 48; q = np.linspace(-np.pi, np.pi, n, endpoint=False); rr = np.interp(q, an, rad, period=2 * np.pi); rings = 9; V, F, U = [c + s.up * sign * -.004], [], [(.75, .5)]
            for j in range(1, rings + 1):
                for k in range(n): f = j / rings; bump = (.004 * np.sin(5 * q[k] + j) + rng.normal() * .0018) * (1 - f) - .010 * (1 - f * f) * -1; V.append(c + (x * np.cos(q[k]) + y * np.sin(q[k])) * rr[k] * f * (1.012 if j == rings else 1) - s.up * sign * -bump * .6); U.append((.75 + .25 * .86 * f * np.cos(q[k]), .5 + .5 * .86 * f * np.sin(q[k])))
            F += [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)]
            for j in range(rings - 1): F += [(1 + j * n + k, 1 + (j + 1) * n + k, 1 + (j + 1) * n + (k + 1) % n, 1 + j * n + (k + 1) % n) for k in range(n)]
            me = bpy.data.meshes.new("cap"); me.from_pydata([tuple(z) for z in V], [], F); uv = me.uv_layers.new(); idx = np.zeros(len(me.loops), int); me.loops.foreach_get("vertex_index", idx); uv.data.foreach_set("uv", np.array(U, "f4")[idx].ravel()); me.polygons.foreach_set("use_smooth", [True] * len(F))
            m = bpy.data.materials.new("cut"); m.use_nodes = True; N = m.node_tree; b = next(z for z in N.nodes if z.type == "BSDF_PRINCIPLED"); t = N.nodes.new("ShaderNodeTexImage"); t.image = R.img(TEX + "/cut.png"); N.links.new(t.outputs[0], b.inputs["Base Color"]); b.inputs["Roughness"].default_value = .22; me.materials.append(m)
            o = bpy.data.objects.new("cap", me); sc.collection.objects.link(o); o.hide_render = True; Wc = np.zeros((len(V), len(BONES))); Wc[:, I["neck_01"]] = 1; s.caps.append(dict(o=o, v=np.array(V), W=Wc, sign=sign))
        return out

    def soak(s, where, much, wide):
        """Blood spread about a place on the body at rest."""
        for i, o in enumerate(s.o):
            f = np.clip(1.25 - np.linalg.norm(s.rest[i] - where, axis=1) / max(wide, 1e-3), 0, 1) * much; s.stain[i] = np.maximum(s.stain[i], f)

    def show(s, D, X, fear, broken=None, head=None):
        """broken: (how much, the way of the blow, where): the skull given in. head: (turn, place) of the loose head's cut, once it is off."""
        H = s.b["head"]; parts = s.b["parts"]
        def put(o, v, Wt, D, X):
            q = np.zeros_like(v)
            for n in np.nonzero(Wt.max(0) > 1e-4)[0]: m = Wt[:, n] > 1e-4; q[m] += Wt[m, n][:, None] * ((v[m] - H[n]) @ D[n].T + X[n])
            if broken is not None and broken[0] > 0:
                u, way, c = broken; hd = Wt[:, I["head"]]; side = unit(np.cross(way, [.3, .2, 1.])); up = np.cross(side, way); r = q - c; al = r @ way; out = np.linalg.norm(r - np.outer(al, way), axis=1)
                gone = u * hd * np.clip(1.15 - out / (.16 * s.p.h), 0, 1); lump = .012 * np.sin(q @ side * 95) * np.sin(q @ up * 80 + 1); low = c @ way + .055 * s.p.h; tgt = np.minimum(low, q @ way + .16 * gone) ; q = q + np.outer((np.maximum(q @ way, low - .055 + lump) - q @ way) * gone, way) + (r - np.outer(al, way)) * (.35 * u * hd * np.clip(1.4 - out / (.2 * s.p.h), 0, 1))[:, None]
                q[:, 2] = np.maximum(q[:, 2], .006)
            o.data.vertices.foreach_set("co", q.astype("f4").ravel()); o.data.update()
        rest0 = s.rest[0] + (s.fear[:len(s.rest[0])] * fear if fear > 0 else 0)
        for i, (o, p) in enumerate(zip(s.o, parts)):
            off = head is not None and s.split[i] is not None; o.hide_render = off
            o.data.attributes["blood"].data.foreach_set("value", s.stain[i].astype("f4"))
            if not off: put(o, rest0 if i == 0 else s.rest[i], p["W"], D, X); continue
            for pc in s.split[i]:
                if pc is None: continue
                pc["o"].hide_render = False; at = pc["o"].data.attributes.get("blood") or pc["o"].data.attributes.new("blood", "FLOAT", "POINT"); d = np.linalg.norm(pc["v"] - s.cut, axis=1); at.data.foreach_set("value", np.clip(1.15 - d / (.13 if pc["sign"] > 0 else .22), 0, 1).astype("f4")); s.half(pc, put, D, X, head)
        for c in getattr(s, "caps", []): c["o"].hide_render = head is None; s.half(c, put, D, X, head) if head is not None else None

    def half(s, pc, put, D, X, head):
        if pc["sign"] < 0: put(pc["o"], pc["v"], pc["W"], D, X)
        else: M, at = head; pc["o"].data.vertices.foreach_set("co", ((pc["v"] - s.cut) @ M.T + at).astype("f4").ravel()); pc["o"].data.update()


victim = Victim(pair.v); BL = blood(); drops = []


class Pool:
    """Blood spreading on the ground from under a place."""
    def __init__(s, seed):
        r = np.random.default_rng(seed); n = 96; s.q = np.linspace(0, 2 * np.pi, n, endpoint=False); s.e = 1 + sum(r.uniform(.03, .16) / k ** .6 * np.sin(k * s.q + r.uniform(0, 6)) for k in range(2, 12)); me = bpy.data.meshes.new("pool"); me.from_pydata([(0, 0, 0)] * (3 * n + 1), [], [(0, 1 + k, 1 + (k + 1) % n) for k in range(n)] + [(1 + j * n + k, 1 + (j + 1) * n + k, 1 + (j + 1) * n + (k + 1) % n, 1 + j * n + (k + 1) % n) for j in range(2) for k in range(n)])
        me.polygons.foreach_set("use_smooth", [True] * len(me.polygons)); me.materials.append(BL); s.o = bpy.data.objects.new("pool", me); sc.collection.objects.link(s.o)
    def set(s, x, y, r):
        s.o.hide_render = bool(r < .01); e = s.e ** min(1.6, .6 + r * 2); V = [(x, y, .006)] + [(x + r * f * np.cos(q) * g, y + r * f * np.sin(q) * g, h) for f, h in ((.8, .006), (.96, .005), (1., .0005)) for q, g in zip(s.q, e)]; s.o.data.vertices.foreach_set("co", np.array(V, "f4").ravel()); s.o.data.update()


ball = bpy.data.meshes.new("drop"); bm = bmesh.new(); bmesh.ops.create_icosphere(bm, subdivisions=2, radius=1.); bm.to_mesh(ball); bm.free(); ball.materials.append(BL); ball.polygons.foreach_set("use_smooth", [True] * len(ball.polygons)); blot = bpy.data.meshes.new("blot"); bm = bmesh.new(); bmesh.ops.create_circle(bm, cap_ends=True, segments=14, radius=1.); bm.to_mesh(blot); bm.free(); blot.materials.append(BL)


def spray(t0, at, way, n, speed, wide, size=.006, lasts=.05):
    """Drops thrown from a place; each falls and leaves a blot."""
    for _ in range(n):
        v = way * speed * rng.uniform(.35, 1.1) + rng.normal(size=3) * wide; t = t0 + rng.uniform(0, lasts); h = max(at[2], .02); fall = (v[2] + math.sqrt(v[2] ** 2 + 19.6 * h)) / 9.8; o = bpy.data.objects.new("d", ball); q = bpy.data.objects.new("b", blot); sc.collection.objects.link(o); sc.collection.objects.link(q); r = size * .55 * rng.lognormal(0, .45); drops.append((t, np.array(at) + rng.normal(size=3) * .01, v, t + fall, r, o, q))


def drops_at(t):
    for t0, p, v, t1, r, o, q in drops:
        o.hide_render = bool(not t0 <= t < t1); q.hide_render = bool(t < t1)
        if t0 <= t < t1: u = t - t0; o.location = p + v * u - np.array([0, 0, 4.9 * u * u]); s = v - np.array([0, 0, 9.8 * u]); L = np.linalg.norm(s); o.scale = (r, r, r * (1 + .22 * L)); o.rotation_euler = Vector(s).to_track_quat("Z", "Y").to_euler()
        elif t >= t1: e = p + v * (t1 - t0); k = np.hypot(*v[:2]); o.hide_render = True; q.location = (e[0], e[1], .0035); q.scale = (r * (2 + .9 * k), r * 2.1, 1); q.rotation_euler = (0, 0, math.atan2(v[1], v[0]))


# What happens to the body, and the loose head's way: with the hand that holds it, then flung.
OUT = {}
def seen(t):
    k = round(t * 1000)
    if k not in OUT: OUT[k] = pair.at(t)
    return OUT[k]
def cutframe(D, X, H): return D[I["head"]], X[I["head"]] + D[I["head"]] @ (victim.cut - H[I["head"]])


HV = pair.v.H; HK = I["hand_l"]; toss = cue.get("toss"); hold = None; flight = []
if sever:
    o = seen(sever - 1e-3); M0, c0 = cutframe(*o["V"], HV)
    if toss: o1 = seen(sever + .02); Dk, Xk = o1["K"]; hold = (Dk[HK].T @ M0, Dk[HK].T @ (c0 - Xk[HK]))
def head_at(t):
    if not sever or t < sever: return None
    if toss and t < toss: Dk, Xk = seen(t)["K"]; return Dk[HK] @ hold[0], Xk[HK] + Dk[HK] @ hold[1]
    if not flight:
        if toss: M, c = head_at(toss - 1e-4); M1, c1 = head_at(toss - .06); v = (c - c1) / .06; v = v * min(1, 5. / max(1e-6, np.linalg.norm(v))) + [0, 0, .6]; sp = np.array([3., 5., 1.])
        else: M, c = M0, c0; w = seen(sever); g0, g1 = seen(sever - .03)["weapon"], w["weapon"]; tip = lambda q: q[0] + q[1] * pair.arm[0] * .8; v = unit((tip(g1) - tip(g0)) * [1, 1, .1]) * 1.5 + np.array([.5, 0, 1.3]); sp = np.cross(Z, v) * 2.4
        ball_c = victim.up * .13 * pair.v.h; dt = 1 / 240.; p = c + M @ ball_c; r = .098 * pair.v.h; tt = toss or sever; M = M.copy()
        for i in range(int((pair.T + 3 - tt) / dt)):
            flight.append((M.copy(), p - M @ ball_c)); v = v - [0, 0, 9.8 * dt]; p = p + v * dt
            if p[2] < r:
                p[2] = r; hit = -v[2]; v = np.array([v[0], v[1], hit * .22 if hit > .5 else 0.]); roll = np.cross(Z, v) / r; sp += (roll - sp) * .25; d = max(0, 1 - 2.2 * dt); v[:2] *= d; sp = sp * d
                # It ends on the heavy side of the face, not on its chin.
                if np.hypot(*v[:2]) < .25: v[:2] *= .97; sp *= .95
            ang = np.linalg.norm(sp) * dt
            if ang > 1e-6: M = partly_axis(sp, ang) @ M
    return flight[min(len(flight) - 1, int((t - (toss or sever)) * 240))]
def partly_axis(ax, ang): v = unit(ax); K = np.array([[0, -v[2], v[1]], [v[2], 0, -v[0]], [-v[1], v[0], 0]]); return np.eye(3) + np.sin(ang) * K + (1 - np.cos(ang)) * K @ K


wound = {"stab": "spine_03", "throat": "neck_01", "sever": "neck_01", "saw": "neck_01", "chop": "neck_01", "crush": "head", "crack": "head", "bash": "head", "last_punch": "head", "punch": "head", "shot": "head", "pull": "spine_03", "push": "spine_02"}; bleeding = []
for t, c in beats:
    if c not in wound: continue
    o = seen(t); X = o["V"][1]; w = o["weapon"]; at = X[I[wound[c]]] + [0, 0, .04]; way = np.array([0, 0, .6])
    if c in ("sever",): spray(t, at, np.array([.4, 0, .9]), 60, 2.2, .7, .007, .5); spray(t + .3, at, np.array([.5, 0, .7]), 40, 1.6, .4, .007, .9)
    elif c in ("throat", "saw"): spray(t, at - [0, 0, .06], np.array([.7, 0, -.1]), 50 if c == "throat" else 14, 1.9, .5, .006, .5)
    elif c in ("stab", "pull", "chop", "push"): spray(t, at, np.array([0, 0, 1.]), 26, 1.5, .5, .005, .12)
    elif c == "crush": spray(t, at, np.array([0, 0, .5]), 90, 1.6, 1.4, .007, .08)
    elif c == "shot": d = w[1]; spray(t, at + d * .08, unit(d * [1, 1, .1] + [0, 0, .3]), 60, 2.4, .8, .005, .04)
    elif c in ("bash", "crack", "punch", "last_punch"): spray(t, at, np.array([.2, 0, .6]), 18 if c != "punch" else 6, 1.5, .8, .005, .05)
    bleeding.append((t, c))
pool = Pool(3); lens = a.cam.split(","); yaw, high = map(float, lens[:2]); foc = float(lens[2]) if len(lens) > 2 else 40.; turnby = float(lens[3]) if len(lens) > 3 else 5.; near = float(lens[4]) if len(lens) > 4 else 1.; aim = None


def framing(t):
    """The middle of the two and how far off all of both is seen: over the second around, so that the camera drifts and never jumps."""
    P = [];
    for q in np.linspace(max(0, t - .8), min(pair.T, t + .8), 9): o = seen(q); P += [o["K"][1][I[n]] for n in ("head", "foot_l", "foot_r", "hand_l", "hand_r")] + [o["V"][1][I[n]] for n in ("head", "head", "spine_03", "spine_03", "pelvis", "hand_l", "hand_r")] + [o["K"][1][I["head"]] + [0, 0, .2]]
    P = np.array(P); lo, hi = P.min(0), P.max(0); return (lo + hi) / 2, np.linalg.norm(hi - lo) / 2
FRAMES = [framing(t) for t in np.arange(0, pair.T + .01, .2)]
SHOTS = [tuple(map(float, x.split(","))) for x in a.shots.split(";")] if a.shots else []; PLATE = {}; from bpy_extras.object_utils import world_to_camera_view


def aimed(n):
    """A camera that sees all of both from its time to the next one's."""
    t0, yaw, high, foc, near = SHOTS[n]; t1 = SHOTS[n + 1][0] if n + 1 < len(SHOTS) else pair.T; F = [FRAMES[i] for i in range(int(t0 / .2), min(len(FRAMES), int(math.ceil(t1 / .2)) + 1))]
    lo, hi = np.min([m - r * .55 for m, r in F], 0), np.max([m + r * .55 for m, r in F], 0); mid = (lo + hi) / 2; mid[2] *= .93; wide = max(max(r for _, r in F), np.linalg.norm(hi - lo) / 2)
    dist = near * wide * .98 / math.sin(math.atan(18. * min(1, H / W) / foc)); q, tilt = math.radians(yaw), math.radians(high); at = Vector((mid[0] + dist * math.cos(q) * math.cos(tilt), mid[1] + dist * math.sin(q) * math.cos(tilt), mid[2] + dist * math.sin(tilt))); to = Vector(mid)
    if sc.camera is None: R.cam(at, to, foc)
    sc.camera.data.lens = foc; sc.camera.location = at; sc.camera.rotation_euler = (to - at).to_track_quat("-Z", "Y").to_euler(); bpy.context.view_layer.update()


VIEW = {}
def players(t):
    """From behind the shoulder, where the game's own camera is, into the view it picks: same numbers as ExecutionSubsystem.cpp."""
    spot = lambda q: np.array([*pair.place(pair.m["killer"], q)[0], 0.]); mid = lambda q: (spot(q) + np.array([*pair.place(pair.m["victim"], q)[0], 0.])) / 2 + [0, 0, .86 * pair.k.h / 1.7]
    turn = pair.place(pair.m["killer"], 0)[1] - math.pi / 2; fwd = np.array([math.cos(turn), math.sin(turn), 0]); side = np.array([fwd[1], -fwd[0], 0]); eye = spot(0) - fwd * 2.7 + side * .45 + [0, 0, 1.75]; look = eye + fwd * 4 - [0, 0, .9]
    if not VIEW:
        m = mid(0); line = unit((spot(0) - [*pair.place(pair.m["victim"], 0)[0], 0]) * [1, 1, 0]); now = math.atan2(*(eye - m)[[1, 0]]); best = 0
        for i in range(16):
            y = now + 2 * math.pi * i / 16; out = np.array([math.cos(y), math.sin(y), 0]); far = abs((y - now + math.pi) % (2 * math.pi) - math.pi) / math.pi; score = 2.25 + .6 * (1 - abs(out @ line)) + .35 * (out @ fwd) - .7 * far
            if score > best: best = score; VIEW["yaw"] = y
    y = VIEW["yaw"] + math.radians(5 * t); near = 4.20 - (min(.25, .05 * t) if pair.name.endswith("Long") else 0); m = mid(t); u = min(1, t / .75); u = u * u * (3 - 2 * u)
    f = eye - m; y0 = math.atan2(f[1], f[0]); r = y0 + u * ((y - y0 + math.pi) % (2 * math.pi) - math.pi); d = np.hypot(*f[:2]) * (1 - u) + near * u; at = m + [math.cos(r) * d, math.sin(r) * d, f[2] * (1 - u) + .40 * u]; look = eye + unit(look - eye) * np.linalg.norm(f); v = min(1, 2 * u); to = look * (1 - v) + m * v
    return Vector(at), Vector(to), 18 / math.tan(math.radians((80 * (1 - u) + 60 * u) / 2))


def still(k, t, o, Xk, Xv):
    n = max(i for i, x in enumerate(SHOTS) if x[0] <= t + 1e-6); r = sc.render
    if PLATE.get("n") != n:
        # The place without anybody, drawn well once a shot.
        PLATE["n"] = n; aimed(n); hid = [(q, q.hide_render) for q in sc.objects if q.type == "MESH" and q not in GROUND]
        for q, _ in hid: q.hide_render = True
        r.use_border = False; sc.cycles.samples = 48; f = f"{a.out}/plate{n}.png"
        if pi == 0 or not os.path.exists(f): r.image_settings.file_format = "PNG"; R.shot(f)
        r.image_settings.file_format = "JPEG"; r.image_settings.quality = 97; sc.cycles.samples = a.samples
        for q, h in hid: q.hide_render = h
        r.use_border = r.use_crop_to_border = True
    P = []
    for q in sc.objects:
        if q.type != "MESH" or q.hide_render or q in GROUND: continue
        if len(q.data.vertices) < 500: P += [q.matrix_world @ Vector(c) for c in q.bound_box]; continue
        co = np.empty(len(q.data.vertices) * 3, "f4"); q.data.vertices.foreach_get("co", co); P += [q.matrix_world @ Vector(c) for c in co.reshape(-1, 3)[::23]]
    ray = sun.matrix_world.to_3x3() @ Vector((0, 0, -1)); P += [p + ray * (p.z / -ray.z) for p in P if p.z > 0]; U = np.array([world_to_camera_view(sc, sc.camera, p)[:2] for p in P]); m = np.array([36 / W, 36 / H])
    lo, hi = np.clip(U.min(0) - m, 0, 1), np.clip(U.max(0) + m, 0, 1); x0, y0 = int(lo[0] * W), int(lo[1] * H); x1, y1 = int(math.ceil(hi[0] * W)), int(math.ceil(hi[1] * H)); r.border_min_x, r.border_min_y, r.border_max_x, r.border_max_y = x0 / W + 1e-6, y0 / H + 1e-6, x1 / W - 1e-6, y1 / H - 1e-6
    R.shot(f"{a.out}/{k:04d}_{n}_{x0}_{H - y1}.jpg")
stained = [m for o in arm for m in o.data.materials]; tipblood = [solid("wet", [(pair.arm[0] * f, .031 * k, .0072 * k) for f, k in ((.45, .5), (.6, 1.), (.85, .85), (.97, .4))], BL)] if pair.kind in ("Slash", "TwoSlash") else []
if tipblood:
    m = blood("smear"); n = m.node_tree; b = next(x for x in n.nodes if x.type == "BSDF_PRINCIPLED"); ns = n.nodes.new("ShaderNodeTexNoise"); ns.inputs["Scale"].default_value = 45; ns.inputs["Detail"].default_value = 5; q = n.nodes.new("ShaderNodeMath"); q.operation = "GREATER_THAN"; q.inputs[1].default_value = .5; c = n.nodes.new("ShaderNodeTexCoord"); n.links.new(c.outputs["Object"], ns.inputs[0]); n.links.new(ns.outputs[0], q.inputs[0]); n.links.new(q.outputs[0], b.inputs["Alpha"]); tipblood[0].data.materials[0] = m
if a.at: when = [float(x) for x in a.at.split(",")]
else: s0, e0 = map(float, (a.range or f"0,{pair.T}").split(",")); when = [s0 + i / a.fps for i in range(int((e0 - s0) * a.fps))]
pi, pn = map(int, a.part.split("/")); first = next((t for t, c in bleeding if c != "punch"), 1e9); dead = next((b["at"] for b in pair.m["beats"] if b.get("kill")), 1e9)
for k, t in enumerate(when):
    if k % pn != pi: continue
    o = seen(t); Dv, Xv = o["V"]; Dk, Xk = o["K"]; killer.set(Dk, Xk); u = np.clip((t - first) / 3.5, 0, 1); victim.stain = [np.zeros(len(v)) for v in victim.rest]
    for tb, c in bleeding:
        if t >= tb: g = np.clip((t - tb) / 2.5, 0, 1); at = victim.cut if c in ("throat", "sever", "saw", "chop") else HV[I[wound[c]]]; victim.soak(at + (np.array([0, .10, 0]) if c in ("stab", "pull", "push") else 0), 1., (.05 if c == "punch" else .07) + (.16 if EDGED else .06) * g)
    fear = 0. if t > dead + .5 else min(1., .35 + .9 * np.clip(t / 1.2, 0, 1)) * (1 - np.clip((t - dead) / .5, 0, 1)); hd = head_at(t); br = None
    if crush and t >= crush - .01: w = seen(crush)["weapon"]; way = np.array([0., 0, -1.]); br = (np.clip((t - crush + .01) / .05, 0, 1) * .9, way, seen(max(t, crush))["V"][1][I["head"]] + Dv[I["head"]] @ np.array([0, 0, .09]) * pair.v.h)
    victim.show(Dv, Xv, fear, br, hd)
    if o["weapon"] is not None:
        p, x, slid = o["weapon"]; hh = Xk[I["hand_r"]] - p; z = hh - x * (hh @ x); z = unit(z); y = np.cross(z, x); M = Matrix(((x[0], -z[0], y[0], p[0]), (x[1], -z[1], y[1], p[1]), (x[2], -z[2], y[2], p[2]), (0, 0, 0, 1))) @ Matrix.Translation((slid * 1., 0, 0))
        for m in arm + tipblood: m.matrix_world = M
        for m in tipblood: m.hide_render = bool(t < first)
    drops_at(t); c = Xv[I["neck_01"]] * .7 + Xv[I["spine_03"]] * .3; pool.set(c[0], c[1], (.42 if sever or cue.get("throat") else .26) * u ** .6 * (0 if pair.kind == "Fist" else 1))
    if SHOTS: still(k, t, o, Xk, Xv); continue
    if a.player: at, to, foc = players(t)
    if a.player:
        if sc.camera is None: R.cam(at, to, foc)
        sc.camera.data.lens = foc; sc.camera.location = at; sc.camera.rotation_euler = (to - at).to_track_quat("-Z", "Y").to_euler(); R.shot(f"{a.out}/{k:04d}.jpg"); continue
    f = min(len(FRAMES) - 1.001, t / .2); f0 = int(f); mid, wide = (FRAMES[f0][n] * (1 - f + f0) + FRAMES[f0 + 1][n] * (f - f0) for n in (0, 1)); half = math.atan(18. * min(1, H / W) / foc) ; dist = near * wide * .98 / math.sin(half)
    q = math.radians(yaw + turnby * (t / pair.T - .5) * 2); tilt = math.radians(high); at = Vector((mid[0] + dist * math.cos(q) * math.cos(tilt), mid[1] + dist * math.sin(q) * math.cos(tilt), mid[2] + dist * math.sin(tilt))); to = Vector(mid)
    if sc.camera is None: R.cam(at, to, foc)
    sc.camera.location = at; sc.camera.rotation_euler = (to - at).to_track_quat("-Z", "Y").to_euler(); R.shot(f"{a.out}/{k:04d}.jpg")
print("FILMED", len(when))
