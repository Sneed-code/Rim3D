"""Writes the ONE index of all motion clips and their videos: project files Mocap/INDEX.md (docs/design/mocap-clips.md).

    python3 tools/mocap/clip_index.py <project files Mocap folder> [<checkout of the newest branch that plays motions>]

What a clip shows comes from the tables in docs/design/mocap-clips.md, else from the video's line in Mocap/README.md.
"In the game" = the branch's defs or C++ name the clip (default: this checkout)."""
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
mocap = Path(sys.argv[1])
game = Path(sys.argv[2]) if len(sys.argv) > 2 else REPO

doc = (REPO / 'docs/design/mocap-clips.md').read_text(encoding='utf-8')
about, video_about = {}, {}
for line in doc[doc.index('## Batch 6'):].splitlines():
    cells = [c.strip() for c in line.strip().strip('|').split('|')]
    if not line.startswith('|') or len(cells) < 3 or set(cells[0]) <= {'-', ' '}:
        continue
    numbered = cells[0].isdigit()
    text = cells[1] if numbered else cells[1]
    for name in re.findall(r'\b[A-Z][a-z]+(?:[A-Z][a-z]*)+\b|\bRefuel\b|\bSkygaze\b|\bCheer\b|^[A-Z]\w+', cells[-1] if numbered else cells[0]):
        about.setdefault(name, text)
for line in (mocap / 'README.md').read_text(encoding='utf-8').splitlines():
    m = re.match(r'\|\s*((?:omni|muse)_[^|]+?)\s*\|\s*(.+?)\s*\|$', line)
    if m:
        for part in re.findall(r'(?:omni|muse)_\d+', m[1]):
            video_about.setdefault(part, m[2])
prompts = (mocap / 'prompts/grok1.md').read_text(encoding='utf-8')
for m in re.finditer(r'^(\d{3})_\w+: (.+)$', prompts, re.M):
    video_about.setdefault('grok_' + m[1], m[2][:150])

used = set()
wanted = ['data/defs/Motions', 'data/defs/MotionTakes', 'data/defs/MotionClips', 'data/defs/HoldStyles', 'game/Source/Rim3D/PawnActor.cpp',
          'game/Source/Rim3D/CreatorWeapons.cpp', 'game/Source/Rim3D/PawnAnimInstance.cpp', 'game/Source/Rim3D/MakeHumanAnimInstance.cpp']
for w in wanted:
    p = game / w
    for f in (sorted(p.glob('*.json')) if p.is_dir() else [p] if p.exists() else []):
        text = f.read_text(encoding='utf-8', errors='ignore')
        text = re.sub(r'Mixamo/[\w/.]+', '', text)
        used |= set(re.findall(r'"([A-Z]\w+)"', text)) | set(re.findall(r'\bA_(\w+)', text))

spec = json.loads((REPO / 'assets/mocap_clips.json').read_text(encoding='utf-8'))
report = json.loads((mocap / 'clean/clean_report.json').read_text(encoding='utf-8'))
finished = {p.name for p in (mocap / 'clean').iterdir() if p.is_dir()}
# The films themselves may have moved to the PC: every name ever seen stays in videos.txt.
listed = mocap / 'videos.txt'
names_seen = set(listed.read_text(encoding='utf-8').split()) if listed.exists() else set()
names_seen |= {f'{k}/{p.name}' for k in ('omni', 'muse', 'grok') for p in (mocap / k).glob('*.mp4')}
listed.write_text('\n'.join(sorted(names_seen)) + '\n', encoding='utf-8')
videos = {n.split('/')[1][:-4]: n for n in sorted(names_seen)}
groups = {'omni': 'Filmed with Omni (one person, work and daily life)', 'muse': 'Filmed with Meta Muse (mostly two people)',
          'grok': 'Filmed with Grok (mounts, spells, storms, fright, monsters, smoking and drugs, town life)', 'cmu': 'Free recordings of real people (CMU library, no video)'}
rows, seen, waiting = {g: [] for g in groups}, set(), []
for clip in spec['clips']:
    v, kind = clip['video'], clip['video'].split('_')[0]
    kind = {'msolo': 'muse'}.get(kind, kind)
    source = videos.get(v) or videos.get(re.sub(r'_(red|blue)$', '_pair', v)) or next((f for n, f in videos.items() if v.split('_')[1].rstrip('rs') == n.split('_')[1] and n.startswith(kind)), 'see clean_report')
    if clip.get('drop'):
        continue
    for piece in clip.get('pieces', [{'name': clip['name']}]):
        name = piece['name']
        if piece.get('drop'):
            continue
        takes = report.get(name, {}).get('takes', {})
        names = list(takes) or [name]
        seen |= set(names)
        if not any(n in finished for n in names):
            waiting.append(f'{name} ({v})')
            continue
        length = next((f"{t['seconds']} s" for t in takes.values()), '')
        what = about.get(name) or video_about.get('_'.join(v.split('_')[:2]).split('-')[0], '')
        rows[kind].append((name + (' + ' + names[1] if len(names) > 1 else ''), what.rstrip(' .'), length + (', loops' if piece.get('loop') else ''),
                           v if kind == 'cmu' else source, 'yes' if set(names) & used else 'not yet'))
other = sorted(finished - seen)
total = sum(map(len, rows.values()))
yes = sum(r[4] == 'yes' for g in rows.values() for r in g) + sum(n in used for n in other)
out = ['# Every motion clip: what it shows and where it is', '',
       'Made by `tools/mocap/clip_index.py`; run it again after adding clips, never edit by hand.', '',
       '- **Finished motion**: `Mocap/clean/<Name>/<Name>.fbx` in the project files; on the PC `C:\\Dev\\Rim3D\\game\\Saved\\Mocap\\<Name>\\` (the game loads it there: never move it).',
       '- **Video**: `Mocap/omni`, `Mocap/muse` or `Mocap/grok` in the project files, or once moved the same folders in `D:\\Archive\\Projects\\Rimworld-Rim3D`.',
       '- **Reference videos** (weather, fire, animals, monsters; to look at, not motions): `grok-reference/`, and `...\\Grok-clips\\reference-videos`.',
       '- **In the game** = the newest branch plays it (waiting packs included). "Not yet" = finished, but nothing plays it.', '',
       f'{total + len(other)} finished motions, {yes} of them in the game or a waiting pack.', '']
for g, title in groups.items():
    out += [f'## {title}', '', '| Motion | What it shows | Length | Video | In the game |', '|---|---|---|---|---|']
    out += ['| ' + ' | '.join(r) + ' |' for r in rows[g]] + ['']
out += ['## Made by other jobs (own cuts, swimming, executions, martial arts)', '',
        'Executions (Exec...) and martial arts (Dash, Leap, Whirlwind) are played by their own branches, which go in after this one.', '', '| Motion | In the game |', '|---|---|']
out += [f"| {n} | {'yes' if n in used else 'not yet'} |" for n in other] + ['']
used_videos = {r[3] for g in rows.values() for r in g}
spare = sorted(f for f in videos.values() if f not in used_videos)
out += ['## Videos with no finished motion', '', *(f'- {f}' for f in spare), '']
if waiting:
    out += ['## Planned cuts whose motion is not made yet', '', *(f'- {w}' for w in waiting), '']
(mocap / 'INDEX.md').write_text('\n'.join(out), encoding='utf-8')
print(f'{total} + {len(other)} motions, {yes} in the game, {len(spare)} spare videos, {len(waiting)} waiting; no description:',
      [r[0] for g in rows.values() for r in g if not r[1]])
