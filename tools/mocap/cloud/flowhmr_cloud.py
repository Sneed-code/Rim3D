"""Headless FlowHMR pipeline driver for RGBMoCap (no GUI, no code changes in RGBMoCap).

Runs the same worker commands the RGBMoCap GUI starts (runtime\\python.exe -I -X utf8
worker_boot.py <stage> ...), in the same order the GUI buttons use, at BelowNormal
priority with no console windows. One GPU job at a time.

GUI button -> worker stage(s):
  Reconstruct 3D (FlowHMR, Static Camera, Motion Correction on)
      prepare -> track -> flow_camera -> flow_features -> flowhmr -> correct -> flow_export
  Apply Correction        correct + export (--result corrected_initial)
  Export (FBX / BVH)      save_fbx / copy_bvh with a JSON request of rows
  Import Character        character  (job mode=import, Blender 4.5 runtime_character)
  Retarget > Person 1     character  (job mode=retarget)
  Export Character        character  (job mode=export)

Usage (run with RGBMoCap's own runtime python):
  <RGBMoCap>\\runtime\\python.exe flowhmr_headless.py --clip X.mp4 --name 01_mine_pickaxe
      --character source.fbx --out C:\\Dev\\Rim3D-mocap\\flowhmr\\01_mine_pickaxe
"""
import argparse, json, os, shutil, subprocess, sys, threading, time, uuid
from pathlib import Path

RGB = Path(os.environ.get('RGB_MOCAP_ROOT', '/opt/rgb'))
os.environ['RGB_MOCAP_MANAGED'] = '0'
PREFIX = '@@MOCAP@@'
FLAGS = 0  # cloud: no Windows flags


class VramPoll:
    """Samples whole-GPU used memory (MiB) once a second via nvidia-smi."""
    def __init__(self):
        self.peak = 0; self.base = None; self._stop = threading.Event()
        self._t = threading.Thread(target=self._run, daemon=True)
    def sample(self):
        return None
        try:
            out = subprocess.run(['nvidia-smi', '--query-gpu=memory.used', '--format=csv,noheader,nounits'],
                                 capture_output=True, text=True, creationflags=0x08000000, timeout=10).stdout
            return int(out.strip().splitlines()[0])
        except Exception:
            return None
    def _run(self):
        while not self._stop.is_set():
            v = self.sample()
            if v is not None: self.peak = max(self.peak, v)
            self._stop.wait(1.0)
    def __enter__(self):
        self.base = self.sample(); self.peak = self.base or 0; self._t.start(); return self
    def __exit__(self, *a):
        self._stop.set(); self._t.join()


def env(static=True):
    e = dict(os.environ)
    for k in ('PYTHONHOME', 'PYTHONPATH'): e.pop(k, None)
    e.update(RGB_MOCAP_MANAGED='0', RGB_CPU_SHIM='1', RGB_MOCAP_DATA=str(RGB), PYTHONDONTWRITEBYTECODE='1',
             HF_HOME=str(RGB / 'cache/huggingface'), TORCH_HOME=str(RGB / 'cache/torch'),
             XDG_CACHE_HOME=str(RGB / 'cache'), PYTHONIOENCODING='utf-8', PYTHONUNBUFFERED='1',
             PYTHONUTF8='1', RGB_MOCAP_COMPUTE_MODE='auto', RGB_MOCAP_RESOURCE_SAFETY='1',
             RGB_MOCAP_FLOW_INTERVAL='-1' if static else '0', RGB_MOCAP_FLOW_FAST_SAM='1',
             RGB_MOCAP_FLOW_BATCH4='1', RGB_MOCAP_FLOW_GPU_CROP='1', RGB_MOCAP_FLOW_HAND_STRIDE4='1',
             RGB_MOCAP_FLOW_HAMER='0',
             RGB_MOCAP_EXMR_OPTIONS=json.dumps({'static_camera': True, 'smoothing': 'global'}))
    return e


PY = os.environ.get('RGB_PY', '/opt/rgbenv/bin/python')


def command(stage, args):
    return ['/opt/mocapcloud/stage.sh', stage, *args]


def _unused_command(stage, args):
    # Cloud CPU: dev-mode worker entry (same as runtime_registry's non-managed path) in our Linux venv.
    return [PY, '-X', 'utf8', '-m', 'mocap.worker_progress', stage, *args]


