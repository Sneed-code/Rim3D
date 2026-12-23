"""Preview renders of the imperial ship (Cycles).

    python3 tools/imperial/scene.py <sheets> <out.jpg> [--view match|port|...] [--w 1000] [--spp 12] [--backdrop pic] [--only piece]
"""
import argparse
import json
import math
import os
import sys
import time

import bpy  # noqa: I001
import numpy as np
from mathutils import Matrix, Vector

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ship  # noqa: E402
from islib import R, T  # noqa: E402

LIT = {"IS_Lit": ((1.0, .50, .15), 3.0), "IS_LitBig": ((1.0, .42, .10), 1.5), "IS_Cyan": ((.25, .8, 1.0), 5.0), "IS_Red": ((1.0, .10, .02), 9.0),
       "IS_Hot": ((1.0, .22, .04), 5.0), "IS_Jet": ((.42, .8, 1.0), 60.0), "IS_Plasma": ((.02, .17, 1.0), 3.4), "IS_JetRim": ((.3, .65, 1.0), 5.0), "IS_Screen": ((.25, .75, 1.0), 2.0)}


DETAIL = ["IS_Detail"]                                                                  # the shared detail sheet
SKIP = set()                                                                            # materials another ship's scene makes itself
# Close-up sheets (make_micro.py) over each slot's own: sheet, repeats a tile of the slot, bumps, tone, roughness. Then how much of the
# weather's dirt it takes, and the soft shine cloth has at a slant. The same table: ImperialArtCommandlet.cpp, ImperialArtMicro.
MICRO = {"IS_Steel": ("Cast", 14, 1.0, 1.0, 1.0), "IS_Dark": ("Cast", 12, .6, .7, .7), "IS_Deck": ("Cast", 9, .7, .7, .7), "IS_Bronze": ("Cast", 14, .7, .8, .8),
         "IS_Gold": ("Brushed", 12, .8, .7, .9), "IS_Cloth": ("Weave", 5, 1.0, 1.0, 1.0), "IS_ClothGold": ("Weave", 6, 1.0, 1.2, 1.0), "IS_Leather": ("Leather", 3, 1.0, 1.0, 1.0),
         "IS_LeatherRed": ("Leather", 3, 1.0, 1.0, 1.0), "IS_EmblemCloth": ("Weave", 4, .8, .8, 1.0)}
MICRO_ELSE = ("Paint", 9, 1.0, 1.0, 1.0)
SOIL = {"IS_Cloth": 0.0, "IS_ClothGold": 0.0, "IS_EmblemCloth": 0.0, "IS_Leather": .3, "IS_LeatherRed": .3}


BURNT = False                                                                            # a wreck: every lamp out, paint burnt off. The same steps: ImperialArtCommandlet.cpp, Burnt


