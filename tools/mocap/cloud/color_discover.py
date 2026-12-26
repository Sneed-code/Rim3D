"""Find person for coloured-dummy pair clips without YOLO (it does not see red/blue mannequins as people).
Builds the same people.json / observations / per-person tracking.npz that RGBMoCap's 'people' stage makes,
from colour-mask boxes: person 1 = first colour, person 2 = second.
Usage: color_discover.py <flowhmr scene project> red,blue"""
import json, sqlite3, sys, uuid
from pathlib import Path
import cv2, numpy as np
sys.path.insert(0, '/opt/rgb')
from mocap import person_tracking as pt

RANGES = {'red': [((0, 90, 50), (10, 255, 255)), ((170, 90, 50), (180, 255, 255))],
          'blue': [((95, 90, 40), (130, 255, 255))]}
project = Path(sys.argv[1]); colours = sys.argv[2].split(',')
manifest = json.loads((project / 'project.json').read_text(encoding='utf-8'))
generation = 'people/' + uuid.uuid4().hex
folder = pt.safe_child(project, generation); folder.mkdir(parents=True)
db = sqlite3.connect(folder / 'observations.sqlite')
db.execute('CREATE TABLE observations(person INTEGER, frame INTEGER, x1 REAL,y1 REAL,x2 REAL,y2 REAL, score REAL, PRIMARY KEY(person,frame))')
people = {}
for pid, c in enumerate(colours, 1):
    people[pid] = dict(id=pid, name=f'{c.title()} actor', color=pt.person_color(pid), checked=pid == 1, first=None, last=0,
                       observations=0, preview=f'{generation}/person_{pid:04d}', takes=[])
cap = cv2.VideoCapture(str(project / 'input.mp4'))
for index in range(manifest['frames']):
    ok, img = cap.read()
    if not ok: break
    h, w = img.shape[:2]; hsv = cv2.cvtColor(img, cv2.COLOR_BGR2HSV)
    for pid, c in enumerate(colours, 1):
        m = sum(cv2.inRange(hsv, lo, hi) for lo, hi in RANGES[c]).astype(np.uint8)
        m = cv2.morphologyEx(m, cv2.MORPH_OPEN, np.ones((3, 3), np.uint8))
        n, lab, stats, _ = cv2.connectedComponentsWithStats(m)
        if n < 2: continue
        big = stats[1:, cv2.CC_STAT_AREA].max()
        keep = [i for i in range(1, n) if stats[i, cv2.CC_STAT_AREA] >= 0.05 * big]
        if sum(stats[i, cv2.CC_STAT_AREA] for i in keep) < 0.002 * w * h: continue
        x1 = min(stats[i, 0] for i in keep); y1 = min(stats[i, 1] for i in keep)
        x2 = max(stats[i, 0] + stats[i, 2] for i in keep); y2 = max(stats[i, 1] + stats[i, 3] for i in keep)
        px, py = 0.06 * (x2 - x1), 0.04 * (y2 - y1)
        box = (max(0., x1 - px), max(0., y1 - py), min(w - 1., x2 + px), min(h - 1., y2 + py))
        db.execute('INSERT INTO observations VALUES(?,?,?,?,?,?,?)', (pid, index, *map(float, box), 0.99))
        e = people[pid]; e['first'] = index if e['first'] is None else e['first']; e['last'] = index + 1; e['observations'] += 1
        if e['observations'] == 1:
            t = pt.safe_child(project, e['preview']); t.mkdir(exist_ok=True)
            crop = img[int(box[1]):int(box[3]), int(box[0]):int(box[2])]
            cv2.imwrite(str(t / 'thumbnail.png'), cv2.resize(crop, (64, 128)))
    if index % 60 == 0:
        print(json.dumps(dict(type='progress', stage='color_people', current=index, total=manifest['frames'])), flush=True)
db.commit()
for pid, e in people.items():
    print(f"person {pid} {colours[pid-1]}: frames {e['first']}-{e['last']} ({e['observations']} of {manifest['frames']})", flush=True)
people = {k: v for k, v in people.items() if v['observations'] >= 3}
sel = pt.publish_discovery(project, manifest, db, people, generation, 'colour-' + uuid.uuid4().hex,
                           'colour mask boxes (' + ','.join(colours) + ')')
db.close()
print('PEOPLE_OK', [(p['id'], p['name']) for p in sel], flush=True)
