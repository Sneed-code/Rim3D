"""What stands round the starship and what it is made of: the dock's crane and the seven parts one carries to it.

Same kit, same sheets as the hull (hull.py). Metres, origin on the ground in the middle of the footprint, front to -y.
Small parts get their sheets several times finer (`fine`), or the wear of a hull plate would cover them whole.

    python3 props.py <sheets> <out.png>      one picture of them all
"""
import math
import os
import sys

from mathutils import Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from hull import CU, DARK, H, P, PALE, RAW, SC, STEEL, TILE, VOID, Kit, R, S, T, pipes  # noqa: E402


def bolts(k, pts, r=.03, mat="IS_Steel"):
    for p in pts:
        with k.at(T(*p)):
            k.bolt(r, mat)


def lattice(k, a, b, w0, w1, bays, chord=.16, brace=.08, up=(0, 0, 1), mat=P):
    """A square girder from a to b, w0 wide at a and w1 at b, laced on all four sides."""
    a, b = Vector(a), Vector(b)
    d = (b - a).normalized()
    s = d.cross(Vector(up)).normalized()
    u = s.cross(d)

    def corner(i, t):
        w = w0 + (w1 - w0) * t
        x, z = ((-1, -1), (1, -1), (1, 1), (-1, 1))[i % 4]
        return a.lerp(b, t) + s * x * w / 2 + u * z * w / 2

    for i in range(4):
        k.bar(corner(i, 0), corner(i, 1), chord, chord, mat, .02, u)
        for j in range(bays):
            t0, t1 = j / bays, (j + 1) / bays
            p, q = (corner(i, t0), corner(i + 1, t1)) if (i + j) % 2 else (corner(i + 1, t0), corner(i, t1))
            k.bar(p, q, brace, brace, k.rng.choice((mat, mat, RAW)), .01, u)
            k.bar(corner(i, t1), corner(i + 1, t1), brace, brace, mat, .01, u)
    return corner