def materials(tex):
    for m in bpy.data.materials:
        if m.name.startswith("FLAME") or m.name in SKIP:
            continue
        m.use_nodes = True
        t = m.node_tree
        t.nodes.clear()
        new, link = t.nodes.new, t.links.new
        out = new("ShaderNodeOutputMaterial")
        b = new("ShaderNodeBsdfPrincipled")
        link(b.outputs[0], out.inputs[0])
        look = new("ShaderNodeVertexColor")
        look.layer_name = "Look"
        sep = new("ShaderNodeSeparateColor")
        link(look.outputs[0], sep.inputs[0])

        def mth(op, a, c=None, d=None, cl=False):
            n = new("ShaderNodeMath")
            n.operation, n.use_clamp = op, cl
            for i, v in enumerate((a, c, d)):
                if v is None:
                    continue
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                else:
                    link(v, n.inputs[i])
            return n.outputs[0]

        def mixc(f, a, c, mode="MIX"):
            n = new("ShaderNodeMix")
            n.data_type, n.blend_type = "RGBA", mode
            for i, v in ((0, f), (6, a), (7, c)):
                if isinstance(v, (int, float)):
                    n.inputs[i].default_value = v
                elif isinstance(v, tuple):
                    n.inputs[i].default_value = (*v, 1)
                else:
                    link(v, n.inputs[i])
            return n.outputs[2]

        if m.name in LIT:
            col, power = LIT[m.name]
            power = 0.0 if BURNT else power
            b.inputs["Base Color"].default_value = (*[c * .3 for c in col], 1)
            c = tuple(col)
            if m.name in ("IS_LitBig", "IS_Lit"):                                       # rooms behind the panes, not flat light
                g = new("ShaderNodeNewGeometry")
                nz = new("ShaderNodeTexNoise")
                nz.inputs["Scale"].default_value = 1.7
                link(g.outputs["Position"], nz.inputs["Vector"])
                f = mth("MULTIPLY", mth("MULTIPLY_ADD", nz.outputs[0], 2.4, -.65, True), power)
                f = mth("MULTIPLY", f, mth("MULTIPLY_ADD", sep.outputs[0], 1.6, .2))
                link(f, b.inputs["Emission Strength"])
            else:
                b.inputs["Emission Strength"].default_value = power
            b.inputs["Emission Color"].default_value = (*c, 1)
            b.inputs["Roughness"].default_value = .25
            continue
        if m.name == "IS_Display":                                                      # pictures of make_screens.py behind smooth glass
            n, uv = new("ShaderNodeTexImage"), new("ShaderNodeUVMap")
            uv.uv_map = "UVMap"
            n.image = bpy.data.images.load(f"{tex}/IS_Display.png", check_existing=True)
            link(uv.outputs[0], n.inputs[0])
            link(n.outputs[0], b.inputs["Emission Color"])
            b.inputs["Emission Strength"].default_value = 0.0 if BURNT else 1.5
            b.inputs["Base Color"].default_value = (.01, .012, .015, 1)
            b.inputs["Roughness"].default_value = .16
            continue
        if m.name == "IS_Glass":
            b.inputs["Base Color"].default_value = (.012, .016, .02, 1)
            b.inputs["Roughness"].default_value = .06
            continue
        name = {"IS_Hazard": "IS_Dark", "IS_Mark": "IS_Floor"}.get(m.name, m.name)
        uv = new("ShaderNodeUVMap")
        uv.uv_map = "UVMap"

        def img(kind):
            n = new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(f"{tex}/{name}_{kind}.jpg", check_existing=True)
            if kind != "col":
                n.image.colorspace_settings.name = "Non-Color"
            link(uv.outputs[0], n.inputs[0])
            return n.outputs[0]

        mi = MICRO.get(name, MICRO_ELSE)
        mm = new("ShaderNodeMapping")
        mm.inputs["Scale"].default_value = (mi[1], mi[1], 1)
        link(uv.outputs[0], mm.inputs[0])
        mt = new("ShaderNodeTexImage")
        mt.image = bpy.data.images.load(f"{tex}/IS_Micro_{mi[0]}.png", check_existing=True)
        mt.image.colorspace_settings.name, mt.image.alpha_mode = "Non-Color", "CHANNEL_PACKED"
        link(mm.outputs[0], mt.inputs[0])
        ms = new("ShaderNodeSeparateColor")
        link(mt.outputs[0], ms.inputs[0])

        col = img("col")
        if m.name in ("IS_Hazard", "IS_Mark"):                                          # worn yellow paint over the sheet
            g = new("ShaderNodeNewGeometry")
            sx = new("ShaderNodeSeparateXYZ")
            link(g.outputs["Position"], sx.inputs[0])
            f = mth("FRACT", mth("MULTIPLY", mth("ADD", sx.outputs[0], sx.outputs[1]), .9), 0)
            f = mth("GREATER_THAN", f, .5) if m.name == "IS_Hazard" else 1.0
            nz = new("ShaderNodeTexNoise")
            nz.inputs["Scale"].default_value = 3.0
            nz.inputs["Detail"].default_value = 6
            link(g.outputs["Position"], nz.inputs["Vector"])
            f = mth("MULTIPLY", f, mth("MULTIPLY_ADD", nz.outputs[0], 5, -1.9, True))
            col = mixc(f, col, (.72, .46, .07))
        tone = mth("MULTIPLY", mth("MULTIPLY_ADD", sep.outputs[0], 1.5, .25), mth("MULTIPLY_ADD", mt.outputs[1], 2 * mi[3], 1 - mi[3]))
        cc = new("ShaderNodeCombineColor")
        for i in range(3):
            link(tone, cc.inputs[i])
        col = mixc(1.0, col, cc.outputs[0], "MULTIPLY")
        pl, ps, xy, wh = (new("ShaderNodeUVMap"), new("ShaderNodeUVMap"), new("ShaderNodeSeparateXYZ"), new("ShaderNodeSeparateXYZ"))
        pl.uv_map, ps.uv_map = "Plate", "PlateSize"
        link(pl.outputs[0], xy.inputs[0])
        link(ps.outputs[0], wh.inputs[0])
        pu, pv, pw, ph = xy.outputs[0], xy.outputs[1], wh.outputs[0], mth("ABSOLUTE", wh.outputs[1], 0)
        soil = mth("MULTIPLY", mth("SUBTRACT", 1.0, mth("MULTIPLY", mth("LESS_THAN", wh.outputs[1], 0.0), .7)), SOIL.get(m.name, 1.0))
        isp = mth("GREATER_THAN", pw, .3)
        rnd = mth("FRACT", mth("MULTIPLY", mth("SINE", mth("ADD", mth("MULTIPLY", pw, 12.98), mth("ADD", mth("MULTIPLY", ph, 78.2), mth("MULTIPLY", sep.outputs[0], 41.3)))), 4375.85), 0)
        rnd2 = mth("FRACT", mth("MULTIPLY", rnd, 61.7), 0)
        # the detail picture: measured from the nearest corner, so corners and rims always sit right
        near = lambda q, w_: mth("ADD", mth("MULTIPLY", mth("GREATER_THAN", q, mth("MULTIPLY", w_, .5)), mth("SUBTRACT", 4.0, w_)), q)  # noqa: E731
        cell = mth("FLOOR", mth("MULTIPLY", rnd, 15.999), 0)
        cx_, cy_ = mth("MODULO", cell, 4.0), mth("FLOOR", mth("DIVIDE", cell, 4.0), 0)
        clampm = lambda q: mth("MINIMUM", mth("MAXIMUM", q, .02), 3.98)                 # noqa: E731
        duv = new("ShaderNodeCombineXYZ")
        link(mth("DIVIDE", mth("ADD", mth("MULTIPLY", cx_, 4.0), clampm(near(pu, pw))), 16.0), duv.inputs[0])
        link(mth("SUBTRACT", 1.0, mth("DIVIDE", mth("ADD", mth("MULTIPLY", cy_, 4.0), mth("SUBTRACT", 4.0, clampm(near(pv, ph)))), 16.0)), duv.inputs[1])
        wuv = new("ShaderNodeCombineXYZ")
        link(mth("ADD", mth("DIVIDE", pu, 5.0), rnd), wuv.inputs[0])
        link(mth("ADD", mth("DIVIDE", pv, 9.0), rnd2), wuv.inputs[1])

        def sheet(file, at):
            n = new("ShaderNodeTexImage")
            n.image = bpy.data.images.load(f"{tex}/{file}.png", check_existing=True)
            n.image.colorspace_settings.name = "Non-Color"
            link(at.outputs[0], n.inputs[0])
            return n.outputs[0]

        dm, wm = new("ShaderNodeSeparateColor"), new("ShaderNodeSeparateColor")
        link(sheet(DETAIL[0] + "_msk", duv), dm.inputs[0])
        link(sheet("IS_Wear", wuv), wm.inputs[0])
        blot = wm.outputs[1]
        ed = mth("MINIMUM", mth("MINIMUM", pu, mth("SUBTRACT", pw, pu)), mth("MINIMUM", pv, mth("SUBTRACT", ph, pv)))
        down = mth("SUBTRACT", ph, pv)                                                  # metres below the plate's upper edge
        age = mth("MULTIPLY_ADD", rnd2, .8, .35)                                        # some plates are older than others
        # dirt creeping in from the seams, ragged
        rim = mth("MULTIPLY", mth("SUBTRACT", 1.0, mth("DIVIDE", ed, mth("MULTIPLY_ADD", blot, .9, .04)), None, True), isp)
        # runs that start at the upper seam and thin out below
        run = mth("MULTIPLY", mth("MULTIPLY", wm.outputs[0], mth("POWER", 2.0, mth("MULTIPLY", down, -.75))), mth("MULTIPLY", isp, age))
        if m.name.startswith("CS_"):                                                    # small craft: fewer runs, and none on what lies flat
            gn, zz = new("ShaderNodeNewGeometry"), new("ShaderNodeSeparateXYZ")
            link(gn.outputs["True Normal"], zz.inputs[0])
            run = mth("MULTIPLY", run, mth("MULTIPLY", .62, mth("SUBTRACT", 1.0, mth("POWER", mth("ABSOLUTE", zz.outputs[2], 0), 2.0))))
        rust = mth("MULTIPLY", mth("MULTIPLY_ADD", blot, 5.0, -3.0, True), isp)
        col = mixc(mth("MULTIPLY", mth("MULTIPLY", rim, .55), soil), col, mixc(1.0, col, (.30, .25, .20), "MULTIPLY"))
        col = mixc(mth("MULTIPLY", mth("MULTIPLY", run, .95, None, True), soil), col, mixc(1.0, col, (.36, .27, .19), "MULTIPLY"))
        rs = mth("ADD", mth("MULTIPLY", run, mth("MULTIPLY", rust, .9)), mth("MULTIPLY", dm.outputs[2], mth("MULTIPLY", isp, mth("MULTIPLY_ADD", blot, 1.2, -.1, True))), None, True)
        rs = mth("ADD", rs, mth("MULTIPLY", mth("POWER", rim, 2.0), mth("MULTIPLY", rust, .7)), None, True)
        col = mixc(mth("MULTIPLY", mth("MULTIPLY", rs, .62), soil), col, (.17, .082, .040))
        col = mixc(mth("MULTIPLY", mth("MULTIPLY", dm.outputs[0], isp), .82), col, (.03, .027, .024))
        chip = mth("MULTIPLY", mth("ADD", mth("MULTIPLY", dm.outputs[1], .7), mth("MULTIPLY", wm.outputs[2], .55)), isp, None, True)
        col = mixc(chip, col, (.36, .34, .32))
        # slow grime across the whole ship so neighbours belong together
        g = new("ShaderNodeNewGeometry")
        mp = new("ShaderNodeVectorMath")
        mp.operation = "MULTIPLY"
        mp.inputs[1].default_value = (1, 1, .35)
        link(g.outputs["Position"], mp.inputs[0])
        nz = new("ShaderNodeTexNoise")
        nz.inputs["Scale"].default_value = .16
        nz.inputs["Detail"].default_value = 7
        nz.inputs["Roughness"].default_value = .68
        link(mp.outputs[0], nz.inputs["Vector"])
        col = mixc(mth("MULTIPLY", mth("MULTIPLY_ADD", nz.outputs[0], 2.2, -1.28, True), soil), col, mixc(1.0, col, (.42, .38, .33), "MULTIPLY"))
        # rain and vent streaks: long thin brown runs, only in some places
        st = new("ShaderNodeVectorMath")
        st.operation = "MULTIPLY"
        st.inputs[1].default_value = (1, 1, .07)
        link(g.outputs["Position"], st.inputs[0])
        ns = new("ShaderNodeTexNoise")
        ns.inputs["Scale"].default_value = 2.6
        ns.inputs["Detail"].default_value = 4
        ns.inputs["Roughness"].default_value = .7
        link(st.outputs[0], ns.inputs["Vector"])
        f = mth("MULTIPLY", mth("MULTIPLY_ADD", ns.outputs[0], 5.0, -2.75, True), mth("MULTIPLY_ADD", nz.outputs[0], 3.5, -1.35, True))
        col = mixc(mth("MULTIPLY", mth("MULTIPLY", mth("MULTIPLY", f, .75), mth("SUBTRACT", 1.0, isp)), soil), col, mixc(1.0, col, (.40, .30, .22), "MULTIPLY"))
        # worn edges: bright metal on dark, rubbed grey on paint
        nz2 = new("ShaderNodeTexNoise")
        nz2.inputs["Scale"].default_value = 2.2
        nz2.inputs["Detail"].default_value = 5
        link(g.outputs["Position"], nz2.inputs["Vector"])
        w = mth("MULTIPLY", sep.outputs[1], mth("MULTIPLY_ADD", nz2.outputs[0], 4.0, -1.5, True))
        edge = {"IS_White": (.33, .30, .27), "CS_White": (.33, .30, .27), "IS_Gold": (.80, .63, .33), "IS_Bronze": (.7, .5, .24)}.get(m.name, (.42, .42, .42))
        near = new("ShaderNodeCombineColor")                                            # bare metal has its grain too
        for i in range(3):
            link(mth("MULTIPLY_ADD", mt.outputs[1], 2.4, -.2), near.inputs[i])
        col = mixc(mth("MULTIPLY", w, .75), col, mixc(1.0, near.outputs[0], edge, "MULTIPLY"))
        gr = mth("MULTIPLY", sep.outputs[2], mth("MULTIPLY_ADD", nz2.outputs[0], 2.0, -.3, True))   # grease round a bolt's foot
        col = mixc(mth("MULTIPLY", gr, .85), col, mixc(1.0, col, (.30, .235, .17), "MULTIPLY"))
        orm = new("ShaderNodeSeparateColor")
        link(img("orm"), orm.inputs[0])
        ro, me = mth("MULTIPLY_ADD", ms.outputs[2], 2 * mi[4], mth("SUBTRACT", orm.outputs[1], mi[4]), True), mth("MAXIMUM", orm.outputs[2], mth("MAXIMUM", mth("MULTIPLY", w, .7), mth("MULTIPLY", chip, .8)))
        if BURNT:                                                                       # soot in big patches, blistered paint, bare steel gone rusty and pale ash where it burnt hottest
            def cloud(scale, more):
                n = new("ShaderNodeTexNoise")
                n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value = scale, 6, .62
                n.inputs["Distortion"].default_value = more
                link(g.outputs["Position"], n.inputs["Vector"])
                return n.outputs[0]
            big, small = cloud(.55, .3), cloud(3.1, 0)
            soot = mth("MULTIPLY_ADD", mth("MULTIPLY_ADD", small, .35, big), 5.0, -2.35, True)
            bare = mth("MULTIPLY", soot, mth("MULTIPLY_ADD", mth("MULTIPLY_ADD", small, .8, cloud(1.3, 0)), 7.0, -6.6, True))
            ash = mth("MULTIPLY", bare, mth("MULTIPLY_ADD", cloud(7.0, 0), 6.0, -3.2, True))
            col = mixc(1.0, col, (.62, .57, .52), "MULTIPLY")
            col = mixc(mth("MULTIPLY", soot, .93), col, (.014, .012, .011))
            col = mixc(mth("MULTIPLY", bare, .8), col, (.115, .058, .034))
            col = mixc(mth("MULTIPLY", ash, .55), col, (.30, .285, .265))
            ro, me = mth("MAXIMUM", ro, mth("MULTIPLY", soot, .88)), mth("MULTIPLY", me, mth("SUBTRACT", 1.0, soot))
        link(col, b.inputs["Base Color"])
        link(ro, b.inputs["Roughness"])
        if m.name in ("IS_Cloth", "IS_EmblemCloth"):
            b.inputs["Sheen Weight"].default_value = .35
            b.inputs["Sheen Roughness"].default_value = .35
            b.inputs["Sheen Tint"].default_value = (1.0, .45, .40, 1)
        link(me, b.inputs["Metallic"])
        nm = new("ShaderNodeNormalMap")
        nm.inputs["Strength"].default_value = .8
        lean, both = new("ShaderNodeVectorMath"), new("ShaderNodeVectorMath")
        lean.operation = both.operation = "MULTIPLY_ADD"
        link(mt.outputs[0], lean.inputs[0])
        lean.inputs[1].default_value, lean.inputs[2].default_value = (mi[2], mi[2], 0), (-.5 * mi[2], -.5 * mi[2], 0)
        link(img("nor"), both.inputs[0])
        both.inputs[1].default_value = (1, 1, 1)
        link(lean.outputs[0], both.inputs[2])
        link(both.outputs[0], nm.inputs["Color"])
        dn = new("ShaderNodeNormalMap")                                                 # the detail picture's own bumps on top
        dn.uv_map = "Plate"
        link(isp, dn.inputs["Strength"])
        link(sheet(DETAIL[0] + "_nor", duv), dn.inputs["Color"])
        va, vb = new("ShaderNodeVectorMath"), new("ShaderNodeVectorMath")
        g3 = new("ShaderNodeNewGeometry")
        va.operation, vb.operation = "SUBTRACT", "ADD"
        link(dn.outputs[0], va.inputs[0])
        link(g3.outputs["Normal"], va.inputs[1])
        link(nm.outputs[0], vb.inputs[0])
        link(va.outputs[0], vb.inputs[1])
        nn = new("ShaderNodeVectorMath")
        nn.operation = "NORMALIZE"
        link(vb.outputs[0], nn.inputs[0])
        link(nn.outputs[0], b.inputs["Normal"])
        ht = mth("SUBTRACT", 1.0, look.outputs[1])                                      # hot metal: dull red to orange
        b.inputs["Emission Color"].default_value = (1.0, .13, .015, 1)
        link(mth("MULTIPLY", mth("POWER", ht, 3.0), mth("MULTIPLY_ADD", nz.outputs[0], 4.0, -1.2, True)), b.inputs["Emission Strength"])


