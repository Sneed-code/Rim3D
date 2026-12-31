"""Gives an animal its own body: from a free model (tools/animals/kind_extract.py) or another animal's, reshaped by numbers, with a new
coat, eyes, horns, long hair or feathers, the shared bones and its movements.

    python3 tools/animals/kind.py <Animal> --from <folder of extracted models> --out <folder> [--fast]

Each animal is a function in kinds_*.py: a new one is a table of bone places and a few colours. Runs without Blender or Unreal."""
import argparse
import importlib
import os
import sys
import time

import numpy as np

import kind_coat as C
import kind_kit as K
import kind_rig as R

V3 = np.array
KINDS = {"Cassowary": "kinds_birds", "Rooster": "kinds_birds", "Hen": "kinds_birds", "Iguana": "kinds_small", "Squirrel": "kinds_small",
         "Muffalo": "kinds_hoofed", "Yak": "kinds_hoofed", "Muskox": "kinds_hoofed", "Caribou": "kinds_hoofed", "Gazelle": "kinds_hoofed",
         "Sheep": "kinds_hoofed", "Cougar": "kinds_hoofed"}


def refit(V, W, sk, old, girth=None, bones=None, turns=None):
    """The skin moved from the bones it was made on (`old`, a place for each of ours) to where ours are: each bone's flesh turned,
    stretched along it, and made thicker or thinner (`girth`: bone -> times, or (across, up)). `turns`: a turn of its own for a bone
    whose flesh hangs from no other (a head held lower)."""
    old = V3(old, float)
    s0 = 1.0
    girth = girth or {}
    out = np.zeros((len(V), 3))
    follow = bones or {}
    for i, n in enumerate(sk.names):
        w = W[:, i]
        k = np.nonzero(w > 0)[0]
        if not len(k):
            continue
        g = girth.get(n, girth.get(n.split(".")[0], girth.get("all", s0)))
        kid = follow.get(n, follow.get(n.split(".")[0]))
        if kid is None:
            c = sk.kids(i)
            kid = sk.names[c[0]] if c else None
        elif kid and "." not in kid and "." in n and kid + n[-2:] in sk.at:
            kid += n[-2:]
        q = V[k] - old[i]
        if kid:
            j = sk.at[kid]
            a, b = old[j] - old[i], sk.J[j] - sk.J[i]
            T = R.between(a[None], b[None])[0]
            l = np.linalg.norm(b) / np.linalg.norm(a)
            d = K.unit(b)
            q = q @ T.T
            along = (q @ d)[:, None] * d
            q = along * l + (q - along) * g
        else:
            q = q * g
            if turns and n in turns:
                q = q @ turns[n].T
        out[k] += w[k, None] * (q + sk.J[i])
    return out


class Animal:
    def __init__(self, name, args):
        self.name, self.a = name, args
        self.size = 2048 if args.fast else 4096
        self.dir = os.path.join(args.out, name + "_maps")
        os.makedirs(self.dir, exist_ok=True)
        self.parts, self.mats, self.clips = [], [], {}
        self.sk = None

    def source(self, name):
        return K.read(os.path.join(self.a.source, name + ".npz"))

    def stem(self, name):
        return os.path.join(self.dir, self.name + "_" + name)

    def material(self, name, maps):
        self.mats.append(dict(maps, name=self.name + "_" + name))
        return len(self.mats) - 1

    def part(self, p, mat):
        self.parts.append(dict(p, mat=mat))

    def eyes(self, centre, radius, look, bone="head", **kw):
        """A pair of eyes; `centre` and `look` of the left one."""
        m = self.material("Eye", {"colour": C.iris(self.stem("Eye_Color.jpg"), **kw), "gloss": 0.06})
        for s in (1, -1):
            c, d = V3(centre) * V3([s, 1, 1]), V3(look) * V3([s, 1, 1])
            V, F, UV, N = C.eyeball(c, radius, d)
            W = np.zeros((len(V), len(self.sk)))
            W[:, self.sk.at[bone]] = 1
            self.part(C.flat(V, F, UV, N, W), m)

    def finish(self):
        path = os.path.join(self.a.out, self.name + ".glb")
        if "scapula.L" in self.sk.at:
            for n in ("Walk", "Gallop"):
                R.blades(self.clips[n], getattr(self, "blades", 0.03) * (1 if n == "Walk" else 0.7))
                if n == "Walk" and getattr(self, "even", 0):
                    R.evened(self.clips[n], self.parts[0]["V"], self.parts[0]["W"], self.even)
                R.cleared(self.clips[n], self.parts[0]["V"], self.parts[0]["W"])
            self.sk = R.halfway(self.sk, self.parts, self.clips)
        R.write_glb(path, self.name, self.sk, self.parts, self.mats, self.clips)
        tris = [len(p["F"]) for p in self.parts]
        low = {k: round(float(self.low(c)), 4) for k, c in self.clips.items()}
        print(self.name, "%.1f MB" % (os.path.getsize(path) / 1e6), "triangles", sum(tris), tris, "speeds cm/s", {k: round(c.speed * 100) for k, c in self.clips.items() if c.speed}, "lowest", low)
        return path

    def low(self, c):
        """The lowest place of the skin in a clip."""
        p = self.parts[0]
        k = slice(None, None, 7)
        P = c.places()
        return min(R.skin(c, p["V"][k], p["W"][k], f, P)[:, 2].min() for f in range(0, c.n, 3))


def main():
    p = argparse.ArgumentParser()
    p.add_argument("names", nargs="+")
    p.add_argument("--from", dest="source", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--donors", default="", help="folder with the files whose movements are carried over")
    p.add_argument("--fast", action="store_true", help="half-size maps, for a first look")
    a = p.parse_args()
    for n in a.names:
        t = time.time()
        x = Animal(n, a)
        getattr(importlib.import_module(KINDS[n]), n.lower())(x)
        x.finish()
        print(n, "%.0f s" % (time.time() - t))


if __name__ == "__main__":
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    main()
