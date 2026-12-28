"""Every movement of a monster, one after another, drawn fast (quick.py), to look at how it moves.

  QUICK=<quick.cpp built> SCANS=... python3 tools/monsters/look_moves.py <who> <folder> <out.mp4 or out.jpg> [Clip,Clip:from-to,...] [--size 960x540] [--away 1.0] [--one Troll:7] [--sheet 24]

An .mp4 at 30 pictures a second, or a .jpg with `--sheet` pictures spread over it all."""
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path[:0] = [HERE, HERE + "/../party_line"]
from film_undead import built, option, own  # noqa: E402
from quick import Stage, part  # noqa: E402
from rig import Rig  # noqa: E402

WHO, FOLDER, OUT = sys.argv[1:4]
rig, M = Rig(FOLDER, WHO), np.load(FOLDER + "/Moves.npz")
have = [str(n) for n in M["names"]]
want = [q for q in (sys.argv[4] if len(sys.argv) > 4 and not sys.argv[4].startswith("--") else "Idle:0-3,Walk:0-4,Run:0-3,Attack,AttackL,AttackBite,Roar,Hit,Death").split(",") if q.split(":")[0] in have]
wide, high = map(int, option("--size", "960x540").split("x"))
size, build = own(*(lambda a, b: (a, int(b)))(*option("--one", "x:0").split(":")))[:2] if "--one" in sys.argv else (1.0, {})
tall = float(rig.P[:, 2].max()) * size
rows = []                                                        # what, G, J, how far along
gone = 0.0
for q in want:
    name, _, when = q.partition(":")
    G, J, pace = M[name + "_G"], M[name + "_J"], dict(zip(have, M["paces"]))[name]
    a, b = (float(x) for x in when.split("-")) if when else (0.0, len(G) / 60)
    for f in range(round(a * 60), round(b * 60), 2):
        i = f % (len(G) - 1) if name in ("Idle", "Walk", "Run") else min(f, len(G) - 1)
        rows.append((name, G[i].astype(float), J[i].astype(float), gone))
        gone += pace / 30
if OUT.endswith(".jpg"):
    n = int(option("--sheet", "24"))
    rows = [rows[i] for i in np.linspace(0, len(rows) - 1, n).round().astype(int)]
stage = Stage(WHO, FOLDER, (wide, high))
away = float(option("--away", "1.0")) * max(tall, 1.6)
pics = []
pipe = None if OUT.endswith(".jpg") else subprocess.Popen(["ffmpeg", "-loglevel", "error", "-y", "-f", "rawvideo", "-pix_fmt", "rgb24", "-s", f"{wide}x{high}", "-r", "30", "-i", "-", "-c:v", "libx264", "-crf", "19", "-pix_fmt", "yuv420p", OUT], stdin=subprocess.PIPE)
for name, G, J, x in rows:
    P = built(rig, G, J, build) * size + (x % 2.4, 0, 0)
    c = np.array((x % 2.4, 0, tall * 0.47))
    side = (0.35, -2.5, 0.35) if name in ("Walk", "Run") else (1.9, -1.7, 0.30)
    pic = np.array(stage.shot(c + np.array(side) * away, c, 50, [part(P, rig.F, rig.d["UV"], rig.d["slot"])], man=False))
    pics.append(pic) if pipe is None else pipe.stdin.write(pic.tobytes())
if pipe:
    pipe.stdin.close(), pipe.wait()
else:
    from PIL import Image
    across = 6
    o = Image.new("RGB", (across * wide, -(-len(pics) // across) * high))
    for k, p in enumerate(pics):
        o.paste(Image.fromarray(p), (k % across * wide, k // across * high))
    o.save(OUT, quality=88)
