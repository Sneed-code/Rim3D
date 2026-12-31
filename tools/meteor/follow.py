"""Follows the smoke of a meteor from picture to picture in comp.py's finished frames (KEEP=1 leaves how thick it is in NNNN.npy, every tenth frame):
  python3 follow.py <folder> cam to lens first,last,gap
Squares along (the ones at least a second old) the smoke are found again `gap` frames later, a shift of the picture that fits best; prints how far they went, metres a second as seen from there."""
import sys, os, numpy as np
D = sys.argv[1]; CAM, TO = (np.array([float(x) for x in q.split(',')]) for q in sys.argv[2:4]); LENS = float(sys.argv[4]); A, B, GAP = (int(x) for x in sys.argv[5].split(',')); HIT = np.array([64.506, 64.491, 0]); GO = np.array([.29845, -.43788, -.84805])
F = (TO - CAM) / np.linalg.norm(TO - CAM); R = np.cross(F, [0, 0, 1]); R /= np.linalg.norm(R); U = np.cross(R, F); N = 48; w = np.hanning(N)[:, None] * np.hanning(N)[None]


def see(p, h, wd): q = p - CAM; z = q @ F; k = 18 / LENS; return (q @ R / z / k * .5 + .5) * wd, (.5 - q @ U / z / k * wd / h * .5) * h, 2 * z * k / wd


down, up, along, seen = [], [], [], 0
for n in range(A, B + 1, 10):
    if not (os.path.exists(f'{D}/{n:04d}.npy') and os.path.exists(f'{D}/{n + GAP:04d}.npy')): continue
    a, b = np.load(f'{D}/{n:04d}.npy'), np.load(f'{D}/{n + GAP:04d}.npy'); h, wd = a.shape; tip = max(0, (209 - n) / 30 * 314)
    for back in np.arange(tip + max(4, 314 * (1 - max(0, (n - 209) / 30))), 2100, max(3, np.linalg.norm(CAM - HIT) / 30)):
        x, y, m = see(HIT - GO * back, h, wd); x, y = int(x), int(y)
        if not (N < x < wd - N and N < y < h - N): continue
        p, q = (i[y - N // 2:y + N // 2, x - N // 2:x + N // 2] for i in (a, b))
        if p.std() < .03 or q.std() < .03: continue
        c = np.fft.ifft2(np.conj(np.fft.fft2((p - p.mean()) * w)) * np.fft.fft2((q - q.mean()) * w)).real; j, i = np.unravel_index(c.argmax(), c.shape)
        sub = lambda l, o, r: .5 * (l - r) / (l - 2 * o + r + 1e-12); j += sub(c[j - 1, i], c[j, i], c[(j + 1) % N, i]); i += sub(c[int(round(j)) % N, i - 1], c.max(), c[int(round(j)) % N, (i + 1) % N])
        if c.max() < .35 * np.sqrt((((p - p.mean()) * w) ** 2).sum() * (((q - q.mean()) * w) ** 2).sum()): continue
        dx, dy = (i + N / 2) % N - N / 2, (j + N / 2) % N - N / 2; v = np.array([dx, -dy]) * m / (GAP / 30); x2, y2, _ = see(HIT - GO * (back - 5), h, wd); g = np.array([x2 - x, y - y2]); g /= np.linalg.norm(g) + 1e-9; up.append(v[1]); along.append(v @ g)
up, along = np.array(up), np.array(along)
print(f'{len(up)} squares followed: up at {np.median(up):.2f} m/s in the middle ({np.percentile(up, 2):.2f} to {np.percentile(up, 98):.2f}), {100 * (up < -.3).mean():.1f}% went down; along the way it flew {np.median(along):.2f} m/s')
