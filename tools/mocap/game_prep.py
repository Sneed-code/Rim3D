"""Cuts cleaned mocap clips to how the game plays them (docs/design/mocap-clips.md "In the game"): getting into and out of
bed with the head on the pillow, sitting down, the partner of a pair about its own spot, a hug that lets go again. Each
result is an FBX beside the cleaned ones (with the body's mesh: the game's importer makes a skeletal mesh of each clip and
reads the rest pose off it), and a row in assets/animations.json.

Usage (Blender 4.5 or later): blender -b --python tools/mocap/game_prep.py -- <folder of cleaned clips> <out folder> [names]
Then on any Python: python3 tools/mocap/game_prep.py --register <out folder>  (animations.json and MotionTakes.json)

A clip's body faces -Y, its left is +X. A bed clip has the hips' resting place at the origin and the head towards +Y.
"""
import json
import math
import os
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
FPS = 30
# parts: (clip, from, to, reversed[, slower: this many times as long]), blended over `blend` seconds, each turned and moved to carry on from the one before.
# scoot: (metres to the left, from, to seconds): moved that far over the bed while the legs swing, so it stands clear of it.
# closer: (metres forward, in from, to, out from, to seconds): the tracking kept the two of a hug apart, so each steps in more.
# head: turned so the head points to +Y at the "start" or the "end"; turn: degrees more. origin: where the hips are at (0, 0).
# along: metres towards +Y (the head of a bed: the toes stay clear of its foot board). close: a loop made of parts, its end
# blended into its beginning. narrow: degrees each leg comes in, where somebody was filmed standing too wide (the feet stay flat).
CLIPS = {
    "BedLieDown": {"parts": [("LieDownInBed", 0.0, 6.2, False)], "head": "end", "origin": "end", "scoot": (-0.25, 1.1, 2.1),
                   "comment": "Into bed: stands at the bed's side (on its right), sits, swings its legs up, lies down."},
    "BedGetUp": {"parts": [("WakeUpStretch", 0.4, 4.6, False), ("GetUpFromBed", 1.9, 3.3, False)], "head": "start", "origin": "start",
                 "scoot": (0.3, 1.0, 1.8), "along": 0.07, "comment": "Wakes, sits up on the bed's edge, stretches and stands up on its left."},
    "BedGetUpB": {"parts": [("WakeUpRubEyes", 0.0, 4.0, False), ("GetUpFromBed", 1.9, 3.3, False)], "head": "start", "origin": "start",
                  "scoot": (0.3, 1.1, 2.0), "along": 0.07, "comment": "Wakes, sits up on the bed's edge, rubs its eyes and stands up on its left."},
    "FloorGetUp": {"parts": [("GetUpFromBed", 0.0, 3.3, False)], "head": "start", "origin": "start",
                   "comment": "Gets up off a bedroll or the ground."},
    "SitDown": {"parts": [("SitToEat", 1.5, 2.5, False)], "origin": "end", "comment": "Sits down on a chair behind it."},
    "StandUp": {"parts": [("SitToEat", 1.5, 2.5, True)], "origin": "start", "comment": "Gets up from a chair (the sitting down, backwards)."},
    "SofaSit": {"parts": [("PairSitOnBed", 1.2, 2.0, False, 5), ("PairSitOnBed", 2.0, 1.2, True, 5)], "origin": "start", "loop": True, "close": True,
                "comment": "Sits back at ease, hands in the lap, shifting a little."},
    "SofaWatch": {"parts": [("PairSitOnBed", 1.2, 2.0, False, 5), ("PairSitOnBed", 2.0, 1.2, True, 5), ("WatchTv", 0.0, 1.4, False, 1.6)],
                  "origin": "start", "loop": True, "close": True, "comment": "Watches television: sits at ease, then leans in with the remote."},
    "ResearchLong": {"parts": [("ResearchDesk", 0.0, None, False)] * 3 + [("StretchAtDesk", 0.0, None, False)], "origin": "start", "loop": True, "close": True,
                     "comment": "Works at a desk and now and then stretches."},
    "SewLong": {"parts": [("SewCloth", 0.0, None, False)] * 3 + [("HoldUpCloth", 0.0, None, False)], "origin": "start", "loop": True, "close": True,
                "comment": "Sews and now and then holds the cloth up to look at it."},
    "SmithLong": {"parts": [("SmithAnvil", 0.0, None, False)] * 3 + [("Quench", 0.0, None, False)], "origin": "start", "loop": True, "close": True,
                  "comment": "Hammers at the anvil and now and then cools the metal."},
    "LiftWounded": {"parts": [("PairRescueCarry", 1.9, 5.6, False)], "origin": "end", "along": -0.15,
                    "comment": "Down on a knee beside the wounded, takes hold and stands up with them."},
    "SlaveBrace": {"parts": [("Vomit", 1.9, 5.3, False), ("Vomit", 5.3, 1.9, True)], "origin": "start", "loop": True, "close": True,
                   "comment": "Bent over with the hands on the knees, holding still."},
    "SlaveKneel": {"parts": [("Surrender", 0.0, 6.0, False)], "origin": "start",
                   "comment": "Puts its hands up and goes down on its knees."},
    "WhipStrokes": {"parts": [("WhipStroke", 0.0, None, False)], "origin": "start", "loop": True, "close": True,
                    "comment": "One overhand stroke with a step, right hand, over and over."},
    "CaneStrokes": {"parts": [("CaneStroke", 0.0, None, False)], "origin": "start", "loop": True, "close": True,
                    "comment": "One sideways stroke with the right hand, over and over."},
    "SmokeEasy": {"parts": [("SmokeDraw", 0.5, 4.2, False), ("SmokeDraw", 4.2, 3.5, True, 5)], "origin": "start", "loop": True, "close": True,
                    "comment": "A draw on a smoke, standing; then the arm held out at ease for a while."},
    "PlayFluteStand": {"parts": [("PlayFlute", 0.0, None, False)], "origin": "start", "loop": True, "narrow": 6.5,
                       "comment": "Plays a flute to the right, the feet under the hips."},
    "JuggleStand": {"parts": [("Juggle", 0.0, None, False)], "origin": "start", "loop": True, "narrow": 4.0,
                    "comment": "Juggles three balls, the feet under the hips."},
    "PickUpLoad": {"parts": [("PickUpBasket", 0.4, 1.3, False, 1.6)], "origin": "end",
                   "comment": "Bends to a basket or box on the ground and comes up with it in both hands."},
    "PutDownLoad": {"parts": [("PickUpBasket", 1.3, 0.4, True, 1.6)], "origin": "start",
                    "comment": "Sets a basket or box down on the ground and straightens up (the picking up, backwards)."},
    "PairCuddleB": {"parts": [("PairCuddlePartner", 0.0, None, False)], "own": True, "pair": "PairCuddle", "loop": True},
    "PairChitchatB": {"parts": [("PairChitchatPartner", 0.0, None, False)], "own": True, "pair": "PairChitchat", "loop": True},
    "PairArgumentB": {"parts": [("PairArgumentPartner", 0.0, 6.0, False)], "own": True, "pair": "PairArgument"},
    "PairProposalB": {"parts": [("PairProposalPartner", 0.0, None, False)], "own": True, "pair": "PairProposal"},
    "PairPassJointB": {"parts": [("PairPassJointPartner", 0.0, None, False)], "own": True, "pair": "PairPassJoint"},
    "PairGiveLightB": {"parts": [("PairGiveLightPartner", 0.0, None, False)], "own": True, "pair": "PairGiveLight"},
    "PairTalkSmokeB": {"parts": [("PairTalkSmokePartner", 0.0, None, False)], "own": True, "pair": "PairTalkSmoke", "loop": True},
    "PairBarkeeperB": {"parts": [("PairBarkeeperPartner", 0.0, None, False)], "own": True, "pair": "PairBarkeeper"},
    "PairBegCoinB": {"parts": [("PairBegCoinPartner", 0.0, None, False)], "own": True, "pair": "PairBegCoin"},
    "PairBlessingB": {"parts": [("PairBlessingPartner", 0.0, None, False)], "own": True, "pair": "PairBlessing"},
    "PairGateGuardB": {"parts": [("PairGateGuardPartner", 0.0, None, False)], "own": True, "pair": "PairGateGuard"},
    "PairGiveBreadB": {"parts": [("PairGiveBreadPartner", 0.0, None, False)], "own": True, "pair": "PairGiveBread"},
    "PairHaggleB": {"parts": [("PairHagglePartner", 0.0, None, False)], "own": True, "pair": "PairHaggle"},
    "PairLoadCartB": {"parts": [("PairLoadCartPartner", 0.0, None, False)], "own": True, "pair": "PairLoadCart"},
    "PairPickpocketB": {"parts": [("PairPickpocketPartner", 0.0, None, False)], "own": True, "pair": "PairPickpocket"},
    "PairPortersA": {"parts": [("PairPorters", 0.0, 2.27, False), ("PairPorters", 2.27, 2.22, True, 16), ("PairPorters", 2.22, 2.27, False, 16), ("PairPorters", 2.27, 0.0, True)], "own": True, "pair": "PairPorters",
                     "comment": "Two take a heavy chest by its ends, lift it with bent knees and back, hold it so, and set it down again where it stood."},
    "PairPortersB": {"parts": [("PairPortersPartner", 0.0, 2.27, False), ("PairPortersPartner", 2.27, 2.22, True, 16), ("PairPortersPartner", 2.22, 2.27, False, 16), ("PairPortersPartner", 2.27, 0.0, True)], "own": True, "pair": "PairPorters",
                     "comment": "Two take a heavy chest by its ends, lift it with bent knees and back, hold it so, and set it down again where it stood."},
    "PairSlowDanceA": {"parts": [("PairSlowDance", 3.9, 5.7, False), ("PairSlowDance", 0.0, 1.4, False), ("PairSlowDance", 1.4, 0.0, True), ("PairSlowDance", 5.7, 3.9, True)], "own": True, "pair": "PairSlowDance", "loop": True, "close": True,
                       "comment": "A couple sways in each other's arms. Only where the tracking held: between, the one of them spins (Grok)."},
    "PairSlowDanceB": {"parts": [("PairSlowDancePartner", 3.9, 5.7, False), ("PairSlowDancePartner", 0.0, 1.4, False), ("PairSlowDancePartner", 1.4, 0.0, True), ("PairSlowDancePartner", 5.7, 3.9, True)], "own": True, "pair": "PairSlowDance", "loop": True, "close": True,
                       "comment": "A couple sways in each other's arms. Only where the tracking held: between, the one of them spins (Grok)."},
    "PairSealDealB": {"parts": [("PairSealDealPartner", 0.0, None, False)], "own": True, "pair": "PairSealDeal"},
    "PairServePotB": {"parts": [("PairServePotPartner", 0.0, None, False)], "own": True, "pair": "PairServePot"},
    "PairShareBenchA": {"parts": [("PairShareBench", 0.0, 8.7, False), ("PairShareBench", 8.7, 0.0, True)], "own": True, "pair": "PairShareBench", "loop": True,
                        "comment": "Two on a bench: one draws, hands it over, the other draws; then the same backwards, so it comes back (Grok)."},
    "PairShareBenchB": {"parts": [("PairShareBenchPartner", 0.0, 8.7, False), ("PairShareBenchPartner", 8.7, 0.0, True)], "own": True, "pair": "PairShareBench", "loop": True,
                        "comment": "Two on a bench: one draws, hands it over, the other draws; then the same backwards, so it comes back (Grok)."},
    "PairHugA": {"parts": [("PairHug", 0.3, 1.5, False), ("PairHug", 2.7, 4.4, False), ("PairHug", 4.4, 3.2, True), ("PairHug", 1.5, 0.6, True)],
                 "own": True, "pair": "PairHug", "closer": (0.15, 0.4, 1.2, 3.0, 3.8)},
    "PairHugB": {"parts": [("PairHugPartner", 0.3, 1.5, False), ("PairHugPartner", 2.7, 4.4, False), ("PairHugPartner", 4.4, 3.2, True), ("PairHugPartner", 1.5, 0.6, True)],
                 "own": True, "pair": "PairHug", "closer": (0.15, 0.4, 1.2, 3.0, 3.8)},
    "BackRubTableLie": {"parts": [("PairBackRubTableB", 0.0, None, False)], "head": "start", "origin": "start", "loop": True,
                        "comment": "Lies on the front on a massage table; its other is PairBackRubTableA."},
    "PairShoulderRubA": {"parts": [("PairShoulderRub", 0.0, None, False)], "own": True, "pair": "PairShoulderRub", "loop": True,
                         "comment": "Massages the shoulders and upper back of somebody sitting in front (CMU 22_09, tools/mocap/cmu_pair.py)."},
    "PairShoulderRubB": {"parts": [("PairShoulderRubPartner", 0.0, None, False)], "own": True, "pair": "PairShoulderRub", "loop": True,
                         "comment": "Sits on a stool, 0.45 m, and has the shoulders massaged (CMU 23_09, tools/mocap/cmu_pair.py)."},
}
PAIRS = {"PairShareBench": (0.0, None), "PairPassJoint": (0.0, None), "PairGiveLight": (0.0, None), "PairTalkSmoke": (0.0, None), "PairChitchat": (0.0, None), "PairArgument": (0.0, 1.0), "PairProposal": (0.0, 1.0), "PairHug": (0.3, 0.4), "PairCuddle": (0.0, None), "PairShoulderRub": (0.0, None), "PairSlowDance": (0.0, 1.4),
         "PairBarkeeper": (0.0, None), "PairBegCoin": (3.0, 6.0), "PairBlessing": (1.0, 7.0), "PairGateGuard": (1.5, None), "PairGiveBread": (0.3, 2.5), "PairHaggle": (0.0, None), "PairLoadCart": (2.0, 3.4), "PairPickpocket": (3.0, 7.0), "PairPorters": (0.5, 3.0), "PairSealDeal": (0.5, None), "PairServePot": (0.0, None)}
