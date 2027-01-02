cd /home/user/orc; export SEX=f; (python3 sculpt.py f0 f1 f2 >/tmp/c1.log 2>&1 & python3 sculpt.py f3 f4 >/tmp/c2.log 2>&1; wait); grep -h "Error\|moved" /tmp/c1.log /tmp/c2.log
python3 - <<'P'
from PIL import Image
o=Image.new('RGB',(2000,1640))
for i in range(5):
    t=Image.open(f'c_f{i}.png').convert('RGB')
    for r,(x0,b) in enumerate(((0,(170,170,530,520)),(700,(170,170,530,520)),(1400,(80,170,440,520)),(2050,(50,170,410,520)))):
        o.paste(t.crop((x0+b[0],b[1],x0+b[2],b[3])).resize((400,410)),(400*i,410*r))
o.save('/tmp/a.png')
P