CACHE = {}


def piece(name):
    if name not in CACHE:
        k = ship.PIECES[name]()
        CACHE[name] = (k.mesh(), k.tris())
    return CACHE[name]


def put(me, m, name="x"):
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    o.matrix_world = m
    return o


def gun_places(parts, m, yaw=0.0, pitch=0.0, recoil=()):
    """World place of every part of a gun turned so. parts: {part: (.., pivot, parent, ..)}"""
    world = {}
    for p, (_, piv, par, *_) in parts.items():
        w = (world[par] if par is not None else m) @ T(*piv)
        if p == "Yaw":
            w = w @ R(0, 0, yaw)
        elif p == "Pitch":
            w = w @ R(-pitch, 0, 0)
        elif p.startswith("Barrel"):
            i = int(p[6:]) - 1
            w = w @ T(0, recoil[i] if i < len(recoil) else 0, 0)
        world[p] = w
    return world


def gun(name, m, yaw=0.0, pitch=0.0, recoil=(), tag=None):
    if name not in CACHE:
        CACHE[name] = {p: (k.mesh() if k.f else None, piv, par, k.tris()) for p, (k, piv, par) in ship.GUNS[name]().items()}
    world = gun_places(CACHE[name], m, yaw, pitch, recoil)
    for p, (me, *_) in CACHE[name].items():
        if me:
            put(me, world[p], f"{tag or name}|{p}")
    return world


