"""The dead that walk (docs/design/undead.md): a person's real skeleton (BodyParts3D, CC BY 4.0), each bone a stiff piece on a rig with the troll's names,
and what they still wear: cloth draped by simulation over the bones, plate, mail, leather. lich.py, dead.py and wraith.py put theirs together from this.

  body = Dead(scale=1.15); body.bones(); body.cloth("Robe", ...); body.save(path)"""
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector
from scipy.ndimage import gaussian_filter1d
from scipy.spatial import cKDTree

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import anatomy  # noqa: E402
from sculpt import V, unit  # noqa: E402

SIDES = ((1, "L"), (-1, "R"))
FINGERS = (1, 2, 3, 4, 5)


def rot(axis, deg):
    a = np.array({"X": (1, 0, 0), "Y": (0, 1, 0), "Z": (0, 0, 1)}[axis] if isinstance(axis, str) else axis, float)
    a = a / np.linalg.norm(a)
    t = math.radians(deg)
    k = np.array(((0, -a[2], a[1]), (a[2], 0, -a[0]), (-a[1], a[0], 0)))
    return np.eye(3) + math.sin(t) * k + (1 - math.cos(t)) * k @ k


def noise(P, size, seed, octaves=3):
    from scipy import ndimage
    q = np.random.RandomState(seed)
    out, amp, tot = np.zeros(len(P)), 1.0, 0.0
    for _ in range(octaves):
        grid = q.uniform(-1, 1, (32, 32, 32)).astype(np.float32)
        out += amp * ndimage.map_coordinates(grid, ((P / size) + 100).T, order=1, mode="grid-wrap")
        tot, amp, size = tot + amp, amp * 0.55, size * 0.5
    return out / tot


def split(p, f):
    e = np.sort(np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]]), 1)
    u, i = np.unique(e, axis=0, return_inverse=True)
    i = i.ravel() + len(p)
    a, b, c = np.split(i, 3)
    return np.concatenate([p, (p[u[:, 0]] + p[u[:, 1]]) / 2]), np.concatenate([np.stack(q, 1) for q in ((f[:, 0], a, c), (a, f[:, 1], b), (c, b, f[:, 2]), (a, b, c))])


def normals(p, f):
    n = np.cross(p[f[:, 1]] - p[f[:, 0]], p[f[:, 2]] - p[f[:, 0]])
    out = np.zeros_like(p)
    for k in range(3):
        np.add.at(out, f[:, k], n)
    return out / np.maximum(np.linalg.norm(out, axis=1, keepdims=True), 1e-12)


def smooth(p, f, rounds, much=0.5):
    from scipy.sparse import coo_matrix
    e = np.concatenate([f[:, [0, 1]], f[:, [1, 2]], f[:, [2, 0]]])
    w = coo_matrix((np.ones(2 * len(e)), (np.r_[e[:, 0], e[:, 1]], np.r_[e[:, 1], e[:, 0]])), shape=(len(p),) * 2).tocsr()
    w.data[:] = 1
    d = np.maximum(np.asarray(w.sum(1)).ravel(), 1)[:, None]
    for k in range(rounds):
        p = p + (w @ p / d - p) * (much if k % 2 == 0 else -much * 1.04)
    return p


def world(name, p, f):
    me = bpy.data.meshes.new(name)
    me.from_pydata(np.asarray(p).tolist(), [], f if isinstance(f, list) else np.asarray(f).tolist())
    o = bpy.data.objects.new(name, me)
    bpy.context.scene.collection.objects.link(o)
    return o


def tris_of(o):
    me = o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data
    me.calc_loop_triangles()
    p, t = np.empty(len(me.vertices) * 3, np.float32), np.empty(len(me.loop_triangles) * 3, np.int32)
    me.vertices.foreach_get("co", p), me.loop_triangles.foreach_get("vertices", t)
    return p.reshape(-1, 3).astype(float), t.reshape(-1, 3), me


