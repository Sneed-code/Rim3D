import numpy as np,lab as L,ref
from PIL import Image,ImageDraw
# head pictures at the crops' own scale: front crop px = 320+X/4, Y/4 ; side px = 90+X/4.318, Y/4.32
def jobs(q,tag,sub=1,views=('front','side')):
    J=[]
    if 'front' in views: J.append(dict(p=q,view='front',out=f'/tmp/h_{tag}f.png',centre=(float(ref.fx(435)),float(ref.fz(135))),scale=ref.SF*4,size=(920,1080),sub=sub))
    if 'side' in views: J.append(dict(p=q,view='side',out=f'/tmp/h_{tag}s.png',centre=(float(ref.sy(200)),float(ref.sz(125))),scale=ref.SS*4.32,size=(950,1080),sub=sub))
    if 'q' in views: J.append(dict(p=q,view=(35,0),out=f'/tmp/h_{tag}q.png',centre=(0.,float(ref.fz(135))),scale=ref.SF*4,size=(920,1080),sub=sub))
    return J
def paste(tag,out,grid=False,refs=True,views=('front','side')):
    r=Image.open('face_ref.png'); rows=[]
    ms=[]
    for v in views:
        m=Image.open(f'/tmp/h_{tag}{v[0]}.png').convert('RGBA'); w=Image.new('RGBA',m.size,(255,255,255,255)); w.alpha_composite(m); ms.append(w.convert('RGB'))
    if grid:
        for m in ms:
            d=ImageDraw.Draw(m)
            for x in range(0,m.width,100): d.line([(x,0),(x,m.height)],fill=(200,0,0)); d.text((x+2,2),str(x),fill=(0,0,0))
            for y in range(0,m.height,100): d.line([(0,y),(m.width,y)],fill=(200,0,0)); d.text((2,y+2),str(y),fill=(0,0,0))
    W=Image.new('RGB',(sum(m.width for m in ms),1080*(2 if refs else 1)),(255,255,255)); 
    if refs: W.paste(r.crop((0,0,920,1080)),(0,0)); W.paste(r.crop((925,0,1875,1080)),(920,0))
    x=0
    for m in ms: W.paste(m,(x,1080 if refs else 0)); x+=m.width
    W.save(out)
