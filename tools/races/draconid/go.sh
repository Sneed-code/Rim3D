cd /home/user/drac; . ./env.sh; rm -f w/beside*; (timeout 400 bash all.sh $1 > w/all.log 2>&1 &); for i in $(seq 112); do [ -f w/beside_m.jpg ] && [ -f w/beside_f.jpg ] && break; grep -q Error w/all.log && break; sleep 1; done; sleep .5; grep -h Error -B4 w/lm w/lf
python3 -c "
from PIL import Image
a=[Image.open(f'w/beside_{s}.jpg') for s in 'mf']
b=[i.crop((0,i.height//2,i.width,i.height)) for i in a]; b=[i.resize((1500,int(i.height*1500/i.width))) for i in b]
o=Image.new('RGB',(1500,sum(i.height for i in b))); y=0
for i in b: o.paste(i,(0,y)); y+=i.height
o.save('w/two.jpg')"
