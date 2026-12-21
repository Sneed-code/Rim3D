"""Clean every mocapped video listed in assets/mocap_clips.json that has a result, then make one contact sheet:
one row per game clip (6 frames over the clip; loops show the last frame next to the first to check the seam).
Usage: clean_sheet.py <sheet name> [video ...]   (default: every video with a result in /opt/mc/out or cloud_out)
Writes /mnt/project-files/Mocap/clean/<Name>/<Name>.fbx, clean_report.json and Mocap/cloud_checks/<sheet name>.jpg."""
import json, os, shutil, subprocess, sys, tempfile
from pathlib import Path
from PIL import Image, ImageDraw

REPO = Path(__file__).resolve().parents[3]
SPEC = REPO / 'assets/mocap_clips.json'
SRC = Path('/mnt/project-files/Mocap/cloud_out')
OUT = Path('/mnt/project-files/Mocap/clean')
CHECK = Path('/opt/mc/cleancheck')
BLENDER = '/opt/blender45/blender'
RENDER = Path(__file__).with_name('blender_check_render.py')

sheet_name = sys.argv[1]
spec = json.load(open(SPEC))
videos = sys.argv[2:] or [c['video'] for c in spec['clips']]
ready = [v for v in videos if (SRC / v / 'run_summary.json').exists() and 'delegated' not in (SRC / v / 'run_summary.json').read_text()]
CHECK.mkdir(parents=True, exist_ok=True); OUT.mkdir(parents=True, exist_ok=True)
env = dict(os.environ, MOCAP_CHECK_DIR=str(CHECK))
r = subprocess.run([BLENDER, '-b', '-P', str(REPO / 'tools/mocap/clip_clean.py'), '--', str(SPEC), str(SRC), str(OUT), *ready],
                   capture_output=True, text=True, env=env)
print('\n'.join(l for l in r.stdout.splitlines() if l.startswith('[clip_clean]'))[-3000:], r.stderr[-1500:], flush=True)
report = json.load(open(OUT / 'clean_report.json'))
rows = []
for clip in spec['clips']:
    if clip['video'] not in ready:
        continue
    for piece in clip['pieces']:
        for name, info in report.get(piece['name'], {}).get('takes', {}).items():
            rows.append((name, piece.get('loop', False), info))
T = 150
sheet = Image.new('RGB', (T * 6 + 260, T * max(1, len(rows))), (25, 25, 28))
for k, (name, loop, info) in enumerate(rows):
    tmp = Path(tempfile.mkdtemp())
    files = str(CHECK / f'{name}.fbx')
    if name.endswith('Partner'):  # the pair together, to check their contact
        files = str(CHECK / f'{name[:-len("Partner")]}.fbx') + ',' + files
    subprocess.run([BLENDER, '-b', '-P', str(RENDER), '--', files, str(tmp), '3', 'back'], capture_output=True)
    frames = sorted(tmp.glob('f_*.png'))
    if frames:
        n = len(frames)
        pick = [frames[round(i * (n - 1) / 5)] for i in range(6)]
        if loop:
            pick = [frames[0], frames[n // 4], frames[n // 2], frames[3 * n // 4], frames[-1], frames[0]]
        for i, f in enumerate(pick):
            sheet.paste(Image.open(f).convert('RGB').resize((T, T)), (260 + i * T, k * T))
    d = ImageDraw.Draw(sheet)
    d.text((6, k * T + 6), name, fill=(255, 230, 80))
    d.text((6, k * T + 24), f"{info['seconds']} s {'loop (last, first)' if loop else 'one-shot'}", fill=(220, 220, 220))
    d.text((6, k * T + 42), f"loop pop eased {info['loopPopDeg']} deg" if loop else '', fill=(200, 200, 200))
    d.text((6, k * T + 60), f"toe slide {info['footSlideCmPerFrame']} cm/frame", fill=(200, 200, 200))
    shutil.rmtree(tmp, ignore_errors=True)
dst = Path('/mnt/project-files/Mocap/cloud_checks'); dst.mkdir(parents=True, exist_ok=True)
sheet.save(dst / f'{sheet_name}.jpg', quality=85)
print('SHEET', dst / f'{sheet_name}.jpg', len(rows), 'clips', flush=True)
