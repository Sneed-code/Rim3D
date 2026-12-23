#!/usr/bin/env python3
"""Reads the moving parts out of Astra's rigged guns into assets/gun_reloads.json (docs/design/reloading.md).

  python3 -I tools/astra_guns/gun_reloads.py <Rim3D_Codex folder> [Gun_X ...]

Run by hand when Astra's guns change; the result is in Git. Astra's guns (<codex>/_backlog/<Gun>/<Gun>/<Gun>.glb) are one
mesh on a rig, every vertex fully on one bone. The game draws rigid parts, so the bones are put together into a few parts
(`parts`, also used by install_guns.py to cut the models) and each part's motion through a clip becomes one rigid track:
the best fit of all its vertices, from the pose the part's model is cut in. Everything is in the gun's own frame of
assets/guns.json: cm, X forward, Y right, Z up.

Per gun:
  parts     part -> bones ("X_" stands for every bone that starts so); all other bones are the gun's body
  pose      parts that are not there in the ready pose: the clip and second their model is cut from
  clips     name -> seconds, parts (t, p, q, show), points (where a hand point is over time), events (name -> second), sounds (second, cue)
  tacticalBody, emptyBody   when the body's motion must be where: seconds, mark of `bodies`
  points    where each hand point is in the ready pose
  tactical, empty, cycle   the steps of a reload with rounds left, of one from empty, and of the action between shots:
            s seconds; clip; hand = the point the off hand is on ("grip": its own grip, "away": at the pouch, where the
            body's motion has it); loop: once for each missing round; need: only with that many
            rounds missing
"""
import json
import math
import os
import re
import struct
import sys

import numpy as np

FPS = 30.0
MAG = ["Mag", "MagFollower", "MagSpring"]
BOX = {"Magazine": MAG, "Rounds": ["MagRound_"], "Bolt": ["Bolt", "BoltCarrier", "Extractor", "Striker", "BoltHandle"],
       "Handle": ["ChargingHandle"]}
PISTOL = {"Magazine": MAG, "Rounds": ["MagRound_"], "Slide": ["Slide", "Extractor"]}
CELL = {"Magazine": ["Cell", "CellIndicator"] + MAG + ["MagRound_"], "Handle": ["ChargingHandle"], "Bolt": ["Bolt"]}
BREAK = {"Breech": ["Breech", "Extractor", "Sight", "SightSlide", "Latch", "BreechLatch"], "Round": ["ChamberRound", "Projectile"]}

# Steps: (seconds, clip or None, hand, loop)
def mag(out, into, release, release_hand, handle_hand):
    tactical = [(0.3, None, "G_MagGrab"), (0, out, "G_MagGrab"), (0.65, None, "away"), (0, into, "G_MagGrab"), (0.35, None, "grip")]
    empty = [(0.3, None, "G_MagGrab"), (0, out, "G_MagGrab"), (0.65, None, "away"), (0, into, "G_MagGrab"),
             (0.25, None, release_hand or handle_hand), (0, release, release_hand or handle_hand), (0.35, None, "grip")]
    return {"tactical": tactical, "empty": empty}

