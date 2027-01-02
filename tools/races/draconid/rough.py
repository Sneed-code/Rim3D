"rough comparison sheet: the reference on top, ours under it, whole body and close-ups"
from PIL import Image,ImageDraw,ImageFont
S=500; f=ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf',24); o=Image.new('RGB',(380+5*S,4*S+40),(235,235,235)); D=ImageDraw.Draw(o); D.text((12,6),'DRACONIDS, ROUGH LOOK: your sheet above, ours below',(20,20,20),f)
for k,s in enumerate('mf'):
    b=Image.open(f'w/beside_{s}.jpg'); h=b.height//2; R=Image.open(f'w/ref_{s}.jpg'); C=Image.open(f'w/c_{s}.jpg'); t=lambda I,i:I.crop((i%4*600,i//4*600,i%4*600+600,i//4*600+600)).resize((S,S),3)
    for r,(y0,I,ix) in enumerate(((0,R,(0,4,1,2,3)),(h,C,(0,1,2,4,5)))):
        y=40+(2*k+r)*S; q=b.crop((20,y0,740,y0+h)); q=q.resize((380,int(h*380/720)),3); o.paste(Image.new('RGB',(380,S),(190,190,190)),(0,y)); o.paste(q.crop((0,0,380,min(q.height,S))),(0,y))
        for j,i in enumerate(ix): o.paste(t(I,i),(380+j*S,y))
o.save('w/rough.jpg',quality=82); print(o.size)
