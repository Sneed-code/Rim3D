"""The ears close up: front and side, both animals."""
from PIL import Image,ImageDraw,ImageFont
F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',24); W=Image.new('RGB',(1608,1808),(18,18,18)); d=ImageDraw.Draw(W,'RGBA')
for i,(f,t) in enumerate((('r8_ear2','Leopard, front'),('r8_ear3','Leopard, side'),('v8_ear2','Grey wolf, front'),('v8_ear3','Grey wolf, side'))):
    x,y=(i%2)*808,(i//2)*908; W.paste(Image.open(f+'.png').convert('RGB'),(x,y)); w=d.textlength(t,font=F); d.rectangle((x+12,y+850,x+w+36,y+888),fill=(0,0,0,150)); d.text((x+24,y+854),t,font=F,fill=(240,240,240))
W.save('/mnt/project-files/t39zkd/kin-ears.jpg',quality=90); W.resize((1000,1124)).save('/tmp/a.jpg',quality=90)