GUNS = {
    "Gun_AssaultRifle": (BOX, mag("MagOut", "MagIn", "ChamberRelease", "G_BoltRelease", "")),
    "Gun_Autopistol": (PISTOL, mag("MagOut", "MagIn", "ChamberRelease", "G_BoltRelease", "")),
    "Gun_MachinePistol": (PISTOL, mag("MagOut", "MagIn", "ChamberRelease", "G_BoltRelease", "")),
    "Gun_HeavySMG": (BOX, mag("MagOut", "MagIn", "Chamber", "", "G_ChargingHandle")),
    "Gun_HellcatRifle": (BOX, mag("MagOut", "MagIn", "ChamberRelease", "G_BoltRelease", "")),
    "Gun_ChainShotgun": (BOX, mag("MagOut", "MagIn", "ChamberRelease", "G_BoltRelease", "")),
    "Gun_SniperRifle": (BOX, {**mag("MagOut", "MagIn", "Chamber", "", "G_BoltHandle"),
                              "cycle": [(0, "Cycle", "grip")]}),
    "Gun_ChargeRifle": (CELL, mag("CellOut", "CellIn", "Chamber", "", "G_ChargingHandle")),
    "Gun_ChargeLance": (CELL, mag("CellOut", "CellIn", "Chamber", "", "G_ChargingHandle")),
    "Gun_PulseLaser": (CELL, mag("CellOut", "CellIn", "Chamber", "", "G_ChargingHandle")),
    "Gun_NeedleGun": (CELL, mag("CellOut", "CellIn", "ChamberRelease", "G_BoltRelease", "")),
    "Gun_HeavyChargeBlaster": (CELL, mag("CellOut", "CellIn", "Chamber", "", "G_ChargingHandle")),
    "Gun_Incinerator": ({"Magazine": ["Cell"], "Coupler": ["Coupler"], "Valve": ["Valve"]},
                        mag("CellOut", "CellIn", "ChamberRelease", "G_Valve", "")),
    "Gun_BoltActionRifle": (
        {"Bolt": ["Bolt", "BoltHandle", "Striker", "Extractor"], "Clip": ["Clip"], "Round": ["MagRound_01"], "Rounds": ["MagRound_"]},
        {"tactical": [(0.2, None, "grip"), (0, "BoltOpen", "grip"), (0, "LoadOne", "G_LoadingGate", True),
                      (0.15, None, "grip"), (0, "BoltClose", "grip")],
         "empty": [(0.2, None, "grip"), (0, "BoltOpen", "grip"), (0.6, None, "away"), (0, "ClipLoad", "G_Clip"),
                   (0.3, None, "grip"), (0, "BoltClose", "grip")],
         "cycle": [(0, "Cycle", "grip")]}),
    "Gun_PumpShotgun": (
        {"Pump": ["Pump"], "Bolt": ["Bolt", "Extractor"], "Gate": ["LoadingGate"], "Round": ["TubeRound_01"]},
        {"tactical": [(0, "LoadOne", "G_LoadingGate", True)],
         "empty": [(0, "LoadOne", "G_LoadingGate", True), (0.25, None, "grip"), (0, "Pump", "grip")],
         "cycle": [(0, "Pump", "grip")]}),
    "Gun_Revolver": (
        {"Crane": ["Crane", "Cylinder", "EjectorRod"], "Rounds": ["CylRound_", "Gun_Revolver_Round_"],
         "Casings": ["Gun_Revolver_Casing_"]},
        {k: [(0.25, None, "G_CylinderRelease"), (0, "CylOpen", "G_CylinderRelease"), (0.15, None, "G_EjectorRod"),
             (0, "Eject", "G_EjectorRod"), (0.6, None, "away"), (0, "LoadAll", "G_Cylinder"), (0, "CylClose", "G_Cylinder"),
             (0.3, None, "grip")] for k in ("tactical", "empty")}),
    "Gun_LMG": (
        {"Magazine": ["AmmoBox"], "Belt": ["Belt_"], "Cover": ["FeedCover", "CoverLatch", "Sight"],
         "Bolt": ["Bolt", "Extractor"], "Handle": ["ChargingHandle"]},
        {"tactical": [(0.3, None, "G_FeedCover"), (0, "CoverOpen", "G_FeedCover"), (0.25, None, "G_MagGrab"),
                      (0, "BoxOut", "G_MagGrab"), (0.7, None, "away"), (0, "BoxIn", "G_MagGrab"), (0.2, None, "G_Belt"),
                      (0, "BeltOn", "G_Belt"), (0.2, None, "G_FeedCover"), (0, "CoverClose", "G_FeedCover"), (0.35, None, "grip")],
         "empty": [(0.3, None, "G_FeedCover"), (0, "CoverOpen", "G_FeedCover"), (0.25, None, "G_MagGrab"),
                   (0, "BoxOut", "G_MagGrab"), (0.7, None, "away"), (0, "BoxIn", "G_MagGrab"), (0.2, None, "G_Belt"),
                   (0, "BeltOn", "G_Belt"), (0.2, None, "G_FeedCover"), (0, "CoverClose", "G_FeedCover"),
                   (0.25, None, "G_ChargingHandle"), (0, "Chamber", "G_ChargingHandle"), (0.35, None, "grip")]}),
    "Gun_Minigun": (
        {"Magazine": ["AmmoBox"] + MAG + ["MagRound_"], "Belt": ["Belt_", "Chute", "Chute_"],
         "Handle": ["ChargingHandle"], "Bolt": ["Bolt", "Extractor"]},
        {"tactical": [(0.4, None, "G_MagGrab"), (0, "BoxOut", "G_MagGrab"), (0.9, None, "away"), (0, "BoxIn", "G_MagGrab"),
                      (0.3, None, "G_Belt"), (0, "ChuteOn", "G_Belt"), (0.4, None, "grip")],
         "empty": [(0.4, None, "G_MagGrab"), (0, "BoxOut", "G_MagGrab"), (0.9, None, "away"), (0, "BoxIn", "G_MagGrab"),
                   (0.3, None, "G_Belt"), (0, "ChuteOn", "G_Belt"), (0.3, None, "G_ChargingHandle"),
                   (0, "Check", "G_ChargingHandle"), (0.4, None, "grip")]}),
    "Gun_DoomsdayLauncher": (
        {"Bolt": ["Bolt", "BoltHandle"], "Round": ["Rocket_01"]},
        {k: [(1.0, None, "away"), (0, "LoadOne", "G_Tube"), (0.3, None, "G_BoltHandle"), (0, "Chamber", "G_BoltHandle"),
             (0.4, None, "grip")] for k in ("tactical", "empty")}),
    "Gun_TripleRocketLauncher": (
        {f"{p}{i}": [f"{b}_0{i}"] for i in (1, 2, 3) for p, b in (("Cover", "Cover"), ("Round", "Rocket"))},
        {k: [(0.3, None, "G_Breech"), (0, "CoverOpen", "G_Breech"), (0.5, None, "away"), (0, "LoadOne1", "G_Tube"),
             (0.5, None, "away"), (0, "LoadOne2", "G_Tube_02"), (0.5, None, "away"), (0, "LoadOne3", "G_Tube_03"),
             (0.2, None, "G_Breech"), (0, "CoverClose", "G_Breech"), (0.3, None, "grip")] for k in ("tactical", "empty")}),
}
for name, hand in (("Gun_GrenadeLauncher", "G_LoadingGate"), ("Gun_IncendiaryLauncher", "G_LoadingGate"),
                   ("Gun_SmokeLauncher", "G_Tube"), ("Gun_EMPLauncher", "G_LoadingGate"), ("Gun_ToxbombLauncher", "G_Tube")):
    GUNS[name] = (BREAK, {k: [(0.2, None, "G_Breech"), (0, "BreechOpen", "G_Breech"), (0.8, None, "away"),
                              (0, "LoadOne", hand), (0.2, None, "G_Breech"), (0, "BreechClose", "G_Breech"), (0.3, None, "grip")]
                          for k in ("tactical", "empty")})


