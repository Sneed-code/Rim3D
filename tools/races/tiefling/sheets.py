"""The two sheets for sneed: heads and whole bodies beside the pictures.   python3 sheets.py <out folder> <round>   (after beside.py 0 4 and whole.py 0 4)"""
import sys, cv2, numpy as np
T, out, n = '/home/user/tf/', sys.argv[1], sys.argv[2]
def lab(i, t, x, y): cv2.putText(i, t, (x, y), cv2.FONT_HERSHEY_DUPLEX, 1.1, (60, 60, 60), 2, cv2.LINE_AA)
a = np.hstack([cv2.imread(f'{T}beside_{k}.png') for k in (0, 4)]).copy(); lab(a, 'Your picture', 20, 40); lab(a, 'Ours, rough', 20, 1126); cv2.imwrite(f'{out}/rough-heads-{n}.jpg', cv2.resize(a, None, fx=.8, fy=.8, interpolation=3), [1, 88])
w = cv2.imread(T + 'whole.png')
for c in range(6): lab(w, 'Your picture' if c % 2 == 0 else 'Ours, rough', c * 620 + 20, 40)
cv2.imwrite(f'{out}/rough-bodies-{n}.jpg', cv2.resize(w, None, fx=.75, fy=.75, interpolation=3), [1, 88])
