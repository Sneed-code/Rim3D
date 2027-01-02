"""No clipping for hair of our own: how deep beards, plaits and hairline hairs go into skin or cloth, every person show.py has made.   python3 strandcheck.py <work>   (exit 1 over the limit)"""
import glob, json, os, sys
import numpy as np
from scipy.spatial import cKDTree
LIMIT, SHARE = .002, .01        # metres deep, and the share of points that may be deeper (roots sit in the skin)
unit = lambda v: v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9); bad = 0
for home in sorted(glob.glob(os.path.join(sys.argv[1], "*_[fm][0-9]"))):
    z = np.load(home + "/scene.npz"); J = json.load(open(home + "/job.json")); P, N = [], []; rng = np.random.default_rng(1)
    for name in ["body"] + [c["name"] for c in J["cloth"] if c["name"][:3] not in ("bel", "buc", "rin", "tie")]:
        f = z[name + "_f"]; f = f if f.shape[1] == 3 else np.r_[f[:, :3], f[:, [0, 2, 3]]]; p = z[name + "_p"]; q = p[f]; q = q[q[:, :, 2].mean(1) > z["mid"][2] - .6]; w = rng.dirichlet((1, 1, 1), 5); n = unit(np.cross(q[:, 1] - q[:, 0], q[:, 2] - q[:, 0])); k = np.einsum("kj,njd->nkd", w, q).reshape(-1, 3); n = np.repeat(n, 5, 0)
        out = np.sign((n * (k - [0, k[:, 1].mean(), 0]) * [1, 1, 0]).sum(1).mean()) or 1; P.append(k); N.append(n * out)
    P, N = np.concatenate(P), np.concatenate(N); T = cKDTree(P); say = []
    for j in range(J["strands"]):
        H = z[f"strand{j}_p"].reshape(len(z[f"strand{j}_n"]), -1, 3); H = H[:: max(1, len(H) // 1500), 2:].reshape(-1, 3); d, i = T.query(H, k=6); g = ((H[:, None] - P[i]) * N[i]).sum(2); g = np.median(g, 1); deep = (g < -LIMIT) & (d[:, 0] < .02); say.append(f"{100 * deep.mean():.1f}% ({1000 * max(0, -np.quantile(g[d[:, 0] < .02], .01)) if (d[:, 0] < .02).any() else 0:.1f} mm)"); bad += deep.mean() > SHARE
    if say: print(os.path.basename(home), "share deeper than 2 mm (worst hundredth):", *say, flush=True)
print("strands:", "FAILED" if bad else "passed"); sys.exit(bool(bad))
