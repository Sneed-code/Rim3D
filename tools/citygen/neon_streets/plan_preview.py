# Plan view of StreetDress output: surfaces textured from scan crops, decals, prop footprints + labels.
import json,sys,glob,math
from PIL import Image,ImageDraw,ImageFont
dj,cx,cy,R,out=sys.argv[1],float(sys.argv[2]),float(sys.argv[3]),float(sys.argv[4]),sys.argv[5]
PPM=24; N=int(2*R*PPM)
D=json.load(open(dj)); T=json.load(open('/work/neon/NS/p2/out/assets/street_textures.json'))['layers']
img=Image.new('RGB',(N,N),(25,25,28)); dr=ImageDraw.Draw(img,'RGBA')
def P(x,y): return ((x-cx+R)*PPM,(R-(y-cy))*PPM)
def rect(o,l,w):
    c,s=math.cos(math.radians(o['yaw'])),math.sin(math.radians(o['yaw']))
    return [P(o['x']+c*u-s*v,o['y']+s*u+c*v) for u,v in((-l/2,-w/2),(l/2,-w/2),(l/2,w/2),(-l/2,w/2))]
tx={}
def tex(k):
    if k in tx: return tx[k]
    L=T.get(k,{}); f=sorted(glob.glob(f"/work/neon/tex1k/{L.get('id','x')}/*_diff_*.jpg"))
    if f:
        im=Image.open(f[0]); t=max(.5,L.get('tileMetres',2)); px=max(8,int(t*PPM)); tx[k]=im.resize((px,px))
    else: tx[k]=None
    return tx[k]
near=lambda o:abs(o['x']-cx)<R+3 and abs(o['y']-cy)<R+3
for s in D['surfaces']:
    if not near(s): continue
    poly=rect(s,s['length']+.05,s['width']); t=tex(s['primary'])
    m=Image.new('L',(N,N),0); ImageDraw.Draw(m).polygon(poly,fill=255)
    bb=[int(min(p[0] for p in poly)),int(min(p[1] for p in poly)),int(max(p[0] for p in poly))+1,int(max(p[1] for p in poly))+1]
    bb=[max(0,bb[0]),max(0,bb[1]),min(N,bb[2]),min(N,bb[3])]
    if bb[2]<=bb[0] or bb[3]<=bb[1]: continue
    if t is None: img.paste((120,120,115),bb,m.crop(bb)); continue
    tile=Image.new('RGB',(bb[2]-bb[0],bb[3]-bb[1]))
    for i in range(0,tile.width,t.width):
        for j in range(0,tile.height,t.height): tile.paste(t,(i,j))
    if s['zone']=='kerb': tile=Image.blend(tile,Image.new('RGB',tile.size,(200,200,190)),.15)
    img.paste(tile,bb,m.crop(bb))
for d in D['decals']:
    if not near(d): continue
    i=d['id']; c=(10,12,16,150) if 'puddle' in i else (230,225,200,170) if 'paint' in i and 'yellow' not in i else (220,170,30,170) if 'yellow' in i else (40,80,20,140) if 'moss' in i else (90,60,25,150) if ('leaf' in i or 'frond' in i) else (0,0,0,120)
    dr.polygon(rect(d,d['l'],d['w']),fill=c)
CAT={'drainage':(60,160,255),'lighting':(255,200,60),'sign':(255,80,80),'barrier':(200,200,200),'greenery':(60,220,90),'commercial':(255,120,220),'seating':(160,110,60)}
fnt=ImageFont.load_default()
for p in D['props']:
    if not near(p): continue
    f=p['footprint']; c=CAT.get(p['category'],(180,140,255))
    dr.polygon(rect(p,max(f[0],.3),max(f[1],.3)),fill=c+(220,),outline=(0,0,0,255))
    x,y=P(p['x'],p['y']); dr.text((x+4,y-4),p['id'].replace('Thalassa','T.').replace('Street','S.')[:16],fill=(255,255,255,230),font=fnt)
dr.rectangle([0,0,N,18],fill=(0,0,0,200)); dr.text((6,4),f"StreetDress C3 plan, {2*R:.0f} m square at ({cx:.0f},{cy:.0f}); props coloured: blue drain, yellow light, red sign, grey barrier, green plant, pink shop",fill=(255,255,255),font=fnt)
img.save(out,quality=88)
