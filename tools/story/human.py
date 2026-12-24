"""A grown woman's shape from MakeHuman's base mesh (CC0), for a machine made to look like one (ordo.py). About forty-five:
between their young and their old face. Frame: x forward, y left, z up, metres, moved so that the eyes are where ordo.py wants them.
The folder needs base.obj, default_weights.mhw and the four targets below, from makehuman/data in MakeHuman's repository."""
import json
import os

import numpy as np

HERE = os.environ.get("MAKEHUMAN", "/tmp/art/mh")
SHAPE = {"caucasian-female-young": .55, "caucasian-female-old": .45, "universal-female-young-averagemuscle-averageweight": 1,
         "universal-female-young-averagemuscle-minweight": .35}


class Human:
    def __init__(self, move):
        v, self.faces, self.groups, g = [], {}, {}, None
        for line in open(os.path.join(HERE, "base.obj")):
            if line.startswith("v "):
                v.append([float(a) for a in line.split()[1:4]])
            elif line.startswith("g "):
                g = line.split()[1]
            elif line.startswith("f "):
                f = [int(a.split("/")[0]) - 1 for a in line.split()[1:]]
                self.faces.setdefault(g, []).append(f)
        v = np.array(v)
        for name, w in SHAPE.items():
            for line in open(os.path.join(HERE, name + ".target")):
                p = line.split()
                if len(p) == 4 and p[0][0] != "#":
                    v[int(p[0])] += w * np.array([float(a) for a in p[1:]])
        self.P = np.stack([v[:, 2], v[:, 0], v[:, 1]], 1) * .1 + np.array(move)
        self.W = json.load(open(os.path.join(HERE, "default_weights.mhw")))["weights"]

    def joint(self, name):
        return self.P[sorted({i for f in self.faces["joint-" + name] for i in f})].mean(0)

    def weight(self, test):
        w = np.zeros(len(self.P))
        for bone, points in self.W.items():
            if test(bone):
                for i, a in points:
                    if i < len(w):
                        w[i] += a
        return w

    def mesh(self, group, keep):
        """The faces of a group whose corners are all kept: (points, faces)."""
        fs = [f for f in self.faces[group] if all(keep[i] for i in f)]
        used = sorted({i for f in fs for i in f})
        at = {i: k for k, i in enumerate(used)}
        return self.P[used], [[at[i] for i in f] for f in fs]