# The body's motion for each family of guns (docs/design/reloading.md): real motion capture, none of it posed by hand. The
# marks are seconds in the clip at which the free hand takes the old magazine, is at the pouch, puts the new one in, works
# the action and is back on the gun; the game stretches the clip so they meet the gun's own moments. A clip with `loop`
# (a man feeding shells one by one) runs between those two moments instead.
FIREARMS = "Mixamo/Firearms/A_"
BODIES = {
    "Pistol": {"clip": FIREARMS + "Reload", "start": 0.2, "grab": 0.45, "pouch": 1.0, "in": 1.7, "act": 2.45, "end": 3.0},
    "RifleMag": {"clip": FIREARMS + "Reload2", "start": 0.5, "grab": 0.9, "pouch": 1.4, "in": 2.0, "act": 2.7, "end": 3.1},
    "BullpupMag": {"clip": FIREARMS + "Reloading1", "start": 0.1, "grab": 0.4, "pouch": 1.0, "in": 1.5, "act": 2.1, "end": 2.6},
    "Revolver": {"clip": FIREARMS + "Reloading", "start": 0.3, "grab": 0.6, "pouch": 1.6, "in": 2.3, "act": 2.7, "end": 3.3},
    "BreakOpen": {"clip": FIREARMS + "Reloading", "start": 0.3, "grab": 0.6, "pouch": 1.6, "in": 2.3, "act": 2.7, "end": 3.3},
    "BeltFed": {"clip": FIREARMS + "Reload1", "start": 0.1, "grab": 0.6, "pouch": 1.35, "in": 2.9, "act": 4.6, "end": 6.1},
    "MinigunBox": {"clip": FIREARMS + "Reload1", "start": 0.1, "grab": 0.6, "pouch": 1.35, "in": 2.9, "act": 4.6, "end": 6.1},
    "RocketTube": {"clip": FIREARMS + "Reload1", "start": 0.1, "grab": 0.6, "pouch": 2.1, "in": 2.9, "act": 4.6, "end": 6.1},
    "BoltClip": {"clip": "ShotgunReload/A_ShotgunReload", "loop": [0.6, 9.4]},
    "ShotgunTube": {"clip": "ShotgunReload/A_ShotgunReload", "loop": [0.6, 9.4]},
    "Prone": {"clip": FIREARMS + "ProneReloading", "start": 0.4, "grab": 0.8, "pouch": 1.35, "in": 2.2, "act": 3.8, "end": 5.9},
}
# What an empty magazine let go of sounds like on the ground (AG_MagDrop_<this>_<surface>). Guns not named here drop none.
DROPS = {"Gun_AssaultRifle": "Polymer", "Gun_HellcatRifle": "Polymer", "Gun_HeavySMG": "Polymer", "Gun_Autopistol": "Steel",
         "Gun_MachinePistol": "Steel", "Gun_SniperRifle": "Steel", "Gun_ChainShotgun": "Drum", "Gun_LMG": "Box",
         "Gun_Minigun": "Box", "Gun_Incinerator": "Box", "Gun_ChargeRifle": "Cell", "Gun_ChargeLance": "Cell",
         "Gun_PulseLaser": "Cell", "Gun_HeavyChargeBlaster": "Cell", "Gun_NeedleGun": "Cell"}
