"""Side-by-side checks for each retargeted FBX in ..\\out\\<clip>\\:
checks\\<fbx stem>_check.mp4 (source video left, Mixamo body right, real time, 30 fps)
checks\\<fbx stem>_sheet.jpg (6 matching frames, source above, body below).
Run with RGBMoCap runtime python (PIL, imageio-ffmpeg). Usage: make_checks.py [clip names]
"""
import subprocess, sys, shutil, tempfile, time, os, json
from pathlib import Path
from PIL import Image, ImageDraw

RGB = Path(os.environ.get('RGB_MOCAP_ROOT', r'C:\Tools\RGBMoCap'))
BLENDER = Path('/opt/blender45/blender')
FFMPEG = next((p for p in (RGB / 'tools/bin/ffmpeg.exe',) if p.is_file()), None)
if FFMPEG is None:
    import imageio_ffmpeg; FFMPEG = Path(imageio_ffmpeg.get_ffmpeg_exe())
BASE = Path(os.environ.get('MC_BASE', '/opt/mc'))
SCRIPT = Path(__file__).with_name('blender_check_render.py')
FLAGS = 0
CHECKS = BASE / 'checks'; CHECKS.mkdir(exist_ok=True)
H = 480

names = sys.argv[1:] or sorted(p.name for p in (BASE / 'out').iterdir() if p.is_dir())
for name in names:
    clip = BASE / 'clips' / f'{name}.mp4'
    for fbx in sorted((BASE / 'out' / name).glob('*_mixamo_retargeted.fbx')):
        stem = fbx.stem.replace('_mixamo_retargeted', '')
        t0 = time.monotonic()
        tmp = Path(tempfile.mkdtemp(prefix=f'check_{stem}_'))
        try:
            p = subprocess.run([str(BLENDER), '-b', '--factory-startup', '--disable-autoexec', '--threads', '3',
                                '--python-exit-code', '1', '--python', str(SCRIPT), '--', str(fbx), str(tmp), '1'],
                               capture_output=True, text=True, encoding='utf-8', errors='replace')
            (BASE / 'out' / name / f'{stem}_check_render.log').write_text(p.stdout + p.stderr, encoding='utf-8')
            frames = sorted(tmp.glob('f_*.png'))
            if p.returncode or not frames:
                print(f'FAIL {stem}: blender exit {p.returncode}, {len(frames)} frames', flush=True); continue
            n = len(frames)
            takes = BASE / 'out' / name / 'takes.json'
            tag = stem[len(name):]
            first = json.loads(takes.read_text(encoding='utf-8')).get(tag, 0) if takes.exists() else 0
            # Source video resampled to the 30 fps working grid, same frame count as the render.
            src = tmp / 'src'; src.mkdir()
            subprocess.run([str(FFMPEG), '-y', '-loglevel', 'error', '-i', str(clip), '-vf', f'fps=30,trim=start_frame={first},setpts=PTS-STARTPTS,scale=-2:{H}',
                            '-frames:v', str(n), str(src / 's_%04d.png')], check=True)
            srcs = sorted(src.glob('s_*.png'))
            pairs = list(zip(srcs + [srcs[-1]] * (n - len(srcs)), frames))
            side = tmp / 'side'; side.mkdir()
            for i, (a, b) in enumerate(pairs):
                A = Image.open(a).convert('RGB'); B = Image.open(b).convert('RGB').resize((H, H))
                im = Image.new('RGB', (A.width + H, H)); im.paste(A, (0, 0)); im.paste(B, (A.width, 0))
                ImageDraw.Draw(im).text((6, 6), f'{stem}  {(i + first) / 30:.2f}s', fill=(255, 255, 0))
                im.save(side / f'p_{i:04d}.png')
            mp4 = CHECKS / f'{stem}_check.mp4'
            q = subprocess.run([str(FFMPEG), '-y', '-loglevel', 'error', '-framerate', '30', '-i', str(side / 'p_%04d.png'),
                                '-vf', 'pad=ceil(iw/2)*2:ceil(ih/2)*2', '-c:v', 'libx264', '-pix_fmt', 'yuv420p', '-crf', '22', str(mp4)],
                               capture_output=True, text=True)
            if q.returncode:
                print(f'FAIL {stem}: ffmpeg {q.stderr[-300:]}', flush=True); continue
            pick = [pairs[round(i * (n - 1) / 5)] for i in range(6)]
            tw = 260; sh = Image.new('RGB', (6 * tw, 2 * tw), (30, 30, 30))
            for i, (a, b) in enumerate(pick):
                A = Image.open(a).convert('RGB'); A.thumbnail((tw, tw)); B = Image.open(b).convert('RGB').resize((tw, tw))
                sh.paste(A, (i * tw + (tw - A.width) // 2, (tw - A.height) // 2)); sh.paste(B, (i * tw, tw))
            ImageDraw.Draw(sh).text((6, 6), stem, fill=(255, 255, 0))
            sh.save(CHECKS / f'{stem}_sheet.jpg', quality=90)
            print(f'OK {stem}: {n} frames, {time.monotonic() - t0:.1f}s', flush=True)
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