BLEND = 0.35


def main_blender(src, out, names):
    import bpy
    import numpy as np
    from mathutils import Matrix, Quaternion, Vector

    def load(name, meshes=False):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.fbx(filepath=f"{src}/{name}/{name}.fbx", use_anim=True)
        for o in list(bpy.data.objects):
            if o.type != "ARMATURE" and not (meshes and o.type == "MESH"):
                bpy.data.objects.remove(o)
        return next(o for o in bpy.data.objects if o.type == "ARMATURE")

    cache = {}

    def sample(name):
        """World matrix of the hips and the other bones' own turns, for each frame."""
        if name in cache:
            return cache[name]
        arm = load(name)
        first, last = (int(round(v)) for v in arm.animation_data.action.frame_range)
        hips = next(b for b in arm.pose.bones if b.parent is None)
        root, rots, marks = [], [], []
        by = {b.name.split(":")[-1]: b for b in arm.pose.bones}
        for f in range(first, last + 1):
            bpy.context.scene.frame_set(f)
            world = arm.matrix_world @ hips.matrix
            root.append((world.to_translation(), world.to_quaternion()))
            rots.append({b.name: b.matrix_basis.to_quaternion() for b in arm.pose.bones if b.parent is not None})
            at = {k: arm.matrix_world @ by[k].head for k in ("Hips", "Head", "LeftUpLeg", "RightUpLeg")}
            marks.append(at)
        cache[name] = (root, rots, marks)
        return cache[name]

    def yaw(mark):
        v = mark["LeftUpLeg"] - mark["RightUpLeg"]
        return math.atan2(v.y, v.x)

    def moved(frames, angle, shift):
        """The frames turned about the world's origin, then moved over the ground."""
        q = Quaternion((0, 0, 1), angle)
        s = Vector((shift[0], shift[1], 0.0))
        return [((q @ p + s, q @ r), rot, {k: q @ v + s for k, v in m.items()}) for (p, r), rot, m in frames]

    def between(x, y, t):
        (p0, r0), q0, m0 = x
        (p1, r1), q1, m1 = y
        return ((p0.lerp(p1, t), r0.slerp(r1, t)), {k: q0[k].slerp(q1[k], t) for k in q0}, {k: m0[k].lerp(m1[k], t) for k in m0})

    def stretched(part, times):
        out = []
        for i in range(int(round((len(part) - 1) * times)) + 1):
            at = min(i / times, len(part) - 1)
            j = min(int(at), len(part) - 2)
            out.append(between(part[j], part[j + 1], at - j))
        return out

    def pair_frame(pair):
        """Of a pair as captured: where each stands and faces at the start (means), so either can stand on its own spot."""
        a, b = PAIRS[pair]
        res = []
        for name in (pair, pair + "Partner"):
            marks = sample(name)[2]
            i0 = int(a * FPS)
            i1 = len(marks) if b is None else max(i0 + 1, int(b * FPS))
            part = marks[i0:i1]
            at = sum((m["Hips"] for m in part), Vector()) / len(part)
            c = sum(math.cos(yaw(m)) for m in part)
            s = sum(math.sin(yaw(m)) for m in part)
            res.append((at, math.atan2(s, c)))
        return res

    report_path = Path(out) / "game_prep.json"
    report = json.loads(report_path.read_text()) if report_path.exists() else {"clips": {}, "pairs": {}}
    for name, spec in CLIPS.items():
        if names and name not in names:
            continue
        frames = []
        for clip, a, b, back, *slower in spec["parts"]:
            root, rots, marks = sample(clip)
            lo, hi = (a, b) if not back else (min(a, b), max(a, b))
            i0 = int(round(lo * FPS))
            i1 = len(root) if hi is None else min(len(root), int(round(hi * FPS)) + 1)
            part = list(zip(root[i0:i1], rots[i0:i1], marks[i0:i1]))
            if back:
                part.reverse()
            if slower:
                part = stretched(part, slower[0])
            if frames:
                n = int(BLEND * FPS)
                if not spec.get("own"):  # carries on from where the last part ended
                    turn = yaw(frames[-n][2]) - yaw(part[0][2])
                    part = moved(part, turn, (0, 0))
                    d = frames[-n][2]["Hips"] - part[0][2]["Hips"]
                    part = moved(part, 0.0, (d.x, d.y))
                mixed = []
                for i in range(n):
                    t = (i + 1) / (n + 1)
                    t = t * t * (3 - 2 * t)
                    mixed.append(between(frames[len(frames) - n + i], part[i], t))
                frames = frames[:-n] + mixed + part[n:]
            else:
                frames = part
        if spec.get("close"):
            n = int(BLEND * FPS)
            head = moved(frames[:n], yaw(frames[-n][2]) - yaw(frames[0][2]), (0, 0))
            d = frames[-n][2]["Hips"] - head[0][2]["Hips"]
            head = moved(head, 0.0, (d.x, d.y))
            smooth = lambda t: t * t * (3 - 2 * t)
            frames = frames[n:-n] + [between(frames[len(frames) - n + i], head[i], smooth((i + 1) / (n + 1))) for i in range(n)]
            # What the turns and steps of its parts add up to, spread over the whole loop.
            a, z = frames[0][2], frames[-1][2]
            turn, off = yaw(z) - yaw(a), z["Hips"] - a["Hips"]
            centre = a["Hips"].copy()
            even = []
            for i, frame in enumerate(frames):
                t = i / (len(frames) - 1)
                f = moved([frame], 0.0, (-centre.x - off.x * t, -centre.y - off.y * t))
                even += moved(moved(f, -turn * t, (0, 0)), 0.0, (centre.x, centre.y))
            frames = even
        if spec.get("own"):
            pair = spec["pair"]
            (la, lyaw), (pa, pyaw) = pair_frame(pair)
            partner = not name.endswith("A")
            at, face = (pa, pyaw) if partner else (la, lyaw)
            frames = moved(frames, 0.0, (-at.x, -at.y))
            frames = moved(frames, -face, (0, 0))
            line = pa - la
            ahead = math.atan2(line.y, line.x)
            turn = lambda way, facing: (math.degrees(way - (facing - math.pi / 2)) + 180) % 360 - 180
            report["pairs"][pair] = {"apart": round(line.xy.length, 3), "leadTurn": round(turn(ahead, lyaw), 1),
                                     "partnerTurn": round(turn(ahead + math.pi, pyaw), 1)}
        else:
            key = frames[-1] if spec["origin"] == "end" else frames[0]
            hips, head = key[2]["Hips"], key[2]["Head"]
            angle = math.pi / 2 - math.atan2(head.y - hips.y, head.x - hips.x) if spec.get("head") else -yaw(key[2])
            frames = moved(frames, 0.0, (-hips.x, -hips.y))
            frames = moved(frames, angle, (0, 0))
        if spec.get("scoot"):
            far, a, b = spec["scoot"]
            shifted = []
            for i, frame in enumerate(frames):
                t = min(1.0, max(0.0, (i / FPS - a) / (b - a)))
                t = t * t * (3 - 2 * t)
                shifted += moved([frame], 0.0, (far * (1.0 - t if spec["origin"] == "end" else t), 0.0))
            frames = shifted
        if spec.get("along"):
            frames = moved(frames, 0.0, (0.0, spec["along"]))
        if spec.get("closer"):
            far, a, b, c, d = spec["closer"]
            shifted = []
            for i, frame in enumerate(frames):
                t = min(1.0, max(0.0, min((i / FPS - a) / (b - a), (d - i / FPS) / (d - c))))
                shifted += moved([frame], 0.0, (0.0, -far * t * t * (3 - 2 * t)))
            frames = shifted

        arm = load(spec["parts"][0][0], meshes=True)
        hipbone = next(b for b in arm.pose.bones if b.parent is None)
        old = arm.animation_data.action
        arm.animation_data.action = bpy.data.actions.new(name)
        bpy.data.actions.remove(old)
        inv = arm.matrix_world.inverted()
        rest = hipbone.bone.matrix_local.inverted()
        scale = Matrix.Diagonal((*arm.matrix_world.to_scale(), 1.0))
        last = {}
        bones = {b.name.split(":")[-1]: b for b in arm.pose.bones}

        def narrowed(degrees):
            """Each leg comes in by so much, the feet keep their turn, and the hips rise by what that makes the legs longer."""
            view = bpy.context.view_layer
            view.update()
            low = min((arm.matrix_world @ bones[s + "Foot"].head).z for s in ("Left", "Right"))
            for side, way in (("Left", 1), ("Right", -1)):
                leg, foot = bones[side + "UpLeg"], bones[side + "Foot"]
                flat = (arm.matrix_world @ foot.matrix).to_quaternion()
                world = arm.matrix_world @ leg.matrix
                at = Matrix.Translation(world.to_translation())
                leg.matrix = inv @ at @ Matrix.Rotation(math.radians(way * degrees), 4, "Y") @ at.inverted() @ world
                view.update()
                foot.matrix = inv @ Matrix.Translation(arm.matrix_world @ foot.head) @ flat.to_matrix().to_4x4() @ scale
                view.update()
            rise = low - min((arm.matrix_world @ bones[s + "Foot"].head).z for s in ("Left", "Right"))
            hipbone.matrix = inv @ Matrix.Translation((0, 0, rise)) @ arm.matrix_world @ hipbone.matrix
            view.update()

        for b in arm.pose.bones:
            b.rotation_mode = "QUATERNION"
        for i, ((p, r), rot, _) in enumerate(frames):
            basis = rest @ inv @ Matrix.Translation(p) @ r.to_matrix().to_4x4() @ scale
            hipbone.location = basis.to_translation()
            quats = {hipbone.name: basis.to_quaternion(), **rot}
            if spec.get("narrow"):
                for b in arm.pose.bones:
                    b.rotation_quaternion = quats[b.name]
                narrowed(spec["narrow"])
                quats = {b.name: b.matrix_basis.to_quaternion() for b in arm.pose.bones}
            hipbone.keyframe_insert("location", frame=1 + i)
            for b in arm.pose.bones:
                q = quats[b.name]
                if b.name in last and last[b.name].dot(q) < 0:
                    q = -q
                last[b.name] = q
                b.rotation_quaternion = q
                b.keyframe_insert("rotation_quaternion", frame=1 + i)
        scene = bpy.context.scene
        scene.render.fps = FPS
        scene.frame_start, scene.frame_end = 1, len(frames)
        os.makedirs(f"{out}/{name}", exist_ok=True)
        bpy.ops.object.select_all(action="SELECT")
        bpy.ops.export_scene.fbx(filepath=f"{out}/{name}/{name}.fbx", use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False,
                                 bake_anim=True, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False, bake_anim_simplify_factor=0.0, mesh_smooth_type="FACE")
        a, z = frames[0][2]["Hips"], frames[-1][2]["Hips"]
        report["clips"][name] = {"seconds": round((len(frames) - 1) / FPS, 3), "loop": bool(spec.get("loop")),
                                 "hipsFrom": [round(v, 3) for v in a], "hipsTo": [round(v, 3) for v in z]}
        print("prepared", name, report["clips"][name], flush=True)
        report_path.write_text(json.dumps(report, indent=1))
    print(json.dumps(report["pairs"]))


