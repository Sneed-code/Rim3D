"""Skin and lip tones by measure: renders the bare head small, compares patch by patch with the picture, writes tones.json.
    python3 tones.py 0 1 2 ...   (after person.py; the next person.py run uses the new tones)"""
import json, subprocess
from fit import *
PATCH = dict(skin=[50, 280, 101, 330, 151, 108, 337, 4, 199, 172, 397, 118, 347], lip=[17, 84, 314, 0])
lin = lambda c: np.where(c <= .04045, c / 12.92, ((c + .055) / 1.055) ** 2.4); back = lambda c: np.where(c <= .0031308, c * 12.92, 1.055 * np.clip(c, 0, None) ** (1 / 2.4) - .055)
if __name__ == '__main__':
    import person as PR; J = os.path.dirname(os.path.abspath(__file__)) + '/tones.json'; D = json.load(open(J)) if os.path.exists(J) else {}
    ids = [int(a) for a in sys.argv[1:] if a.isdigit()]; 'norender' in sys.argv or subprocess.run([sys.executable, os.path.dirname(J) + '/beside.py', *map(str, ids), 'nohair', 's=6', 'k=.5', 'small'])
    for n in ids:
        if not os.path.exists(f'{T}lm_{n}.npy'): print(n, 'has no marks yet: run person.py'); continue
        ref = lin(cv2.imread(f'{T}ref{n}.png')[..., ::-1] / 255.); im = cv2.resize(cv2.imread(f'{T}b{n}_front.png', -1), (813, 1086)); own = lin(im[..., 2::-1] / 255.); lm = np.load(f'{T}lm_{n}.npy'); mk = np.load(f'{T}marks_{n}.npy'); pc = Pic(n); X = int(n % 8 * 2172 / 8); out = {}
        cx = (pc.x(X) + pc.x(X + 271)) / 2; cz = (pc.z(0) + pc.z(362)) / 2
        for key, ids_ in PATCH.items():
            R = []
            for j in ids_:
                a = np.array([(mk[j, 0] - X) * 3, mk[j, 1] * 3]).astype(int); b = np.array([406.5 + (lm[j, 0] - cx) * 3 / pc.s, 543 - (lm[j, 2] - cz) * 3 / pc.s]).astype(int); r = 4 if key == 'lip' else 11; med = lambda I, c: np.median(I[c[1] - r:c[1] + r, c[0] - r:c[0] + r].reshape(-1, 3), 0); R.append(med(ref, a) / np.maximum(med(own, b), 1e-3))
            k = np.clip(np.median(R, 0), .35, 2.2); old = np.array(PR.LOOK[n][key]); out[key] = [round(float(v), 3) for v in back(np.clip(lin(old) * k ** .9, .002, .9))]; print(n, key, 'times', np.round(k, 2), old, '->', out[key])
        D[str(n)] = {**D.get(str(n), {}), **out}
    json.dump(D, open(J, 'w'), indent=0)