# What an event of Astra's clips sounds like: the first of these cues the gun has (Guns_Sounds_A and _B).
SOUNDS = {"MagReleased": ["MagReleased"], "MagFree": ["ClipOff", "MagFree", "BoxOut", "CellOut"], "CellOut": ["CellOut"],
          "MagAtWell": ["ClipIn"], "MagSeated": ["MagSeated", "CellIn", "BoxIn"], "CellIn": ["CellIn"],
          "HandleGrab": ["BoltUp"], "HandleBack": ["BoltBack", "HandleBack"], "HandleRelease": ["BoltDown", "HandleRelease"],
          "ActionForward": ["BoltForward", "ActionForward", "HandleRelease", "ChargeUp"], "ChargeUp": ["ChargeUp"],
          "ShellIn": ["ShellIn"], "ShellOut": ["ShellOut"], "BreechOpen": ["BreechOpen"], "BreechClosed": ["BreechClosed"],
          "CoverOpen": ["CoverOpen"], "CoverClosed": ["CoverClosed"], "BeltOn": ["BeltOn", "ChuteOn"], "PumpBack": ["PumpBack"],
          "PumpForward": ["PumpForward"], "CylOpen": ["CylOpen"], "CylClosed": ["CylClosed"], "CasingsOut": ["CasingsOut"]}
SOUND_SOURCE = "Astra 6.3 (layered CC0/CC BY recordings + synthesis, credits in Rim3D_Codex/_backlog/Guns_Sounds_*/sources.json), tools/astra_guns/install_sounds.py"


def cue_names(codex):
    names = set()
    for part in ("A", "B", "Shared"):
        with open(os.path.join(codex, "_backlog", f"Guns_Sounds_{part}", "cues.json"), encoding="utf-8") as f:
            d = json.load(f)
        d = d.get("cues", d)
        names |= set(d) if isinstance(d, dict) else {c.get("name") or c.get("cue") for c in d}
    return {n for n in names if n and re.fullmatch(r"[A-Za-z0-9_]+", n)}


def write_cues(guns, cues):
    """The SoundCues defs of the sounds the reloads play, and of magazines hitting the ground."""
    used = {s[1] for g in guns.values() for c in g["clips"].values() for s in c.get("sounds", [])}
    rows = []
    for cue in sorted(used) + ["AG_Mag_Pouch"] + sorted("AG_" + c for c in cues if c.startswith("MagDrop_")):
        drop = cue.startswith("AG_MagDrop_")
        rows.append({"defName": cue, "label": cue[3:].replace("_", " ") + " (Astra)", "loop": False,
                     "volume": 0.5 if drop else 0.35 if cue == "AG_Mag_Pouch" else 0.6, "range": 25 if drop else 40, "priority": 0,
                     "tone": {"wave": "noise", "hz": 900 if drop else 1800, "seconds": 0.08}, "source": SOUND_SOURCE})
    path = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "data", "defs", "SoundCues", "GunsAstraActions.json")
    with open(path, "w", encoding="utf-8", newline="\n") as f:
        f.write("[\n" + ",\n".join(" " + json.dumps(r) for r in rows) + "\n]\n")
    return len(rows)