def crane(name="SS_Crane"):
    """Tower crane on a 5 x 3 m foot with the foreman's desk in front; the jib reaches 26 m over the dock behind it (+y)."""
    k = Kit(name)
    k.box((0, .1, .2), (4.8, 2.7, .4), DARK, .06)                                        # ballast frame
    for x in (-1.75, 1.75):
        k.box((x, .1, .75), (.9, 2.4, .72), RAW, .06)
        k.box((x, .1, 1.18), (.7, 2.0, .1), STEEL, .03)
        bolts(k, [(x + dx, .1 + dy, 1.23) for dx in (-.25, .25) for dy in (-.8, 0, .8)], .05)
    lattice(k, (0, .3, .4), (0, .3, 19.0), 1.9, 1.7, 11, .2, .09, up=(0, 1, 0))
    for i in range(38):                                                                  # ladder up the inside
        k.bar((-.25, -.3, .8 + i * .48), (.25, -.3, .8 + i * .48), .04, .04, STEEL, .005, (0, 1, 0))
    for x in (-.27, .27):
        k.bar((x, -.3, .5), (x, -.3, 19.0), .05, .05, STEEL, .005, (0, 1, 0))
    k.cyl((0, .3, 19.0), (0, .3, 19.5), 1.25, DARK, 28, ch=.05)                          # slewing ring
    k.cyl((0, .3, 19.5), (0, .3, 19.75), 1.05, STEEL, 28, ch=.03)
    k.box((0, .3, 20.0), (2.3, 2.6, .5), RAW, .05)
    # cab, its window band to the dock
    k.box((1.75, 1.5, 19.75), (1.5, 2.0, .16), DARK, .03)
    k.armour([(1.75 + x, 1.5 + y, z) for x in (-.7, .7) for y in (-.95, .9) for z in (19.85, 20.55)], H, size=(.7, 1.4))
    k.box((1.75, 1.45, 21.1), (1.3, 1.75, 1.1), "IS_Glass", .02)
    for x in (1.08, 2.42):
        for y in (.55, 2.35):
            k.bar((x, y, 20.5), (x, y, 21.7), .1, .1, P, .015, (0, 1, 0))
    k.box((1.75, 1.45, 21.75), (1.6, 2.1, .14), PALE, .03)
    k.box((1.75, 2.35, 20.55), (.6, .12, .16), "IS_Lit", .02)
    # jib to the dock, counter jib with its weights, the mast between them and the stays
    lattice(k, (0, 1.2, 20.7), (0, 27.0, 21.4), 1.3, .7, 15, .13, .06)
    lattice(k, (0, -.6, 20.7), (0, -7.6, 20.7), 1.3, 1.2, 4, .13, .07)
    lattice(k, (0, .3, 20.2), (0, .3, 24.8), 1.1, .5, 4, .12, .06, up=(0, 1, 0))
    for i, y in enumerate((-7.4, -6.7, -6.0)):
        k.box((0, y, 19.75), (1.7, .55, 2.3 - .2 * i), k.rng.choice((RAW, DARK, STEEL)), .05)
    for x in (-.2, .2):
        for y, z in ((14.0, 21.7), (25.0, 21.8), (-7.2, 21.4)):
            k.tube([(x, .3, 24.8), (x, y, z)], .035, DARK, 6)
    k.box((0, -3.2, 21.6), (1.3, 1.6, .95), H, .05)                                       # winch house
    k.cyl((-.75, -4.7, 21.7), (.75, -4.7, 21.7), .42, STEEL, 20, ch=.03)
    for i in range(12):
        k.lathe([(.47, -.055), (.5, 0), (.47, .055)], DARK, 20, T(-.66 + i * .12, -4.7, 21.7) @ R(0, 90, 0), cap=False)
    # trolley, ropes and the lifting beam
    y = 17.5
    k.box((0, y, 20.45), (1.5, 1.3, .3), DARK, .04)
    for x in (-.4, .4):
        for d in (-.35, .35):
            k.cyl((x - .1, y + d, 20.3), (x + .1, y + d, 20.3), .17, STEEL, 14)
            k.tube([(x, y + d, 20.3), (x * .7, y + d * .6, 14.7)], .022, DARK, 5)
    k.box((0, y, 14.45), (.8, .6, .55), P, .06)
    k.cyl((0, y, 13.8), (0, y, 14.2), .08, STEEL, 12)
    k.tube([(0, y, 13.85), (.16, y, 13.7), (.2, y, 13.45), (.02, y, 13.27), (-.18, y, 13.4)], [.07, .08, .085, .08, .05], STEEL, 10)
    k.box((0, 27.0, 21.35), (.25, .12, .2), "IS_Red", .02)
    # the foreman's desk on the front side, under a tin roof
    k.box((0, -1.12, .82), (2.3, .66, .1), STEEL, .02)
    for x in (-1.05, 1.05):
        k.box((x, -1.12, .4), (.09, .58, .78), DARK, .015)
        k.bar((x, -.95, .85), (x, -.95, 2.35), .07, .07, P, .01, (0, 1, 0))
    k.box((0, -1.08, 2.4), (2.5, .95, .05), RAW, .01, rot=(8, 0, 0))
    with k.at(T(-.45, -.93, 1.24) @ R(-14, 0, 0)):
        k.box((0, 0, 0), (.86, .08, .54), DARK, .02)
        k.box((0, -.045, 0), (.76, .02, .44), "IS_Screen", .005)
    with k.at(T(.5, -.95, 1.16) @ R(-14, 0, 12)):
        k.box((0, 0, 0), (.6, .08, .4), DARK, .02)
        k.box((0, -.045, 0), (.52, .02, .32), "IS_Screen", .005)
    k.box((-.4, -1.28, .89), (.55, .2, .04), DARK, .01)
    k.box((.55, -1.26, .885), (.42, .3, .02), PALE, .004, rot=(0, 0, 9))
    k.box((0, -1.05, 2.3), (1.5, .1, .06), "IS_Lit", .01)
    pipes(k, (2.2, 1.35, .5), (.9, 1.05, 3.2), 3, .12, r=(.03, .05), up=(0, 1, 0))
    k.box((2.05, -.95, .95), (.6, .5, 1.5), H, .04)                                       # switch box
    for i in range(4):
        k.box((2.05, -1.21, .6 + i * .28), (.44, .03, .16), DARK, .008)
    return k