def register(out):
    """Rows for the prepared clips in assets/animations.json, and every clip the Motions defs name in MotionTakes.json."""
    report = json.loads((Path(out) / "game_prep.json").read_text())
    path = REPO / "assets/animations.json"
    anims = json.loads(path.read_text(encoding="utf-8"))
    rows = {c["name"]: c for c in anims["clips"]}
    for name, info in report["clips"].items():
        spec = CLIPS[name]
        cuts = ", ".join(f"{c} {a}-{b if b is not None else 'end'} s{' backwards' if back else ''}" for c, a, b, back, *_ in spec["parts"])
        text = spec.get("comment") or f"One of the pair {spec['pair']}, about its own spot and facing."
        row = {"name": name, "fbx": f"game/Saved/Mocap/{name}/{name}.fbx", "loop": info["loop"],
               "comment": f"{text} Cut by tools/mocap/game_prep.py from {cuts}.", "source": f"project files Mocap/clean/{name}/{name}.fbx"}
        if name in rows:
            rows[name].clear()
            rows[name].update(row)
        else:
            anims["clips"].append(row)
            rows[name] = row
    path.write_text(json.dumps(anims, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")

    motions = json.loads((REPO / "data/defs/Motions/Motions.json").read_text(encoding="utf-8"))
    used = {m[k] for m in motions for k in ("enter", "clip", "exit", "partner") if m.get(k)}
    takes_path = REPO / "data/defs/MotionTakes/MotionTakes.json"
    takes = {t["defName"]: t for t in json.loads(takes_path.read_text(encoding="utf-8"))} if takes_path.exists() else {}
    seconds = json.loads(Path(os.environ["MOCAP_SECONDS"]).read_text()) if os.environ.get("MOCAP_SECONDS") else {}
    lines = []
    for name in sorted(used):
        if name not in rows and takes.get(name, {}).get("seconds") == 0:
            lines.append(json.dumps(takes[name]))  # still to be filmed: the game leaves its motion out until then
            continue
        if name not in rows:
            raise SystemExit(f"{name}: not in assets/animations.json")
        length = report["clips"].get(name, {}).get("seconds") or seconds.get(name) or takes.get(name, {}).get("seconds")
        if not length:
            raise SystemExit(f"{name}: its length is not known (MOCAP_SECONDS)")
        row = {"defName": name, "seconds": round(length, 3), "loop": bool(rows[name].get("loop"))}
        row.update({k: v for k, v in takes.get(name, {}).items() if k not in row})  # draws, breaths, what is in the hands: docs/design/smoking.md
        lines.append(json.dumps(row))
    takes_path.parent.mkdir(parents=True, exist_ok=True)
    takes_path.write_text("[\n  " + ",\n  ".join(lines) + "\n]\n", encoding="utf-8")
    print(len(report["clips"]), "prepared clips registered,", len(lines), "takes")


if "--register" in sys.argv:
    register(sys.argv[sys.argv.index("--register") + 1])
else:
    args = sys.argv[sys.argv.index("--") + 1:]
    main_blender(args[0], args[1], args[2:])
