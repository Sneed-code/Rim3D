"""Cloud CPU batch: mocap clips (FlowHMR via RGBMoCap, CPU shim), skipping ones already done.
Usage: run_batch_cloud.py [clip_list.txt]   (names without .mp4, one per line; default: every clip in /opt/mc/clips)
Pair clips (muse_* or *_pair_*) run with 2 people, red = person 1, blue = person 2.
Finished FBX/BVH/JSON go to /mnt/project-files/Mocap/cloud_out/<clip>/ (a clip with run_summary.json there is skipped)."""
import subprocess, sys, time, shutil
from pathlib import Path
CLIPS = Path('/opt/mc/clips'); OUT = Path('/opt/mc/out'); PROJ = Path('/opt/mc/proj')
SHARE = Path('/mnt/project-files/Mocap/cloud_out')
CHAR = '/opt/mc/char/source.fbx'
if len(sys.argv) > 1:
    names = [l.strip() for l in open(sys.argv[1]) if l.strip()]
else:
    names = sorted(p.stem for p in CLIPS.glob('*.mp4'))
t_all = time.time()
for name in names:
    clip = CLIPS / f'{name}.mp4'; out = OUT / name
    if (out / 'run_summary.json').exists() or (SHARE / name / 'run_summary.json').exists():
        continue
    if out.exists(): shutil.rmtree(out)
    if (PROJ / name).exists(): shutil.rmtree(PROJ / name)
    out.mkdir(parents=True)
    cmd = ['/opt/rgbenv/bin/python', '-B', '/opt/mocapcloud/flowhmr_cloud.py', '--clip', str(clip), '--name', name,
           '--character', CHAR, '--out', str(out), '--workspace', str(PROJ / name)]
    if name.startswith('muse_') or '_pair_' in name:
        cmd += ['--people', '2', '--color-people', 'red,blue']
    t0 = time.time()
    print(f'{time.strftime("%H:%M:%S")} START {name}', flush=True)
    with open(out / 'console.txt', 'w', encoding='utf-8') as f:
        code = subprocess.run(cmd, stdout=f, stderr=subprocess.STDOUT).returncode
    print(f'{time.strftime("%H:%M:%S")} MOCAP {name} exit={code} {time.time()-t0:.0f}s', flush=True)
    if code == 0:
        r = subprocess.run(['/opt/rgbenv/bin/python', '/opt/mocapcloud/make_checks_cloud.py', name], capture_output=True, text=True)
        print((r.stdout + r.stderr).strip()[-400:], flush=True)
        dst = SHARE / name; dst.mkdir(parents=True, exist_ok=True)
        for p in sorted(out.iterdir()):
            if p.suffix in ('.fbx', '.bvh', '.json', '.log', '.txt'):
                shutil.copy2(p, dst / p.name)
        chk = Path('/mnt/project-files/Mocap/cloud_checks'); chk.mkdir(parents=True, exist_ok=True)
        for p in Path('/opt/mc/checks').glob(f'{name}*'):
            shutil.copy2(p, chk / p.name)
print(f'BATCH_DONE {time.time()-t_all:.0f}s', flush=True)