def slab(name="SS_Slab"):
    """8 x 8 m of dock: four pours of concrete between steel joints, tie-down eyes, a drain and the scuffs of heavy feet."""
    k = Kit(name)
    k.box((0, 0, .015), (8, 8, .03), DARK, 0)
    e = [-3.985, -.02, .02, 3.985]
    for i in (0, 2):
        for j in (0, 2):
            x0, x1, y0, y1 = e[i], e[i + 1], e[j], e[j + 1]
            k.prism([(x0, y0), (x1, y0), (x1, y1), (x0, y1)], 0, .06, "SS_Concrete", .008)
    for x, y in ((-2, -2), (2, -2), (-2, 2), (2, 2)):                                     # tie-down eyes in their cups
        with k.at(T(x, y, .056) @ R(0, 0, k.rng.uniform(0, 180))):
            k.cyl((0, 0, 0), (0, 0, .008), .17, STEEL, 24, ch=.003)
            k.tube([(.09 * math.cos(a), .09 * math.sin(a), .012) for a in [math.tau * i / 14 for i in range(15)]], .009, RAW, 6)
            k.box((0, .09, .012), (.07, .04, .012), DARK, .003)
    k.box((0, 0, .058), (.9, .9, .01), STEEL, .004)                                      # the drain where the pours meet
    for i in range(9):
        k.box((-.36 + i * .09, 0, .0635), (.05, .74, .006), DARK, .001)
    for x in (-3.96, 3.96):                                                              # the edge irons slabs are joined by
        k.box((x, 0, .053), (.07, 7.9, .02), RAW, .004)
        for y in (-3, -1, 1, 3):
            with k.at(T(x, y, .062)):
                k.bolt(.02)
    return k


def hull_plate(name="SS_ItemPlate"):
    k = Kit(name)
    k.fine = 2.7
    k.prism([(-.45, -.24), (-.39, -.3), (.39, -.3), (.45, -.24), (.45, .24), (.39, .3), (-.39, .3), (-.45, .24)], 0, .022, STEEL, .004)
    k.prism([(-.44, -.235), (-.385, -.29), (.385, -.29), (.44, -.235), (.44, .235), (.385, .29), (-.385, .29), (-.44, .235)], .022, .036, DARK, .002)
    k.prism([(-.45, -.24), (-.39, -.3), (.39, -.3), (.45, -.24), (.45, .24), (.39, .3), (-.39, .3), (-.45, .24)], .036, .055, H, .005)
    bolts(k, [(x, y, .055) for x in (-.4, -.13, .13, .4) for y in (-.255, .255)], .012)
    for x in (-.2, .2):                                                                  # lifting lugs
        k.tube([(x - .05, 0, .053), (x - .05, 0, .06), (x + .05, 0, .06), (x + .05, 0, .053)], .006, STEEL, 6)
    return k


def heat_tile(name="SS_ItemTile"):
    k = Kit(name)
    k.fine = 4
    k.prism([(-.15, -.15), (.15, -.15), (.15, .15), (-.15, .15)], .012, .08, TILE, .012)
    k.prism([(-.135, -.135), (.135, -.135), (.135, .135), (-.135, .135)], 0, .014, PALE, .003)
    return k


def turbopump(name="SS_ItemPump"):
    k = Kit(name)
    k.fine = 2.7
    for x in (-.17, .17):
        k.box((x, 0, .03), (.06, .42, .06), DARK, .008)
    k.box((0, 0, .075), (.42, .2, .03), STEEL, .006)
    Z = .27
    k.lathe([(.0, -.29), (.06, -.29), (.075, -.27), (.075, -.2), (.12, -.17), (.12, -.05), (.09, -.03), (.09, .06), (.15, .09), (.15, .19), (.08, .22), (.08, .28), (.05, .3), (0, .3)],
            [STEEL, STEEL, CU, STEEL, RAW, RAW, STEEL, CU, H, H, H, STEEL, STEEL], 32, T(0, 0, Z) @ R(-90, 0, 0), cap=False)
    turn = [(math.cos(a) * (.13 + .035 * a / math.tau), .14, Z + math.sin(a) * (.13 + .035 * a / math.tau)) for a in [math.tau * i / 28 for i in range(29)]]
    k.tube(turn, [.035 + .035 * i / 28 for i in range(29)], RAW, 12)                     # the volute
    k.cyl((.165, .14, Z), (.165, .14, Z + .2), .065, RAW, 18, ch=.006)
    k.cyl((.165, .14, Z + .19), (.165, .14, Z + .215), .095, STEEL, 18, ch=.005)
    bolts(k, [(.165 + .078 * math.cos(math.tau * i / 8), .14 + .078 * math.sin(math.tau * i / 8), Z + .215) for i in range(8)], .009)
    for y, r in ((-.17, .135), (.09, .165), (.19, .165)):
        k.lathe([(r - .03, -.012), (r, -.012), (r, .012), (r - .03, .012)], STEEL, 32, T(0, y, Z) @ R(-90, 0, 0), cap=False)
        for i in range(12):
            a = math.tau * i / 12
            with k.at(T(math.cos(a) * (r - .012), y - .012, Z + math.sin(a) * (r - .012)) @ R(90, 0, 0)):
                k.bolt(.008)
    for i in range(3):
        k.tube([(-.1 + .03 * i, -.2, Z + .1), (-.13, -.05 + .03 * i, Z + .17), (-.12, .1, Z + .16 + .015 * i)], .009, (CU, DARK, STEEL)[i], 7)
    k.box((0, -.11, Z + .14), (.1, .09, .05), DARK, .006)
    return k


