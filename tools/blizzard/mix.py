"""The finished film with its sounds: python3 mix.py <work> <sounds: folder Spell_Sounds_Blizzard> <out.mp4>. Pictures of comp.py in <work>/f_wide, f_inside, f_thaw."""
import glob, subprocess, sys
WK, SND, OUT = sys.argv[1:4]; FPS = 24
N = {k: len(glob.glob(f'{WK}/f_{k}/*.jpg')) for k in ('wide', 'inside', 'thaw')}; first = {k: int(sorted(glob.glob(f'{WK}/f_{k}/*.jpg'))[0][-8:-4]) for k in N}
opens = 1.5 - first['wide'] / FPS; a = N['wide'] / FPS; b = a + N['inside'] / FPS; ends = b + .8; full = b + N['thaw'] / FPS  # seconds: it breaks loose, one stands in it, seen from outside again, it dies down
cue = lambda n, k: ['-i', f'{SND}/Spell_Blizzard{n}/Spell_Blizzard{n}_0{k}.wav']; loop = lambda n, k: ['-stream_loop', '3'] + cue(n, k)
ins = sum((['-start_number', str(first[k]), '-framerate', str(FPS), '-i', f'{WK}/f_{k}/%04d.jpg'] for k in N), []) + cue('Call', 1) + cue('Break', 1) + cue('Freeze', 1) + loop('Howl', 1) + loop('Hail', 1) + cue('Thaw', 1)
ms = lambda s: f'adelay={int(s * 1000)}'; near = lambda far, close: f"volume='if(between(t,{a - opens},{b - opens}),{close},{far})':eval=frame,afade=t=in:d=0.6,afade=t=out:st={ends - opens - .3}:d=1.2,atrim=0:{ends - opens + 1}"
graph = ('[0:v][1:v][2:v]concat=n=3:v=1[v];' + f'[3:a]{ms(opens - 1)}[c];[4:a]{ms(opens)}[d];[5:a]{ms(opens)}[e];[6:a]{near(.7, 1.)},{ms(opens)}[f];[7:a]{near(1.2, 1.8)},{ms(opens)}[g];[8:a]volume=1.6,{ms(ends)}[h];'
         f'[c][d][e][f][g][h]amix=inputs=6:normalize=0:duration=longest,apad,atrim=0:{full},volume=0.8,alimiter=limit=0.8:level=false,afade=t=out:st={full - .5}:d=0.5[m]')
subprocess.run(['ffmpeg', '-v', 'error', '-y', *ins, '-filter_complex', graph, '-map', '[v]', '-map', '[m]', '-c:v', 'libx264', '-crf', '21', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-b:a', '160k', '-movflags', '+faststart', OUT], check=True)
