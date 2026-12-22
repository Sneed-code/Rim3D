from PIL import Image,ImageDraw,ImageFont
f=lambda s:ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',s)
W=['astra','astratech','coil']; N=["Astra: chain shotgun (the starting gun)","Astra: tech shotgun","Claude: coil shotgun (new variant)"]
cw=960; a=Image.new('RGB',(cw*3,60+420+540+600+600),(24,27,32)); d=ImageDraw.Draw(a)
for i,(w,n) in enumerate(zip(W,N)):
    d.text((cw*i+20,14),n,font=f(28),fill=(235,235,235)); y=60
    for v,h in (('side',420),('front',540),('receiver',600),('muzzle',600)): a.paste(Image.open(f'/root/work/r/{w}_{v}.png').convert('RGB').resize((cw-4,h-4),Image.LANCZOS),(cw*i,y)); y+=h
a.save('/root/work/r/compare.jpg',quality=92)
