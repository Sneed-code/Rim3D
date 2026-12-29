"clay pictures of fitted heads beside the picture: python3 look.py 0 4"
from fit import *
from fit import _g
def look(ns, tag='', load=lambda n: np.load(f'{T}face_{n}.npy')):
    js, out = [], []
    for n in ns:
        P = load(n); pc = Pic(n); lm = np.load(f'{T}marks_{n}.npy'); r0 = (lm[33, 1] + lm[152, 1]) / 2 - 12; half = 95; k = 7
        x0 = pc.mid; sr = float(np.interp(r0, pc.rf, pc.rs)); sc = SIDE[n]['at']['eye_out']; cs = _g(n, *sc)[0] + 32
        for v, c, s in (('front', (0., float(pc.z(r0))), k / pc.s), ('side', (float(pc.y(cs)), float(pc.zs(sr))), k / pc.ss), (-40, (.02, float(pc.z(r0))), k / pc.s)):
            j, png = seen(P, f'{tag}{n}{v}', v, s, (half * 2 * k, half * 2 * k), c); d = json.load(open(j)); d['clay'] = 1; d['view'] = {'front': 0, 'side': -90}.get(v, v)
            if v == 'side': d['centre'] = (-c[0], c[1])
            if v == -40: d['mid'] = -.07
            json.dump(d, open(j, 'w')); js.append(j); out.append((n, v, png))
        A = Image.open(T + 'heads.png').convert('RGB').resize((2172 * 1, 724)); f = A.crop((int(x0 - half), int(r0 - half), int(x0 + half), int(r0 + half))).resize((half * 2 * k,) * 2, 3); g = A.crop((int(cs - half), int(sr - half), int(cs + half), int(sr + half))).resize((half * 2 * k,) * 2, 3); f.save(f'/tmp/rf{n}.png'); g.save(f'/tmp/rs{n}.png')
    blender(js); w = half * 2 * k; O = Image.new('RGB', (w * 5, w * len(ns)))
    for a, n in enumerate(ns):
        P_ = [Image.open(p).convert('RGBA') for m, v, p in out if m == n]; P_ = [Image.alpha_composite(Image.new('RGBA', q.size, (255,) * 4), q).convert('RGB') for q in P_]
        for b, q in enumerate((Image.open(f'/tmp/rf{n}.png'), P_[0], Image.open(f'/tmp/rs{n}.png'), P_[1], P_[2])): O.paste(q, (b * w, a * w))
    O = O.resize((2400, 480 * len(ns)), 3) if len(ns) > 1 else O.resize((2400, 480), 3); O.save(T + f'look{tag}.png')
if __name__ == '__main__': look([int(a) for a in sys.argv[1:]])