def body_keys(steps, clips):
    """When the free hand grabs, is at the pouch, puts the new one in, works the action and is back: [seconds, mark]."""
    t, keys, after = 0.0, [], False
    for step in steps:
        end = t + step["s"]
        if step["hand"] == "away":
            keys.append([round(t + 0.5 * step["s"], 3), "pouch"])
            after = True
        elif "clip" in step and after:
            events = clips[step["clip"]].get("events", {})
            keys.append([round(t + min([events[e] for e in ("MagSeated", "ShellIn") if e in events] or [step["s"]]), 3), "in"])
            after = False
        elif "clip" in step and not keys:
            keys.append([round(t, 3), "grab"])
        elif "clip" in step and step is [s for s in steps if "clip" in s][-1]:
            keys.append([round(t + 0.5 * step["s"], 3), "act"])
        t = end
    keys.append([round(t, 3), "end"])
    return keys


def read_glb(path):
    with open(path, "rb") as f:
        data = f.read()
    n = struct.unpack("<I", data[12:16])[0]
    return json.loads(data[20:20 + n]), data[28 + n:]


def accessor(j, blob, i):
    a = j["accessors"][i]
    v = j["bufferViews"][a["bufferView"]]
    count = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[a["type"]]
    kind = {5126: "<f4", 5123: "<u2", 5125: "<u4", 5121: "u1"}[a["componentType"]]
    at = v.get("byteOffset", 0) + a.get("byteOffset", 0)
    size = np.dtype(kind).itemsize * count
    stride = v.get("byteStride", size)
    if stride == size:
        out = np.frombuffer(blob, kind, a["count"] * count, at).reshape(-1, count)
    else:
        out = np.stack([np.frombuffer(blob, kind, count, at + k * stride) for k in range(a["count"])])
    if a.get("normalized"):
        out = out / float(np.iinfo(np.dtype(kind)).max)
    return out


def quat_matrix(q):
    x, y, z, w = q / max(1e-9, np.linalg.norm(q))
    return np.array([[1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)],
                     [2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)],
                     [2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)]])


def matrix_quat(m):
    """x, y, z, w of a rotation matrix (column vectors)."""
    k = np.array([[m[0, 0] - m[1, 1] - m[2, 2], 0, 0, 0],
                  [m[0, 1] + m[1, 0], m[1, 1] - m[0, 0] - m[2, 2], 0, 0],
                  [m[0, 2] + m[2, 0], m[1, 2] + m[2, 1], m[2, 2] - m[0, 0] - m[1, 1], 0],
                  [m[2, 1] - m[1, 2], m[0, 2] - m[2, 0], m[1, 0] - m[0, 1], m[0, 0] + m[1, 1] + m[2, 2]]]) / 3.0
    values, vectors = np.linalg.eigh(k)
    q = vectors[:, int(np.argmax(values))]
    return q if q[3] >= 0 else -q


def unreal(p):
    """glTF metres (Y up) -> the gun's frame, cm."""
    return np.stack([p[..., 0], p[..., 2], p[..., 1]], axis=-1) * 100.0