class Dead:
    """scale: against a person of 1.70. arms: how far its arms hang from its sides (degrees), for cloth to have room."""

    def __init__(self, scale=1.0, arms=20, elbows=12, seed=3, stoop=0.0):
        bpy.ops.wm.read_factory_settings(use_empty=True)
        self.scale, self.seed, self.r = scale, seed, np.random.default_rng(seed)
        self.raw = np.load(os.path.join(anatomy.DATA, "Skeleton.npz"))
        self.parts, self.rig, self.colliders = {}, [], []      # kind -> pieces; bones (name, parent, from, to, girth); what cloth lies on
        self._joints(arms, elbows, stoop)

    # ---- the rig, and every bone in its place ----
    def _joints(self, arms, elbows, stoop):
        raw = {str(n): self.raw["P_" + str(n)].astype(float) for n in self.raw["names"]}
        mid = lambda n: raw[n].mean(0)
        _, j = anatomy.person()
        on = {}
        for n in raw:
            s, side = n[-1], len(n) > 2 and n[-2] == "_" and n[-1] in "LR"
            digit = next((int(c) for c in n if c.isdigit()), 0)
            if n.startswith("tooth_D") or n == "mandible":
                b = "Jaw"
            elif n.startswith("tooth") or any(w in n for w in ("occipital", "frontal", "parietal", "temporal", "sphenoid", "ethmoid", "maxilla", "zygomatic", "nasal", "vomer", "palatine", "C1")) and not n.startswith("nav"):
                b = "Head"
            elif n in ("C2", "C3", "C4", "C5", "C6", "C7", "hyoid"):
                b = "Neck"
            elif n in ("L1", "L2", "L3") or n in ("T10", "T11", "T12") or n.startswith(("rib_11", "rib_12")):
                b = "Spine2"
            elif n in ("L4", "L5"):
                b = "Spine1"
            elif n == "sacrum" or n.startswith("hip_"):
                b = "Body"
            elif side and n.startswith(("clavicle", "scapula")):
                b = f"Shoulder{s}"
            elif side and n.startswith("humerus"):
                b = f"Arm{s}_Upper"
            elif side and n.startswith(("ulna", "radius")):
                b = f"Arm{s}_Fore"
            elif n.startswith("finger"):
                b = f"Arm{s}_F{digit - 1}{'a' if 'proximal' in n else 'b'}"
            elif side and any(w in n for w in ("metacarpal", "capitate", "lunate", "scaphoid", "trapez", "hamate", "triquetral", "pisiform")):
                b = f"Arm{s}_Hand"
            elif side and n.startswith(("femur", "patella")):
                b = f"{s}_Upper"
            elif side and n.startswith(("tibia", "fibula")):
                b = f"{s}_Fore"
            elif n.startswith("toe"):
                b = f"{s}_F{digit - 1}{'a' if 'proximal' in n else 'b'}"
            elif n.startswith(("rib", "cartilage", "body_of", "manubrium", "xiphoid", "disc")) or n[0] == "T" and n[1:].isdigit():
                b = "Chest"
            elif side or "sesamoid" in n:
                b = ("L" if "left" in n else "R" if "right" in n else s) + "_Hand"
            else:
                b = "Chest"
            on[n] = b
        self.on = on
        J = {}
        J["Body"], J["Spine1"], J["Spine2"], J["Chest"] = j["tail"] + (0, 0, 0.03), mid("L5") * (0, 1, 1), (mid("L3") + mid("L4")) / 2 * (0, 1, 1), mid("T9") * (0, 1, 1)
        J["Neck"], J["Head"] = mid("C7") * (0, 1, 1), mid("C1") * (0, 1, 1)
        cond = raw["mandible"][raw["mandible"][:, 1] > raw["mandible"][:, 1].max() - 0.012]
        J["Jaw"] = cond[cond[:, 2] > cond[:, 2].max() - 0.02].mean(0) * (0, 1, 1)
        E = {"Body": J["Spine1"], "Spine1": J["Spine2"], "Spine2": J["Chest"], "Chest": J["Neck"], "Neck": J["Head"], "Head": mid("frontal") * (0, 1, 1) + (0, 0.02, 0.05), "Jaw": raw["mandible"][raw["mandible"][:, 1].argmin()] * (0, 1, 1)}
        par = {"Body": "", "Spine1": "Body", "Spine2": "Spine1", "Chest": "Spine2", "Neck": "Chest", "Head": "Neck", "Jaw": "Head"}
        fat = {"Body": 0.10, "Spine1": 0.05, "Spine2": 0.06, "Chest": 0.125, "Neck": 0.035, "Head": 0.085, "Jaw": 0.03}
        for _, s in SIDES:
            J[f"Shoulder{s}"], E[f"Shoulder{s}"] = j["clav_" + s], j["shoulder_" + s]
            J[f"Arm{s}_Upper"], E[f"Arm{s}_Upper"] = j["shoulder_" + s], j["elbow_" + s]
            J[f"Arm{s}_Fore"], E[f"Arm{s}_Fore"] = j["elbow_" + s], j["wrist_" + s]
            J[f"Arm{s}_Hand"], E[f"Arm{s}_Hand"] = j["wrist_" + s], np.mean([raw[f"finger{q}_proximal_{s}"].max(0) * 0 + raw[f"finger{q}_proximal_{s}"][raw[f"finger{q}_proximal_{s}"][:, 2].argmax()] for q in (2, 3, 4, 5)], 0)
            J[f"{s}_Upper"], E[f"{s}_Upper"] = j["hip_" + s], j["knee_" + s]
            J[f"{s}_Fore"], E[f"{s}_Fore"] = j["knee_" + s] + (0, -0.022, 0), j["ankle_" + s]           # a little ahead, so that it always knows which way to bend
            J[f"{s}_Hand"], E[f"{s}_Hand"] = j["ankle_" + s], np.mean([raw[f"toe{q}_proximal_{s}"].mean(0) for q in (1, 2, 3, 4, 5)], 0)
            par.update({f"Shoulder{s}": "Chest", f"Arm{s}_Upper": f"Shoulder{s}", f"Arm{s}_Fore": f"Arm{s}_Upper", f"Arm{s}_Hand": f"Arm{s}_Fore", f"{s}_Upper": "Body", f"{s}_Fore": f"{s}_Upper", f"{s}_Hand": f"{s}_Fore"})
            fat.update({f"Shoulder{s}": 0.03, f"Arm{s}_Upper": 0.022, f"Arm{s}_Fore": 0.024, f"Arm{s}_Hand": 0.03, f"{s}_Upper": 0.028, f"{s}_Fore": 0.028, f"{s}_Hand": 0.03})
            for limb, what, first, down in ((f"Arm{s}", "finger", "metacarpal", (0, 0, 1)), (s, "toe", "metatarsal", (0, 1, 0))):
                for q in FINGERS:
                    a = raw[f"{what}{q}_proximal_{s}"]
                    root = raw[f"{first}{q}_{s}"].mean(0)
                    d = np.linalg.norm(a - root, axis=1)
                    near, far = a[d < np.percentile(d, 12)].mean(0), a[d > np.percentile(d, 88)].mean(0)
                    b = raw[f"{what}{q}_distal_{s}"]
                    J[f"{limb}_F{q - 1}a"], E[f"{limb}_F{q - 1}a"], J[f"{limb}_F{q - 1}b"] = near, far, far
                    E[f"{limb}_F{q - 1}b"] = b[np.linalg.norm(b - far, axis=1).argmax()]
                    par.update({f"{limb}_F{q - 1}a": f"{limb}_Hand", f"{limb}_F{q - 1}b": f"{limb}_F{q - 1}a"})
                    fat.update({f"{limb}_F{q - 1}a": 0.008, f"{limb}_F{q - 1}b": 0.007})
        # stand it as cloth wants it: arms off its sides, elbows a little bent, its back as it was in life or bent
        turns = {}
        for k, s in SIDES:
            turns[f"Arm{s}_Upper"] = rot("Y", -k * arms)
            turns[f"Arm{s}_Fore"] = rot("X", -elbows)
        for b in ("Spine2", "Chest", "Neck"):
            turns[b] = rot("X", stoop / 3 * (1 if b != "Neck" else 1.2))
        turns["Head"] = rot("X", -stoop)
        order = [b for b in par]
        order.sort(key=lambda b: self._deep(b, par))
        G, O = {}, {}
        for b in order:
            p = par[b]
            Gp, Op = (G[p], O[p]) if p else (np.eye(3), J[b])
            O[b] = Op + Gp @ (J[b] - J[p]) if p else J[b]
            G[b] = Gp @ turns.get(b, np.eye(3))
        self.carry = {b: (J[b], O[b], G[b]) for b in par}
        put = lambda b, x: (O[b] + (x - J[b]) @ G[b].T) * self.scale
        self.put = put
        for b in order:
            self.rig.append([b, par[b], put(b, J[b]), put(b, E[b]), fat[b] * self.scale])
        self.J = {b[0]: b[2] for b in self.rig}
        self.E = {b[0]: b[3] for b in self.rig}
        self.floor = min(put(on[n], raw[n])[:, 2].min() for n in raw)
        self.rawp = raw

    @staticmethod
    def _deep(b, par):
        n = 0
        while par[b]:
            b, n = par[b], n + 1
        return n

    def at(self, b, x):
        """A place given on the bone of a person of 1.70 standing straight, where it is on this one."""
        return self.put(b, V(x, float))

    # ---- pieces ----
    def piece(self, kind, p, f, bone, low=None, weights=None, **marks):
        """One stiff thing on one bone; `low`: (points, triangles) as the game has it. `weights`: {bone: how much for each point} for what isn't stiff."""
        self.parts.setdefault(kind, []).append(dict(p=np.asarray(p, float), f=np.asarray(f), bone=bone, low=low, weights=weights, marks=marks))

    def bones(self, less=(), big={}, wear=1.0, fine=2, runes=None):
        """All its bones but `less`, pitted and cracked by age; `runes`: strokes cut into some, as (x, z) to (x, z) seen from the front; `big`: bones made larger (name part -> how much)."""
        for q, (n, p) in enumerate(self.rawp.items()):
            if any(w in n for w in less):
                continue
            f = self.raw["F_" + n].astype(int)
            k = next((v for w, v in big.items() if w in n), None)
            if k:
                p = (p - p.mean(0)) * k + p.mean(0)
            tooth = n.startswith("tooth")
            size = np.ptp(p, axis=0).max()
            hp, hf = p, f
            for _ in range(fine if len(f) < 5000 and not tooth else 1 if len(f) < 16000 else 0):
                hp, hf = split(hp, hf)
            hp = smooth(hp, hf, 4, 0.5)
            N = normals(hp, hf)
            out = noise(hp, 0.030, 40 + q % 7) * 0.0006 + noise(hp, 0.008, 50 + q % 5) * 0.00035
            pit = noise(hp, 0.0065, 61, 2)
            out -= np.clip(pit - 0.42, 0, 1) * 0.0022 * (not tooth)
            line = np.abs(noise(hp * (1, 1, 0.45), 0.030, 70 + q % 9, 2))
            crack = np.clip(1 - line / 0.018, 0, 1) * np.clip(noise(hp, 0.09, 75) * 2.5, 0, 1) * (not tooth)
            out -= crack * 0.0011
            knob = np.clip(np.abs((hp - p.mean(0)) @ np.array((0, 0, 1.0))) / max(size, 1e-6) * 2 - 0.55, 0, 1) if size > 0.15 else np.zeros(len(hp))
            hp = hp + N * (out * wear)[:, None]
            b = self.on[n]
            own = np.full(len(hp), self.r.uniform())
            few = int(np.clip(2300 * size ** 0.72 + 0.012 * len(f), 80, 900)) if not tooth else 90
            lp, lf = p, f
            if len(f) > few:
                o = world("few", p, f)
                mo = o.modifiers.new("d", "DECIMATE")
                mo.ratio, mo.use_collapse_triangulate = few / len(f), True
                lp, lf, _ = tris_of(o)
                bpy.data.objects.remove(o)
            rune = np.zeros(len(hp))
            for m_, strokes in (runes or {}).items():
                if m_ in n:
                    for a, z in strokes:                       # cut from the front, straight in
                        a, z = np.array(a, float), np.array(z, float)
                        q_ = hp[:, [0, 2]]
                        t = np.clip((q_ - a) @ (z - a) / max((z - a) @ (z - a), 1e-9), 0, 1)
                        far = np.linalg.norm(q_ - a - t[:, None] * (z - a), axis=1)
                        rune = np.maximum(rune, np.clip(1.6 - far / 0.0009, 0, 1) * (N[:, 1] < -0.15))
            hp = hp - N * (rune * 0.0010)[:, None]
            self.piece("tooth" if tooth else "bone", self.put(b, hp), hf, b, (self.put(b, lp), lf), rune=rune, own=own, crack=crack, knob=knob, pit=np.clip(pit * 2, 0, 1))
        return self

    # ---- what cloth lies on ----
    def solid(self, p, f, sheet=False):
        o = world(f"solid{len(self.colliders)}", p, f)
        o.modifiers.new("c", "COLLISION")
        o.collision.thickness_outer, o.collision.cloth_friction = 0.006 * self.scale, 14
        o.collision.use_culling = not sheet                    # a sheet stops what comes from either side
        self.colliders.append(o)
        return o

    def lie_on(self, names, fat=0.004, hull=True):
        """Lets cloth rest on these of its bones (by a word in the name): the hull of each, or of all together."""
        from scipy.spatial import ConvexHull
        for n, p in self.rawp.items():
            if any(w in n for w in names):
                q = self.put(self.on[n], p)
                h = ConvexHull(q)
                used, f = np.unique(h.simplices, return_inverse=True)
                q, f = q[used], f.reshape(-1, 3)
                c = q.mean(0)
                flip = ((np.cross(q[f[:, 1]] - q[f[:, 0]], q[f[:, 2]] - q[f[:, 0]])) * (q[f].mean(1) - c)).sum(1) < 0
                f[flip] = f[flip][:, ::-1]
                self.solid(q + unit_rows(q - c) * fat, f)

    def capsule(self, a, b, ra, rb, n=20):
        a, b = V(a, float), V(b, float)
        d = unit(b - a)
        x = unit(np.cross(d, (0.31, 0.2, 0.9)))
        y = np.cross(d, x)
        rings = [(a - d * ra * math.cos(t), ra * math.sin(t)) for t in np.linspace(0.05, math.pi / 2, 5)] + [(b + d * rb * math.sin(t), rb * math.cos(t)) for t in np.linspace(0, math.pi / 2 - 0.05, 5)]
        p = np.array([c + (x * math.cos(g) + y * math.sin(g)) * r for c, r in rings for g in np.linspace(0, 2 * math.pi, n, endpoint=False)])
        m = len(rings)
        f = [(k * n + i, k * n + (i + 1) % n, k * n + n + (i + 1) % n, k * n + n + i) for k in range(m - 1) for i in range(n)] + [tuple(range(n))[::-1], tuple((m - 1) * n + i for i in range(n))]
        return self.solid(p, f)

    # ---- cloth ----
    def cloth(self, name, rest, pin, hold, chains=0, links=3, hang=None, parent=None, closed=True, torn=0, holes=0, kind="cloth", thick=0.004, frames=50, stiff=1.0, tail=0.0, seed=1, flat=False, wind=None):
        """`rest`: its cut, rows from top to hem x columns x 3. `pin`: rows (or a mask) that stay where they are. `hold`: bones that carry it, nearest first come.
        `chains`: how many strings of swinging bones run down it from row `hang` on (they hang on `parent`), `links` long each. `torn`: tears up from the hem,
        `holes`: worn through. `tail`: how ragged the hem is, 0..1. `flat`: no simulation, it is stiff."""
        q = np.random.default_rng(seed)
        rest = np.asarray(rest, float).copy()
        nz, na = rest.shape[:2]
        down = np.repeat(np.linspace(0, 1, nz), na).reshape(nz, na)
        if tail:
            w = gaussian_filter1d(q.normal(size=na), 1.2, mode="wrap") * 1.3 + gaussian_filter1d(q.normal(size=na), 5, mode="wrap") * 2.2
            much = np.clip(1 + tail * w * 0.30, 0.45, 1.25)
            top = max(1, int(nz * 0.45))
            for i in range(na):                                # long and short tails: the lower half of a column is stretched or cut short
                rest[top:, i] = rest[top, i] + (rest[top:, i] - rest[top, i]) * much[i]
        idx = np.arange(nz * na).reshape(nz, na)
        gone = np.zeros((nz, na), bool)
        for _ in range(torn):
            i, deep = int(q.integers(na)), int(q.uniform(0.08, 0.42) * nz)
            for j in range(nz - deep, nz):
                gone[j, i] = True
                i = (i + int(q.integers(-1, 2)) * (q.random() < 0.18)) % na
        for _ in range(holes):
            j, i, r = q.uniform(nz * 0.35, nz * 0.95), q.uniform(0, na), q.uniform(0.6, 2.2)
            jj, ii = np.mgrid[0:nz, 0:na]
            gone |= ((jj - j) / 1.6) ** 2 + (((ii - i + na / 2) % na - na / 2)) ** 2 < r * r * (0.7 + 0.6 * q.random((nz, na)))
        cols = na if closed else na - 1
        quads = [(idx[j, i], idx[j, (i + 1) % na], idx[j + 1, (i + 1) % na], idx[j + 1, i]) for j in range(nz - 1) for i in range(cols) if not gone[j, i]]
        quads = np.array(quads)                                # scraps that hang on nothing fall away
        from scipy.sparse import coo_matrix
        from scipy.sparse.csgraph import connected_components
        e = np.concatenate([quads[:, [0, 1]], quads[:, [1, 2]], quads[:, [2, 3]]])
        _, isle = connected_components(coo_matrix((np.ones(len(e)), (e[:, 0], e[:, 1])), (nz * na, nz * na)), False)
        quads = quads[np.isin(isle[quads[:, 0]], isle[idx[0]])]
        used, inv = np.unique(quads, return_inverse=True)
        quads = inv.reshape(-1, 4)
        P0 = rest.reshape(-1, 3)[used]
        mask = np.zeros((nz, na), bool)
        if isinstance(pin, int):
            mask[:pin] = True
        else:
            mask |= pin
        mask = mask.ravel()[used]
        if flat:
            X = P0
        else:
            o = world(name, P0, quads.tolist())
            g = o.vertex_groups.new(name="pin")
            g.add(np.nonzero(mask)[0].tolist(), 1.0, "REPLACE")
            m = o.modifiers.new("cloth", "CLOTH")
            s = m.settings
            s.quality, s.mass, s.vertex_group_mass = 6, 0.35, "pin"
            s.tension_stiffness = s.compression_stiffness = 25 * stiff
            s.shear_stiffness, s.bending_stiffness, s.air_damping = 8 * stiff, 0.6 * stiff, 1.5
            m.collision_settings.collision_quality, m.collision_settings.distance_min = 3, 0.006 * self.scale
            m.point_cache.frame_end = frames
            S = bpy.context.scene
            if wind:
                e = bpy.data.objects.new("wind", None)
                S.collection.objects.link(e)
                e.location, e.rotation_euler = (0, -3, 1), Vector(wind[:3]).to_track_quat("Z", "Y").to_euler()
                with bpy.context.temp_override(object=e, active_object=e):
                    bpy.ops.object.forcefield_toggle()
                e.field.type, e.field.strength, e.field.noise = "WIND", wind[3], 2.0
            for fr in range(1, frames + 1):
                S.frame_set(fr)
            X = np.array([v.co for v in o.evaluated_get(bpy.context.evaluated_depsgraph_get()).data.vertices])
            bpy.data.objects.remove(o)
            if wind:
                bpy.data.objects.remove(e)
            self.solid(X, quads.tolist(), True)                      # the next one lies on it
        full = rest.copy().reshape(-1, 3)
        full[used] = X
        full = full.reshape(nz, na, 3)
        # its bones
        col = [int(round(k * (na if closed else na - 1) / (chains if closed else max(chains - 1, 1)))) % na for k in range(chains)]
        first = int(nz * 0.25) if hang is None else hang
        names = []
        for c, i in enumerate(col):
            rows = [int(round(first + (nz - 1 - first) * k / links)) for k in range(links + 1)]
            line = [full[j, max(0, min(na - 1, i))] if not gone[min(j, nz - 2), i % na] else None for j in rows]
            for k in range(links + 1):                         # where it is torn just there, go by its neighbours
                if line[k] is None:
                    ok = [(abs((x - i + na / 2) % na - na / 2), x) for x in range(na) if not gone[min(rows[k], nz - 2), x]]
                    line[k] = full[rows[k], min(ok)[1]]
            names.append([f"Cloth{name}{c}_{k}" for k in range(links)])
            for k in range(links):
                top = parent[c] if isinstance(parent, (list, tuple)) else parent
                if np.linalg.norm(line[k + 1] - line[k]) < 0.02:
                    line[k + 1] = line[k] + (0, 0, -0.03)
                self.rig.append([names[c][k], names[c][k - 1] if k else top, line[k], line[k + 1], 0.012 * self.scale])
        # finer, thick, its edge worn; and the light one
        J, I = np.divmod(used, na)
        wide = float(np.linalg.norm(np.diff(rest, axis=1), axis=2).sum(1).mean())
        tall = float(np.linalg.norm(np.diff(rest, axis=0), axis=2).sum(0).mean())
        about = dict(edge=np.clip((down.ravel()[used] - 0.90) / 0.1, 0, 1) if tail or torn else np.zeros(len(used)), u=I / na, v=down.ravel()[used], iu=I.astype(float), iv=J.astype(float))
        if closed:                                             # u runs round: as a circle, so it doesn't break where it closes
            about["us"], about["uc"] = np.sin(2 * math.pi * I / na), np.cos(2 * math.pi * I / na)
        rag = np.zeros(len(used))
        for (j, i) in np.argwhere(gone):
            rag[(np.abs(J - j) <= 1) & (np.abs((I - i + na / 2) % na - na / 2) <= 1)] = 1
        about["edge"] = np.maximum(about["edge"], rag * 0.8)

        def grown(level):
            o = world(name + "_f", X, quads.tolist())
            for k, v in about.items():
                o.data.attributes.new(k, "FLOAT", "POINT").data.foreach_set("value", v.astype(np.float32))
            if level:
                mo = o.modifiers.new("s", "SUBSURF")
                mo.levels = mo.render_levels = level
            mo = o.modifiers.new("t", "SOLIDIFY")
            mo.thickness, mo.offset = thick * self.scale, 0.0
            p, f, me = tris_of(o)
            got = {}
            for k in about:
                got[k] = np.zeros(len(p), np.float32)
                me.attributes[k].data.foreach_get("value", got[k])
            bpy.data.objects.remove(o)
            return p, f, got
        p, f, got = grown(2)
        lp, lf, lgot = grown(0)

        def weigh(p, got):
            W = {}
            far = np.stack([np.linalg.norm(p - self._near(b, p), axis=1) for b in hold], 1)
            w = np.exp(-(far - far.min(1, keepdims=True)) / (0.030 * self.scale))
            w[w < 0.05] = 0
            w /= w.sum(1, keepdims=True)
            v = got["v"] * (nz - 1)
            free = np.clip((v - first + (nz - first) * 0.10) / ((nz - first) * 0.22), 0, 1) if chains else np.zeros(len(p))
            free = free * free * (3 - 2 * free)
            for k, b in enumerate(hold):
                W[b] = w[:, k] * (1 - free)
            if chains:
                span = (na if closed else na - 1) / (chains if closed else max(chains - 1, 1))
                i = np.mod(np.arctan2(got["us"], got["uc"]) / (2 * math.pi) * na, na) if closed else got["iu"]
                c0 = np.floor(i / span).astype(int)
                t = i / span - c0
                t = t * t * (3 - 2 * t)
                c0 = c0 % chains if closed else np.clip(c0, 0, chains - 1)
                c1 = (c0 + 1) % chains if closed else np.clip(c0 + 1, 0, chains - 1)
                u = np.clip((v - first) / (nz - 1 - first), 0, 1) * links
                for c in range(chains):
                    m = (c0 == c) * (1 - t) + (c1 == c) * t
                    for k in range(links):
                        a = np.clip(1 - np.abs(u - k - 0.5), 0, 1)
                        a = np.where((k == 0) & (u < 0.5), 1, np.where((k == links - 1) & (u > links - 0.5), 1, a))
                        W[names[c][k]] = m * a * free
            return W
        self.piece(kind, p, f, None, (lp, lf, weigh(lp, lgot)), weigh(p, got), edge=got["edge"], u=got["iu"] / na * wide, v=got["v"], down=got["v"] * tall, make=np.full(len(p), float(seed)))
        return full

    def _near(self, b, p):
        a, z = self.J[b], self.E[b]
        t = np.clip((p - a) @ (z - a) / max((z - a) @ (z - a), 1e-9), 0, 1)
        return a + t[:, None] * (z - a)

    # ---- hard shapes ----
    def shell(self, kind, rows, thick, bone, bevel=0.0015, closed=False, cut=1, gone=None, few=0, **marks):
        """A plate: a net of points made `thick`, its edges broken by a bevel. `gone`: a mask over its squares, for what is cut or broken out of it. `few`: triangles for the game."""
        rows = np.asarray(rows, float)
        nz, na = rows.shape[:2]
        idx = np.arange(nz * na).reshape(nz, na)
        o = world("shell", rows.reshape(-1, 3), [(idx[j, i], idx[j, (i + 1) % na], idx[j + 1, (i + 1) % na], idx[j + 1, i]) for j in range(nz - 1) for i in range(na if closed else na - 1) if gone is None or not gone[j][i]])
        s = o.modifiers.new("s", "SUBSURF")
        s.levels = s.render_levels = cut
        t = o.modifiers.new("t", "SOLIDIFY")
        t.thickness, t.offset = thick, 1.0
        lp, lf, _ = tris_of(o) if cut < 2 else (None, None, None)
        if cut >= 2:
            s.levels = s.render_levels = cut - 1
            lp, lf, _ = tris_of(o)
            s.levels = s.render_levels = cut
        if few and len(lf) > few:
            d = o.modifiers.new("d", "DECIMATE")
            d.ratio, d.use_collapse_triangulate = few / len(lf), True
            lp, lf, _ = tris_of(o)
            o.modifiers.remove(d)
        if bevel:
            b = o.modifiers.new("b", "BEVEL")
            b.width, b.segments, b.limit_method = bevel, 2, "ANGLE"
        p, f, _ = tris_of(o)
        bpy.data.objects.remove(o)
        self.piece(kind, p, f, bone, (lp, lf), **marks)

    def tube(self, kind, line, rad, bone, n=8, taper=1.0, low=None, closed=False):
        """A cord, a rod, a horn, along a line; `rad`: one number or one for each point."""
        def made(line, rad, n):
            line = V(line, float)
            rad = np.broadcast_to(rad, len(line)) * np.linspace(1, taper, len(line))
            d = unit_rows(np.gradient(line, axis=0) if not closed else np.roll(line, -1, 0) - np.roll(line, 1, 0))
            x = unit(np.cross(d[0], (0.31, 0.2, 0.9)))
            pts = []
            for i, p in enumerate(line):
                x = unit(x - d[i] * (x @ d[i]))
                y = np.cross(d[i], x)
                pts += [p + (x * math.cos(g) + y * math.sin(g)) * rad[i] for g in 2 * math.pi * np.arange(n) / n]
            m = len(line)
            f = []
            for j in range(m if closed else m - 1):
                for q in range(n):
                    a, b, c, e = j * n + q, j * n + (q + 1) % n, (j + 1) % m * n + (q + 1) % n, (j + 1) % m * n + q
                    f += [(a, b, c), (a, c, e)]
            if not closed:
                f += [(0, q + 1, q) for q in range(1, n - 1)] + [((m - 1) * n, (m - 1) * n + q, (m - 1) * n + q + 1) for q in range(1, n - 1)]
            return np.array(pts), np.array(f)
        p, f = made(line, rad, max(n, 10))
        self.piece(kind, p, f, bone, made(line, rad, low or max(4, n // 2)))

    def lathe(self, kind, at, axis, prof, bone, n=32, low=12, **marks):
        """A body of revolution: (radius, along) from `at`."""
        def made(n):
            d = unit(V(axis, float))
            x = unit(np.cross(d, (0.31, 0.2, 0.9)))
            y = np.cross(d, x)
            p = np.array([V(at, float) + d * z + (x * math.cos(g) + y * math.sin(g)) * max(r, 1e-4) for r, z in prof for g in 2 * math.pi * np.arange(n) / n])
            f = [t for j in range(len(prof) - 1) for q in range(n) for a, b, c, e in [(j * n + q, j * n + (q + 1) % n, j * n + n + (q + 1) % n, j * n + n + q)] for t in ((a, b, c), (a, c, e))]
            return p, np.array(f)
        p, f = made(n)
        self.piece(kind, p, f, bone, made(low), **marks)

    def swing(self, name, parent, a, b, girth=0.02):
        """A bone for something that hangs."""
        self.rig.append([name, parent, V(a, float), V(b, float), girth])
        self.J[name], self.E[name] = V(a, float), V(b, float)
        return name

    def fist(self, s, thick):
        """Where something `thick` lies in its closed hand, and how: the turn that lays an upright thing across the palm, its head on the thumb's side."""
        k = [self.J[f"Arm{s}_F{q}a"] for q in (1, 2, 3, 4)]
        f = unit(np.mean(k, 0) - self.J[f"Arm{s}_Hand"])
        t = unit(k[0] - k[3] - f * ((k[0] - k[3]) @ f))
        palm = np.cross(f, t) * (1 if s == "R" else -1)
        side = np.cross(t, f)
        return np.mean(k, 0) + f * 0.020 * self.scale + palm * (thick + 0.009 * self.scale), np.stack([side, f, t], 1)

    def lay(self, bone, first, g, Q):
        """Turns what has been made for `bone` since `first` (pieces of each kind until then) about g."""
        put = lambda p: g + (np.asarray(p, float) - g) @ Q.T
        for kind, ps in self.parts.items():
            for x in ps[first.get(kind, 0):]:
                if x["bone"] == bone:
                    x["p"] = put(x["p"])
                    if x["low"]:
                        x["low"] = (put(x["low"][0]), *x["low"][1:])
        for b in self.rig:
            if b[0] == bone:
                b[2], b[3] = put(b[2]), put(b[3])
                self.J[bone], self.E[bone] = b[2], b[3]

    # ---- together ----
    def save(self, path, less={}, **more):
        """`less`: kind -> how many triangles the game gets of it (thinned from its light version)."""
        names, left, order = {""}, list(self.rig), []
        while left:
            now = [b for b in left if b[1] in names]
            assert now, left[:3]
            order += now
            names |= {b[0] for b in now}
            left = [b for b in left if b[0] not in names]
        at = {b[0]: i for i, b in enumerate(order)}
        up = V((0, 0, -self.floor))
        out = {}

        def four(w, n):
            if w is None:
                return None
            M = np.zeros((n, len(order)), np.float32)
            for b, m in w.items():
                M[:, at[b]] += m
            o = np.argsort(-M, 1)[:, :4]
            m = np.take_along_axis(M, o, 1)
            return o.astype(np.int32), m / np.maximum(m.sum(1, keepdims=True), 1e-9)
        total = 0
        for kind, ps in self.parts.items():
            P, F, B, N, I, W, LP, LF, LI, LW, LN, marks = [], [], [], [], [], [], [], [], [], [], [], {}
            n = ln = 0
            keys = {k for q in ps for k in q["marks"]}
            for q, x in enumerate(ps):
                m = len(x["p"])
                stiff = lambda m, b: (np.tile((b, 0, 0, 0), (m, 1)).astype(np.int32), np.tile((1.0, 0, 0, 0), (m, 1)).astype(np.float32))
                b = at[x["bone"]] if x["bone"] else 0
                i, w = four(x["weights"], m) or stiff(m, b)
                P.append(x["p"] + up), F.append(x["f"] + n), B.append(np.full(m, b)), N.append(np.full(m, q)), I.append(i), W.append(w)
                for k in keys:
                    marks.setdefault(k, []).append(np.broadcast_to(x["marks"].get(k, 0.0), m))
                lp, lf, *lw = x["low"] or (x["p"], x["f"])
                i, w = four(lw[0], len(lp)) if lw else stiff(len(lp), b)
                LP.append(lp + up), LF.append(lf + ln), LI.append(i), LW.append(w), LN.append(np.full(len(lp), q))
                n, ln = n + m, ln + len(lp)
            c = np.concatenate
            lp, lf, li, lw, lnn = c(LP), c(LF), c(LI), c(LW), c(LN)
            if kind in less and len(lf) > less[kind]:
                o = world("thin", lp, lf)
                mo = o.modifiers.new("d", "DECIMATE")
                mo.ratio, mo.use_collapse_triangulate = less[kind] / len(lf), True
                p2, f2, _ = tris_of(o)
                bpy.data.objects.remove(o)
                near = cKDTree(lp).query(p2)[1]
                lp, lf, li, lw, lnn = p2, f2, li[near], lw[near], lnn[near]
            total += len(lf)
            out.update({f"H_{kind}_P": c(P).astype(np.float32), f"H_{kind}_F": c(F).astype(np.int32), f"H_{kind}_B": c(B).astype(np.int32), f"H_{kind}_N": c(N).astype(np.int32), f"H_{kind}_I": c(I), f"H_{kind}_W": c(W),
                        f"H_{kind}_LP": lp.astype(np.float32), f"H_{kind}_LF": lf.astype(np.int32), f"H_{kind}_LI": li, f"H_{kind}_LW": lw, f"H_{kind}_LN": lnn, **{f"H_{kind}_M_{k}": c(v).astype(np.float32) for k, v in marks.items()}})
            print(f"  {kind:8}{len(ps):5} pieces {len(c(F)):8} -> {len(lf)} triangles")
        np.savez(path, kinds=np.array(list(self.parts)), marks=np.array([]), names=np.array([b[0] for b in order]), parents=np.array([at.get(b[1], -1) for b in order]), head=np.array([b[2] + up for b in order]), tail=np.array([b[3] + up for b in order]),
                 size=np.array([(b[4], b[4]) for b in order]), soft=np.full(len(order), 0.01), **out, **more)
        print("DEAD", path, len(order), "bones", total, "triangles for the game", flush=True)


def unit_rows(a):
    return a / np.maximum(np.linalg.norm(a, axis=1, keepdims=True), 1e-12)
