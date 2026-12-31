"""four.py out.jpg [NAME ...]: the same pieces in all four conditions, same camera, same light. Shows that wear is one number per thing (condition.py) and that no two copies carry the same marks."""
import sys,os; import proof; from proof import *; import condition as C, surface; from PIL import Image,ImageDraw,ImageFont
os.environ.setdefault('PLASTER_LOSS','1')      # no wear.py here: the shader breaks the plaster
_on=surface.on; surface.on=lambda:(setattr(surface,'FINE',True),setattr(bpy.context.scene.cycles,'max_bounces',3),_on())[-1]; os.environ.setdefault('RAW','.4')
out=os.path.abspath(sys.argv[1]); P=sys.argv[2:] or ['door','pump','pots']; X=int(os.environ.get('PX','640')); SP=int(os.environ.get('SPP','32')); LV=os.environ.get('LV','well used worn damaged').split(); T=[]; KEEP=os.environ.get('KEEP','').split()      # KEEP=door pump: use the pictures already made
WHAT=dict(well='Well kept: 60 of 100',used='Lightly used: 30 of 100',worn='Worn: 8 of 100',damaged='Damaged: 2 of 100')
for n in P:
    for i,l in enumerate(LV):
        if n in KEEP: continue
        kd.reset(11); B,cam,look=ALL[n](); at=kd.V((7.3*C.NAMES.index(l)+31*len(n),11.*C.NAMES.index(l),0)); plank=B.pop() if n=='pots' else None; o=kd.join(B,n); bpy.context.view_layer.update(); C.give({n:[o]},'street',5+i,{n:l}); o['wseed']=(.137+.2618*C.NAMES.index(l))%1
        wr,sd_=o['wear'],o['wseed']
        if l=='damaged' and n in('door','pots'): C.bite(o,n=9 if n=='door' else 8,size=.17 if n=='door' else .042)
        if plank: o=kd.join([o,plank],n); o['wear'],o['wseed']=wr,sd_
        o.location=at; bpy.context.view_layer.update(); kd.stage((52,0,38),3.4,sky=1.); g=bpy.data.materials['g'].node_tree.nodes['Principled BSDF']; g.inputs[0].default_value=(.13,.13,.135,1)
        for q in bpy.data.objects:
            if q is not o and q.type=='MESH' and q.parent is None: q.location+=at
        f=f'{out}.{n}.{l}.jpg'; kd.shot(f,tuple(kd.V(cam)+at),tuple(kd.V(look)+at),(X,X),38 if n!='door' else 40,SP,int(os.environ.get('TH','4')),.1); T.append(f)
h=X//13; W=Image.new('RGB',(X*len(LV)+6*(len(LV)-1),(X+6)*len(P)+h),(24,24,26)); d=ImageDraw.Draw(W); F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',int(h*.46))
for i,l in enumerate(LV): d.text((i*(X+6)+X/2,h/2),WHAT[l],(235,232,225),F,anchor='mm')
for j,n in enumerate(P):
    for i,l in enumerate(LV): W.paste(Image.open(f'{out}.{n}.{l}.jpg').convert('RGB').resize((X,X)),(i*(X+6),h+j*(X+6)))
W.save(out,quality=92)