AIM = {"FrontDeck": (8, 4), "Main1": (3, 6), "Main2": (3, 7), "Tower": (4, 10)}


def build(aim=None):
    aim = AIM if aim is None else aim
    pieces, guns_, d = ship.layout()
    for n, m in pieces:
        if n != "fighter":
            put(piece(n)[0], m, n)
    rng = np.random.default_rng(4)
    for n, m, yl, pl, tag in guns_:
        y, p = aim.get(tag, (float(rng.uniform(-9, 9)) if yl[1] else 0, float(rng.uniform(0, 7)) if pl[1] else 0))
        if tag.startswith("Broadside"):
            y, p = (-14 if tag.endswith("Port") else 14), -4
        if tag.startswith("Rib"):
            y, p = (-20 if tag.endswith("Port") else 20), 3
        if tag.startswith("Shoulder"):
            y, p = (14 if tag.endswith("Port") else -14), 5
        gun(n, m, y, p, tag=tag)
    return d


def jets(tex, eye, rows, frame=0):
    """Engine fire: the simulated flipbook (FireSim.h Scene::Jet) on cards along each jet that turn to the camera, as the
    game will draw it, plus round puffs for when one looks into the jet. rows: (nozzle point, radius, brightness[, way it blows])."""
    im = bpy.data.images.load(f"{tex}/IS_Jet.png", check_existing=True)
    im.colorspace_settings.name = "Non-Color"

    def mat(name, power, puff):
        m = bpy.data.materials.new(name)
        m.use_nodes = True
        t = m.node_tree
        t.nodes.clear()
        N, K = t.nodes.new, t.links.new

        def M(op, *v):
            n = N("ShaderNodeMath")
            n.operation = op
            for i, q in enumerate(v):
                if isinstance(q, (int, float)):
                    n.inputs[i].default_value = q
                else:
                    K(q, n.inputs[i])
            return n.outputs[0]

        tx = N("ShaderNodeTexImage")
        tx.image = im
        uv = N("ShaderNodeUVMap")
        K(uv.outputs[0], tx.inputs[0])
        sp = N("ShaderNodeSeparateColor")
        K(tx.outputs[0], sp.inputs[0])
        hot, rim = sp.outputs[0], sp.outputs[1]
        em = N("ShaderNodeEmission")
        # colour by heat: deep blue rim, blue-white body, white core
        cc = N("ShaderNodeCombineColor")
        for i, (a_, b_, c_) in enumerate(((.07, .60, 2.6), (.42, 1.15, 2.4), (1.5, 1.7, 2.2))):
            K(M("ADD", M("MULTIPLY", M("POWER", rim, 1.8), a_), M("ADD", M("MULTIPLY", M("POWER", hot, 1.3), b_), M("MULTIPLY", M("POWER", hot, 4.0), c_ * 3))), cc.inputs[i])
        K(cc.outputs[0], em.inputs[0])
        em.inputs[1].default_value = power
        tr, ad, ou = N("ShaderNodeBsdfTransparent"), N("ShaderNodeAddShader"), N("ShaderNodeOutputMaterial")
        K(tr.outputs[0], ad.inputs[0])
        K(em.outputs[0], ad.inputs[1])
        K(ad.outputs[0], ou.inputs[0])
        return m

    for i, (p, r, power, *way) in enumerate(rows):
        p = Vector(p)
        ax, W = Vector(way[0] if way else (0, 1, 0)), r * 6.45
        L = W * 207 / 71 * 1.3                                                         # drawn out a little: fast gas streaks
        side = ax.cross(Vector(eye) - (p + ax * L * .25)).normalized()
        f = (frame + i * 19) % 64                                                       # every engine at another moment
        u0, v0 = f % 8 / 8, 1 - (f // 8 + 1) / 8
        e = .5 / 2048
        me = bpy.data.meshes.new("jet")
        me.from_pydata([p - side * W / 2, p + side * W / 2, p + side * W / 2 + ax * L, p - side * W / 2 + ax * L], [], [(0, 1, 2, 3)])
        uvl = me.uv_layers.new(name="UVMap")
        for q, c in zip(uvl.data, ((u0 + e, v0 + e), (u0 + .125 - e, v0 + e), (u0 + .125 - e, v0 + .125 - e), (u0 + e, v0 + .125 - e))):
            q.uv = c
        me.materials.append(mat(f"FLAME{i}", power, False))
        o = put(me, T(), "jet")
        o.visible_shadow = o.visible_diffuse = False
        ld = bpy.data.lights.new("jl", "POINT")                                         # what the fire throws on the hull and the bell
        ld.energy, ld.shadow_soft_size, ld.color = 160 * r * r * power, r * .8, (.45, .72, 1.0)
        lo = bpy.data.objects.new("jl", ld)
        lo.location = p + ax * r * 1.3
        bpy.context.scene.collection.objects.link(lo)


def planet(tex, axis, half, co, sun, far=30000.0):
    """A world below: a cone of half angle `half` round `axis` from the camera, lit by hand so it never lights the ship."""
    r = far * math.sin(half)
    bpy.ops.mesh.primitive_uv_sphere_add(segments=256, ring_count=128, radius=1)
    o = bpy.context.object
    bpy.ops.object.shade_smooth()
    o.scale = (r, r, r)
    o.location = co + axis * far
    o.rotation_euler = (math.radians(48), math.radians(18), math.radians(-38))
    m = bpy.data.materials.new("PLANET")
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new

    def math_(op, *v, cl=False):
        n = N("ShaderNodeMath")
        n.operation, n.use_clamp = op, cl
        for i, q in enumerate(v):
            if isinstance(q, (int, float)):
                n.inputs[i].default_value = q
            else:
                K(q, n.inputs[i])
        return n.outputs[0]

    def mix(f, a, b, mode="MIX"):
        n = N("ShaderNodeMix")
        n.data_type, n.blend_type = "RGBA", mode
        for i, q in ((0, f), (6, a), (7, b)):
            if isinstance(q, (int, float)):
                n.inputs[i].default_value = q
            elif isinstance(q, tuple):
                n.inputs[i].default_value = (*q, 1)
            else:
                K(q, n.inputs[i])
        return n.outputs[2]

    def noise(sc, det, off=0.0, ro=.6, dist=0.0):
        n, mp = N("ShaderNodeTexNoise"), N("ShaderNodeMapping")
        mp.inputs["Location"].default_value = (off, off, off)
        K(tc.outputs["Object"], mp.inputs[0])
        K(mp.outputs[0], n.inputs["Vector"])
        n.inputs["Scale"].default_value, n.inputs["Detail"].default_value, n.inputs["Roughness"].default_value, n.inputs["Distortion"].default_value = sc, det, ro, dist
        return n.outputs[0]

    tc = N("ShaderNodeTexCoord")
    im = N("ShaderNodeTexImage")
    im.image = bpy.data.images.load(f"{tex}/planet.jpg")
    im.projection = "SPHERE" if False else "FLAT"
    K(tc.outputs["UV"], im.inputs[0])
    col = mix(1.0, im.outputs[0], (1.7, 1.55, 1.45), "MULTIPLY")
    col = mix(math_("MULTIPLY_ADD", noise(60, 10, 3), 1.6, -.4, cl=True), mix(1.0, col, (.62, .62, .66), "MULTIPLY"), col)
    big, small = noise(5.5, 12, 7, .62, .55), noise(26, 12, 2, .66, .8)
    cl = math_("MULTIPLY_ADD", math_("ADD", math_("MULTIPLY", big, .68), math_("MULTIPLY", small, .32)), 6.2, -3.15, cl=True)
    g = N("ShaderNodeNewGeometry")
    dt = N("ShaderNodeVectorMath")
    dt.operation = "DOT_PRODUCT"
    K(g.outputs["Normal"], dt.inputs[0])
    dt.inputs[1].default_value = sun
    lit = math_("MULTIPLY_ADD", dt.outputs["Value"], .85, .16, cl=True)
    fr = N("ShaderNodeVectorMath")
    fr.operation = "DOT_PRODUCT"
    K(g.outputs["Normal"], fr.inputs[0])
    K(g.outputs["Incoming"], fr.inputs[1])
    haze = math_("POWER", math_("SUBTRACT", 1.0, math_("ABSOLUTE", fr.outputs["Value"])), 3.0)
    c = mix(math_("MULTIPLY", cl, .93), col, (.92, .94, .97))
    c = mix(math_("MULTIPLY_ADD", haze, .85, .07, cl=True), c, (.16, .36, .72))
    em = N("ShaderNodeEmission")
    K(c, em.inputs[0])
    K(math_("MULTIPLY", lit, 1.15), em.inputs[1])
    ou = N("ShaderNodeOutputMaterial")
    K(em.outputs[0], ou.inputs[0])
    o.data.materials.append(m)
    # thin air: a slightly larger shell, brightest right at the edge
    a = o.copy()
    a.data = o.data.copy()
    a.data.materials.clear()
    a.scale = [q * 1.0075 for q in o.scale]
    bpy.context.scene.collection.objects.link(a)
    m2 = bpy.data.materials.new("PLANET_AIR")
    m2.use_nodes = True
    t = m2.node_tree
    t.nodes.clear()
    N, K = t.nodes.new, t.links.new
    g, fr, tr, em, ad, ou = (N("ShaderNode" + n) for n in ("NewGeometry", "VectorMath", "BsdfTransparent", "Emission", "AddShader", "OutputMaterial"))
    fr.operation = "DOT_PRODUCT"
    K(g.outputs["Normal"], fr.inputs[0])
    K(g.outputs["Incoming"], fr.inputs[1])
    x = math_("ABSOLUTE", fr.outputs["Value"])                                          # 0 at the shell's edge, .122 at the ground's edge
    s = math_("MULTIPLY", math_("POWER", math_("DIVIDE", x, .122, cl=True), 2.6), math_("POWER", math_("SUBTRACT", 1.0, x), 5.0))
    s = math_("MULTIPLY", s, math_("SUBTRACT", 1.0, g.outputs["Backfacing"]))
    em.inputs[0].default_value = (.22, .50, 1.0, 1)
    K(math_("MULTIPLY", s, .9), em.inputs[1])
    K(tr.outputs[0], ad.inputs[0])
    K(em.outputs[0], ad.inputs[1])
    K(ad.outputs[0], ou.inputs[0])
    a.data.materials.append(m2)
    for q in (o, a):
        q.visible_diffuse = q.visible_glossy = q.visible_shadow = q.visible_volume_scatter = q.visible_transmission = False


def limb_from_picture(pts, m, f):
    """Axis and half angle of the planet whose edge passes through picture points (2000 x 1125)."""
    D = []
    for u, v in pts:
        d = m.to_3x3() @ Vector(((u - 1000) / 1000 / f, (562.5 - v) / 1000 / f, -1))
        D.append(d.normalized()[:])
    D = np.array(D)
    n, *_ = np.linalg.lstsq(D, np.ones(len(D)), rcond=None)                             # d . n = 1 -> cos(half) = 1/|n|
    L = np.linalg.norm(n)
    return Vector(n / L), math.acos(min(1, 1 / L))


def match_camera(fit):
    """The camera solved from the picture (fit.json) as Blender camera settings."""
    px, py, pz, yaw, pit, roll, f = fit["cam"]
    fw = Vector((math.cos(pit) * math.cos(yaw), math.cos(pit) * math.sin(yaw), math.sin(pit)))
    r = fw.cross(Vector((0, 0, 1))).normalized()
    u = r.cross(fw)
    r2, u2 = r * math.cos(roll) + u * math.sin(roll), -r * math.sin(roll) + u * math.cos(roll)
    m = Matrix((r2, u2, -fw)).transposed().to_4x4()
    m.translation = (px, py, pz)
    return m, 2 * math.atan(1 / f)


VIEWS = {"film1": ((37, 6, 27), (1, 52, 13), 50), "film2": ((56, 88, 26), (11, 115.5, 20), 44), "tower": ((52, 66, 40), (2, 104, 27), 42), "engines": ((74, 205, 26), (12, 172, 3), 48), "port": ((190, 60, 40), (0, 92, 4), 52), "stern": ((95, 300, 70), (6, 120, 4), 38), "under": ((120, -60, -75), (4, 85, 0), 44), "top": ((10, 60, 330), (0, 95, 0), 38),
         "hangar": ((40, 40, 8), (12, 55, 5), 50), "bridge": ((48, 62, 42), (2, 106, 25), 45), "bowside": ((62, -26, 22), (9, 22, 5), 48), "deck": ((22, -8, 30), (0, 48, 14), 55)}


# The Thalassa pictures of the city job (tools/citygen/astra_tcg/tools/render.py): their own cameras and suns, so the ship can be
# laid over them at its true size. eye, look at, lens (36 mm film), way the light goes, ship: (metres away, px across, altitude)
CITY = {"city": ((160, -460, 597), (160 + math.sin(math.radians(34)) * 3000, -460 + math.cos(math.radians(34)) * 3000, 597 - math.tan(.244) * 3000), 48, (.9, -.32, -.37), (1500, 1290, 452, -.86)),
        "crown": ((1870, 2510, 401), (2060, 2800, 366), 40, (.9, -.32, -.92), (540, 318, 398, .72))}


def city_camera(name):
    """Camera and light of a city picture in the ship's frame."""
    eye, at, lens, light, (dist, px, alt, side) = CITY[name]
    eye, at = Vector(eye), Vector(at)
    f = 1600 * lens / 36
    q = (at - eye).to_track_quat("-Z", "Y")
    v = q @ Vector(((px - 800) / f, 0, -1))                                             # out to where the ship hangs
    v = Vector((v.x, v.y, 0)).normalized()
    left = Vector((-v.y, v.x, 0))
    bow = (left * side - v * math.sqrt(1 - side * side)).normalized()
    where = eye + v * dist
    where.z = alt
    M = T(*where) @ R(0, 0, math.degrees(math.atan2(bow.y, bow.x)) + 90) @ T(0, -91, -10)
    C = T(*eye) @ q.to_matrix().to_4x4()
    return M.inverted() @ C, 2 * math.atan(18 / lens), M.inverted().to_3x3() @ Vector(light)


def main():
    a = argparse.ArgumentParser()
    a.add_argument("tex")
    a.add_argument("out")
    a.add_argument("--view", default="match")
    a.add_argument("--fit", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "picture_camera.json"))
    a.add_argument("--w", type=int, default=1000)
    a.add_argument("--spp", type=int, default=12)
    a.add_argument("--only")
    a.add_argument("--save")
    a.add_argument("--city", choices=list(CITY), help="see-through picture through the camera of a city picture")
    a.add_argument("--fire", action="store_true", help="only the engine fire, on black (to be added on top)")
    a.add_argument("--frame", type=int, default=0, help="moment of the engine fire")
    a.add_argument("--crop", help="x0,y0,x1,y1 of the picture, 0..1 from the top left")
    a.add_argument("--space", action="store_true", help="planet and stars behind the ship")
    a = a.parse_args()
    t0 = time.time()
    bpy.ops.wm.read_factory_settings(use_empty=True)
    sc = bpy.context.scene
    if a.only:
        if a.only in ship.GUNS:
            gun(a.only, T(), 25, 12, (0, .6))
        else:
            put(piece(a.only)[0], T())
    else:
        d = build()
        put(piece("fighter")[0], T(14.6, 91.8, 3.5) @ R(0, 0, 90) @ R(0, 0, -8))
        put(piece("fighter")[0], T(45, 37, 8.4) @ R(-4, 0, 0) @ R(0, 10, 4))
        put(piece("fighter")[0], T(-30, 69, 12.6) @ R(-3, 0, 0) @ R(0, -8, -6))
        for px, py, a_ in ((10.6, 52.2, 40), (11.2, 54.6, -20), (10.0, 55.6, 150), (8.4, 88.0, 100), (13.2, 95.2, 200)):
            put(piece("figure")[0], T(px, py, 1.93) @ R(0, 0, a_))
        ye = 166.4 + d + 9
        FIRE = ship.fires()
        FIRE += [((f[0] + s * 1.95, f[1] + 4.6, f[2] + .1), .42, 1.6) for f in ((45, 37, 8.4), (-30, 69, 12.6)) for s in (-1, 1)]
        for yy in (46.0, 46.0 + 16.4 + 21.8):                                           # hangar lamps
            for s in (1, -1):
                for x in (5, 10):
                    ld = bpy.data.lights.new("h", "AREA")
                    ld.energy, ld.size, ld.size_y, ld.shape, ld.color = 480, 1.2, 9, "RECTANGLE", (.72, .87, 1.0)
                    lo = bpy.data.objects.new("h", ld)
                    lo.location = (x * s, yy + 8.2, 7.3)
                    sc.collection.objects.link(lo)
    materials(a.tex)
    tri = sum(v[1] if isinstance(v, tuple) else sum(q[3] for q in v.values()) for v in CACHE.values())
    inst = sum(sum(len(p.vertices) - 2 for p in o.data.polygons) for o in sc.objects if o.type == "MESH") if a.only else 0
    print("pieces", len(CACHE), "own triangles", tri, inst, "objects", len(sc.objects), "built in", round(time.time() - t0), "s", flush=True)
    # sun from port and astern, high; earthlight from below
    su = bpy.data.lights.new("sun", "SUN")
    su.energy, su.angle, su.color = 6.4, .01, (1, .93, .83)
    so = bpy.data.objects.new("sun", su)
    so.rotation_euler = Vector((.60, .36, .72)).to_track_quat("Z", "Y").to_euler()
    sc.collection.objects.link(so)
    w = bpy.data.worlds.new("w")
    sc.world = w
    w.use_nodes = True
    t = w.node_tree
    g = t.nodes.new("ShaderNodeTexCoord")
    sx = t.nodes.new("ShaderNodeSeparateXYZ")
    rp = t.nodes.new("ShaderNodeValToRGB")
    mr = t.nodes.new("ShaderNodeMapRange")
    t.links.new(g.outputs["Generated"], sx.inputs[0])
    t.links.new(sx.outputs[2], mr.inputs[0])
    mr.inputs[1].default_value, mr.inputs[2].default_value = -1, 1
    t.links.new(mr.outputs[0], rp.inputs[0])
    e = rp.color_ramp.elements
    e[0].position, e[0].color = 0, (.20, .26, .33, 1)
    e[1].position, e[1].color = 1, (.12, .135, .165, 1)
    for p, c in ((.46, (.34, .43, .54, 1)), (.56, (.13, .16, .22, 1))):
        q = e.new(p)
        q.color = c
    bg = t.nodes["Background"] if "Background" in t.nodes else t.nodes.new("ShaderNodeBackground")
    t.links.new(rp.outputs[0], bg.inputs[0])
    bg.inputs[1].default_value = 1.0
    if not any(n.type == "OUTPUT_WORLD" for n in t.nodes):
        t.links.new(bg.outputs[0], t.nodes.new("ShaderNodeOutputWorld").inputs[0])
    cd = bpy.data.cameras.new("c")
    co = bpy.data.objects.new("c", cd)
    sc.collection.objects.link(co)
    sc.camera = co
    cd.clip_end = 5000
    asp = 1125 / 2000
    if a.only:
        bb = [o.matrix_world @ Vector(c) for o in sc.objects if o.type == "MESH" for c in o.bound_box]
        lo, hi = Vector(map(min, zip(*bb))), Vector(map(max, zip(*bb)))
        c, r = (lo + hi) / 2, (hi - lo).length / 2
        co.location = c + Vector((.75, -.75, .5)).normalized() * r * 2.7
        co.rotation_euler = (co.location - c).to_track_quat("Z", "Y").to_euler()
        cd.angle = math.radians(42)
        so.rotation_euler = Vector((.7, -.2, .7)).to_track_quat("Z", "Y").to_euler()
    elif a.city:
        co.matrix_world, cd.angle, way = city_camera(a.city)
        so.rotation_euler = way.to_track_quat("-Z", "Y").to_euler()
        su.energy, su.color = (7.7 if a.city == "city" else 5.0), (1, .875, .7)
    elif a.view == "match":
        co.matrix_world, cd.angle = match_camera(json.load(open(a.fit)))
    else:
        p, q, fov = VIEWS[a.view]
        co.location = p
        co.rotation_euler = (Vector(p) - Vector(q)).to_track_quat("Z", "Y").to_euler()
        cd.angle = math.radians(fov)
        if a.view in ("bowside", "deck", "under"):
            so.rotation_euler = Vector((.75, -.1, .66)).to_track_quat("Z", "Y").to_euler()
    if not a.only:
        jets(a.tex, co.matrix_world.translation if a.view == "match" or a.city else co.location, FIRE, a.frame)
    r = sc.render
    r.engine = "CYCLES"
    r.resolution_x, r.resolution_y = a.w, round(a.w * asp)
    if a.crop:
        x0, y0, x1, y1 = map(float, a.crop.split(","))
        r.use_border = r.use_crop_to_border = True
        r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = x0, x1, 1 - y1, 1 - y0
    r.film_transparent = not a.space
    if a.space:
        m, ang = match_camera(json.load(open(a.fit)))
        axis, half = limb_from_picture([(0, 258), (500, 262), (1030, 335), (1560, 478), (2000, 645)], m, 1 / math.tan(ang / 2))
        sun = Vector((.60, .36, .72))
        planet(a.tex, axis, half, co.location.copy(), (sun + Vector((.2, 0, .3))).normalized())
        cd.clip_end = 90000
        bpy.context.view_layer.objects.active = None
        rng = np.random.default_rng(2)                                                  # stars: specks far behind
        me = bpy.data.meshes.new("stars")
        V, F = [], []
        for _ in range(2600):
            d = Vector(rng.normal(size=3)).normalized()
            s_ = 80000 * .00022 * (rng.random() ** 5 * 2.4 + .5)
            u_ = d.orthogonal().normalized() * s_
            w_ = d.cross(u_)
            k = len(V)
            V += [co.location + d * 80000 + q for q in (u_, w_, -u_, -w_)]
            F.append((k, k + 1, k + 2, k + 3))
        me.from_pydata(V, [], F)
        ms = bpy.data.materials.new("STARS")
        ms.use_nodes = True
        ms.node_tree.nodes.clear()
        e_, o_ = ms.node_tree.nodes.new("ShaderNodeEmission"), ms.node_tree.nodes.new("ShaderNodeOutputMaterial")
        e_.inputs[1].default_value = 1.4
        ms.node_tree.links.new(e_.outputs[0], o_.inputs[0])
        me.materials.append(ms)
        q = put(me, T(), "stars")
        q.visible_diffuse = q.visible_glossy = False
        lp = t.nodes.new("ShaderNodeLightPath")                                         # black sky for the eye only
        mx = t.nodes.new("ShaderNodeMath")
        mx.operation = "SUBTRACT"
        mx.inputs[0].default_value = 1
        t.links.new(lp.outputs["Is Camera Ray"], mx.inputs[1])
        t.links.new(mx.outputs[0], bg.inputs[1])
    if a.city:
        bg.inputs[1].default_value = 2.3                                                # open sky and bright ground all round, no black space
    if a.fire:
        for o in sc.objects:
            if o.type == "MESH" and o.name.split(".")[0] != "jet":
                o.is_holdout = True
        r.film_transparent = False
        bg.inputs[1].default_value = 0
        for i in bg.inputs[0].links:
            t.links.remove(i)
        bg.inputs[0].default_value = (0, 0, 0, 1)
    c = sc.cycles
    c.device, c.samples, c.use_adaptive_sampling = "CPU", a.spp, True
    c.max_bounces, c.diffuse_bounces, c.glossy_bounces, c.volume_bounces, c.transparent_max_bounces = 5, 2, 3, 0, 8
    c.sample_clamp_indirect = 6
    c.use_denoising, c.denoiser = True, "OPENIMAGEDENOISE"
    sc.view_settings.view_transform = "AgX"
    sc.view_settings.look = "AgX - High Contrast"
    sc.view_settings.exposure = {"city": .28, "crown": -.05}.get(a.city, .3)
    r.image_settings.file_format, r.image_settings.color_mode = "PNG", "RGBA"
    r.filepath = a.out
    if a.save:
        bpy.ops.wm.save_as_mainfile(filepath=a.save)
    if a.save:
        return
    bpy.ops.render.render(write_still=True)
    print("done", a.out, round(time.time() - t0), "s", flush=True)


if __name__ == "__main__":
    main()
