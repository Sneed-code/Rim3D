"""The finished sheet: heads on top, whole bodies and close-ups below."""
from PIL import Image,ImageDraw,ImageFont
F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',26); W=2400; pad=8
def row(items,h=None):
    I=[(Image.open(f+'.png').convert('RGB'),t,c) for f,t,c in items]; I=[(i.crop(c) if c else i,t) for i,t,c in I]
    k=(W-pad*(len(I)-1))/sum(i.width/i.height for i,_ in I); r=Image.new('RGB',(W,round(k)),(18,18,18)); x=0
    for i,t in I:
        i=i.resize((round(k*i.width/i.height),round(k)),Image.LANCZOS); r.paste(i,(x,0)); d=ImageDraw.Draw(r,'RGBA'); w=d.textlength(t,font=F); d.rectangle((x+12,r.height-52,x+w+36,r.height-12),fill=(0,0,0,150)); d.text((x+24,r.height-47),t,font=F,fill=(240,240,240)); x+=i.width+pad
    return r
b=(0,60,800,860)
R=[row([('r1_face','Leopard, woman',b),('r4_face2','Cougar, man',b),('r2_face2','Black panther, man, snarling',b),('r9_front','Snow leopard, woman',b)]),
   row([('v1_face','Grey wolf, woman',b),('v2_front','Grey wolf, man',b),('v4_face2','Red wolf, woman',b),('v3_side','Black wolf, man, snarling',b)]),
   row([('r5_front','Leopard, woman',(60,60,600,960)),('r5_back','Tail and back',(60,60,600,960)),('v6_front','Black wolf, man',(40,60,580,960)),('v6_back','Tail and back',(40,60,580,960)),('r8_ear2','Ear with its canal',(200,0,740,900))])]
o=Image.new('RGB',(W,sum(r.height for r in R)+pad*2),(18,18,18)); y=0
for r in R: o.paste(r,(0,y)); y+=r.height+pad
o.save('/mnt/project-files/t39zkd/kin-sheet-2.jpg',quality=90); print(o.size); o.resize((1500,round(1500*o.height/W))).save('/tmp/a.jpg',quality=90)
