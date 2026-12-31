"eyes, nose and mouth of each head beside the picture, enlarged: python3 eyecmp.py f0 f1 ..  -> /tmp/eye.png"
import sys; from PIL import Image
T=sys.argv[1]; N=sys.argv[2:]; o=Image.new('RGB',(1700,656*len(N)),'white')
for i,n in enumerate(N):
    r=Image.open(f'{T}_{n}.png').convert('RGB'); k=r.width/3400
    for j,x in enumerate((0,700)):
        c=r.crop((int((x+165)*k),int(210*k),int((x+535)*k),int(500*k))).resize((840,656),Image.LANCZOS); o.paste(c,(j*855,i*656))
o.save('/tmp/eye.png')
