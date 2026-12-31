"""Puts the game's own cues under a finished shadow or nova film: python3 mix.py <spell> <frames folder> <first frame> <out.mp4>"""
import os, subprocess, sys

CUES = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../game/Content/Rim3D/Sounds/cues')
BEGIN, LEAVES, HITS = .487, 1.067, 1.471
# cue, file, second, loudness, length (0: all), slower
PLAN = {'shadow': [('Spell_ShadowCall', 1, BEGIN, .8, 0), ('Spell_ShadowHold', 1, BEGIN + .1, .5, .50), ('Spell_ShadowThrow', 1, LEAVES - .05, .9, 0), ('Spell_ShadowFly', 1, LEAVES, .8, HITS - LEAVES), ('Spell_ShadowBurst', 1, HITS, 1., 0)],
        'nova': [('Spell_NovaCall', 1, BEGIN, .8, 0), ('Spell_NovaBurst', 1, LEAVES, 1., 0), ('Spell_IceForm', 1, LEAVES + .22, .55, 0), ('Spell_IceForm', 2, LEAVES + .33, .45, 0), ('Spell_IceCrack', 1, LEAVES + 1.3, .35, 0)]}

spell, frames, first, out = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
inputs, parts = [], []
for i, (cue, n, at, loud, long) in enumerate(PLAN[spell]):
    folder = os.path.join(CUES, cue); files = sorted(f for f in os.listdir(folder) if f.endswith('.wav'))
    inputs += ['-i', os.path.join(folder, files[(n - 1) % len(files)])]
    cut = f'atrim=0:{long:.3f},afade=t=out:st={max(0, long - .08):.3f}:d=0.08,' if long else ''
    parts.append(f'[{i + 1}:a]{cut}volume={loud},adelay={max(0, round((at - first / 24) * 1000))}:all=1[a{i}]')
graph = ';'.join(parts) + ';' + ''.join(f'[a{i}]' for i in range(len(parts))) + f'amix={len(parts)}:normalize=0,alimiter=limit=.9,apad[a]'
subprocess.run(['ffmpeg', '-v', 'error', '-y', '-framerate', '24', '-start_number', str(first), '-i', f'{frames}/%04d.jpg', *inputs, '-filter_complex', graph, '-map', '0:v', '-map', '[a]', '-shortest', '-c:v', 'libx264', '-crf', '17', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-ar', '48000', '-movflags', '+faststart', out], check=True)