class Rig:
    def __init__(self, path):
        self.j, self.blob = read_glb(path)
        self.nodes = self.j["nodes"]
        self.parent = {c: i for i, n in enumerate(self.nodes) for c in n.get("children", [])}
        self.index = {n["name"]: i for i, n in enumerate(self.nodes)}
        skin = self.j["skins"][0]
        self.joints = skin["joints"]
        self.ibm = accessor(self.j, self.blob, skin["inverseBindMatrices"]).reshape(-1, 4, 4).transpose(0, 2, 1).astype(float)
        self.bones = {self.nodes[k]["name"]: i for i, k in enumerate(self.joints)}
        mesh = next(n for n in self.nodes if "skin" in n)
        verts, owner = [], []
        for prim in self.j["meshes"][mesh["mesh"]]["primitives"]:
            at = prim["attributes"]
            v = accessor(self.j, self.blob, at["POSITION"]).astype(float)
            w = accessor(self.j, self.blob, at["WEIGHTS_0"])
            b = accessor(self.j, self.blob, at["JOINTS_0"])
            verts.append(v)
            owner.append(b[np.arange(len(b)), np.argmax(w, axis=1)])
        self.verts = np.concatenate(verts)
        self.owner = np.concatenate(owner).astype(int)
        self.clips = {}
        for a in self.j.get("animations", []):
            tracks, seconds = {}, 0.0
            for c in a["channels"]:
                s = a["samplers"][c["sampler"]]
                t = accessor(self.j, self.blob, s["input"])[:, 0].astype(float)
                tracks[(c["target"]["node"], c["target"]["path"])] = (t, accessor(self.j, self.blob, s["output"]).astype(float))
                seconds = max(seconds, float(t[-1]))
            self.clips[a["name"]] = (seconds, tracks)

    def under(self, bone, top):
        """Whether the bone is `top` or hangs on it."""
        i = self.index[bone]
        while i is not None and i != self.index[top]:
            i = self.parent.get(i)
        return i is not None

    def pose(self, clip, at):
        """World matrices of every node, `at` seconds into the clip."""
        tracks = self.clips[clip][1] if clip in self.clips else {}
        out = {}

        def world(i):
            if i in out:
                return out[i]
            n = self.nodes[i]
            trs = {"translation": n.get("translation", [0, 0, 0]), "rotation": n.get("rotation", [0, 0, 0, 1]),
                   "scale": n.get("scale", [1, 1, 1])}
            for k in trs:
                if (i, k) in tracks:
                    t, v = tracks[(i, k)]
                    r = int(np.clip(np.searchsorted(t, at + 1e-6), 1, len(t) - 1)) if len(t) > 1 else 0
                    if len(t) == 1:
                        trs[k] = v[0]
                    else:
                        f = float(np.clip((at - t[r - 1]) / max(1e-9, t[r] - t[r - 1]), 0.0, 1.0))
                        b = v[r] if k != "rotation" or np.dot(v[r - 1], v[r]) >= 0 else -v[r]
                        trs[k] = v[r - 1] * (1 - f) + b * f
            m = np.eye(4)
            m[:3, :3] = quat_matrix(np.asarray(trs["rotation"], float)) * np.asarray(trs["scale"], float)
            m[:3, 3] = trs["translation"]
            if "matrix" in n:
                m = np.asarray(n["matrix"], float).reshape(4, 4).T
            out[i] = world(self.parent[i]) @ m if i in self.parent else m
            return out[i]
        for i in range(len(self.nodes)):
            world(i)
        return out

    def points_of(self, world, mask):
        """Where the vertices of `mask` are in this pose, gun frame."""
        v = self.verts[mask]
        o = self.owner[mask]
        out = np.empty_like(v)
        for b in np.unique(o):
            m = world[self.joints[b]] @ self.ibm[b]
            k = o == b
            out[k] = v[k] @ m[:3, :3].T + m[:3, 3]
        return unreal(out)


def biggest_bone(points, owner):
    """The size of the largest bone's piece: Astra hides a part by shrinking each of its bones in its place."""
    return max(float(np.ptp(points[owner == b], axis=0).max()) for b in np.unique(owner))


def fit(a, b):
    """The rotation and place that take the points a onto b, and the worst miss in cm."""
    ca, cb = a.mean(0), b.mean(0)
    u, _, vt = np.linalg.svd((a - ca).T @ (b - cb))
    d = np.sign(np.linalg.det(vt.T @ u.T)) or 1.0
    r = vt.T @ np.diag([1, 1, d]) @ u.T
    p = cb - r @ ca
    return r, p, float(np.abs(a @ r.T + p - b).max())


def thin(times, rows, near):
    """Drops the keys a straight line between their neighbours gives anyway. rows: arrays; near: allowed miss of each."""
    keep = [0]
    i = 0
    while i < len(times) - 1:
        j = len(times) - 1
        while j > i + 1:
            ok = True
            for row, eps in zip(rows, near):
                f = (times[i + 1:j] - times[i]) / (times[j] - times[i])
                line = row[i] + (row[j] - row[i]) * f[:, None]
                if np.abs(line - row[i + 1:j]).max() > eps:
                    ok = False
                    break
            if ok:
                break
            j -= 1
        keep.append(j)
        i = j
    return keep


def bones_of(rig, names):
    return [b for b in rig.bones if any(b == n or (n.endswith("_") and b.startswith(n)) for n in names)]


def events_of(folder, clip):
    path = os.path.join(folder, "manifest.json")
    with open(path, encoding="utf-8") as f:
        man = json.load(f)
    found = {}

    def walk(x, name):
        if isinstance(x, dict):
            if name == clip and "events" in x:
                e = x["events"]
                if isinstance(e, dict):
                    found.update(e)
                else:
                    found.update({k["name"]: k["frame"] for k in e if isinstance(k, dict)})
                return
            if x.get("name") == clip and "events" in x:
                walk(x, clip)
            for k, v in x.items():
                walk(v, k)
        elif isinstance(x, list):
            for v in x:
                walk(v, v.get("name", "") if isinstance(v, dict) else "")
    if name_ok(clip):
        walk(man, "")
    return found


def name_ok(n):
    return re.fullmatch(r"[A-Za-z0-9_]+", n) is not None


