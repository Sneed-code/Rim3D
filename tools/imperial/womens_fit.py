"""The women's fit of the thin suits: one soft change of shape over the finished trunk pieces (sneed 2026-12-22: "just morph").
Same points, same paint, so in the game it is a morph on the same model. The bulky suits don't use it."""
import numpy as np

PARTS = ("Chest", "Under", "Harness", "Sash", "Belt", "Webbing", "HipL", "HipR", "Plates")
SUITS = ("Guard", "Trooper", "Gunner")
HEIGHT = .93  # the wearer against a man's 1.80 m


def womens(v):
    """v: (n, 3) metres, x to the front, y to the wearer's left, z up. Returns the new places."""
    v = np.asarray(v, float)
    x, y, z = v.T
    o = v.copy()
    front = np.clip((x - .02) / .09, 0, 1)
    front = front * front * (3 - 2 * front)
    dz = z - 1.315
    lift = np.exp(-(dz / np.where(dz > 0, .080, .052)) ** 2)
    o[:, 0] += .036 * front * lift * np.minimum(1, sum(np.exp(-((y - s * .088) / .066) ** 2) for s in (-1, 1)))
    waist = np.exp(-((z - 1.12) / .085) ** 2)
    hips = np.exp(-((z - .93) / .07) ** 2)
    o[:, 1] *= 1 - .13 * waist + .05 * hips
    o[:, 0] = .02 + (o[:, 0] - .02) * (1 - .08 * waist + .03 * hips)
    return o
