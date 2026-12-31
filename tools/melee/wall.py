"""The guard's wall of light over the frames of a film (arts.py draw guard ... with DEPTH=1), by the game's own shader (FieldBubbleShader.hlsl):
python3 tools/melee/wall.py <frames folder> <scene> [fps]. Rewrites each NNNN.jpg from its NNNN.npz."""
import ctypes, glob, json, os, pickle, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE + "/../fieldbubble"); import film
WORK = os.environ.get("PAIR_WORK", "/root/work/pair"); GREEN = np.array([.42, 1.0, .58], np.float32); ARC = float(next(d for d in json.load(open(HERE + "/../../data/defs/Abilities/Abilities.json")) if "holds" in d.get("move", {}))["move"]["arc"]); P = ctypes.POINTER(ctypes.c_float); g = lambda a: a.ctypes.data_as(P)


def main():
    out, scene = sys.argv[1:3]; fps = float(sys.argv[3]) if len(sys.argv) > 3 else 30; f = film.shader(); S = pickle.load(open(f"{WORK}/arts/{scene}.pkl", "rb")); C0 = S["frames"][0]
    left = np.array(S["guard"]); steps = np.nonzero((np.array(S["phases"]) == 2) & (left > 0))[0]
    if len(steps) == 0: sys.exit("no wall stood")
    up, down = steps[0] / 30, (steps[-1] + 1) / 30; broken = left[min(steps[-1] + 1, len(left) - 1)] <= 0 and left[steps[-1]] < .5; hits = [(m[0] / 30, np.array([m[2], -m[3], m[4]])) for m in S["marks"] if m[1] in ("guarded", "burst")]
    for p in sorted(glob.glob(out + "/*.npz")):
        z = np.load(p); t = float(z["t"]); jpg = p[:-3] + "jpg"; e = min(len(C0) - 1, int(round(t * 60))); C = np.array([*C0[e][1][0][:2] * 0 + S["hips"][e][:2], S["ball"][0]]); R = S["ball"][1]
        if t < up or t > down + .9: continue
        pic = np.array(Image.open(jpg).convert("RGB")).astype(np.float32) / 255; H, W = pic.shape[:2]; lin = np.where(pic <= .04045, pic / 12.92, ((pic + .055) / 1.055) ** 2.4); eye, turn, lens = z["eye"], z["turn"], float(z["lens"])
        x, y = np.meshgrid((np.arange(W) + .5) / W * 2 - 1, (1 - (np.arange(H) + .5) / H * 2) * H / W); ray = np.stack([x * lens, y * lens, -np.ones_like(x)], -1) @ turn.T; ray /= np.linalg.norm(ray, axis=-1, keepdims=True)
        o = eye - C; b = (ray * o).sum(-1); disc = b * b - (o @ o - R * R); root = np.sqrt(np.maximum(disc, 0)); depth = np.asarray(Image.fromarray(z["depth"]).resize((W, H), Image.NEAREST)); i = min(len(S["ways"]) - 1, int(t * 30)); w = np.array(S["ways"][i]); w = w / np.hypot(*w)
        front = np.array([w[0], -w[1], 0, np.cos(np.radians(ARC))], np.float32); last = [m for m in hits if m[0] <= t][-4:][::-1]; h = np.array([[*((q - C) / np.linalg.norm(q - C)), min(9, t - s)] for s, q in last] + [[0, 0, 1, 9]] * (4 - len(last)), np.float32)
        life = np.array([t - up, t - down if t >= down else 9, max(.03, left[i]) if t < down else 1, 3.7], np.float32)
        for d_ in (-b - root, -b + root):
            see = (disc > 0) & (d_ > 0) & (d_ < depth); d = ((o + ray * d_[..., None])[see] / R).astype(np.float32); c = np.zeros((len(d), 3), np.float32)
            f(g(d), g(np.abs((d * ray[see]).sum(-1)).astype(np.float32)), g((d_[see] * lens * 2 / W).astype(np.float32)), len(d), ctypes.c_float(R), ctypes.c_float(t), g(h), g(life), ctypes.c_float(0. if t >= down else 1.), g(GREEN), ctypes.c_float(1), g(c), g(front)); lin[see] += c
        for s, q in hits:  # the shot's own streak, just before it is stopped
            if 0 <= s - t < 2.2 / fps:
                far = min(S["shots"], key=lambda a: abs(np.arctan2(*(np.array(a) - q[:2])) - np.arctan2(*(q - C)[:2]))) if S["shots"] else (q + (q - C))[:2]; way = np.array([*(np.array(far) - q[:2]), 0.]); way /= np.linalg.norm(way); a = np.linspace(.02, 1.6, 900) + (s - t) * 90
                v = (q + way * a[:, None] - eye) @ turn; px = np.stack([(v[:, 0] / -v[:, 2] / lens + 1) * W / 2, (1 - v[:, 1] / -v[:, 2] / lens * W / H) * H / 2], 1).astype(int); ok = (v[:, 2] < -.1) & (px[:, 0] > 0) & (px[:, 0] < W - 1) & (px[:, 1] > 0) & (px[:, 1] < H - 1); px = np.unique(px[ok], axis=0); lin[px[:, 1], px[:, 0]] += (1., .72, .35); lin[px[:, 1] + 1, px[:, 0]] += (.5, .3, .12)
        lin = np.where(lin > .8, .8 + .2 * (1 - np.exp(-(lin - .8) / .2)), lin); Image.fromarray((np.clip(np.where(lin <= .0031308, lin * 12.92, 1.055 * np.maximum(lin, 1e-9) ** (1 / 2.4) - .055), 0, 1) * 255).astype(np.uint8)).save(jpg, quality=93)


if __name__ == "__main__": main()