def read_gun(codex, gun, cues):
    folder = os.path.join(codex, "_backlog", gun)
    if not os.path.exists(os.path.join(folder, "manifest.json")):
        folder = os.path.join(folder, gun)
    path = next(p for p in (os.path.join(codex, "_backlog", gun, gun, gun + ".glb"), os.path.join(folder, gun + ".glb")) if os.path.exists(p))
    rig = Rig(path)
    groups, sequences = GUNS[gun]
    out = {"parts": {}, "pose": {}, "points": {}, "clips": {}}
    masks, ready, leads = {}, {}, {}
    taken = set()
    fire = rig.pose("Fire", 0.0)
    used = []
    for steps in sequences.values():
        for step in steps:
            if step[1] and step[1] not in used:
                used.append(step[1])
    if any(s[1] in ("ChamberRelease", "Chamber") for s in sequences["empty"]):
        used.append("FireLast")  # its end: locked open on an empty magazine
    for name, bones in groups.items():
        own = [b for b in bones_of(rig, bones) if b not in taken and (rig.owner == rig.bones[b]).any()]
        if name not in ("Belt", "Rounds", "Casings") and len(own) > 1:
            # Only what hangs on the part's first bone moves with it (a launcher's latch may stay on the gun).
            first = next(b for n in bones for b in rig.bones if b == n or (n.endswith("_") and b.startswith(n)))
            own = [b for b in own if rig.under(b, first)]
        mask = np.isin(rig.owner, [rig.bones[b] for b in own])
        if not mask.any():
            continue
        taken.update(own)
        size = lambda p: biggest_bone(p, rig.owner[mask])
        full = size(unreal(rig.verts[mask]))
        at = rig.points_of(fire, mask)
        if size(at) < 0.5 * full:  # not there while the gun is ready: cut where a clip shows it whole
            best = max(((size(rig.points_of(rig.pose(c, t), mask)), c, t) for c in used
                        for t in np.arange(0.0, rig.clips[c][0] + 1e-6, 1 / FPS)), default=(0, "", 0))
            at = rig.points_of(rig.pose(best[1], best[2]), mask)
            out["pose"][name] = {"clip": best[1], "at": round(float(best[2]), 4)}
        out["parts"][name] = [b for b in bones if any(x == b or (b.endswith("_") and x.startswith(b)) for x in own)]
        # The part moves with its first bone that has any mesh (little ones on it, a latch or a spring, may move a bit by themselves), rounds
        # in a magazine with the magazine; a belt has no main bone and goes by all of its links.
        lead = mask
        if name == "Rounds" and "Magazine" in masks:
            lead = leads["Magazine"][0]
        elif own and name not in ("Belt", "Rounds", "Casings"):
            first = next(b for n in bones for b in own if b == n or (n.endswith("_") and b.startswith(n)))
            lead = rig.owner == rig.bones[first]
        pose_at = rig.pose(out["pose"][name]["clip"], out["pose"][name]["at"]) if name in out["pose"] else fire
        leads[name] = (lead, rig.points_of(pose_at, lead))
        masks[name], ready[name] = mask, at
    points = {n["name"]: i for i, n in enumerate(rig.nodes) if n["name"].startswith("G_") and i in fire}
    for n, i in sorted(points.items()):
        out["points"][n] = [round(float(x), 2) for x in unreal(fire[i][:3, 3])]
    hands = {s[2] for steps in sequences.values() for s in steps} | {"G_Off"}
    worst = (0.0, "", "")
    for clip in used:
        seconds = rig.clips[clip][0]
        times = np.minimum(np.arange(0, math.ceil(seconds * FPS) + 1) / FPS, seconds)
        times = np.unique(times)
        poses = [rig.pose(clip, float(t)) for t in times]
        entry = {"s": round(seconds, 3), "parts": {}, "points": {}, "events": {}}
        for name, mask in masks.items():
            a = ready[name]
            whole = biggest_bone(a, rig.owner[mask])
            p, q, show, last = [], [], [], None
            for w in poses:
                b = rig.points_of(w, mask)
                seen = biggest_bone(b, rig.owner[mask]) > 0.5 * whole
                if seen:
                    r, at, miss = fit(leads[name][1], rig.points_of(w, leads[name][0]))
                    k = matrix_quat(r)
                    if last is not None and np.dot(last[1], k) < 0:
                        k = -k
                    last = (at, k)
                    if miss > worst[0]:
                        worst = (miss, clip, name)
                show.append(1 if seen else 0)
                p.append(last[0] if last else np.zeros(3))
                q.append(last[1] if last else np.array([0, 0, 0, 1.0]))
            p, q, show = np.array(p), np.array(q), np.array(show)
            hidden = name in out["pose"]
            still = np.abs(p).max() < 0.05 and np.abs(q[:, :3]).max() < 0.004
            if still and show.all() and not hidden:
                continue
            if hidden and not show.any():
                continue
            keep = thin(times, [p, q, show[:, None].astype(float)], [0.04, 0.003, 0.01])
            track = {"t": [round(float(times[k]), 3) for k in keep], "p": [[round(float(x), 2) for x in p[k]] for k in keep]}
            if np.abs(q[:, :3]).max() >= 0.004:
                track["q"] = [[round(float(x), 4) for x in q[k]] for k in keep]
            if not show.all():
                track["show"] = [int(show[k]) for k in keep]
            entry["parts"][name] = track
        for n in sorted(hands & set(points)):
            at = np.array([unreal(w[points[n]][:3, 3]) for w in poses])
            if np.abs(at - np.array(out["points"][n])).max() < 0.1:
                continue
            keep = thin(times, [at], [0.05])
            entry["points"][n] = {"t": [round(float(times[k]), 3) for k in keep], "p": [[round(float(x), 2) for x in at[k]] for k in keep]}
        for name, frame in events_of(folder, clip).items():
            for f in frame if isinstance(frame, list) else [frame]:
                if not isinstance(f, (int, float)):
                    continue
                entry["events"].setdefault(name, round(min(seconds, float(f) / FPS), 3))
        heard = {}
        for name, at in entry["events"].items():
            cue = next((gun[4:] + "_" + c for c in SOUNDS.get(name, []) if gun[4:] + "_" + c in cues), None)
            if cue:
                heard["AG_" + cue] = min(at, heard.get("AG_" + cue, seconds))
        entry["sounds"] = [[at, cue] for cue, at in sorted(heard.items(), key=lambda k: k[1])]
        for k in ("parts", "points", "events", "sounds"):
            if not entry[k]:
                del entry[k]
        out["clips"][clip] = entry
    if not out["pose"]:
        del out["pose"]
    for kind, steps in sequences.items():
        rows = []
        for step in steps:
            hand = step[2]
            if hand.startswith("G_") and hand not in points:
                raise SystemExit(f"{gun}: no hand point {hand} ({', '.join(points)})")
            row = {"s": round(step[0] or rig.clips[step[1]][0], 3)}
            if step[1]:
                row["clip"] = step[1]
            row["hand"] = hand
            if len(step) > 3 and step[3]:
                row["loop"] = True
            rows.append(row)
        if gun == "Gun_TripleRocketLauncher":
            # Only the tubes that are empty (the first tube fires first): each "away" and the rocket after it.
            for i, row in enumerate(rows):
                clip = row.get("clip") or (rows[i + 1].get("clip", "") if row["hand"] == "away" else "")
                if clip.startswith("LoadOne"):
                    row["need"] = int(clip[-1])
        out[kind] = rows
        if kind != "cycle" and not any(r.get("loop") for r in rows):
            out[kind + "Body"] = body_keys(rows, out["clips"])
    return out, worst


