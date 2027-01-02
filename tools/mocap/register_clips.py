"""Adds (or updates) an assets/animations.json entry for every cleaned mocap clip in clean_report.json
(tools/mocap/clip_clean.py), in the order of assets/mocap_clips.json. Clips not cleaned yet are left out.
Usage: python3 tools/mocap/register_clips.py <clean_report.json>
The FBX goes to game/Saved/Mocap/<Name>/<Name>.fbx on the PC (copied from project files Mocap/clean/<Name>/)."""
import json
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]
spec = json.loads((REPO / 'assets/mocap_clips.json').read_text(encoding='utf-8'))
report = json.loads(Path(sys.argv[1]).read_text(encoding='utf-8'))
anims_path = REPO / 'assets/animations.json'
anims = json.loads(anims_path.read_text(encoding='utf-8'))
by_name = {c['name']: i for i, c in enumerate(anims['clips'])}
added = 0
for clip in spec['clips']:
    if clip.get('drop'):
        continue  # dropped (its reason is in mocap_clips.json)
    for piece in clip['pieces']:
        entry = report.get(piece['name'])
        if not entry or piece.get('drop'):
            continue
        for name, info in entry['takes'].items():
            names = list(entry['takes'])  # a pair: initiator first, then partner (names from "suffixes" in the cut list)
            partner = len(names) == 2 and name == names[1]
            text = f"Video mocap ({clip['video']}, {info['seconds']} s"
            if 'cutSeconds' in entry:
                text += f", {entry['cutSeconds'][0]}-{entry['cutSeconds'][1]} s of the video"
            text += "), FlowHMR on cloud CPU, cleaned by tools/mocap/clip_clean.py."
            if clip['video'].startswith('cmu_'):
                text = (text.replace('Video mocap', 'CMU motion capture library').replace(' of the video', ' of the take')
                        .replace('FlowHMR on cloud CPU', 'tools/mocap/cmu_take.py'))
            if partner:
                text += f" Partner half of {names[0]}: play both from the same spot and facing."
            elif 'partnerOffset' in entry:
                text += f" Pair initiator; {names[1]} starts {entry['partnerOffset']} m away."
            row = {'name': name, 'fbx': f'game/Saved/Mocap/{name}/{name}.fbx', 'loop': bool(piece.get('loop')),
                   'comment': text, 'source': f'project files Mocap/clean/{name}/{name}.fbx'}
            if 'partnerOffset' in entry:
                row['pair'] = {'initiator': names[0], 'partner': names[1],
                               'offset': entry['partnerOffset']}
            if name in by_name:
                anims['clips'][by_name[name]] = row
            else:
                anims['clips'].append(row)
                by_name[name] = len(anims['clips']) - 1
                added += 1
anims_path.write_text(json.dumps(anims, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
print('registered', added, 'new clips;', len(anims['clips']), 'in all')
