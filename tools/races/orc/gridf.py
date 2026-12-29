from PIL import Image,ImageDraw
def g(f,cx,x0,x1,y0,y1,k,out,sgn=1):
    m=Image.open(f).convert('RGB').crop((x0,y0,x1,y1)).resize(((x1-x0)*k,(y1-y0)*k),3); d=ImageDraw.Draw(m)
    for y in range(-(-y0//20)*20,y1,20): d.line([(0,(y-y0)*k),(m.width,(y-y0)*k)],fill=(255,0,0) if y%100==0 else (200,120,90)); d.text((2,(y-y0)*k),str(y),fill=(0,0,255))
    for h in range(0,240,20):
        x=(cx+sgn*h-x0)*k
        if 0<=x<m.width: d.line([(x,0),(x,m.height)],fill=(255,0,0) if h%100==0 else (200,120,90)); d.text((x+1,2),str(h),fill=(0,0,255))
    return m
a=g('refF.png',1055,1050,1245,250,720,3,'')
b=g('refF.png',1055,1050,1245,660,1245,3,'')
o=Image.new('RGB',(a.width+b.width+20,max(a.height,b.height)),'white'); o.paste(a,(0,0)); o.paste(b,(a.width+20,0)); o.save('/tmp/g1.png')
a=g('refS.png',1337,1332,1500,220,600,3,''); b=g('refS.png',1337,1332,1450,560,1010,3,'')
o=Image.new('RGB',(a.width+b.width+20,max(a.height,b.height)),'white'); o.paste(a,(0,0)); o.paste(b,(a.width+20,0)); o.save('/tmp/g2.png')
