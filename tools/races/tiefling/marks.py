"""Face landmarks (MediaPipe, 478 points) on the pictures' front views and on our own heads, so both are measured by the same eye.
    python3 marks.py            -> marks_<n>.npy in the work folder, and a picture of them"""
import os, sys, numpy as np, cv2, mediapipe as mp
from mediapipe.tasks.python import vision, BaseOptions
T = '/home/user/tf/'
D = vision.FaceLandmarker.create_from_options(vision.FaceLandmarkerOptions(base_options=BaseOptions(model_asset_path='/tmp/lmk/fl.task'), min_face_detection_confidence=.05, min_face_presence_confidence=.05))


def find(im, up=1000):
    k = up / im.shape[0]
    big = cv2.resize(im, None, fx=k, fy=k, interpolation=cv2.INTER_CUBIC)
    for g in (1, .7, .5):
        a = (255 * (big / 255.) ** g).astype('u1')
        r = D.detect(mp.Image(image_format=mp.ImageFormat.SRGB, data=np.ascontiguousarray(a[..., ::-1])))
        if r.face_landmarks:
            return np.array([(p.x * big.shape[1], p.y * big.shape[0], p.z * big.shape[1]) for p in r.face_landmarks[0]]) / k
    return None


def grey_lit(im):
    "red or blue skin as plain skin: the finder knows people"
    f = im.astype('f4') / 255
    l = cv2.cvtColor(im, cv2.COLOR_BGR2GRAY).astype('f4') / 255
    skin = np.stack([l * .80, l * .95, l * 1.35], -1)
    return (np.clip(skin * 1.25 * .8 + f * .2, 0, 1) * 255).astype('u1')


def crop(i, side=False):
    "one head of the sheet: picture and its left top corner"
    H = cv2.imread(T + ('fiend.png' if i > 7 else 'heads.png')); W = H.shape[1] / 8; i = i % 8
    x0, x1 = int(i * W), int((i + 1) * W); y0, y1 = (362, 712) if side else (0, 352)
    return H[y0:y1, x0:x1], (x0, y0)


if __name__ == '__main__':
    O = []
    for i in (map(int, sys.argv[1:]) if sys.argv[1:] else range(8)):
        im, (x0, y0) = crop(i); p = find(grey_lit(im))
        if p is None: p = find(im)
        if p is None: print('no face', i); continue
        np.save(f'{T}marks_{i}.npy', p + [x0, y0, 0])
        v = cv2.resize(im, None, fx=3, fy=3, interpolation=cv2.INTER_CUBIC)
        for a, b, _ in p: cv2.circle(v, (int(a * 3), int(b * 3)), 1, (0, 255, 0), -1)
        H = cv2.imread(T + ('fiend.png' if i > 7 else 'heads.png')); a = i % 8 * 2172 // 8; up = lambda y0, y1, x0, x1, k: cv2.resize(cv2.copyMakeBorder(H, 0, 0, 12, 40, cv2.BORDER_REPLICATE)[y0:y1, x0 + 12:x1 + 12], None, fx=k, fy=k, interpolation=cv2.INTER_CUBIC); cv2.imwrite(f'{T}ref{i}.png', np.hstack([up(0, 362, a, a + 271, 3), up(362, 724, a, a + 271, 3)]))
        g = up(412, 662, a - 6, a + 278, 5)
        for x in range(0, 1420, 100): cv2.line(g, (x, 0), (x, 1250), (220, 220, 60), 1); cv2.putText(g, str(x), (x + 2, 12), 0, .5, (0, 0, 0), 1)
        for y in range(0, 1250, 100): cv2.line(g, (0, y), (1420, y), (220, 220, 60), 1); cv2.putText(g, str(y), (2, y - 2), 0, .5, (0, 0, 0), 1)
        cv2.imwrite(f'{T}gs{i}.png', g)
        O.append(v[250:900, 120:-120] if v.shape[1] > 700 else v)
    h = min(o.shape[0] for o in O); w = min(o.shape[1] for o in O)
    cv2.imwrite(T + 'marks.png', np.vstack([np.hstack([o[:h, :w] for o in O[k:k + 4]]) for k in range(0, len(O), 4)]))
