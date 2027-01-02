"""The tieflings' horns, bone spurs and fangs, measured where person.py grew them, as numbers the game's own rule takes (tools/races/tiefling_parts.json, read by
tools/races/parts.py): every horn's line in millimetres from the bit of forehead it grows from and how thick it is along it; every spur's foot, way, height and width.
After export.py:  SEX=m python3 partsfit.py; SEX=f python3 partsfit.py"""
import json, os, sys, numpy as np
SEX = os.environ['SEX']
import person as PS, fiend as FD
from fit import *
T_ = T; os.chdir(T_ + 'seat')
import kinds as K, carry as C; K.USUAL.update(dict(m=dict(weight=0., muscle=.5, frame=0.), f=dict(weight=0., muscle=.2, frame=0.)))
import seat
z = np.load(f'{T_}seated_{SEX}.npz'); B = z['B']; FILE = L.R + 'tools/races/tiefling_parts.json'; out = json.load(open(FILE)) if os.path.exists(FILE) else {}
got = []
spur0 = FD.spur
for i, n in enumerate(map(int, z['ids'])):
    q, s = z['fit'][i], z['P'][i]; w = ((B[:S, 2] > B[IDS['e_root'], 2]) & (abs(B[:S, 0]) < .2)).astype(float); R, k, sh = seat.sim(q[:S], s[:S], w); to = lambda p: p @ (k * R).T + sh
    P = PS.ears(np.load(f'{T_}face_{n}.npy'), n); hs = [PS.Horn(n, j) for j in range(len(PS.HORNS[n]))]; P = PS.carved(P, n)
    for hn in hs: n > 7 and hn.seat(P); P = PS.raised(P, hn)
    one = dict(head=n, horns=[], spurs=[], fangs=0)
    for j, hn in enumerate(hs):
        a = max(hn.t0 - .014 / hn.len, 0); t = a + (1 - a) * np.linspace(0, 1, 14); one['horns'].append(dict(sides=list(hn.sides), line=to(hn.cs(t)), exit=to(hn.cs([hn.t0]))[0], r=np.asarray(hn.r(t)) * k, rings=int(hn.h['rings']), twist=float(hn.h.get('twist', 0)), stump=int(bool(hn.h.get('stump')))))
    fk = PS.LOOK[n].get('fiend', {}); lm = PS.landmarks(np.load(f'{T_}bare_{n}.npy'), n)
    if fk.get('bumps'):
        FD.spur = lambda p, nn, way, h, r, seed, skin, lean=.6, foot=.9, axis=None, **kw: (one['spurs'].append(dict(at=to(p[None])[0], n=R @ np.asarray(nn if axis is None else axis, float), way=R @ np.asarray(way, float), h=h * k, r=r * k, lean=lean, foot=foot)), spur0(p, nn, way, h, r, seed, skin, lean=lean, foot=foot, axis=axis, **kw))[1]
        FD.spurs(np.load(f'{T_}bare_{n}.npy'), n, lm, hs, 1., PS.LOOK[n]['skin'], fk['bumps']); FD.spur = spur0
    if fk.get('fangs'): one['fangs'] = 1
    one['lm'] = {str(j): to(lm[[j]])[0] for j in (61, 291, 81, 311, 78, 308, 13)}; got.append(one)
# every pair grows from one bit of skin on all eight heads: the nearest to the middle of where they leave it
slots = {}
for o in got:
    o['horns'].sort(key=lambda h: -h['exit'][2] if len(o['horns']) == 2 and not any(x['stump'] for x in o['horns']) else 0)
pair = lambda o: [h for h in o['horns'] if h['stump'] or len(h['sides']) == 1] or o['horns'][:1]
lowr = lambda o: [] if any(len(h['sides']) == 1 for h in o['horns']) else o['horns'][1:2]
mid = np.mean([h['exit'] - z['face%d' % i][np.linalg.norm(z['P'][i][:S] - h['exit'], axis=1).argmin()] for i, o in enumerate(got) for h in pair(o)], 0)
basis = B + z['use'] + z['all_']; ra = int(np.linalg.norm(basis[:S] - mid, axis=1).argmin())
four = [h['exit'] - z['face%d' % i][np.linalg.norm(z['P'][i][:S] - h['exit'], axis=1).argmin()] for i, o in enumerate(got) for h in lowr(o)]; rb = int(np.linalg.norm(basis[:S] - (np.mean(four, 0) if four else mid), axis=1).argmin())
root = dict(pair=[ra, int(MIRA[ra])], low=[rb, int(MIRA[rb])]); ml = lambda v: [[round(float(x) * 1000, 2) for x in p] for p in np.atleast_2d(v)]; res = []
for i, o in enumerate(got):
    s = z['P'][i]; f = []; r_ = dict(head=o['head'], pair=[], low=[], spurs=[], fangs=o['fangs'])
    for key, hs, ro in (('pair', pair(o), root['pair']), ('low', lowr(o), root['low'])):
        for h in hs:
            r_[key].append(dict(sides=h['sides'], line=ml(h['line'] - s[ro[0]]), r=[round(float(x) * 1000, 2) for x in h['r']], rings=h['rings'], **({'twist': h['twist']} if h['twist'] else {}), **({'stump': 1} if h['stump'] else {})))
    for sp in o['spurs']:
        j = int(np.linalg.norm(s[:S] - sp['at'], axis=1).argmin()); r_['spurs'].append([j, *ml(sp['at'] - s[j])[0], *[round(float(x), 3) for x in np.r_[sp['n'] / np.linalg.norm(sp['n']), sp['way'] / np.linalg.norm(sp['way'])]], round(sp['h'] * 1000, 2), round(sp['r'] * 1000, 2), sp['lean'], sp['foot']])
    if o['fangs']:
        lm = o['lm']; hw = abs(lm['291'][0] - lm['61'][0]) / 2; mx = (lm['291'][0] + lm['61'][0]) / 2; fg = []
        for sg, j in ((1, '311'), (-1, '81')):
            x = mx + sg * hw * .50; ps = np.array([lm[a] for a in ('78', '81', '13', '311', '308')]); ps = ps[np.argsort(ps[:, 0])]; c = np.array([x, np.interp(x, ps[:, 0], ps[:, 1]), lm[j][2]]); v = int(np.linalg.norm(s[:S] - c - [0, 0, .003], axis=1).argmin()); fg.append([v, *ml(c - s[v])[0], 6.2 if SEX == 'm' else 5.8])
        r_['fangs'] = fg
    else: r_['fangs'] = []
    res.append(r_)
out[SEX] = dict(root=root, faces=res)
txt = json.dumps(out); open(FILE, 'w').write(txt.replace('{"head"', '\n{"head"').replace('{"sides"', '\n {"sides"') + '\n'); print(SEX, root, [(r['head'], len(r['pair']), len(r['low']), len(r['spurs']), len(r['fangs'])) for r in res], os.path.getsize(FILE) // 1024, 'KB')
