"""Whole figures beside sneed's pictures: front, side, back.   python3 whole.py 0 4 [s=16]  -> whole.png"""
import sys, json, subprocess
from fit import *
import figure as FG
H = 1100
def go(n, s):
    st = FG.Stand(n); top = 1.24 * 0 + (st.eye - st.foot); k = H * .86 / top; V = []
    z = st.foot + (H * .5 - H * .012) / k
    for v in ('front', 'side', 'back'): V.append(dict(dir=v, px_m=k, centre=[0 if v != 'side' else .06, z], size=[620, H], out=f'{T}w{n}_{v}.png'))
    json.dump(dict(data=f'{T}scene_{n}.npz', hair=f'{T}hair_{n}.npz', tex=f'/tmp/tf_{n}', samples=s, views=V), open(f'{T}jobw{n}.json', 'w')); r = subprocess.run(['blender', '-b', '-P', os.path.dirname(os.path.abspath(__file__)) + '/shot.py', '--', f'{T}jobw{n}.json'], capture_output=True, text=True)
    if 'RENDERDONE' not in r.stdout: print(r.stderr[-1500:]); sys.exit(1)
    out = []; fr, sd = cv2.imread(T + 'front.png'), cv2.imread(T + 'side.png'); (cf, gf, hf), (hx, gs, hs, bx) = st.k['sf'], st.k['ss']; side = hx - 60
    for v, im, cx, g, h in (('front', fr, cf, gf, hf), ('side', sd, side + 0, gs, hs), ('back', sd, bx, gs, hs)):
        a = H * .86 / h; M = np.array([[a, 0, 310 - cx * a], [0, a, H * (1 - .012) - g * a]]); out.append(cv2.warpAffine(im, M, (620, H), flags=cv2.INTER_CUBIC, borderValue=(254, 254, 254))); i = cv2.imread(f'{T}w{n}_{v}.png', -1).astype(float); al = i[..., 3:] / 255; out.append(np.clip(i[..., :3] * 1 + 252 * (1 - al), 0, 255).astype('u1'))
    return np.hstack(out)
if __name__ == '__main__':
    s = next((int(a[2:]) for a in sys.argv if a.startswith('s=')), 16); ns = [int(a) for a in sys.argv[1:] if a.isdigit()]; cv2.imwrite(T + 'whole.png', np.vstack([go(n, s) for n in ns]))