def main():
    codex = sys.argv[1]
    here = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "assets", "gun_reloads.json")
    guns = {}
    cues = cue_names(codex)
    if os.path.exists(here):
        with open(here, encoding="utf-8") as f:
            guns = json.load(f)["guns"]
    for gun in sys.argv[2:] or list(GUNS):
        guns[gun], worst = read_gun(codex, gun, cues)
        if gun in DROPS:
            guns[gun]["drop"] = DROPS[gun]
        total = {k: round(sum(s["s"] for s in guns[gun][k]), 2) for k in ("tactical", "empty")}
        print(f"{gun}: parts {' '.join(guns[gun]['parts'])}; {total}; worst fit {worst[0]:.2f} cm {worst[1]} {worst[2]}; cut from {guns[gun].get('pose', {})}")
    comment = "Made by tools/astra_guns/gun_reloads.py from Astra's rigged guns; do not edit. What it holds: docs/design/reloading.md."
    with open(here, "w", encoding="utf-8", newline="\n") as f:
        f.write('{\n "comment": ' + json.dumps(comment) + ',\n "bodies": ' + json.dumps(BODIES) + ',\n "guns": {\n')
        f.write(",\n".join(f'  "{g}": {json.dumps(guns[g], separators=(",", ":"))}' for g in sorted(guns)))
        f.write("\n }\n}\n")
    print(f"{write_cues(guns, cues)} sound cues")


if __name__ == "__main__":
    main()
