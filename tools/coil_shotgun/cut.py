"""Film frames + cues -> mp4: python3 cut.py <sound work dir> <Astra Guns_Sounds_A/> <out.mp4>
Shot and charge from set 2, overcharge from set 1, reload from Astra's cues (sneed's picks)."""
import sys, os, subprocess
import numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter, ImageChops
H = os.path.dirname(os.path.abspath(__file__)); snd, A, out = sys.argv[1:4]; sys.path[:0] = [H, H+'/sounds']; sys.argv = ['x', A]
import film
os.chdir(snd)
from demo import load, mix, fade, write, R
W = os.environ.get('COIL_WORK', os.path.expanduser('~/work/'))
v2 = lambda c, k: load(f'out2/{c}/{c}_{k:02d}.wav'); v1 = lambda c, k: load(f'out/{c}/{c}_{k:02d}.wav'); a = lambda c, k: load(f'{A}TechShotgun_{c}/TechShotgun_{c}_{k:02d}.wav')
ev = []; nc = nf = nl = nv = 0
for name, f, n in film.PLAN:
    t = f/30
    if name == 'Charge': nc += 1; ev.append((t, v2('Charge', nc), .62))
    if name == 'ChargeHold': ev.append((t, fade(v2('HoldLoop', 1)[:int(n/30*R)], .04, .01), .62))
    if name == 'Overcharge': ev.append((t, v1('Overcharge', 1)[:int(n/30*R)], .62))
    if name == 'FireFull': nf += 1; nv += 1; ev += [(t, v2('Shot_Full', nf), 1.), (t+.1, v2('PelletHits_Metal', nf), .34), (t+.5, a('Vent', nv), .5)]
    if name == 'Fire': nl += 1; ev += [(t, v2('Shot_Low', nl), .8), (t+.09, v2('PelletHits_Stone', nl), .34)]
    if name == 'Reload': ev += [(t+4/30, a('CellOut', 1), .8), (t+36/30, a('CellIn', 1), .8), (t+55/30, a('PrimeSwitch', 1), .7)]
write(W+'film.wav', mix(ev, film.END/30))
LABEL = {'Charge': 'charge: three coils lock, 1.2 s', 'ChargeHold': 'hold', 'Overcharge': 'held too long', 'FireFull': 'full shot, 12 pellets', 'Fire': 'quick tap', 'Reload': 'reload'}
ft = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf', 20)
p = subprocess.Popen(['ffmpeg', '-y', '-loglevel', 'error', '-f', 'rawvideo', '-pix_fmt', 'rgb24', '-s', '960x540', '-r', '30', '-i', '-', '-i', W+'film.wav', '-c:v', 'libx264', '-crf', '18', '-preset', 'medium', '-pix_fmt', 'yuv420p', '-c:a', 'aac', '-b:a', '192k', '-shortest', '-movflags', '+faststart', out], stdin=subprocess.PIPE)


def bloom(im):
    "light spill from the brightest pixels, done at quarter size"
    w, h = im.size; q = im.resize((w//4, h//4), Image.BOX); s = q.point(lambda v: max(0, v-175)*3).convert('RGB'); r = q.split(); keep = r[2].point(lambda v: 255 if v > 200 else 0); s = Image.composite(s, Image.new('RGB', s.size), keep)
    b = ImageChops.add(s.filter(ImageFilter.GaussianBlur(w/160)), s.filter(ImageFilter.GaussianBlur(w/45)), 2); return ImageChops.screen(im, b.resize((w, h), Image.BICUBIC))


for f in range(film.END):
    im = Image.open(W+f'film/{f:04d}.png').convert('RGB')
    if f < film.ACT:      # the wide shot sits high: move it down over the plain backdrop
        o = Image.new('RGB', im.size, im.getpixel((6, 6))); o.paste(im, (0, round(80*(1-(1190-film.camera(f)[2])/500)))); im = o
    im = bloom(im); n = next((q[0] for q in film.PLAN if q[1] <= f < q[1]+q[2]), None)
    if n: ImageDraw.Draw(im).text((28, 496), LABEL[n], font=ft, fill=(225, 228, 230))
    p.stdin.write(im.tobytes())
p.stdin.close(); assert p.wait() == 0; print(out, os.path.getsize(out)//1024, 'KB')
