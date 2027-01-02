"""The sixteen fitted tieflings as the shapes the game wears: assets/mh_races/<sex>_imp_<part>.target.gz ("fitted" in mh_races.py), eight faces a sex: 0 to 3 the
human-like heads, 4 to 7 the fiendish ones. The method is the orcs' (orc/export.py, orc/seat.py): each head on the one body, laid on the game's own bones, less the
plain body and the build every tiefling has (RaceArt.h). The whole body goes out as it is (muscle.py whole_<sex>.npy); no face moves anything below the neck.
    SEX=m python3 export.py        also writes /home/user/tf/seated_<sex>.npz, which partsfit.py and the checks read"""
import glob, gzip, os, sys, numpy as np
SEX = os.environ['SEX']
from fit import *
import kinds as K
USUAL = dict(m=dict(weight=0., muscle=.5, frame=0.), f=dict(weight=0., muscle=.2, frame=0.))      # RaceArt.h's row
K.USUAL.update(USUAL)
os.makedirs(T + 'seat', exist_ok=True); os.chdir(T + 'seat')      # the orcs' scripts read what lies beside them
for a, b in (('ext', L.O + 'ext'), ('ids.json', L.R + 'tools/races/orc/ids.json')): os.path.exists(a) or os.symlink(b, a)
import carry as C, mh_builds, head as HD_, head_only
OUT = L.R + 'assets/mh_races/'; IDS16 = dict(m=[0, 1, 2, 3, 8, 9, 10, 11], f=[4, 5, 6, 7, 12, 13, 14, 15])[SEX]
B = L.base(SEX); whole = np.load(f'{T}whole_{SEX}.npy')
FIT = [C.carry(np.load(f'{T}bare_{n}.npy') + (whole - B), B) for n in IDS16]
import express as E
np.save('orc1.npy' if SEX == 'm' else 'bodyf.npy', C.carry(whole, B)); import seat      # seat.py lays what it finds under these names
P = [seat.seat(p) for p in FIT]; use = K.build(SEX, **USUAL[SEX]); D = [p - B - use for p in P]
for b, v in L.H.joint_verts.items():
    if b in seat.G:
        g = seat.grp(b); sg = 1 if b.endswith('_l') else -1
        for d in D: d[v] = seat.G[b] - seat.a[b] - [sg * (seat.ARM if g in ('arm', 'hand') else seat.LEG if g in ('leg', 'foot') else 0), 0, 0]
mean = sum(D[:4]) / 4      # what everyone has: the middle of the four human-like heads, so that nobody is half fiendish when no face is worn
eye = B[np.r_[C.ids('helper-l-eye'), C.ids('helper-r-eye')]].mean(0); ONLY = head_only.share(B, eye)[:, None]
def spread(w): o = np.zeros(L.NV); o[:S] = w; o[S:] = w[C.KT(B[:S]).query(B[S:])[1]]; return o
J = L.joints(B); st = lambda a, b, x: (lambda t: t * t * (3 - 2 * t))(np.clip((x - a) / (b - a), 0, 1))
fade = st(J['neck_01'][2], J['head'][2], B[:, 2]); fade = np.where(abs(B[:, 0]) > .16, 0, fade)
EARS_ = HD_.EARS; ear = spread(np.clip(L.H.smooth(EARS_.astype(float)[:, None], 2)[:, 0], 0, 1) * EARS_); root = np.zeros((L.NV, 3))
for sg in (1, -1):
    e = EARS_ & (B[:S, 0] * sg > 0); ring = np.unique(L.H.edges[(e[L.H.edges[:, 0]]) & ~e[L.H.edges[:, 1]], 1]); root += np.where((B[:, 0] * sg > 0)[:, None], mean[ring].mean(0), 0)
ears = (mean - root) * (ear * fade)[:, None]; headd = mean * fade[:, None] - ears; body = mean * (1 - fade)[:, None]
def limb(w, joint):
    o = np.zeros((L.NV, 3))
    for sg, sd in ((1, '_l'), (-1, '_r')): m = body[L.H.joint_verts[joint + sd]].mean(0); o += ((body - m) * (w * (B[:, 0] * sg > 0))[:, None])
    return o
HANDS, FEET = ('hand', 'thumb', 'index', 'middle', 'ring', 'pinky'), ('foot', 'ball')
wt = lambda names: (lambda w: np.r_[w[:S], spread(w[:S])[S:]])(L.W[:, [i for i, b in enumerate(L.BN) if b.startswith(names)]].sum(1))
hw, fw = wt(HANDS), wt(FEET)
for sd in ('_l', '_r'):
    for b, v in L.H.joint_verts.items():
        if b.endswith(sd) and b.startswith(HANDS): hw[v] = 1
        if b.endswith(sd) and b.startswith(FEET): fw[v] = 1
hands, feet = limb(hw, 'hand'), limb(fw, 'foot'); body = body - hands - feet
parts = dict(head=headd, body=body, hands=hands, feet=feet, ears=ears); parts.update({f'face{i}': (d - mean) * ONLY for i, d in enumerate(D)})
for i, p in enumerate(P): b = np.zeros((L.NV, 3)); b[:S] = E.shut(p); parts[f'blink{i}'] = b
WH = ('head', 'body', 'hands', 'feet', 'ears'); all_ = sum(parts[k] for k in WH); off = [np.abs(all_ + parts[f'face{i}'] - d)[:S].max(1) for i, d in enumerate(D)]
print('off by at most mm', [round(o.max() * 1000, 2) for o in off], 'of them on the head', [round(o[B[:S, 2] > J['head'][2]].max() * 1000, 2) for o in off]); print('REACH', seat.REACH, 'ARM', seat.ARM)
for f in glob.glob(OUT + f'{SEX}_imp_*.target.gz'): os.remove(f)
for n, d in parts.items():
    u = mh_builds.units(d); at = np.nonzero(np.abs(u).max(1) > (2e-3 if n[:5] != 'blink' else 5e-4))[0]
    with gzip.GzipFile(OUT + f'{SEX}_imp_{n}.target.gz', 'wb', mtime=0) as f: f.write(('# Rim3D race shape, tools/races/tiefling/export.py\n' + ''.join('%d %.4g %.4g %.4g\n' % (i, *u[i]) for i in at)).encode())
    print(n, len(at), 'up to cm', round(np.linalg.norm(d, axis=1).max() * 100, 1), os.path.getsize(OUT + f'{SEX}_imp_{n}.target.gz') // 1024, 'KB')
np.savez(f'{T}seated_{SEX}.npz', ids=IDS16, fit=np.array(FIT), P=np.array(P), B=B, use=use, all_=all_, **{f'face{i}': parts[f'face{i}'] for i in range(8)})