def run(stage, args, log, timings, label=None):
    label = label or stage
    cmd = command(stage, [str(a) for a in args])
    print(f'== {label}: {" ".join(cmd[3:])}', time.strftime('%H:%M:%S'), flush=True)
    log.write(f'\n===== {label} =====\n{cmd}\n'); log.flush()
    events = []
    t0 = time.monotonic()
    with VramPoll() as vram:
        p = subprocess.Popen(cmd, cwd=str(RGB), env=env(), stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                             encoding='utf-8', errors='replace', **({} if os.name != 'nt' else dict(creationflags=FLAGS)))
        for line in p.stdout:
            log.write(line)
            if line.startswith(PREFIX):
                try:
                    ev = json.loads(line[len(PREFIX):]); events.append(ev)
                    if ev.get('type') in ('complete', 'failed', 'prepared', 'blocked', 'compute_plan'):
                        print('   ', {k: v for k, v in ev.items() if k != 'manifest'}, flush=True)
                except ValueError:
                    pass
            elif line.startswith('CHARACTER:'):
                print('   ', line.strip(), flush=True)
        code = p.wait()
    dt = time.monotonic() - t0
    done = next((e for e in reversed(events) if e.get('type') == 'complete'), {})
    timings.append(dict(step=label, stage=stage, seconds=round(dt, 1), exit=code,
                        gpu_used_before_mib=vram.base, gpu_used_peak_mib=vram.peak,
                        torch_peak_alloc_gib=done.get('peak_cuda_allocated_gib'),
                        torch_peak_reserved_gib=done.get('peak_cuda_reserved_gib'),
                        cached=done.get('cached')))
    print(f'   -> exit {code} in {dt:.1f}s, GPU peak {vram.peak} MiB (base {vram.base})', flush=True)
    if code != 0:
        raise SystemExit(f'{label} failed (exit {code}); see log')
    return events


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--clip', type=Path, required=True)
    ap.add_argument('--name', required=True)
    ap.add_argument('--character', type=Path, required=True)
    ap.add_argument('--out', type=Path, required=True)
    ap.add_argument('--workspace', type=Path, help='RGBMoCap project folder (created if missing)')
    ap.add_argument('--no-correction', action='store_true')
    ap.add_argument('--color-people', help='e.g. red,blue: replace tracker boxes with colour-mask boxes')
    ap.add_argument('--people', type=int, default=0, help='Find person and reconstruct up to N people')
    a = ap.parse_args()
    a.out.mkdir(parents=True, exist_ok=True)
    ws = a.workspace or RGB / 'projects' / f'flowhmr_{a.name}_{time.strftime("%Y%m%d-%H%M%S")}'
    kind = 'initial' if a.no_correction else 'corrected_initial'
    timings = []
    log = (a.out / 'pipeline.log').open('a', encoding='utf-8')
    total0 = time.monotonic()
    import cv2  # noqa: available in shared runtime
    cap = cv2.VideoCapture(str(a.clip)); n = cap.get(cv2.CAP_PROP_FRAME_COUNT); fps = cap.get(cv2.CAP_PROP_FPS); cap.release()
    duration = n / fps

    # --- Reconstruct 3D (same job list the GUI's run_full builds) ---
    ev = run('prepare', ['--video', a.clip, '--start', 0.0, '--end', duration, '--project', ws,
                         '--motion-tool', 'flowhmr', '--result', kind], log, timings)
    project = Path(next(e for e in ev if e.get('type') == 'prepared')['project'])
    sys.path.insert(0, str(RGB))
    os.environ['RGB_MOCAP_DATA'] = str(RGB)
    from mocap.motion_tools import selected_export
    chars = ws / 'characters'; chars.mkdir(exist_ok=True)

    def character(job, label, extra=()):
        path = chars / f'job-{uuid.uuid4().hex}.json'
        path.write_text(json.dumps(job), encoding='utf-8')
        try:
            run('character', ['--request', path, *extra], log, timings, label=label)
        finally:
            path.unlink(missing_ok=True)
        return json.loads((Path(job['output']) / 'complete.json').read_text(encoding='utf-8'))

    cid = uuid.uuid4().hex
    imp = character(dict(mode='import', file=str(a.character), output=str(chars / cid / 'asset'), id=cid), 'import_character')
    index_rows = []

    def reconstruct(take, tag, rig_name, start):
        """Motion stages, source export, retarget and character export for one take."""
        if not a.people:
            run('track', ['--project', take], log, timings, label=f'track{tag}')
        for stage in ('flow_camera', 'flow_features', 'flowhmr'):
            run(stage, ['--project', take], log, timings, label=stage + tag)
        if kind.startswith('corrected_'):
            run('correct', ['--project', take, '--result', kind], log, timings, label='correct' + tag)
        run('flow_export', ['--project', take, '--result', kind], log, timings, label='flow_export' + tag)
        source = selected_export(take, kind)
        if source is None:
            raise SystemExit('No current export for ' + kind)
        for fmt, stage in (('bvh', 'copy_bvh'), ('fbx', 'save_fbx')):
            target = a.out / f'{a.name}{tag}_flowhmr.{fmt}'
            row = dict(project=str(take), kind=kind, source=str(source), target=str(target), rig_name=rig_name,
                       prepend_tpose=False, bvh_profile='generic', place_at_origin=False, symmetric_rest=False,
                       origin_group=str(project.resolve()), animate_camera=True, background_refine=False,
                       camera_translation_scale=1.0)
            if fmt == 'fbx': row['fbx_compatibility'] = False
            req = take / f'.fbx-export-{uuid.uuid4().hex}.json'
            req.write_text(json.dumps([row]), encoding='utf-8')
            try:
                run(stage, ['--project', take, '--output', req], log, timings, label=f'export_{fmt}{tag}')
            finally:
                req.unlink(missing_ok=True)
        folder = f'{cid}/animation-{uuid.uuid4().hex}'
        takes = [dict(project=str(take), start=start, transform=None)]
        ret = character(dict(mode='retarget', output=str(chars / folder), asset=str(chars / cid / 'asset'), id=cid,
                             animation=folder, result=kind, source_name=rig_name, takes=takes),
                        'retarget' + tag, extra=['--project', take])
        fbx = a.out / f'{a.name}{tag}_mixamo_retargeted.fbx'
        character(dict(mode='export', output=str(chars / f'export-{uuid.uuid4().hex}'), animation=str(chars / folder),
                       takes=ret['takes'], files=[str(fbx)], source_name=a.character.stem, format='fbx', include_mesh=True),
                  'export_character' + tag)
        index_rows.append(dict(id=cid if not index_rows else uuid.uuid4().hex, name=a.character.stem + tag, kind=imp['kind'],
                               asset=cid + '/asset', visible=True, animation=folder, takes=ret['takes'],
                               source_name=ret['source_name'], result=ret['result']))

    starts = {}
    if a.people:
        # Find person, then one camera-preserving take per person (GUI: Find person + Reconstruct 3D).
        if a.color_people:
            # Cloud: YOLO does not see the red/blue mannequins as people, so Find person is done from colour masks.
            env2 = env(); env2['PYTHONPATH'] = str(RGB)
            r = subprocess.run([sys.executable, '-B', str(Path(__file__).with_name('color_discover.py')), str(project), a.color_people],
                               capture_output=True, text=True, cwd=str(RGB), env=env2)
            print(r.stdout[-800:] + r.stderr[-2000:], flush=True); log.write(r.stdout + r.stderr)
            if r.returncode: raise SystemExit('color_discover failed')
        else:
            run('people', ['--project', project], log, timings)
        frames = json.loads((project / 'project.json').read_text(encoding='utf-8'))['frames']
        fps30 = json.loads((project / 'project.json').read_text(encoding='utf-8'))['fps']
        people = json.loads((project / 'people.json').read_text(encoding='utf-8'))['people']
        print('PEOPLE', [(p['id'], p.get('name')) for p in people], flush=True)
        for person in people[:a.people]:
            ev = run('person', ['--project', project, '--person-id', person['id'], '--first-frame', 0,
                                '--end-frame', frames, '--result', kind], log, timings, label=f"person_{person['id']}")
            projects = next(e for e in ev if e.get('type') == 'person_prepared')['projects']
            for i, take in enumerate(projects):
                take = Path(take)
                first = json.loads((take / 'project.json').read_text(encoding='utf-8'))['person_frames'][0]
                tag = f"_p{person['id']}" + (f'_t{i}' if len(projects) > 1 else '')
                reconstruct(take, tag, person.get('name') or f"Person {person['id']}", first / fps30)
                starts[tag] = first
    else:
        reconstruct(project, '', 'Person 1', 0.0)
    (a.out / 'takes.json').write_text(json.dumps(starts), encoding='utf-8')
    index = chars / 'index.json'
    rows = json.loads(index.read_text(encoding='utf-8')) if index.exists() else []
    index.write_text(json.dumps(rows + index_rows, indent=2), encoding='utf-8')

    for name in ('preview.mp4',):
        if (project / name).is_file(): shutil.copy2(project / name, a.out / f'{a.name}_input_preview.mp4')
    summary = dict(clip=str(a.clip), workspace=str(ws), project=str(project), result=kind,
                   total_seconds=round(time.monotonic() - total0, 1), steps=timings,
                   outputs=sorted(p.name for p in a.out.iterdir()))
    (a.out / 'run_summary.json').write_text(json.dumps(summary, indent=2), encoding='utf-8')
    print(json.dumps(summary, indent=2))


if __name__ == '__main__':
    main()
