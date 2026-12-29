import sys; from PIL import Image,ImageDraw,ImageFont
F=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',26); ns=sys.argv[2:]
o=Image.new('RGB',(2040,50+420*len(ns)),(255,255,255)); d=ImageDraw.Draw(o)
for x,t in((110,'Yours'),(560,'In the game body'),(960,'Yours'),(1330,'In the game body, side and turned')): d.text((x,10),t,fill=(30,30,30),font=F)
for i,n in enumerate(ns): o.paste(Image.open(f't_{n}.png').convert('RGB').resize((2040,420),Image.LANCZOS),(0,50+420*i))
o.save(sys.argv[1],quality=90)
