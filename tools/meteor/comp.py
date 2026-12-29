"""Lays trail, fire and earth over film.py's plates with the game's own looks:
  python3 comp.py <work> <sim out> <meteor look> <gas look> <gas frames> <out folder> cam to lens [first,last]
A frame without a plate of its own takes the nearest one before it (nothing moves till the rock is near)."""
import sys, os, subprocess, numpy as np, OpenEXR
from PIL import Image, ImageFilter
from scipy.ndimage import median_filter
WK, SIM, LOOK, GAS, LIV, OUT = sys.argv[1:7]; ROCKWARDS = sys.argv[8] == 'rock'; CAM, TO = (np.array([float(x) for x in q.split(',')]) for q in (sys.argv[7], '0,0,1' if ROCKWARDS else sys.argv[8])); LENS = float(sys.argv[9]); os.makedirs(OUT, exist_ok=True); EXP = float(os.environ.get('EXP', '1')); rock = {}; lump = {}; fr = -1; base = None
F = open(SIM)
for l in F:
    t = l.split()
    if t[0] == 'frame': fr = int(t[1])
    elif t[0] == 'rock': rock[fr] = [float(x) for x in t[1:]]
    elif t[0] == 'lump': lump.setdefault(int(t[1]), {})[fr] = [float(x) for x in t[2:]]
    elif t[0] == 'land' and base is None: base = [F.readline().split() for _ in range(int(t[4]))]; X0, Y0, ST = map(float, t[1:4])
STRUCK = next(f for f in rock if rock[f][10] >= 0); HIT = np.array(rock[STRUCK][:3]); HIT[2] = float(base[round((HIT[1] - Y0) / ST)][round((HIT[0] - X0) / ST)]); REACH = 11.6
SUN = (.55, -.45, .62); SUNL = (1.5, 1.35, 1.18); SKY = (.34, .42, .54); DIRT = (.20, .145, .10); WIND = (1.4, .4)
plates = sorted(int(f[:4]) for f in os.listdir(WK + '/plates')); span = [int(x) for x in sys.argv[10].split(',')] if len(sys.argv) > 10 else [plates[0], plates[-1]]; seen = None


def plate(n):
    global seen
    k = max(p for p in plates if p <= n)
    if not seen or seen[0] != k:
        ch = {n_: c.pixels for p in OpenEXR.File(f'{WK}/plates/{k:04d}.exr').parts for n_, c in p.channels.items()}; c = next(v for q, v in ch.items() if q.endswith('Combined'))[..., :3].astype('f4'); z = next(v for q, v in ch.items() if q.endswith('Z')); z = np.minimum(z if z.ndim == 2 else z[..., 0], 6000).astype('f4'); z = median_filter(z, 3); h, w = z.shape; kx = 18 / LENS
        z = z * np.sqrt(1 + (((np.arange(w) + .5) / w * 2 - 1) * kx)[None] ** 2 + ((1 - (np.arange(h) + .5) / h * 2) * kx * h / w)[:, None] ** 2).astype('f4'); seen = (k, c, z)
    return seen[1].copy(), seen[2]


def over(c, name, h, w, much=1.): a = np.fromfile(name, 'f4').reshape(h, w, 4) * much; return c * (1 - a[..., 3:]) + a[..., :3]


