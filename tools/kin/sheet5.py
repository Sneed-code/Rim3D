"""Fox-kin and the new eyes: one sheet."""
from PIL import Image,ImageDraw,ImageFont
F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',26); G=12; w=2400; W=Image.new('RGB',(w,3000),(18,18,18)); d=ImageDraw.Draw(W,'RGBA')
def put(f,box,x,y,ww,hh,t):
    a=Image.open(f+'.png').convert('RGB'); a=a.crop(box) if box else a; W.paste(a.resize((ww,hh),Image.LANCZOS),(x,y)); n=d.textlength(t,font=F); d.rectangle((x+12,y+hh-52,x+n+36,y+hh-12),fill=(0,0,0,150)); d.text((x+24,y+hh-48),t,font=F,fill=(240,240,240))
y=0
def row(items,hh):
    global y
    asp=[(b[2]-b[0])/(b[3]-b[1]) for _,b,_ in items]; hh=int((w-G*(len(items)-1))/sum(asp)); x=0
    for (f,b,t),a in zip(items,asp): ww=int(hh*a) if (f,b,t)!=items[-1] else w-x; put(f,b,x,y,ww,hh,t); x+=ww+G
    y+=hh+G
row([('s1_face',(60,0,800,660),'Fox-kin, red, woman'),('s2_q',(110,40,790,646),'Red, man'),('s3_front',(130,110,600,1000),'')][:2],0)
row([('s3_front',(140,150,560,900),'Whole body'),('s3_back',(140,150,560,900),'Tail'),('s5_face2',(60,0,760,720) ,'Silver, man'),('s6_face',(100,0,760,660),'Arctic, woman'),('s7_face',(60,0,760,720),'Sand, man')],0)
e=lambda n,s:(n,)+tuple([s])
row([('y1_eye',(150,270,650,570),'Panther: round pupil'),('y2_eye',(150,270,650,570),'Wolf: round pupil'),('y3_eye',(150,270,650,570),'Fox: upright slit')],0)
row([('y4_eyel',(150,270,650,570),'Snow leopard, man'),('y5_eyel',(150,270,650,570),'Black wolf, man'),('y6_eyel',(150,270,650,570),'Arctic fox, man')],0)
W=W.crop((0,0,w,y-G)); print(W.size); W.save('/tmp/kin-fox-eyes.jpg',quality=90); W.resize((1500,int(1500*W.size[1]/w))).save('/tmp/a.jpg',quality=88)
