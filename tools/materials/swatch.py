"""swatch.py out.jpg NAME ...: every material as it is used: a small plate with a frame, a groove, a round boss, rivets and a ring, seen from .55 m under the surface rule. This is the picture to judge a material by (metal has edges, hollows and round forms to shine on)."""
import sys,os; D=os.environ.get('OUT','/home/user/astra/dock'); os.chdir(D); sys.path.insert(0,D+'/tools')
import bpy,kd,math; from PIL import Image,ImageDraw
out=sys.argv[1]; M=sys.argv[2:]; S=int(os.environ.get('PX','330')); dist=float(os.environ.get('DIST','.55')); os.makedirs('work_gate',exist_ok=True)
os.environ.setdefault('RAW','.5'); import surface; _on=surface.on
def on(): surface.FINE=True; bpy.context.scene.cycles.max_bounces=2; bpy.context.scene.render.use_persistent_data=True; _on()
surface.on=on
for m in M:
    kd.reset(3); B=[kd.box((.46,.03,.46),(0,0,.23),m,.004,grain='z'),kd.box((.46,.03,.05),(0,-.02,.435),m,.004,grain='x'),kd.box((.46,.03,.05),(0,-.02,.025),m,.004,grain='x'),kd.box((.05,.03,.36),(-.205,-.02,.23),m,.004,grain='z'),kd.box((.05,.03,.36),(.205,-.02,.23),m,.004,grain='z')]
    b=kd.lathe([(0,.045),(.03,.041),(.055,.028),(.068,.012),(.075,.006),(.084,.005),(.088,0)],(0,0,0),m,40); b.data.transform(kd.M.Rotation(math.radians(90),4,'X')); b.location=(-.06,-.015,.28); B.append(b)
    B.append(kd.tube([(.10+.045*math.cos(a*math.pi/12),-.035,.16+.045*math.sin(a*math.pi/12)) for a in range(25)],.009,m,12))
    for x in(-.205,.205):
        for z in(.03,.43):
            r=kd.lathe([(0,.009),(.006,.008),(.011,.003),(.012,0)],(0,0,0),m,16); r.data.transform(kd.M.Rotation(math.radians(90),4,'X')); r.location=(x,-.035,z); B.append(r)
    bpy.context.view_layer.update(); o=kd.join(B,'swatch'); kd.stage((55,0,-35),3.4,ground=False,sky=1.); kd.shot(f'work_gate/sw_{m}.jpg',(.10,-dist,.30),(0,0,.23),(S,S),45,int(os.environ.get('SPP','20')),int(os.environ.get('TH','2')),.1)
w=min(6,len(M)); h=-(-len(M)//w); 
I=Image.new('RGB',(w*S,h*(S+22)),(20,20,20)); dr=ImageDraw.Draw(I)
for i,m in enumerate(M): I.paste(Image.open(f'work_gate/sw_{m}.jpg').resize((S,S)),(i%w*S,i//w*(S+22)+22)); dr.text((i%w*S+6,i//w*(S+22)+5),m,fill=(255,255,255))
I.save(out,quality=92)

def shine(f):
    """brightest to darkest over the plate, fine grain left out: metal under 4.4 has stopped being metal"""
    import numpy as np; from scipy.ndimage import gaussian_filter as G
    a=np.asarray(Image.open(f).convert('RGB').resize((270,270),Image.LANCZOS)).astype('f')/255; l=G(((a**2.2)@np.array([.2126,.7152,.0722]))[25:240,15:265],5); p=np.percentile(l,[10,95]); return float(p[1]/p[0])
import sheet_check as SC
bad=[(m,round(q,1)) for m in M if SC.CAT.get(m,{}).get('family')=='metal' and m not in SC.RAW for q in [shine(f'work_gate/sw_{m}.jpg')] if q<4.4]
print('SHINE', 'ok' if not bad else 'FAIL '+str(bad)); sys.exit(bool(bad))
