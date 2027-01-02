cd /home/user/drac; for i in $(seq 110); do [ -f w/beside_m.jpg ] && [ -f w/beside_f.jpg ] && break; sleep 1; done; sleep .5; grep -h Error w/lm w/lf
python3 -c "
from PIL import Image
a=[Image.open(f'w/beside_{s}.jpg') for s in 'mf']; b=[i.crop((0,i.height//2,i.width,i.height)) for i in a]; b=[i.resize((1500,int(i.height*1500/i.width))) for i in b]
o=Image.new('RGB',(1500,sum(i.height for i in b))); y=0
for i in b: o.paste(i,(0,y)); y+=i.height
o.save('w/two.jpg'); b=[Image.open(f'w/hd_{s}.jpg') for s in 'mf']; o=Image.new('RGB',(b[0].width,1200)); o.paste(b[0],(0,0)); o.paste(b[1],(0,600)); o.save('w/hd.jpg')"
