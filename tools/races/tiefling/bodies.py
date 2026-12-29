"""The two bodies, drawn to the outlines of sneed's front, side and back pictures by the orcs' solver (tools/races/orc/solve.py).
    python3 bodies.py m | f   -> body_<sex>.npy (standing as MakeHuman stands), bodies_<sex>.png to look at"""
import sys, os
SEX = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] in 'mf' else 'm'; os.environ['SEX'] = SEX
from fit import *
import ref
W, B0 = L.W[:S], L.base(SEX); foot = B0[:S, 2].min(); MEN = SEX == 'm'
eye = np.mean([B0[e][:, 2].mean() for e in EYE]); px = dict(m=((121, 1236), (96, 874)), f=((168, 1236), (125, 874)))[SEX]
ref.SEX = SEX; ref.Z0 = foot; ref.SF = (px[0][1] - px[0][0]) / (eye - foot); ref.SS = (px[1][1] - px[1][0]) / (eye - foot); ref.GF, ref.GS = px[0][1], px[1][1]; ref.CF = 405. if MEN else 862.; ref.BX = 652. if MEN else 1498.
heel = B0[:S][(B0[:S, 2] < foot + .04)][:, 1].max(); ref.YH = heel; ref.HEEL = 298. if MEN else 1112.
ref.REF = dict(front=(T + 'front.png', (90, 0, 640, 1254) if MEN else (640, 0, 1150, 1254)), side=(T + 'side.png', (150, 0, 470, 887) if MEN else (980, 0, 1295, 887)), back=(T + 'side.png', (480, 0, 840, 887) if MEN else (1330, 0, 1680, 887)))
POSE = dict(up=(.069, -.017, -.264), low=(.022, -.115, -.24), hand=(-.01, -.05, -1.)) if MEN else dict(up=(.058, -.012, -.25), low=(.050, -.095, -.24), hand=(.0, -.05, -1.))
idx = lambda f: [i for i, b in enumerate(L.BN) if f(b)]
wh = W[:, idx(lambda b: b == 'head')].sum(1); hand = W[:, idx(lambda b: b.startswith('hand') or any(k in b for k in ('index', 'middle', 'ring', 'pinky', 'thumb')))].sum(1); arm = W[:, idx(lambda b: b.startswith(('upperarm', 'lowerarm')))].sum(1) + hand; neck = W[:, idx(lambda b: b.startswith('neck'))].sum(1); left = Q.p0[:, 0] > 0; ft = W[:, idx(lambda b: b.startswith(('foot', 'ball', 'toe')))].sum(1)
fa = lambda m: F[m[F].all(1)]
# the near arm in the side picture: front edge, back edge
ARM = [([(232, 215), (230, 250), (237, 290), (240, 320), (232, 350), (222, 385), (210, 425), (200, 452), (190, 470)], 1), ([(305, 235), (307, 270), (303, 305), (292, 335), (287, 355), (275, 385), (255, 415), (240, 440), (229, 458)], -1)] if MEN else [([(1068, 215), (1066, 250), (1070, 290), (1072, 325), (1066, 355), (1058, 390), (1046, 430), (1038, 465)], 1), ([(1131, 235), (1133, 265), (1126, 300), (1114, 335), (1107, 360), (1098, 395), (1082, 425), (1068, 450), (1061, 470)], -1)]


def mask(view):
    a, b, c, d = ref.REF[view][1]; im = cv2.imread(ref.REF[view][0]); m = (im.min(2) < 215).astype('u1'); m[:, :a] = 0; m[:, c:] = 0; m = cv2.morphologyEx(m, cv2.MORPH_OPEN, np.ones((3, 3), 'u1')); n, lab, st, _ = cv2.connectedComponentsWithStats(m); return (lab == 1 + st[1:, 4].argmax()).astype('u1')
def keep(view, p):
    "outline that is the body's own: no tail, no hair, no head"
    x, y = p.T
    if view == 'front': return (y > 205) & ~((x < 290) & (y > 610) & (y < 890)) if MEN else (y > 245) & ~((x > 978) & (y > 690) & (y < 915) & (x > 985)) & ~((x < 832) & (y < 490) & (x > 762))
    if view == 'side': return (y > 160) & ~((x > 316) & (y > 395) & (y < 660)) if MEN else (y > 182) & ~((x > 1136) & (y > 400) & (y < 660)) & ~((x > 1118) & (y < 385))
    return (y > 145) & ~((x > 738) & (y > 540) & (y < 668)) if MEN else (y > 175) & ~((x > 1584) & (y > 545) & (y < 668))
def stage(P, n, far, lap):
    q, A = L.pose(P, ref.turns(P, POSE)); q = q[:S]; nr = Q.normals(q); rows = []; use = (wh < .5) & (hand < .25)
    for v in ('front', 'back', 'side'):
        m = mask(v); rP, rN = Q.contour(m); k = keep(v, rP); vs = use if v != 'side' else use & (arm < .3); rows += Q.match(q, nr, v, np.where(vs)[0], fa((wh < .9) & ((arm < .5) | (v != 'side'))), rP[k], rN[k], m.shape, far)
    if n > 0: rP, rN = Q.lines(ARM); rows += Q.match(q, nr, 'side', np.where((arm > .5) & left & (hand < .6) & use)[0], fa((arm > .3) & left & (hand < .5)), rP, rN, m.shape, far)
    D = Q.sym(Q.solve(rows, lap=lap, lock=np.clip((wh - .6) / .3, 0, 1) + (ft > .8) * .3)); print(n, len(rows), 'gap cm', round(np.abs([r[2] for r in rows]).mean() * 100, 2), 'most', round(np.linalg.norm(D, axis=1).max() * 100, 1), flush=True); P = P.copy(); P[:S] += np.einsum('vji,vj->vi', A[:S], D); return P
def start():
    a = lambda n: L.asset('mh_builds', SEX + '_' + n); sh = L.MR.shapes(L.H, 'orc', SEX); g = a('muscle_torso') + a('muscle_arms') + a('muscle_legs')
    return B0 + (L.muscular('m') * 1. + .25 * a('massive') + 1.15 * g + .3 * a('bigboned') + .35 * sh['hands'] if MEN else L.muscular('f') * .75 + .75 * g)
def sheet(P, out):
    q, _ = L.pose(P, ref.turns(P, POSE)); ref.sheet(q, out, h=887)
if __name__ == '__main__':
    P = start()
    for n, (far, lap) in enumerate([(.09, 40), (.07, 25), (.05, 14), (.04, 8), (.03, 5), (.025, 3.5)]): P = stage(P, n, far, lap)
    h = cKDTree(B0[:S]).query(B0[S:])[1]; w = 1 - np.clip((wh - .15) / .75, 0, 1); w = w * w * (3 - 2 * w); d = (P[:S] - B0[:S]) * w[:, None]; Z = B0.copy(); Z[:S] += d; Z[S:] += d[h]; np.save(f'{T}body_{SEX}.npy', Z); sheet(Z, f'{T}bodies_{SEX}.png')