def fuel_rod(name="SS_ItemRod"):
    k = Kit(name)
    k.fine = 4
    with k.at(T(-.45, 0, .05) @ R(0, 90, 0)):
        k.lathe([(0, 0), (.03, 0), (.035, .01), (.035, .05), (.047, .055), (.047, .1), (.036, .11), (.036, .79), (.047, .8), (.047, .845), (.035, .85), (.035, .88), (.02, .9), (0, .9)],
                [STEEL, STEEL, STEEL, STEEL, P, STEEL, H, STEEL, P, STEEL, STEEL, STEEL, STEEL], 20, cap=False)
        for z in (.26, .45, .64):
            k.lathe([(.036, z - .012), (.041, z - .008), (.041, z + .008), (.036, z + .012)], CU, 20, cap=False)
        k.tube([(-.02, 0, .895), (-.022, 0, .93), (.022, 0, .93), (.02, 0, .895)], .005, STEEL, 6)
    for i in range(6):                                                                   # window slits with the pellets behind
        a = math.tau * i / 6
        k.box((-.09, math.cos(a) * .034, .05 + math.sin(a) * .034), (.13, .006, .006), DARK, 0)
    for x in (-.3, .3):
        k.box((x, 0, .006), (.03, .11, .012), DARK, .003)
    return k


def coil(name="SS_ItemCoil"):
    """A ring of voidstone wedges bound with windings; the same rings stand open in the ship's drive."""
    k = Kit(name)
    k.fine = 3.3
    n = 9
    for i in range(n):
        a0, a1 = math.tau * (i + .05) / n, math.tau * (i + .95) / n
        q = [(r * math.cos(a), r * math.sin(a), z) for a in (a0, a1) for r, z in ((.24, .06), (.24, .19), (.38, .045), (.38, .205))]
        k.solid(q, VOID, .012)
        for j in range(5):
            a = a0 + (a1 - a0) * (.18 + .16 * j)
            c, s = math.cos(a), math.sin(a)
            loop = [(r * c, r * s, z) for r, z in ((.232, .052), (.232, .198), (.388, .213), (.388, .037), (.232, .052))]
            k.tube(loop, .0075, CU, 6)
        a = a1 + math.tau * .05 / n
        with k.at(R(0, 0, math.degrees(a)) @ T(.31, 0, .125)):
            k.box((0, 0, 0), (.2, .035, .2), STEEL, .006)
            k.box((.095, 0, 0), (.02, .05, .07), "IS_Cyan" if i % 3 == 0 else DARK, .004)
    for z in (.02, .23):
        k.lathe([(.2, z - .012), (.225, z - .012), (.225, z + .012), (.2, z + .012), (.2, z - .012)], STEEL, 48, cap=False)
        k.lathe([(.37, z - .014), (.4, z - .014), (.4, z + .014), (.37, z + .014), (.37, z - .014)], RAW, 48, cap=False)
    return k


def chart(name="SS_ItemChart"):
    """An old data slab in a worn leather and brass folder, a few lit points of its last map still on the glass."""
    k = Kit(name)
    k.fine = 9.3
    k.prism([(-.09, -.06), (-.08, -.07), (.08, -.07), (.09, -.06), (.09, .06), (.08, .07), (-.08, .07), (-.09, .06)], 0, .02, DARK, .003)
    k.prism([(-.08, -.06), (.08, -.06), (.08, .06), (-.08, .06)], .02, .026, CU, .002)
    k.box((0, 0, .0265), (.144, .104, .003), "IS_Glass", 0)
    for i in range(16):
        x, y = k.rng.uniform(-.066, .066), k.rng.uniform(-.046, .046)
        k.box((x, y, .0285), (.0022, .0022, .001), "IS_Cyan", 0)
    k.tube([(-.06, -.03, .0288), (-.02, .012, .0288), (.018, -.006, .0288), (.055, .035, .0288)], .0007, "IS_Cyan", 4)
    for x in (-.08, .08):
        for y in (-.06, .06):
            k.box((x, y, .015), (.024, .024, .034), CU, .003)
    k.box((.092, 0, .012), (.01, .05, .014), STEEL, .002)
    return k