for n in range(span[0], span[1] + 1):
    c, z = plate(n); h, w = z.shape; k = rock.get(n); T = (n - STRUCK) / 30; t = f'{OUT}/t'
    J = T - np.linalg.norm(CAM - HIT) / 150; shake = 1.2 * np.clip(1 - np.linalg.norm(CAM - HIT) / 240, 0, 1) * (.30 * np.exp(-J * 3.4) + .13 * np.exp(-J * 1.3)) * np.array([np.sin(J * 61) + .5 * np.sin(J * 23), 0, np.sin(J * 77 + 1) + .6 * np.sin(J * 29)]) if J > 0 else np.zeros(3); to = TO + shake * 0
    if k is None and T > 0: k = rock[max(rock)]
    if ROCKWARDS: q = np.array(k[:3]); to = q - np.array(k[3:6]) * .07 * np.linalg.norm(q - CAM)  # as film.py aims
    if k:
        way = np.array(k[3:6]); z.tofile(t + '.z'); at = k[:3] if T < 0 else rock[STRUCK][:3]; fire = 3. * np.exp(-max(T, 0) / .35) if T >= 0 else 0
        open(t + '.txt', 'w').write(' '.join(map(str, [w, h, *CAM, *to, LENS, *SUN, *SUNL, *SKY, *DIRT, *WIND, *at, *way, k[6], rock[max(f for f in rock if rock[f][10] < 0)][7], k[6] * min(n + 1, STRUCK) / 30, max(T, 0), np.clip((45 - T) / 12, 0, 1), .37, 3.2, 4.4 if 0 < T < 4 else 0, np.hypot(*way[:2]), max(T, 0), fire, fire * .38, fire * .09, 2 if 0 < T < 4 or ROCKWARDS else 1, REACH, max(T, 0)])))
        fly = []; puff = []
        for p in lump.values():
            f0 = min(p)
            if n in p and n - 1 in p and not p[n][4]:
                d = (np.array(p[n][:3]) - p[n - 1][:3]) * 30; q = np.linalg.norm(d); air = next((j for j in range(1, 24) if n - j not in p or p[n - j][4]), 24)
                if q > 1: fly.append((np.linalg.norm(np.array(p[n][:3]) - CAM), [*p[n][:3], *d / q, q, p[n][3], q * min(air, 7) / 30]))
            for j in range(max(f0, n - 100), n):  # what it left in the air stays there, widens and rises
                if j in p and j - 1 in p and not p[j][4]:
                    g = (n - j) / 30; s = p[j][3]; o = .42 * min(1, g / .08) * (1 - g / 3.34) ** 1.3; puff.append((np.linalg.norm(np.array(p[j][:3]) - CAM), [p[j][0] + WIND[0] * g, p[j][1] + WIND[1] * g, p[j][2] + .6 * g, .06 + .4 * s + (.3 + 1.7 * s) * (g / 3.34) ** .5, o, .10 + .10 * g / 3.34, (j * 17 % 101) / 101]))
        open(t + '.l', 'w').write('\n'.join(' '.join(map(str, q)) for _, q in sorted(fly, key=lambda x: -x[0])))
        open(t + '.p', 'w').write('\n'.join(' '.join(map(str, q)) for _, q in sorted(puff, key=lambda x: -x[0])))
        subprocess.run([LOOK, t + '.txt', t + '.z', t + '.o', t + '.e', t + '.l', t + '.p'], check=True); c = over(c, t + '.o', h, w)
        if 'KEEP' in os.environ and n % 10 == 0: np.save(f'{OUT}/{n:04d}.npy', np.fromfile(t + '.o', 'f4').reshape(h, w, 4)[..., 3])  # how thick the smoke is, for follow.py
        liv = f'{LIV}/{1000 + n - STRUCK}.liv'
        if T >= 0 and os.path.exists(liv):
            low = [HIT[0], HIT[1], HIT[2]]; sooty = np.interp(T, [0, .12, .45, 1.2], [0, .12, .6, 1.]); e = CAM - low; q = to - low
            open(t + '.txt', 'w').write(' '.join(map(str, [w, h, *e, *q, LENS, sooty, 3.2, *SUN, *SUNL, *SKY, REACH, *WIND]))); subprocess.run([GAS, t + '.txt', liv, t + '.o', t + '.z'], check=True); c = over(c, t + '.o', h, w, 1 - (lambda u: u * u * (3 - 2 * u))(np.clip((T - 3.4) / 2.6, 0, 1)))  # as SpellGasSubsystem.cpp fades it: MeteorPall takes over
        if T > 0: c = over(c, t + '.e', h, w)
    c = np.clip(c * EXP, 0, None); sm = Image.fromarray((np.clip(np.minimum(c, 12) - .9, 0, None) / 12 * 255).astype('u1')).resize((w // 4, h // 4), Image.BOX)  # the camera's own bloom
    c += sum(np.asarray(sm.filter(ImageFilter.GaussianBlur(q * w / 1280 / 4)).resize((w, h), Image.BILINEAR)).astype('f4') / 255 * 12 * g for q, g in ((4, .10), (16, .07), (60, .045)))
    if T > 0: d = shake * w * .055; e, q = int(d[2]), int(d[0]); c = np.pad(c, ((48, 48), (48, 48), (0, 0)), 'reflect')[48 - e:48 - e + h, 48 - q:48 - q + w]
    c = c * (2.51 * c + .03) / (c * (2.43 * c + .59) + .14); Image.fromarray((np.clip(c, 0, 1) ** (1 / 2.2) * 255 + .5).astype('u1')).save(f'{OUT}/{n:04d}.jpg', quality=94)
for e in ('.z', '.txt', '.o', '.e', '.l', '.p'):
    if os.path.exists(f'{OUT}/t{e}'): os.remove(f'{OUT}/t{e}')