def cryo(name="SS_ItemCryo"):
    """A steel flask with a sight glass."""
    k = Kit(name)
    k.fine = 6
    k.lathe([(0, 0), (.05, 0), (.057, .008), (.057, .05), (.052, .056)], [STEEL, STEEL, P, STEEL], 28, cap=False)
    k.lathe([(.047, .056), (.047, .175)], "IS_Cyan", 28, cap=False)
    for i in range(6):
        a = math.tau * i / 6
        k.bar((math.cos(a) * .052, math.sin(a) * .052, .052), (math.cos(a) * .052, math.sin(a) * .052, .18), .016, .01, STEEL, .002, (math.cos(a), math.sin(a), 0))
    k.lathe([(.052, .175), (.057, .18), (.057, .205), (.045, .225), (.022, .235), (.022, .25), (.03, .252), (.03, .268), (.0, .27)], [STEEL, PALE, PALE, STEEL, STEEL, CU, CU, CU], 28, cap=False)
    k.tube([(-.03, 0, .262), (-.045, 0, .275), (-.03, 0, .285), (.03, 0, .285), (.045, 0, .275), (.03, 0, .262)], .004, DARK, 6)
    return k


PROPS = {"SS_Slab": slab, "SS_Crane": crane, "SS_ItemPlate": hull_plate, "SS_ItemTile": heat_tile, "SS_ItemPump": turbopump, "SS_ItemRod": fuel_rod, "SS_ItemCoil": coil, "SS_ItemChart": chart, "SS_ItemCryo": cryo}


def main():
    import bpy
    import scene
    tex, out = sys.argv[1:3]
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    x = -1.3
    for n in ("SS_ItemPlate", "SS_ItemTile", "SS_ItemPump", "SS_ItemRod", "SS_ItemCoil", "SS_ItemChart", "SS_ItemCryo"):
        me = PROPS[n]().mesh()
        w = max(v.co.x for v in me.vertices) - min(v.co.x for v in me.vertices)
        o = bpy.data.objects.new(n, me)
        o.location = (x + w / 2, 0, 0)
        x += w + .12
        sc.collection.objects.link(o)
    for i in range(-1, 2):
        o = bpy.data.objects.new("slab", bpy.data.meshes.get("SS_Slab") or PROPS["SS_Slab"]().mesh())
        o.location = (400 + 8 * i, 6, 0)
        sc.collection.objects.link(o)
    me = PROPS["SS_Crane"]().mesh()
    o = bpy.data.objects.new("crane", me)
    o.location = (400, 0, 0)
    sc.collection.objects.link(o)
    g = bpy.data.meshes.new("ground")
    g.from_pydata([(-300, -300, 0), (900, -300, 0), (900, 300, 0), (-300, 300, 0)], [], [(0, 1, 2, 3)])
    m = bpy.data.materials.new("ground")
    m.use_nodes = True
    m.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value = (.17, .16, .15, 1)
    g.materials.append(m)
    sc.collection.objects.link(bpy.data.objects.new("ground", g))
    scene.sheets(tex)
    scene.glass()
    su = bpy.data.lights.new("sun", "SUN")
    su.energy, su.angle, su.color = 4.2, .02, (1, .93, .82)
    o = bpy.data.objects.new("sun", su)
    o.rotation_euler = (math.radians(48), math.radians(14), math.radians(28))
    sc.collection.objects.link(o)
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    w.node_tree.nodes["Background"].inputs[0].default_value = (.45, .55, .68, 1)
    w.node_tree.nodes["Background"].inputs[1].default_value = .8
    sc.render.engine, sc.cycles.samples, sc.cycles.use_denoising = "CYCLES", 32, True
    sc.view_settings.view_transform, sc.view_settings.exposure = "AgX", .2
    cam = bpy.data.cameras.new("c")
    c = bpy.data.objects.new("c", cam)
    sc.collection.objects.link(c)
    sc.camera = c
    for tag, eye, to, ang, size in (("items", (.9, -3.4, 1.75), (.9, 0, .1), 50, (1500, 620)), ("crane", (383, -30, 9), (400, 5, 12.2), 60, (900, 900)), ("desk", (397.4, -4.3, 1.9), (400.1, -.6, 1.3), 52, (900, 700))):
        c.location = eye
        c.rotation_euler = (Vector(to) - Vector(eye)).to_track_quat("-Z", "Y").to_euler()
        cam.angle = math.radians(ang)
        sc.render.resolution_x, sc.render.resolution_y = size
        sc.render.image_settings.file_format = "JPEG"
        sc.render.filepath = out.replace(".png", f"_{tag}.jpg")
        bpy.ops.render.render(write_still=True)


if __name__ == "__main__":
    main()
